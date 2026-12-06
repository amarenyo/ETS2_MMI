#include "screen_fit.h"
#include "../scs_logging.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

using namespace scs_logging;

namespace mmi::screen_fit {
namespace {

struct Elem {
    std::string semantic;
    UINT index = 0;
    DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
    UINT slot = 0;
    UINT offset = 0;
};

struct Geometry {
    bool tried = false;
    bool ok = false;
    double uvMin[2] = {0, 0}, uvMax[2] = {1, 1};
    double lenU = 1, lenV = 1;  // Physical length of one texture unit along u and v
    bool orientOk = false;      // Orientation worked out from the mesh itself
    int rightAxis = 0, rightSign = 1, upAxis = 1, upSign = 1;
};

struct DrawSig {
    void* vb;
    void* ib;
    UINT count, start;
    INT base;
    ULONGLONG lastSeen;
};

std::mutex g_mx;
bool g_enabled = true;
int g_mode = 1;  // 0 off, 1 apply, 2 measure and log only
std::unordered_map<ID3D11InputLayout*, std::vector<Elem>> g_layouts;
Geometry g_geo;
std::vector<DrawSig> g_seen;
int g_attempts = 0;
ULONGLONG g_resetTick = 0;
double g_bestArea = 0;
ScreenFit g_fit;

// ---- vertex formats -------------------------------------------------------------------------------------------

float HalfToFloat(uint16_t h)
{
    uint32_t sign = (h >> 15) & 1, exp = (h >> 10) & 31, mant = h & 1023;
    float v;
    if (exp == 0) v = std::ldexp(static_cast<float>(mant), -24);
    else if (exp == 31) v = mant ? NAN : INFINITY;
    else v = std::ldexp(static_cast<float>(mant | 1024), static_cast<int>(exp) - 25);
    return sign ? -v : v;
}

UINT FormatBytes(DXGI_FORMAT f)
{
    switch (f)
    {
    case DXGI_FORMAT_R32G32B32A32_FLOAT: case DXGI_FORMAT_R32G32B32A32_UINT: case DXGI_FORMAT_R32G32B32A32_SINT: return 16;
    case DXGI_FORMAT_R32G32B32_FLOAT: case DXGI_FORMAT_R32G32B32_UINT: case DXGI_FORMAT_R32G32B32_SINT: return 12;
    case DXGI_FORMAT_R32G32_FLOAT: case DXGI_FORMAT_R32G32_UINT: case DXGI_FORMAT_R32G32_SINT:
    case DXGI_FORMAT_R16G16B16A16_FLOAT: case DXGI_FORMAT_R16G16B16A16_UNORM: case DXGI_FORMAT_R16G16B16A16_SNORM:
    case DXGI_FORMAT_R16G16B16A16_UINT: case DXGI_FORMAT_R16G16B16A16_SINT: return 8;
    case DXGI_FORMAT_R16_FLOAT: case DXGI_FORMAT_R16_UNORM: case DXGI_FORMAT_R16_SNORM: case DXGI_FORMAT_R16_UINT:
    case DXGI_FORMAT_R16_SINT: case DXGI_FORMAT_R8G8_UNORM: case DXGI_FORMAT_R8G8_SNORM: return 2;
    case DXGI_FORMAT_R8_UNORM: case DXGI_FORMAT_R8_UINT: return 1;
    default: return 4;
    }
}

bool DecodeAttribute(const uint8_t* p, DXGI_FORMAT f, float out[4], int& n)
{
    out[0] = out[1] = out[2] = out[3] = 0;
    auto s16 = [&](int i) { int16_t v; memcpy(&v, p + 2 * i, 2); return v; };
    auto u16 = [&](int i) { uint16_t v; memcpy(&v, p + 2 * i, 2); return v; };
    switch (f)
    {
    case DXGI_FORMAT_R32G32B32A32_FLOAT: n = 4; memcpy(out, p, 16); return true;
    case DXGI_FORMAT_R32G32B32_FLOAT: n = 3; memcpy(out, p, 12); return true;
    case DXGI_FORMAT_R32G32_FLOAT: n = 2; memcpy(out, p, 8); return true;
    case DXGI_FORMAT_R16G16B16A16_FLOAT: n = 4; for (int i = 0; i < 4; ++i) out[i] = HalfToFloat(u16(i)); return true;
    case DXGI_FORMAT_R16G16_FLOAT: n = 2; for (int i = 0; i < 2; ++i) out[i] = HalfToFloat(u16(i)); return true;
    case DXGI_FORMAT_R16G16B16A16_SNORM: n = 4; for (int i = 0; i < 4; ++i) out[i] = (std::max)(s16(i) / 32767.0f, -1.0f); return true;
    case DXGI_FORMAT_R16G16_SNORM: n = 2; for (int i = 0; i < 2; ++i) out[i] = (std::max)(s16(i) / 32767.0f, -1.0f); return true;
    case DXGI_FORMAT_R16G16B16A16_UNORM: n = 4; for (int i = 0; i < 4; ++i) out[i] = u16(i) / 65535.0f; return true;
    case DXGI_FORMAT_R16G16_UNORM: n = 2; for (int i = 0; i < 2; ++i) out[i] = u16(i) / 65535.0f; return true;
    case DXGI_FORMAT_R16G16B16A16_SINT: n = 4; for (int i = 0; i < 4; ++i) out[i] = (float)s16(i); return true;
    case DXGI_FORMAT_R16G16_SINT: n = 2; for (int i = 0; i < 2; ++i) out[i] = (float)s16(i); return true;
    case DXGI_FORMAT_R16G16B16A16_UINT: n = 4; for (int i = 0; i < 4; ++i) out[i] = (float)u16(i); return true;
    case DXGI_FORMAT_R16G16_UINT: n = 2; for (int i = 0; i < 2; ++i) out[i] = (float)u16(i); return true;
    case DXGI_FORMAT_R8G8B8A8_UNORM: n = 4; for (int i = 0; i < 4; ++i) out[i] = p[i] / 255.0f; return true;
    case DXGI_FORMAT_R8G8B8A8_SNORM: n = 4; for (int i = 0; i < 4; ++i) out[i] = (std::max)(static_cast<int8_t>(p[i]) / 127.0f, -1.0f); return true;
    default: return false;
    }
}

std::string Upper(std::string s)
{
    for (auto& c : s) c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
    return s;
}

// Copies range from GPU buffer to CPU
bool ReadRange(ID3D11DeviceContext* ctx, ID3D11Buffer* src, UINT start, UINT len, std::vector<uint8_t>& out)
{
    D3D11_BUFFER_DESC sd{};
    src->GetDesc(&sd);
    if (len == 0 || len > 16u * 1024 * 1024 || start > sd.ByteWidth || len > sd.ByteWidth - start) return false;
    ID3D11Device* dev = nullptr;
    ctx->GetDevice(&dev);
    if (!dev) return false;
    D3D11_BUFFER_DESC d{};
    d.ByteWidth = len;
    d.Usage = D3D11_USAGE_STAGING;
    d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ID3D11Buffer* staging = nullptr;
    bool ok = SUCCEEDED(dev->CreateBuffer(&d, nullptr, &staging));
    dev->Release();
    if (!ok) return false;
    D3D11_BOX box{start, 0, 0, start + len, 1, 1};
    ctx->CopySubresourceRegion(staging, 0, 0, 0, 0, src, 0, &box);
    D3D11_MAPPED_SUBRESOURCE m{};
    ok = SUCCEEDED(ctx->Map(staging, 0, D3D11_MAP_READ, 0, &m));
    if (ok)
    {
        out.assign(static_cast<const uint8_t*>(m.pData), static_cast<const uint8_t*>(m.pData) + len);
        ctx->Unmap(staging, 0);
    }
    staging->Release();
    return ok;
}

// Gauss-Jordan 3x4 solve
bool Solve3(double a[3][4])
{
    for (int i = 0; i < 3; ++i)
    {
        int piv = i;
        for (int r = i + 1; r < 3; ++r)
        {
            if (std::fabs(a[r][i]) > std::fabs(a[piv][i])) piv = r;
        }
        if (std::fabs(a[piv][i]) < 1e-12) return false;
        if (piv != i)
        {
            for (int c = 0; c < 4; ++c) std::swap(a[i][c], a[piv][c]);
        }
        for (int r = 0; r < 3; ++r)
        {
            if (r == i) continue;
            double f = a[r][i] / a[i][i];
            for (int c = i; c < 4; ++c) a[r][c] -= f * a[i][c];
        }
    }
    for (int i = 0; i < 3; ++i) a[i][3] /= a[i][i];
    return true;
}

struct Vertex {
    double p[3];
    double uv[2];
};

struct Surface {
    double uvMin[2], uvMax[2];
    double lenU, lenV;
    double dU[3], dV[3];
    double error;
};

bool FitSurface(const std::vector<Vertex>& verts, Surface& s)
{
    if (verts.size() < 3) return false;
    s.uvMin[0] = s.uvMin[1] = 1e30;
    s.uvMax[0] = s.uvMax[1] = -1e30;
    double n[3][3] = {}, rhs[3][3] = {};
    for (const Vertex& v : verts)
    {
        for (int k = 0; k < 2; ++k)
        {
            s.uvMin[k] = (std::min)(s.uvMin[k], v.uv[k]);
            s.uvMax[k] = (std::max)(s.uvMax[k], v.uv[k]);
        }
        const double basis[3] = {1.0, v.uv[0], v.uv[1]};
        for (int r = 0; r < 3; ++r)
        {
            for (int c = 0; c < 3; ++c) n[r][c] += basis[r] * basis[c];
            for (int k = 0; k < 3; ++k) rhs[k][r] += basis[r] * v.p[k];
        }
    }
    double coef[3][3];
    for (int k = 0; k < 3; ++k)
    {
        double a[3][4];
        for (int r = 0; r < 3; ++r)
        {
            for (int c = 0; c < 3; ++c) a[r][c] = n[r][c];
            a[r][3] = rhs[k][r];
        }
        if (!Solve3(a)) return false;
        for (int c = 0; c < 3; ++c) coef[k][c] = a[c][3];
    }
    for (int k = 0; k < 3; ++k)
    {
        s.dU[k] = coef[k][1];
        s.dV[k] = coef[k][2];
    }
    s.lenU = std::sqrt(coef[0][1] * coef[0][1] + coef[1][1] * coef[1][1] + coef[2][1] * coef[2][1]);
    s.lenV = std::sqrt(coef[0][2] * coef[0][2] + coef[1][2] * coef[1][2] + coef[2][2] * coef[2][2]);
    double err = 0;
    for (const Vertex& v : verts)
    {
        for (int k = 0; k < 3; ++k)
        {
            double d = v.p[k] - (coef[k][0] + coef[k][1] * v.uv[0] + coef[k][2] * v.uv[1]);
            err += d * d;
        }
    }
    const double pu = s.lenU * (s.uvMax[0] - s.uvMin[0]), pv = s.lenV * (s.uvMax[1] - s.uvMin[1]);
    const double diag = std::sqrt(pu * pu + pv * pv);
    if (!(diag > 0) || !std::isfinite(diag)) return false;
    s.error = std::sqrt(err / verts.size()) / diag;
    return std::isfinite(s.error);
}

bool PlausibleSurface(const Surface& s)
{
    const double du = s.uvMax[0] - s.uvMin[0], dv = s.uvMax[1] - s.uvMin[1];
    if (!(du > 0.02 && dv > 0.02 && s.lenU > 0 && s.lenV > 0)) return false;
    if (s.uvMin[0] < -0.05 || s.uvMin[1] < -0.05 || s.uvMax[0] > 1.05 || s.uvMax[1] > 1.05) return false;
    const double aspect = (s.lenU * du) / (s.lenV * dv);
    return aspect > 0.1 && aspect < 10.0;
}

bool OrientationFromSurface(const Surface& s, int& rightAxis, int& rightSign, int& upAxis, int& upSign)
{
    auto dot = [](const double* a, const double* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
    auto cross = [](const double* a, const double* b, double* o) {
        o[0] = a[1] * b[2] - a[2] * b[1];
        o[1] = a[2] * b[0] - a[0] * b[2];
        o[2] = a[0] * b[1] - a[1] * b[0];
    };
    auto normalize = [&](double* v) {
        double l = std::sqrt(dot(v, v));
        if (!(l > 1e-12)) return false;
        for (int k = 0; k < 3; ++k) v[k] /= l;
        return true;
    };
    double n[3];
    cross(s.dU, s.dV, n);
    if (!normalize(n)) return false;
    if (n[2] < 0)
    {
        for (double& c : n) c = -c;
    }
    if (std::fabs(n[2]) < 0.15) return false;
    double up[3] = {0, 1, 0};
    const double along = n[1];
    for (int k = 0; k < 3; ++k) up[k] -= along * n[k];
    if (!normalize(up) || std::sqrt(dot(up, up)) < 0.5) return false;
    if (std::fabs(n[1]) > 0.9) return false;
    double right[3];
    cross(up, n, right);
    if (!normalize(right)) return false;

    const double g11 = dot(s.dU, s.dU), g12 = dot(s.dU, s.dV), g22 = dot(s.dV, s.dV);
    const double det = g11 * g22 - g12 * g12;
    if (std::fabs(det) < 1e-18) return false;
    auto toUV = [&](const double* d, double& du, double& dv) {
        const double a = dot(s.dU, d), b = dot(s.dV, d);
        du = (g22 * a - g12 * b) / det;
        dv = (-g12 * a + g11 * b) / det;
    };
    double ru, rv, uu, uv;
    toUV(right, ru, rv);
    toUV(up, uu, uv);
    ru *= s.lenU;
    rv *= s.lenV;
    uu *= s.lenU;
    uv *= s.lenV;
    const bool rightIsU = std::fabs(ru) >= std::fabs(rv), upIsU = std::fabs(uu) >= std::fabs(uv);
    const double rMain = rightIsU ? ru : rv, rOther = rightIsU ? rv : ru;
    const double uMain = upIsU ? uu : uv, uOther = upIsU ? uv : uu;
    if (rightIsU == upIsU || std::fabs(rMain) < 2.0 * std::fabs(rOther) || std::fabs(uMain) < 2.0 * std::fabs(uOther))
    {
        return false;
    }
    rightAxis = rightIsU ? 0 : 1;
    rightSign = rMain > 0 ? 1 : -1;
    upAxis = upIsU ? 0 : 1;
    upSign = uMain > 0 ? 1 : -1;
    return true;
}

struct Source {
    const std::vector<uint8_t>* bytes = nullptr;
    UINT stride = 0;
};

bool DecodeVertices(const std::vector<uint32_t>& unique, uint32_t minV, const Source& pos, UINT posOffset, DXGI_FORMAT posFormat,
                    const Source& uv, UINT uvOffset, DXGI_FORMAT uvFormat, std::vector<Vertex>& out)
{
    out.clear();
    for (uint32_t v : unique)
    {
        size_t po = static_cast<size_t>(v - minV) * pos.stride + posOffset;
        size_t uo = static_cast<size_t>(v - minV) * uv.stride + uvOffset;
        if (po + FormatBytes(posFormat) > pos.bytes->size() || uo + FormatBytes(uvFormat) > uv.bytes->size()) return false;
        float a[4], b[4];
        int na = 0, nb = 0;
        if (!DecodeAttribute(pos.bytes->data() + po, posFormat, a, na) || na < 3 ||
            !DecodeAttribute(uv.bytes->data() + uo, uvFormat, b, nb) || nb < 2)
        {
            return false;
        }
        Vertex vx{};
        for (int k = 0; k < 3; ++k) vx.p[k] = a[k];
        vx.uv[0] = b[0];
        vx.uv[1] = b[1];
        if (!std::isfinite(vx.p[0] + vx.p[1] + vx.p[2] + vx.uv[0] + vx.uv[1])) return false;
        if (std::fabs(vx.p[0]) > 1e5 || std::fabs(vx.p[1]) > 1e5 || std::fabs(vx.p[2]) > 1e5) return false;
        out.push_back(vx);
    }
    return out.size() >= 3;
}

const DXGI_FORMAT kPositionGuesses[] = {
    DXGI_FORMAT_R32G32B32_FLOAT, DXGI_FORMAT_R16G16B16A16_FLOAT, DXGI_FORMAT_R16G16B16A16_SNORM, DXGI_FORMAT_R32G32B32A32_FLOAT
};
const DXGI_FORMAT kUvGuesses[] = {
    DXGI_FORMAT_R32G32_FLOAT, DXGI_FORMAT_R16G16_FLOAT, DXGI_FORMAT_R16G16_UNORM, DXGI_FORMAT_R16G16_SNORM
};

struct Layout {
    UINT posOffset = 0, uvOffset = 0;
    DXGI_FORMAT posFormat = DXGI_FORMAT_UNKNOWN, uvFormat = DXGI_FORMAT_UNKNOWN;
    bool guessed = false;
    double error = 0;
};

bool GuessLayout(const std::vector<uint32_t>& unique, uint32_t minV, const Source& src, Layout& best)
{
    best.error = 1e30;
    std::vector<Vertex> verts;
    int plausible = 0;
    for (DXGI_FORMAT pf : kPositionGuesses)
    {
        const UINT psz = FormatBytes(pf);
        for (UINT po = 0; po + psz <= src.stride; po += 4)
        {
            for (DXGI_FORMAT uf : kUvGuesses)
            {
                const UINT usz = FormatBytes(uf);
                for (UINT uo = 0; uo + usz <= src.stride; uo += 2)
                {
                    if (uo < po + psz && po < uo + usz) continue;
                    if (!DecodeVertices(unique, minV, src, po, pf, src, uo, uf, verts)) continue;
                    Surface s;
                    if (!FitSurface(verts, s) || !PlausibleSurface(s)) continue;
                    ++plausible;
                    if (s.error < best.error)
                    {
                        best = Layout{po, uo, pf, uf, true, s.error};
                    }
                }
            }
        }
    }
    return plausible > 0 && best.error < 0.005;
}

bool RobustSubset(const std::vector<Vertex>& v, std::vector<Vertex>& out)
{
    const size_t n = v.size();
    if (n < 4 || n > 60) return false;
    double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30};
    for (const Vertex& x : v)
    {
        for (int k = 0; k < 3; ++k)
        {
            lo[k] = (std::min)(lo[k], x.p[k]);
            hi[k] = (std::max)(hi[k], x.p[k]);
        }
    }
    const double size = std::sqrt((hi[0] - lo[0]) * (hi[0] - lo[0]) + (hi[1] - lo[1]) * (hi[1] - lo[1]) +
                                  (hi[2] - lo[2]) * (hi[2] - lo[2]));
    if (!(size > 0)) return false;
    const double tol = 0.01 * size;

    size_t bestCount = 0;
    double bestArea = 0;
    std::vector<char> bestFlags, flags(n);
    for (size_t i = 0; i < n; ++i)
    {
        for (size_t j = i + 1; j < n; ++j)
        {
            for (size_t k = j + 1; k < n; ++k)
            {
                const double d1u = v[j].uv[0] - v[i].uv[0], d1v = v[j].uv[1] - v[i].uv[1];
                const double d2u = v[k].uv[0] - v[i].uv[0], d2v = v[k].uv[1] - v[i].uv[1];
                const double det = d1u * d2v - d1v * d2u;
                if (std::fabs(det) < 1e-3) continue;
                double A[3], B[3];
                for (int c = 0; c < 3; ++c)
                {
                    const double e1 = v[j].p[c] - v[i].p[c], e2 = v[k].p[c] - v[i].p[c];
                    A[c] = (d2v * e1 - d1v * e2) / det;
                    B[c] = (-d2u * e1 + d1u * e2) / det;
                }
                size_t count = 0;
                double umn = 1e30, umx = -1e30, vmn = 1e30, vmx = -1e30;
                for (size_t m = 0; m < n; ++m)
                {
                    const double du = v[m].uv[0] - v[i].uv[0], dv = v[m].uv[1] - v[i].uv[1];
                    double dist2 = 0;
                    for (int c = 0; c < 3; ++c)
                    {
                        const double d = v[i].p[c] + A[c] * du + B[c] * dv - v[m].p[c];
                        dist2 += d * d;
                    }
                    flags[m] = dist2 <= tol * tol;
                    if (flags[m])
                    {
                        ++count;
                        umn = (std::min)(umn, v[m].uv[0]);
                        umx = (std::max)(umx, v[m].uv[0]);
                        vmn = (std::min)(vmn, v[m].uv[1]);
                        vmx = (std::max)(vmx, v[m].uv[1]);
                    }
                }
                const double area = (umx - umn) * (vmx - vmn);
                if (count > bestCount || (count == bestCount && area > bestArea))
                {
                    bestCount = count;
                    bestArea = area;
                    bestFlags = flags;
                }
            }
        }
    }
    if (bestCount < 4) return false;
    out.clear();
    for (size_t m = 0; m < n; ++m)
    {
        if (bestFlags[m]) out.push_back(v[m]);
    }
    return true;
}

Geometry Analyze(ID3D11DeviceContext* ctx, UINT indexCount, UINT startIndex, INT baseVertex)
{
    Geometry g;
    g.tried = true;
    if (indexCount < 3 || indexCount > 6000) return g;

    ID3D11InputLayout* layout = nullptr;
    ctx->IAGetInputLayout(&layout);
    ID3D11Buffer* vbs[8] = {};
    UINT strides[8] = {}, offsets[8] = {};
    ctx->IAGetVertexBuffers(0, 8, vbs, strides, offsets);
    ID3D11Buffer* ib = nullptr;
    DXGI_FORMAT ibFormat = DXGI_FORMAT_UNKNOWN;
    UINT ibOffset = 0;
    ctx->IAGetIndexBuffer(&ib, &ibFormat, &ibOffset);

    auto cleanup = [&] {
        if (layout) layout->Release();
        for (auto* b : vbs) { if (b) b->Release(); }
        if (ib) ib->Release();
    };

    std::vector<Elem> elems;
    {
        std::lock_guard<std::mutex> lock(g_mx);
        auto it = g_layouts.find(layout);
        if (layout && it != g_layouts.end()) elems = it->second;
    }
    if (!ib)
    {
        cleanup();
        return g;
    }

    const UINT isz = ibFormat == DXGI_FORMAT_R16_UINT ? 2 : ibFormat == DXGI_FORMAT_R32_UINT ? 4 : 0;
    std::vector<uint8_t> ibytes;
    if (!isz || !ReadRange(ctx, ib, ibOffset + startIndex * isz, indexCount * isz, ibytes))
    {
        cleanup();
        return g;
    }

    std::vector<uint32_t> idx(indexCount);
    for (UINT i = 0; i < indexCount; ++i)
    {
        if (isz == 2)
        {
            uint16_t v;
            memcpy(&v, &ibytes[i * 2], 2);
            idx[i] = v;
        }
        else
        {
            memcpy(&idx[i], &ibytes[i * 4], 4);
        }
    }
    const uint32_t minV = *std::min_element(idx.begin(), idx.end()), maxV = *std::max_element(idx.begin(), idx.end());
    if (static_cast<int64_t>(minV) + baseVertex < 0 || maxV - minV > 60000)
    {
        cleanup();
        return g;
    }
    std::vector<uint32_t> unique = idx;
    std::sort(unique.begin(), unique.end());
    unique.erase(std::unique(unique.begin(), unique.end()), unique.end());

    std::vector<uint8_t> slotBytes[8];
    auto loadSlot = [&](UINT s) {
        if (s >= 8 || !vbs[s] || !strides[s]) return false;
        if (!slotBytes[s].empty()) return true;
        UINT first = offsets[s] + static_cast<UINT>(minV + baseVertex) * strides[s];
        UINT len = (maxV - minV + 1) * strides[s];
        return ReadRange(ctx, vbs[s], first, len, slotBytes[s]);
    };

    Layout chosen;
    UINT posSlot = 0, uvSlot = 0;
    if (!elems.empty())
    {
        const Elem *posEl = nullptr, *uvEl = nullptr;
        for (const Elem& e : elems)
        {
            std::string s = Upper(e.semantic);
            if (s == "POSITION" && e.index == 0 && !posEl) posEl = &e;
            if (s == "TEXCOORD" && e.index == 0 && !uvEl) uvEl = &e;
        }
        if (!posEl || !uvEl)
        {
            cleanup();
            return g;
        }
        chosen = Layout{posEl->offset, uvEl->offset, posEl->format, uvEl->format, false, 0};
        posSlot = posEl->slot;
        uvSlot = uvEl->slot;
    }
    else
    {
        if (!loadSlot(0) || !GuessLayout(unique, minV, Source{&slotBytes[0], strides[0]}, chosen))
        {
            cleanup();
            return g;
        }
    }

    if (!loadSlot(posSlot) || !loadSlot(uvSlot))
    {
        cleanup();
        return g;
    }

    std::vector<Vertex> verts;
    bool decoded = DecodeVertices(unique, minV, Source{&slotBytes[posSlot], strides[posSlot]}, chosen.posOffset, chosen.posFormat,
                                  Source{&slotBytes[uvSlot], strides[uvSlot]}, chosen.uvOffset, chosen.uvFormat, verts);
    cleanup();
    if (!decoded) return g;

    double shift[2] = {0, 0};
    for (int k = 0; k < 2; ++k)
    {
        double mn = 1e30, mx = -1e30;
        for (const Vertex& v : verts)
        {
            mn = (std::min)(mn, v.uv[k]);
            mx = (std::max)(mx, v.uv[k]);
        }
        const double base = std::floor(mn + 0.01);
        if (base != 0 && mx - base <= 1.05 && mn - base >= -0.05) shift[k] = base;
    }
    if (shift[0] != 0 || shift[1] != 0)
    {
        for (Vertex& v : verts)
        {
            v.uv[0] -= shift[0];
            v.uv[1] -= shift[1];
        }
    }

    std::vector<Vertex> flat;
    bool robust = RobustSubset(verts, flat);
    if (!robust) flat = verts;

    Surface s;
    if (!FitSurface(flat, s)) return g;
    if (!PlausibleSurface(s) || s.error > 0.03) return g;

    g.ok = true;
    for (int k = 0; k < 2; ++k)
    {
        g.uvMin[k] = s.uvMin[k];
        g.uvMax[k] = s.uvMax[k];
    }
    g.lenU = s.lenU;
    g.lenV = s.lenV;
    g.orientOk = OrientationFromSurface(s, g.rightAxis, g.rightSign, g.upAxis, g.upSign);
    return g;
}

// Caller holds g_mx
void Recompute()
{
    g_fit = ScreenFit{};
    if (!g_geo.ok || !g_geo.orientOk) return;

    int rightAxis = g_geo.rightAxis;
    int rightSign = g_geo.rightSign;
    int upAxis = g_geo.upAxis;
    int upSign = g_geo.upSign;

    const double umin = g_geo.uvMin[0], vmin = g_geo.uvMin[1];
    const double du = g_geo.uvMax[0] - umin, dv = g_geo.uvMax[1] - vmin;
    if (!(du > 0.02 && dv > 0.02)) return;

    const double pu = g_geo.lenU * du, pv = g_geo.lenV * dv;
    double W = rightAxis == 0 ? pu : pv;
    double H = upAxis == 0 ? pu : pv;
    if (!(W > 0 && H > 0)) return;

    const double aspect = W / H;
    const double designAspect = kCanvasWidth / kCanvasHeight;
    double cw = kCanvasWidth, ch = kCanvasHeight;

    if (aspect >= designAspect)
        cw = (std::min)(kCanvasHeight * aspect, 2800.0);
    else
        ch = (std::min)(kCanvasWidth / aspect, 1800.0);

    const double s = (std::min)(W / cw, H / ch);

    auto toTexel = [&](double cx, double cy, double& tx, double& ty) {
        double tr = 0.5 + (cx - cw / 2.0) * s / W;
        double tu = 0.5 - (cy - ch / 2.0) * s / H;
        if (rightSign < 0) tr = 1.0 - tr;
        if (upSign < 0) tu = 1.0 - tu;
        double uv[2];
        const double mn[2] = {umin, vmin}, rg[2] = {du, dv};
        uv[rightAxis] = mn[rightAxis] + tr * rg[rightAxis];
        uv[upAxis] = mn[upAxis] + tu * rg[upAxis];
        tx = uv[0] * kScreenWidth;
        ty = uv[1] * kScreenHeight;
    };

    double x0, y0, x1, y1, x2, y2;
    toTexel(0, 0, x0, y0);
    toTexel(cw, 0, x1, y1);
    toTexel(0, ch, x2, y2);

    double* m = g_fit.canvasToTexel;
    m[0] = (x1 - x0) / cw;  // a
    m[1] = (y1 - y0) / cw;  // b
    m[2] = (x2 - x0) / ch;  // c
    m[3] = (y2 - y0) / ch;  // d
    m[4] = x0;              // e
    m[5] = y0;              // f

    const double det = m[0] * m[3] - m[1] * m[2];
    if (std::fabs(det) < 1e-9 || !std::isfinite(m[0] + m[1] + m[2] + m[3] + m[4] + m[5])) return;

    double* inv = g_fit.texelToCanvas;
    inv[0] = m[3] / det;
    inv[1] = -m[1] / det;
    inv[2] = -m[2] / det;
    inv[3] = m[0] / det;
    inv[4] = -(inv[0] * m[4] + inv[2] * m[5]);
    inv[5] = -(inv[1] * m[4] + inv[3] * m[5]);

    g_fit.canvasW = cw;
    g_fit.canvasH = ch;
    g_fit.designOffsetY = (ch - kCanvasHeight) / 2.0;
    g_fit.fromGeometry = true;
    g_fit.measuredAspect = aspect;
    g_fit.valid = true;

    scs_log(0, "[screen_fit] Measured display physical aspect %.3f (canvas: %.0fx%.0f, texel window u=%.3f..%.3f, v=%.3f..%.3f)",
            aspect, cw, ch, umin, umin + du, vmin, vmin + dv);
}

void ResetLocked(const char* reason)
{
    g_seen.clear();
    g_attempts = 0;
    g_resetTick = GetTickCount64();
    g_geo = Geometry{};
    g_bestArea = 0;
    g_fit = ScreenFit{};
    scs_log(0, "[screen_fit] Reset: %s", reason);
}

} // namespace

void FitInit(int mode)
{
    g_mode = mode;
    g_enabled = (mode >= 1);
    scs_log(0, "[screen_fit] Initialized (mode=%d)", mode);
}

bool FitEnabled()
{
    return g_enabled;
}

void FitReset(const char* reason)
{
    if (!g_enabled) return;
    std::lock_guard<std::mutex> lock(g_mx);
    ResetLocked(reason);
}

void FitOnCreateInputLayout(ID3D11InputLayout* layout, const D3D11_INPUT_ELEMENT_DESC* elements, UINT count)
{
    if (!g_enabled || !layout || !elements) return;
    std::vector<Elem> list;
    std::unordered_map<UINT, UINT> next;
    for (UINT i = 0; i < count; ++i)
    {
        Elem e;
        e.semantic = elements[i].SemanticName ? elements[i].SemanticName : "";
        e.index = elements[i].SemanticIndex;
        e.format = elements[i].Format;
        e.slot = elements[i].InputSlot;
        e.offset = (elements[i].AlignedByteOffset == D3D11_APPEND_ALIGNED_ELEMENT) ? next[e.slot] : elements[i].AlignedByteOffset;
        next[e.slot] = e.offset + FormatBytes(e.format);
        list.push_back(std::move(e));
    }
    std::lock_guard<std::mutex> lock(g_mx);
    g_layouts[layout] = std::move(list);
}

bool FitNeedsGeometry()
{
    return g_enabled;
}

void FitCaptureGeometry(ID3D11DeviceContext* ctx, UINT indexCount, UINT startIndex, INT baseVertex)
{
    ID3D11Buffer* vb = nullptr;
    UINT stride = 0, offset = 0;
    ctx->IAGetVertexBuffers(0, 1, &vb, &stride, &offset);
    ID3D11Buffer* ib = nullptr;
    DXGI_FORMAT fmt = DXGI_FORMAT_UNKNOWN;
    UINT ibOffset = 0;
    ctx->IAGetIndexBuffer(&ib, &fmt, &ibOffset);
    const ULONGLONG now = GetTickCount64();
    DrawSig sig{vb, ib, indexCount, startIndex, baseVertex, now};
    if (vb) vb->Release();
    if (ib) ib->Release();

    {
        std::lock_guard<std::mutex> lock(g_mx);
        for (DrawSig& d : g_seen)
        {
            if (d.vb == sig.vb && d.ib == sig.ib && d.count == sig.count && d.start == sig.start && d.base == sig.base)
            {
                d.lastSeen = now;
                return;
            }
        }
        bool anyRecent = false;
        for (const DrawSig& d : g_seen) anyRecent = anyRecent || (now - d.lastSeen < 1500);
        if (!g_seen.empty() && !anyRecent)
        {
            ResetLocked("Vehicle/display mesh changed");
        }
        const bool budget = g_attempts < 6 && (now - g_resetTick < 20000);
        g_seen.push_back(sig);
        if (!budget) return;
        ++g_attempts;
    }

    Geometry g = Analyze(ctx, indexCount, startIndex, baseVertex);
    std::lock_guard<std::mutex> lock(g_mx);
    if (!g.ok) return;

    const double area = (g.lenU * (g.uvMax[0] - g.uvMin[0])) * (g.lenV * (g.uvMax[1] - g.uvMin[1]));
    if (area > g_bestArea)
    {
        g_bestArea = area;
        g_geo = g;
        Recompute();
    }
}

ScreenFit FitGet()
{
    std::lock_guard<std::mutex> lock(g_mx);
    return (g_mode == 1) ? g_fit : ScreenFit{};
}

} // namespace mmi::screen_fit
