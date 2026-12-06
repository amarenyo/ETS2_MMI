#include "dx11.h"
#include <d3d11.h>
#include <MinHook/MinHook.h>
#include "../scs_logging.h"
#include "../config/mmi_config.h"
#include "../mmi/mmi_renderer.h"
#include "screen_fit.h"

using namespace scs_logging;

typedef HRESULT(__stdcall* CreateTexture2D_t)(ID3D11Device*, const D3D11_TEXTURE2D_DESC*, const D3D11_SUBRESOURCE_DATA*, ID3D11Texture2D**);
static CreateTexture2D_t CreateTexture2D_Original = nullptr;
typedef HRESULT(__stdcall* CreateShaderResourceView_t)(ID3D11Device*, ID3D11Resource*, const D3D11_SHADER_RESOURCE_VIEW_DESC*, ID3D11ShaderResourceView**);
static CreateShaderResourceView_t CreateShaderResourceView_Original = nullptr;

typedef HRESULT(__stdcall* CreateInputLayout_t)(ID3D11Device*, const D3D11_INPUT_ELEMENT_DESC*, UINT, const void*, SIZE_T, ID3D11InputLayout**);
static CreateInputLayout_t CreateInputLayout_Original = nullptr;

typedef void(__stdcall* PSSetShaderResources_t)(ID3D11DeviceContext*, UINT, UINT, ID3D11ShaderResourceView* const*);
static PSSetShaderResources_t PSSetShaderResources_Original = nullptr;

typedef void(__stdcall* DrawIndexed_t)(ID3D11DeviceContext*, UINT, UINT, INT);
static DrawIndexed_t DrawIndexed_Original = nullptr;

typedef void(__stdcall* DrawIndexedInstanced_t)(ID3D11DeviceContext*, UINT, UINT, UINT, INT, UINT);
static DrawIndexedInstanced_t DrawIndexedInstanced_Original = nullptr;

static ID3D11Texture2D* g_liveTexture = nullptr;
static ID3D11ShaderResourceView* g_liveSrv = nullptr;
static thread_local bool t_liveSrvBound = false;

HRESULT __stdcall HookedCreateShaderResourceView(ID3D11Device* pDevice, ID3D11Resource* pResource, const D3D11_SHADER_RESOURCE_VIEW_DESC* pDesc, ID3D11ShaderResourceView** ppSRV)
{
    HRESULT hr = CreateShaderResourceView_Original(pDevice, pResource, pDesc, ppSRV);
    if (SUCCEEDED(hr) && ppSRV && *ppSRV && pResource && pResource == g_liveTexture)
    {
        g_liveSrv = *ppSRV;
        scs_log(0, "[dx11::create_texture_2d] Live screen ShaderResourceView captured (%p)", g_liveSrv);
    }
    return hr;
}

HRESULT __stdcall HookedCreateInputLayout(ID3D11Device* pDevice, const D3D11_INPUT_ELEMENT_DESC* pInputElementDescs, UINT NumElements, const void* pShaderBytecodeWithInputSignature, SIZE_T BytecodeLength, ID3D11InputLayout** ppInputLayout)
{
    HRESULT hr = CreateInputLayout_Original(pDevice, pInputElementDescs, NumElements, pShaderBytecodeWithInputSignature, BytecodeLength, ppInputLayout);
    if (SUCCEEDED(hr) && ppInputLayout && *ppInputLayout)
    {
        mmi::screen_fit::FitOnCreateInputLayout(*ppInputLayout, pInputElementDescs, NumElements);
    }
    return hr;
}

void __stdcall HookedPSSetShaderResources(ID3D11DeviceContext* pContext, UINT StartSlot, UINT NumViews, ID3D11ShaderResourceView* const* ppShaderResourceViews)
{
    bool bound = false;
    if (g_liveSrv && ppShaderResourceViews && NumViews > 0)
    {
        for (UINT i = 0; i < NumViews; ++i)
        {
            if (ppShaderResourceViews[i] == g_liveSrv)
            {
                bound = true;
                break;
            }
        }
    }
    t_liveSrvBound = bound;
    PSSetShaderResources_Original(pContext, StartSlot, NumViews, ppShaderResourceViews);
}

void __stdcall HookedDrawIndexed(ID3D11DeviceContext* pContext, UINT IndexCount, UINT StartIndexLocation, INT BaseVertexLocation)
{
    if (t_liveSrvBound && mmi::screen_fit::FitNeedsGeometry())
    {
        mmi::screen_fit::FitCaptureGeometry(pContext, IndexCount, StartIndexLocation, BaseVertexLocation);
    }
    DrawIndexed_Original(pContext, IndexCount, StartIndexLocation, BaseVertexLocation);
}

void __stdcall HookedDrawIndexedInstanced(ID3D11DeviceContext* pContext, UINT IndexCountPerInstance, UINT InstanceCount, UINT StartIndexLocation, INT BaseVertexLocation, UINT StartInstanceLocation)
{
    if (t_liveSrvBound && mmi::screen_fit::FitNeedsGeometry())
    {
        mmi::screen_fit::FitCaptureGeometry(pContext, IndexCountPerInstance, StartIndexLocation, BaseVertexLocation);
    }
    DrawIndexedInstanced_Original(pContext, IndexCountPerInstance, InstanceCount, StartIndexLocation, BaseVertexLocation, StartInstanceLocation);
}

static ID3D11DeviceContext* g_liveContext = nullptr;
static uint32_t g_liveWidth = 1920;
static uint32_t g_liveHeight = 1080;
static std::vector<uint8_t> g_scratchFrame;

// Original ETS2 navigation RenderTarget capture
static ID3D11Texture2D* g_gpsRenderTarget = nullptr;
static ID3D11Texture2D* g_gpsResolveTexture = nullptr;
static ID3D11Texture2D* g_gpsStagingTexture = nullptr;
static DXGI_FORMAT g_gpsFormat = DXGI_FORMAT_UNKNOWN;
static uint32_t g_gpsWidth = 0;
static uint32_t g_gpsHeight = 0;
static std::vector<uint8_t> g_capturedGpsRgba;

// Native size of ETS2's "BareMapWindow" (streets / route / icons).
// Updated live by HookedRenderUiDrawable in dllmain.cpp; default = size observed in game.log (1024x1024).
volatile uint32_t g_bareMapTargetWidth = 1024;
volatile uint32_t g_bareMapTargetHeight = 1024;

// Only plain 8-bit UNORM colour targets can be the UI map (excludes HDR/float/depth targets)
static bool IsCapturable8BitFormat(DXGI_FORMAT fmt)
{
    switch (fmt)
    {
    case DXGI_FORMAT_R8G8B8A8_TYPELESS:
    case DXGI_FORMAT_R8G8B8A8_UNORM:
    case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
    case DXGI_FORMAT_B8G8R8A8_UNORM:
    case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
    case DXGI_FORMAT_B8G8R8A8_TYPELESS:
    case DXGI_FORMAT_B8G8R8X8_UNORM:
    case DXGI_FORMAT_B8G8R8X8_UNORM_SRGB:
        return true;
    default:
        return false;
    }
}

static bool IsBgraFormat(DXGI_FORMAT fmt)
{
    return (fmt == DXGI_FORMAT_B8G8R8A8_UNORM ||
            fmt == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB ||
            fmt == DXGI_FORMAT_B8G8R8A8_TYPELESS ||
            fmt == DXGI_FORMAT_B8G8R8X8_UNORM ||
            fmt == DXGI_FORMAT_B8G8R8X8_UNORM_SRGB);
}

HRESULT HookedCreateTexture2D(ID3D11Device* pDevice, const D3D11_TEXTURE2D_DESC* pDesc, const D3D11_SUBRESOURCE_DATA* pInitialData, ID3D11Texture2D** ppTexture2D)
{
    if (pDesc)
    {
        // 1. Match ONLY the GPS screen dummy texture (64x2048) -> allocate our composite MMI texture
        // In ETS2 1.62, format can be DXGI_FORMAT_BC3_UNORM (71) or DXGI_FORMAT_BC3_UNORM_SRGB (72).
        // 64x2048 is completely unique to the GPS dummy texture, so matching width and height is safe.
        if (pDesc->Width == 64 && pDesc->Height == 2048)
        {
            scs_log(0, "[dx11::create_texture_2d] Intercepted dummy GPS texture (64x2048, fmt=%d, mips=%u, bind=0x%X)",
                    (int)pDesc->Format, pDesc->MipLevels, pDesc->BindFlags);

            D3D11_TEXTURE2D_DESC modifiedDesc = *pDesc;

            // True Color: If ETS2 1.62 requested an sRGB texture format (e.g. BC3_UNORM_SRGB = 72, R8G8B8A8_UNORM_SRGB = 29),
            // allocate our live texture with DXGI_FORMAT_R8G8B8A8_UNORM_SRGB.
            // This enables hardware sRGB-to-linear conversion in DirectX 11, rendering album art,
            // radio logos and Discord avatars with exact color accuracy and true contrast.
            bool isSrgbRequested = (pDesc->Format == DXGI_FORMAT_BC3_UNORM_SRGB ||
                                    pDesc->Format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB ||
                                    pDesc->Format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB);

            if (g_mmi_config.true_color_mode && isSrgbRequested)
            {
                modifiedDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
                scs_log(0, "[dx11::create_texture_2d] Using sRGB True Color texture format (DXGI_FORMAT_R8G8B8A8_UNORM_SRGB)");
            }
            else
            {
                modifiedDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
                scs_log(0, "[dx11::create_texture_2d] Using Standard UNORM texture format (DXGI_FORMAT_R8G8B8A8_UNORM)");
            }

            modifiedDesc.Usage = D3D11_USAGE_DYNAMIC;
            modifiedDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
            modifiedDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            modifiedDesc.MiscFlags = 0;
            modifiedDesc.Width = g_mmi_config.target_width;
            modifiedDesc.Height = g_mmi_config.target_height;
            modifiedDesc.MipLevels = 1;
            modifiedDesc.ArraySize = 1;
            modifiedDesc.SampleDesc.Count = 1;
            modifiedDesc.SampleDesc.Quality = 0;

            // Note: pInitialData MUST be nullptr because modifiedDesc has 1920x1080 RGBA dimensions,
            // whereas pInitialData points to the 64x2048 BC3 texture (pitch mismatch causes E_INVALIDARG).
            HRESULT hr = CreateTexture2D_Original(pDevice, &modifiedDesc, nullptr, ppTexture2D);
            if (SUCCEEDED(hr) && ppTexture2D && *ppTexture2D)
            {
                if (g_liveTexture) { g_liveTexture->Release(); g_liveTexture = nullptr; }
                if (g_liveContext) { g_liveContext->Release(); g_liveContext = nullptr; }
                g_liveSrv = nullptr;
                mmi::screen_fit::FitReset("Screen texture reallocated");

                g_liveWidth = modifiedDesc.Width;
                g_liveHeight = modifiedDesc.Height;
                g_liveTexture = *ppTexture2D;
                g_liveTexture->AddRef();
                pDevice->GetImmediateContext(&g_liveContext);

                MmiRenderer::Instance().Init(g_liveWidth, g_liveHeight);
                scs_log(0, "[dx11::create_texture_2d] MMI screen texture allocated successfully (%ux%u)", g_liveWidth, g_liveHeight);
            }
            else
            {
                scs_log(0, "[dx11::create_texture_2d] ERROR: CreateTexture2D_Original failed with HRESULT=0x%08X", (unsigned int)hr);
            }
            return hr;
        }

        // 2. Capture ONLY ETS2's "BareMapWindow" RenderTarget (real map: streets, route line, icons).
        //    Matched by its exact native size (reported by the Prism3D UI hook) AND an 8-bit colour format.
        //    No per-texture logging here: overlays (Steam/TruckersMP) create render targets every frame.
        if ((pDesc->BindFlags & D3D11_BIND_RENDER_TARGET) &&
            pDesc->Width == g_bareMapTargetWidth && pDesc->Height == g_bareMapTargetHeight &&
            pDesc->ArraySize == 1 && IsCapturable8BitFormat(pDesc->Format))
        {
            {
                HRESULT hr = CreateTexture2D_Original(pDevice, pDesc, pInitialData, ppTexture2D);
                if (SUCCEEDED(hr) && ppTexture2D && *ppTexture2D)
                {
                    if (g_gpsRenderTarget)   { g_gpsRenderTarget->Release();   g_gpsRenderTarget = nullptr; }
                    if (g_gpsResolveTexture) { g_gpsResolveTexture->Release(); g_gpsResolveTexture = nullptr; }
                    if (g_gpsStagingTexture) { g_gpsStagingTexture->Release(); g_gpsStagingTexture = nullptr; }

                    g_gpsRenderTarget = *ppTexture2D;
                    g_gpsRenderTarget->AddRef();
                    g_gpsFormat = pDesc->Format;
                    g_gpsWidth = pDesc->Width;
                    g_gpsHeight = pDesc->Height;

                    if (!g_liveContext)
                    {
                        pDevice->GetImmediateContext(&g_liveContext);
                    }

                    if (pDesc->SampleDesc.Count > 1)
                    {
                        D3D11_TEXTURE2D_DESC resolveDesc = *pDesc;
                        resolveDesc.SampleDesc.Count = 1;
                        resolveDesc.SampleDesc.Quality = 0;
                        resolveDesc.BindFlags = 0;
                        resolveDesc.MiscFlags = 0;
                        resolveDesc.Usage = D3D11_USAGE_DEFAULT;
                        resolveDesc.CPUAccessFlags = 0;
                        CreateTexture2D_Original(pDevice, &resolveDesc, nullptr, &g_gpsResolveTexture);
                    }

                    D3D11_TEXTURE2D_DESC stagingDesc = *pDesc;
                    stagingDesc.SampleDesc.Count = 1;
                    stagingDesc.SampleDesc.Quality = 0;
                    stagingDesc.MipLevels = 1;
                    stagingDesc.ArraySize = 1;
                    stagingDesc.BindFlags = 0;
                    stagingDesc.MiscFlags = 0;
                    stagingDesc.Usage = D3D11_USAGE_STAGING;
                    stagingDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
                    CreateTexture2D_Original(pDevice, &stagingDesc, nullptr, &g_gpsStagingTexture);

                    scs_log(0, "[dx11::create_texture_2d] Captured ETS2 BareMapWindow RenderTarget (%ux%u, fmt=%d, msaa=%u)",
                            g_gpsWidth, g_gpsHeight, (int)g_gpsFormat, pDesc->SampleDesc.Count);
                }
                return hr;
            }
        }
    }

    return CreateTexture2D_Original(pDevice, pDesc, pInitialData, ppTexture2D);
}

static void ReadOriginalGpsRenderTarget()
{
    if (!g_gpsRenderTarget || !g_gpsStagingTexture || !g_liveContext || g_gpsWidth == 0 || g_gpsHeight == 0)
        return;

    if (g_gpsResolveTexture)
    {
        g_liveContext->ResolveSubresource(g_gpsResolveTexture, 0, g_gpsRenderTarget, 0, g_gpsFormat);
        g_liveContext->CopyResource(g_gpsStagingTexture, g_gpsResolveTexture);
    }
    else
    {
        g_liveContext->CopyResource(g_gpsStagingTexture, g_gpsRenderTarget);
    }

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (SUCCEEDED(g_liveContext->Map(g_gpsStagingTexture, 0, D3D11_MAP_READ, 0, &mapped)) && mapped.pData)
    {
        size_t totalBytes = (size_t)g_gpsWidth * g_gpsHeight * 4;
        if (g_capturedGpsRgba.size() != totalBytes)
            g_capturedGpsRgba.resize(totalBytes);

        const uint8_t* srcBase = static_cast<const uint8_t*>(mapped.pData);
        bool isBgra = IsBgraFormat(g_gpsFormat);

        for (uint32_t y = 0; y < g_gpsHeight; ++y)
        {
            // Flip vertically here so that when mmi_on_frame flips the final frame into g_liveTexture,
            // the original ETS2 GPSWindow texture ends up with its exact native D3D11 orientation!
            uint32_t srcY = g_gpsHeight - 1 - y;
            const uint8_t* srcRow = srcBase + (size_t)srcY * mapped.RowPitch;
            uint8_t* dstRow = g_capturedGpsRgba.data() + (size_t)y * g_gpsWidth * 4;

            if (isBgra)
            {
                for (uint32_t x = 0; x < g_gpsWidth; ++x)
                {
                    dstRow[x * 4 + 0] = srcRow[x * 4 + 2]; // R
                    dstRow[x * 4 + 1] = srcRow[x * 4 + 1]; // G
                    dstRow[x * 4 + 2] = srcRow[x * 4 + 0]; // B
                    dstRow[x * 4 + 3] = 255;               // A
                }
            }
            else
            {
                for (uint32_t x = 0; x < g_gpsWidth; ++x)
                {
                    dstRow[x * 4 + 0] = srcRow[x * 4 + 0];
                    dstRow[x * 4 + 1] = srcRow[x * 4 + 1];
                    dstRow[x * 4 + 2] = srcRow[x * 4 + 2];
                    dstRow[x * 4 + 3] = 255;
                }
            }
        }

        g_liveContext->Unmap(g_gpsStagingTexture, 0);
    }
}

void mmi_on_frame()
{
    if (!g_liveTexture || !g_liveContext) return;

    // 1. Read latest rendered original ETS2 GPSWindow map (if available)
    ReadOriginalGpsRenderTarget();

    const uint8_t* gpsPtr = g_capturedGpsRgba.empty() ? nullptr : g_capturedGpsRgba.data();

    // 2. Render Material 3 Expressive MMI composite frame (Original GPS Map + Media/Radio Hub)
    MmiRenderer::Instance().RenderFrame(g_scratchFrame, gpsPtr, g_gpsWidth, g_gpsHeight);

    // 3. Blit to in-cabin DX11 texture
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (SUCCEEDED(g_liveContext->Map(g_liveTexture, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)) && mapped.pData)
    {
        const uint8_t* src = g_scratchFrame.data();
        uint8_t* dst = static_cast<uint8_t*>(mapped.pData);

        for (uint32_t y = 0; y < g_liveHeight; ++y)
        {
            uint32_t srcY = g_liveHeight - 1 - y;
            memcpy(dst + (size_t)y * mapped.RowPitch, src + (size_t)srcY * g_liveWidth * 4, (size_t)g_liveWidth * 4);
        }

        g_liveContext->Unmap(g_liveTexture, 0);
    }
}

namespace dx11::create_texture_2d {
    bool init()
    {
        dx11::present::on_frame(mmi_on_frame);

        ID3D11Device* pDummyDevice = nullptr;
        ID3D11DeviceContext* pDummyContext = nullptr;

        if (FAILED(D3D11CreateDevice(
            nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
            nullptr, 0, D3D11_SDK_VERSION,
            &pDummyDevice, nullptr, &pDummyContext)))
        {
            scs_log(0, "[dx11::create_texture_2d] D3D11CreateDevice failed");
            return false;
        }

        void** deviceVtbl = *reinterpret_cast<void***>(pDummyDevice);
        void* createTexture2DAddr = deviceVtbl[5];

        MH_CreateHook(createTexture2DAddr, &HookedCreateTexture2D, reinterpret_cast<LPVOID*>(&CreateTexture2D_Original));
        MH_EnableHook(createTexture2DAddr);

        pDummyContext->Release();
        pDummyDevice->Release();
        return true;
    }
}
