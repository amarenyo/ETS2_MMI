#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#undef min
#undef max

#include "mmi_renderer.h"
#include "../dx11/screen_fit.h"
#include "../config/mmi_config.h"
#include "mmi_manager.h"
#include "mmi_shared_broadcaster.h"
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <cmath>
#include <algorithm>
#include <ctime>
#include <sstream>
#include <iomanip>

#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "windowscodecs.lib")

namespace
{
    ID2D1Factory*          g_d2dFactory = nullptr;
    IDWriteFactory*        g_dwriteFactory = nullptr;
    IWICImagingFactory*    g_wicFactory = nullptr;

    ID2D1RenderTarget*     g_d2dRT = nullptr;
    IWICBitmap*            g_wicBitmap = nullptr;
    ID2D1SolidColorBrush*  g_brush = nullptr;
    ID2D1StrokeStyle*      g_roundStroke = nullptr;

    IDWriteTextFormat*     g_fmtHeadline = nullptr;
    IDWriteTextFormat*     g_fmtTitle = nullptr;
    IDWriteTextFormat*     g_fmtBody = nullptr;
    IDWriteTextFormat*     g_fmtLabel = nullptr;
    IDWriteTextFormat*     g_fmtHeroSpeed = nullptr;
    IDWriteTextFormat*     g_fmtLimitNum = nullptr;

    uint32_t g_rtWidth = 0;
    uint32_t g_rtHeight = 0;

    std::vector<uint8_t> g_bgraScratch;

    std::wstring Utf8ToWide(const std::string& str)
    {
        if (str.empty()) return L"";
        int sizeNeeded = MultiByteToWideChar(CP_UTF8, 0, str.c_str(), (int)str.size(), NULL, 0);
        std::wstring wstr(sizeNeeded, 0);
        MultiByteToWideChar(CP_UTF8, 0, str.c_str(), (int)str.size(), &wstr[0], sizeNeeded);
        return wstr;
    }

    D2D1_COLOR_F HslToColor(float h, float s, float l, float a = 1.0f)
    {
        h = fmodf(h, 360.0f);
        if (h < 0.0f) h += 360.0f;
        s = std::clamp(s, 0.0f, 1.0f);
        l = std::clamp(l, 0.0f, 1.0f);

        float c = (1.0f - fabsf(2.0f * l - 1.0f)) * s;
        float x = c * (1.0f - fabsf(fmodf(h / 60.0f, 2.0f) - 1.0f));
        float m = l - c * 0.5f;

        float r1 = 0, g1 = 0, b1 = 0;
        if (h < 60.0f)       { r1 = c; g1 = x; b1 = 0; }
        else if (h < 120.0f) { r1 = x; g1 = c; b1 = 0; }
        else if (h < 180.0f) { r1 = 0; g1 = c; b1 = x; }
        else if (h < 240.0f) { r1 = 0; g1 = x; b1 = c; }
        else if (h < 300.0f) { r1 = x; g1 = 0; b1 = c; }
        else                 { r1 = c; g1 = 0; b1 = x; }

        return D2D1::ColorF(r1 + m, g1 + m, b1 + m, a);
    }

    float RgbToHue(float r, float g, float b)
    {
        float maxVal = (r > g) ? ((r > b) ? r : b) : ((g > b) ? g : b);
        float minVal = (r < g) ? ((r < b) ? r : b) : ((g < b) ? g : b);
        float delta = maxVal - minVal;
        if (delta < 0.00001f) return 210.0f; // Neutral blue fallback

        float hue = 0.0f;
        if (maxVal == r)
            hue = 60.0f * fmodf(((g - b) / delta), 6.0f);
        else if (maxVal == g)
            hue = 60.0f * (((b - r) / delta) + 2.0f);
        else
            hue = 60.0f * (((r - g) / delta) + 4.0f);

        if (hue < 0.0f) hue += 360.0f;
        return hue;
    }

    float ExtractDominantHue(const uint8_t* rgba, uint32_t w, uint32_t h, float defaultHue)
    {
        if (!rgba || w == 0 || h == 0) return defaultHue;

        uint32_t totalR = 0, totalG = 0, totalB = 0;
        uint32_t sampleCount = 0;
        uint32_t step = (std::max)(1u, (w * h) / 400u);

        for (uint32_t i = 0; i < w * h; i += step)
        {
            uint8_t r = rgba[i * 4 + 0];
            uint8_t g = rgba[i * 4 + 1];
            uint8_t b = rgba[i * 4 + 2];
            uint8_t a = rgba[i * 4 + 3];

            if (a < 128) continue;

            uint8_t maxC = (r > g) ? ((r > b) ? r : b) : ((g > b) ? g : b);
            uint8_t minC = (r < g) ? ((r < b) ? r : b) : ((g < b) ? g : b);
            if (maxC - minC < 24) continue; // Skip grays / neutrals

            totalR += r;
            totalG += g;
            totalB += b;
            sampleCount++;
        }

        if (sampleCount < 10) return defaultHue;

        float avgR = (float)totalR / (float)sampleCount / 255.0f;
        float avgG = (float)totalG / (float)sampleCount / 255.0f;
        float avgB = (float)totalB / (float)sampleCount / 255.0f;

        return RgbToHue(avgR, avgG, avgB);
    }

    struct ThemePalette
    {
        D2D1_COLOR_F background;
        D2D1_COLOR_F cardBg;
        D2D1_COLOR_F cardBorder;
        D2D1_COLOR_F primary;
        D2D1_COLOR_F onPrimary;
        D2D1_COLOR_F primaryContainer;
        D2D1_COLOR_F onPrimaryContainer;
        D2D1_COLOR_F surfaceContainer;
        D2D1_COLOR_F surfaceContainerHigh;
        D2D1_COLOR_F surfaceContainerHighest;
        D2D1_COLOR_F textPrimary;
        D2D1_COLOR_F textSecondary;
        float cardCornerRadius;
        float btnCornerRadius;
    };

    ThemePalette BuildThemePalette(float seedHue, bool useCustom, const float customRgb[3], bool oledMode)
    {
        ThemePalette p{};
        D2D1_COLOR_F customCol = D2D1::ColorF(customRgb[0], customRgb[1], customRgb[2], 1.0f);

        if (oledMode)
        {
            // OLED Deep Black Mode: Pure inky blacks (#000000, 0 nits) & smoked obsidian cards
            p.background              = D2D1::ColorF(0.0f, 0.0f, 0.0f, 1.0f);
            p.cardBg                  = HslToColor(seedHue, 0.20f, 0.045f, 0.96f);
            p.cardBorder              = HslToColor(seedHue, 0.40f, 0.36f, 0.85f);
            p.primary                 = useCustom ? customCol : HslToColor(seedHue, 0.96f, 0.75f);
            p.onPrimary               = HslToColor(seedHue, 0.80f, 0.08f);
            p.primaryContainer        = HslToColor(seedHue, 0.65f, 0.22f);
            p.onPrimaryContainer      = HslToColor(seedHue, 0.95f, 0.92f);
            p.surfaceContainer        = HslToColor(seedHue, 0.22f, 0.075f);
            p.surfaceContainerHigh    = HslToColor(seedHue, 0.24f, 0.11f);
            p.surfaceContainerHighest = HslToColor(seedHue, 0.26f, 0.16f);
            p.textPrimary             = D2D1::ColorF(1.0f, 1.0f, 1.0f, 1.0f);
            p.textSecondary           = HslToColor(seedHue, 0.18f, 0.78f);
            p.cardCornerRadius        = 36.0f;
            p.btnCornerRadius         = 44.0f;
        }
        else
        {
            // Standard LCD Mode: Slightly tinted dark gray background
            p.background              = HslToColor(seedHue, 0.28f, 0.04f);
            p.cardBg                  = HslToColor(seedHue, 0.24f, 0.10f);
            p.cardBorder              = HslToColor(seedHue, 0.22f, 0.32f, 0.65f);
            p.primary                 = useCustom ? customCol : HslToColor(seedHue, 0.88f, 0.74f);
            p.onPrimary               = HslToColor(seedHue, 0.70f, 0.12f);
            p.primaryContainer        = HslToColor(seedHue, 0.60f, 0.26f);
            p.onPrimaryContainer      = HslToColor(seedHue, 0.92f, 0.90f);
            p.surfaceContainer        = HslToColor(seedHue, 0.26f, 0.14f);
            p.surfaceContainerHigh    = HslToColor(seedHue, 0.28f, 0.19f);
            p.surfaceContainerHighest = HslToColor(seedHue, 0.30f, 0.25f);
            p.textPrimary             = D2D1::ColorF(0.95f, 0.96f, 0.98f, 1.0f);
            p.textSecondary           = HslToColor(seedHue, 0.18f, 0.72f);
            p.cardCornerRadius        = 36.0f;
            p.btnCornerRadius         = 44.0f;
        }

        return p;
    }

    ID2D1Bitmap* CreateD2DBitmapFromRgba(ID2D1RenderTarget* rt, const uint8_t* rgba, uint32_t w, uint32_t h)
    {
        if (!rt || !rgba || w == 0 || h == 0) return nullptr;
        size_t totalBytes = (size_t)w * h * 4;
        if (g_bgraScratch.size() < totalBytes)
            g_bgraScratch.resize(totalBytes);

        for (size_t i = 0; i < totalBytes; i += 4)
        {
            g_bgraScratch[i + 0] = rgba[i + 2]; // B
            g_bgraScratch[i + 1] = rgba[i + 1]; // G
            g_bgraScratch[i + 2] = rgba[i + 0]; // R
            g_bgraScratch[i + 3] = 255;         // A
        }

        D2D1_BITMAP_PROPERTIES props = D2D1::BitmapProperties(
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE));

        ID2D1Bitmap* bmp = nullptr;
        rt->CreateBitmap(D2D1::SizeU(w, h), g_bgraScratch.data(), w * 4, &props, &bmp);
        return bmp;
    }

    void ConfigureSingleLineEllipsis(IDWriteTextFormat* fmt)
    {
        if (!fmt || !g_dwriteFactory) return;
        fmt->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        IDWriteInlineObject* ellipsis = nullptr;
        if (SUCCEEDED(g_dwriteFactory->CreateEllipsisTrimmingSign(fmt, &ellipsis)) && ellipsis)
        {
            DWRITE_TRIMMING trimming{};
            trimming.granularity = DWRITE_TRIMMING_GRANULARITY_CHARACTER;
            fmt->SetTrimming(&trimming, ellipsis);
            ellipsis->Release();
        }
    }

    void DrawProgressBar(
        ID2D1RenderTarget* rt,
        ID2D1SolidColorBrush* brush,
        ID2D1StrokeStyle* roundStroke,
        float startX, float centerY, float width,
        float progress, bool isPlaying, float animTime,
        const ThemePalette& pal)
    {
        progress = std::clamp(progress, 0.0f, 1.0f);
        float endX = startX + width;
        float activeEndX = startX + width * progress;

        // Inactive background track
        float inactiveStartX = (std::min)(endX, activeEndX + 18.0f);
        if (endX > inactiveStartX + 4.0f)
        {
            brush->SetColor(pal.surfaceContainerHighest);
            rt->DrawLine(D2D1::Point2F(inactiveStartX, centerY), D2D1::Point2F(endX, centerY), brush, 8.0f, roundStroke);
            brush->SetColor(pal.primary);
            rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(endX - 4.0f, centerY), 5.0f, 5.0f), brush);
        }

        // Animated wavy active track
        float waveEndX = (std::max)(startX, activeEndX - 12.0f);
        if (waveEndX > startX + 2.0f && g_d2dFactory)
        {
            ID2D1PathGeometry* path = nullptr;
            if (SUCCEEDED(g_d2dFactory->CreatePathGeometry(&path)) && path)
            {
                ID2D1GeometrySink* sink = nullptr;
                if (SUCCEEDED(path->Open(&sink)) && sink)
                {
                    float amp = isPlaying ? 7.5f : 0.0f;
                    float freq = 0.110f;
                    float phase = animTime * 5.2f;

                    float y0 = centerY + amp * sinf(-phase);
                    sink->BeginFigure(D2D1::Point2F(startX, y0), D2D1_FIGURE_BEGIN_HOLLOW);
                    for (float x = startX + 3.0f; x <= waveEndX; x += 3.0f)
                    {
                        float y = centerY + amp * sinf((x - startX) * freq - phase);
                        sink->AddLine(D2D1::Point2F(x, y));
                    }
                    float yLast = centerY + amp * sinf((waveEndX - startX) * freq - phase);
                    sink->AddLine(D2D1::Point2F(waveEndX, yLast));
                    sink->EndFigure(D2D1_FIGURE_END_OPEN);
                    sink->Close();
                    sink->Release();

                    brush->SetColor(pal.primary);
                    rt->DrawGeometry(path, brush, 9.0f, roundStroke);
                }
                path->Release();
            }
        }

        D2D1_ROUNDED_RECT thumbRect = D2D1::RoundedRect(
            D2D1::RectF(activeEndX - 6.0f, centerY - 18.0f, activeEndX + 6.0f, centerY + 18.0f), 6.0f, 6.0f);
        brush->SetColor(pal.primary);
        rt->FillRoundedRectangle(thumbRect, brush);
    }
}

MmiRenderer& MmiRenderer::Instance()
{
    static MmiRenderer instance;
    return instance;
}

MmiRenderer::MmiRenderer()
{
}

MmiRenderer::~MmiRenderer()
{
    ReleaseD2DResources();
}

void MmiRenderer::Init(uint32_t width, uint32_t height)
{
    m_width = width;
    m_height = height;
}

void MmiRenderer::Resize(uint32_t width, uint32_t height)
{
    if (m_width != width || m_height != height)
    {
        m_width = width;
        m_height = height;
        ReleaseD2DResources();
    }
}

void MmiRenderer::ReleaseD2DResources()
{
    if (g_fmtHeadline)  { g_fmtHeadline->Release();  g_fmtHeadline = nullptr; }
    if (g_fmtTitle)     { g_fmtTitle->Release();     g_fmtTitle = nullptr; }
    if (g_fmtBody)      { g_fmtBody->Release();      g_fmtBody = nullptr; }
    if (g_fmtLabel)     { g_fmtLabel->Release();     g_fmtLabel = nullptr; }
    if (g_fmtHeroSpeed) { g_fmtHeroSpeed->Release(); g_fmtHeroSpeed = nullptr; }
    if (g_fmtLimitNum)  { g_fmtLimitNum->Release();  g_fmtLimitNum = nullptr; }
    if (g_roundStroke)  { g_roundStroke->Release();  g_roundStroke = nullptr; }
    if (g_brush)        { g_brush->Release();        g_brush = nullptr; }
    if (g_d2dRT)        { g_d2dRT->Release();        g_d2dRT = nullptr; }
    if (g_wicBitmap)    { g_wicBitmap->Release();    g_wicBitmap = nullptr; }
    g_rtWidth = 0;
    g_rtHeight = 0;
}

void MmiRenderer::EnsureD2DResources()
{
    if (m_width == 0 || m_height == 0)
        return;

    if (g_d2dRT && g_rtWidth == m_width && g_rtHeight == m_height)
        return;

    ReleaseD2DResources();

    if (!g_d2dFactory)
    {
        D2D1CreateFactory(D2D1_FACTORY_TYPE_MULTI_THREADED, &g_d2dFactory);
    }
    if (!g_dwriteFactory)
    {
        DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(&g_dwriteFactory));
    }
    if (!g_wicFactory)
    {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&g_wicFactory));
    }

    if (!g_d2dFactory || !g_dwriteFactory || !g_wicFactory)
        return;

    HRESULT hr = g_wicFactory->CreateBitmap(
        m_width, m_height,
        GUID_WICPixelFormat32bppPBGRA,
        WICBitmapCacheOnDemand,
        &g_wicBitmap);
    if (FAILED(hr) || !g_wicBitmap)
        return;

    D2D1_RENDER_TARGET_PROPERTIES rtProps = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_DEFAULT,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
        96.0f, 96.0f);

    hr = g_d2dFactory->CreateWicBitmapRenderTarget(g_wicBitmap, &rtProps, &g_d2dRT);
    if (FAILED(hr) || !g_d2dRT)
        return;

    g_d2dRT->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    g_d2dRT->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);

    g_d2dRT->CreateSolidColorBrush(D2D1::ColorF(D2D1::ColorF::White), &g_brush);

    D2D1_STROKE_STYLE_PROPERTIES strokeProps = D2D1::StrokeStyleProperties(
        D2D1_CAP_STYLE_ROUND,
        D2D1_CAP_STYLE_ROUND,
        D2D1_CAP_STYLE_ROUND,
        D2D1_LINE_JOIN_ROUND);
    g_d2dFactory->CreateStrokeStyle(&strokeProps, nullptr, 0, &g_roundStroke);

    // Large high-legibility typography for in-cabin screen (Driver seat distance)
    g_dwriteFactory->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_EXTRA_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 62.0f, L"en-us", &g_fmtHeadline);
    g_dwriteFactory->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 46.0f, L"en-us", &g_fmtTitle);
    g_dwriteFactory->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 40.0f, L"en-us", &g_fmtBody);
    g_dwriteFactory->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 38.0f, L"en-us", &g_fmtLabel);
    g_dwriteFactory->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_BLACK, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 84.0f, L"en-us", &g_fmtHeroSpeed);
    g_dwriteFactory->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_BLACK, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 68.0f, L"en-us", &g_fmtLimitNum);

    ConfigureSingleLineEllipsis(g_fmtHeadline);
    ConfigureSingleLineEllipsis(g_fmtTitle);
    ConfigureSingleLineEllipsis(g_fmtBody);

    if (g_fmtLabel)
    {
        g_fmtLabel->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        g_fmtLabel->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }
    if (g_fmtLimitNum)
    {
        g_fmtLimitNum->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        g_fmtLimitNum->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }

    g_rtWidth = m_width;
    g_rtHeight = m_height;
}

void MmiRenderer::RenderFrame(std::vector<uint8_t>& outRgbaBuffer,
                              const uint8_t* sourceGpsRgba,
                              uint32_t sourceGpsWidth,
                              uint32_t sourceGpsHeight)
{
    m_animTime += 0.033f;
    size_t totalBytes = (size_t)m_width * m_height * 4;
    if (outRgbaBuffer.size() != totalBytes)
    {
        outRgbaBuffer.resize(totalBytes);
    }

    EnsureD2DResources();
    if (!g_d2dRT || !g_brush || !g_wicBitmap)
        return;

    MmiRenderState state = MmiManager::Instance().GetRenderState();

    // Determine active hero image for Material dynamic seed color extraction
    const uint8_t* heroPixels = nullptr;
    uint32_t heroW = 0, heroH = 0;
    float defaultHue = (state.activeSource == active_media_source_t::INGAME_RADIO) ? 198.0f : 145.0f;

    if (state.activeSource == active_media_source_t::INGAME_RADIO)
    {
        if (state.radioStation.hasTrackCover && !state.radioStation.trackCoverRgba.empty())
        {
            heroPixels = state.radioStation.trackCoverRgba.data();
            heroW = state.radioStation.trackCoverWidth;
            heroH = state.radioStation.trackCoverHeight;
        }
        else if (state.radioStation.logoLoaded && !state.radioStation.logoRgba.empty())
        {
            heroPixels = state.radioStation.logoRgba.data();
            heroW = state.radioStation.logoWidth;
            heroH = state.radioStation.logoHeight;
        }
    }
    else if (state.mediaTrack.hasThumbnail && !state.mediaTrack.thumbnailRgba.empty())
    {
        heroPixels = state.mediaTrack.thumbnailRgba.data();
        heroW = state.mediaTrack.thumbWidth;
        heroH = state.mediaTrack.thumbHeight;
    }

    float targetHue = defaultHue;
    if (state.useCustomColor)
    {
        targetHue = RgbToHue(state.customColorRgb[0], state.customColorRgb[1], state.customColorRgb[2]);
    }
    else
    {
        targetHue = ExtractDominantHue(heroPixels, heroW, heroH, defaultHue);
    }

    float hueDiff = targetHue - m_currentHue;
    if (hueDiff > 180.0f) hueDiff -= 360.0f;
    if (hueDiff < -180.0f) hueDiff += 360.0f;
    m_currentHue = fmodf(m_currentHue + hueDiff * 0.08f + 360.0f, 360.0f);

    // Broadcast live telemetry, exact dynamic seed hue, and artwork image to mobile phone / server
    MmiSharedBroadcaster::Instance().Broadcast(state, m_currentHue, heroPixels, heroW, heroH);

    ThemePalette pal = BuildThemePalette(m_currentHue, state.useCustomColor, state.customColorRgb, state.oledMode);

    g_d2dRT->BeginDraw();
    g_d2dRT->Clear(pal.background);

    float W = (float)m_width;
    float H = (float)m_height;

    if (g_mmi_config.auto_screen_fit)
    {
        mmi::screen_fit::ScreenFit fit = mmi::screen_fit::FitGet();
        if (fit.valid)
        {
            W = (float)fit.canvasW;
            H = (float)fit.canvasH;
            const double* m = fit.canvasToTexel;
            D2D1::Matrix3x2F uiTransform(
                (float)m[0], (float)m[1],
                (float)m[2], (float)m[3],
                (float)m[4], (float)m[5]
            );
            D2D1::Matrix3x2F drawTransform = D2D1::Matrix3x2F::Translation(0.0f, (float)fit.designOffsetY) * uiTransform;
            g_d2dRT->SetTransform(drawTransform);
        }
        else
        {
            g_d2dRT->SetTransform(D2D1::Matrix3x2F::Identity());
        }
    }
    else
    {
        g_d2dRT->SetTransform(D2D1::Matrix3x2F::Identity());
    }

    bool isFullNav = (state.layoutMode == mmi_layout_mode_t::FULL_NAV);
    bool isFullMmi = (state.layoutMode == mmi_layout_mode_t::FULL_MMI);
    bool showNav = (state.layoutMode == mmi_layout_mode_t::SPLIT_SCREEN || isFullNav);
    bool showMmi = (state.layoutMode == mmi_layout_mode_t::SPLIT_SCREEN || isFullMmi);

    // Helper: Draw European Speed Limit Sign
    auto DrawSpeedLimitSign = [&](float cx, float cy, float radius)
    {
        int limitKmh = (int)roundf(state.telemetry.speedLimitKmh);
        float innerWhiteRadius = radius * 0.74f;

        if (limitKmh > 0)
        {
            // Outer Red Circle
            g_brush->SetColor(D2D1::ColorF(0.92f, 0.15f, 0.15f, 1.0f));
            g_d2dRT->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), radius, radius), g_brush);

            // Inner White Circle
            g_brush->SetColor(D2D1::ColorF(0.98f, 0.98f, 0.98f, 1.0f));
            g_d2dRT->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), innerWhiteRadius, innerWhiteRadius), g_brush);

            wchar_t limBuf[16]{};
            swprintf_s(limBuf, L"%d", limitKmh);
            g_brush->SetColor(D2D1::ColorF(0.08f, 0.08f, 0.10f, 1.0f));
            if (g_fmtLimitNum)
            {
                D2D1_RECT_F lr = D2D1::RectF(cx - innerWhiteRadius, cy - innerWhiteRadius, cx + innerWhiteRadius, cy + innerWhiteRadius);
                g_d2dRT->DrawText(limBuf, (UINT32)wcslen(limBuf), g_fmtLimitNum, lr, g_brush);
            }
        }
        else
        {
            // Unrestricted / No Speed Limit Detected
            g_brush->SetColor(D2D1::ColorF(0.40f, 0.44f, 0.50f, 0.60f));
            g_d2dRT->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), radius, radius), g_brush);

            g_brush->SetColor(D2D1::ColorF(0.92f, 0.93f, 0.95f, 0.85f));
            g_d2dRT->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), innerWhiteRadius, innerWhiteRadius), g_brush);

            g_brush->SetColor(D2D1::ColorF(0.35f, 0.38f, 0.44f, 1.0f));
            if (g_fmtLimitNum)
            {
                D2D1_RECT_F lr = D2D1::RectF(cx - innerWhiteRadius, cy - innerWhiteRadius, cx + innerWhiteRadius, cy + innerWhiteRadius);
                g_d2dRT->DrawText(L"--", 2, g_fmtLimitNum, lr, g_brush);
            }
        }
    };

    // Helper: Draw Clock Pill
    auto DrawClockPill = [&](float x, float y, float w, float h)
    {
        time_t rawtime;
        time(&rawtime);
        struct tm timeinfo{};
        localtime_s(&timeinfo, &rawtime);
        wchar_t clockBuf[16]{};
        wcsftime(clockBuf, _countof(clockBuf), L"%H:%M", &timeinfo);

        D2D1_ROUNDED_RECT clockPill = D2D1::RoundedRect(D2D1::RectF(x, y, x + w, y + h), pal.btnCornerRadius, pal.btnCornerRadius);
        g_brush->SetColor(pal.surfaceContainerHigh);
        g_d2dRT->FillRoundedRectangle(clockPill, g_brush);
        g_brush->SetColor(pal.textPrimary);
        if (g_fmtLabel)
        {
            g_d2dRT->DrawText(clockBuf, (UINT32)wcslen(clockBuf), g_fmtLabel, clockPill.rect, g_brush);
        }
    };

    // Helper: Draw CarPlay / Android Auto style Discord Voice Banner Pill
    bool discordConnected = false, discordMuted = false, discordDeafened = false, discordSpeaking = false;
    uint8_t discordPosition = 0; // 0 = TOP/HEADER, 1 = LEFT_SIDE
    std::wstring discordChannel, discordSpeaker, discordUser;
    MmiSharedBroadcaster::Instance().GetDiscordVoiceState(
        discordConnected, discordMuted, discordDeafened, discordSpeaking, discordPosition,
        discordChannel, discordSpeaker, discordUser);

    bool isDiscordLeft = (discordConnected && discordPosition == 1);

    auto DrawDiscordPill = [&](float x, float y, float w, float h)
    {
        if (!discordConnected || w < 80.0f) return;

        D2D1_RECT_F pillRect = D2D1::RectF(x, y, x + w, y + h);
        D2D1_ROUNDED_RECT pillRounded = D2D1::RoundedRect(pillRect, pal.btnCornerRadius, pal.btnCornerRadius);

        if (discordSpeaking)
        {
            float pulse = 0.5f + 0.5f * sinf(m_animTime * 6.0f);
            g_brush->SetColor(D2D1::ColorF(0.137f, 0.647f, 0.353f, 0.25f + 0.15f * pulse));
        }
        else if (discordMuted)
        {
            g_brush->SetColor(D2D1::ColorF(0.929f, 0.260f, 0.271f, 0.22f));
        }
        else
        {
            g_brush->SetColor(D2D1::ColorF(0.345f, 0.396f, 0.949f, 0.25f)); // Discord Blurple
        }
        g_d2dRT->FillRoundedRectangle(pillRounded, g_brush);

        if (discordSpeaking)
        {
            g_brush->SetColor(D2D1::ColorF(0.137f, 0.647f, 0.353f, 0.90f));
        }
        else if (discordMuted)
        {
            g_brush->SetColor(D2D1::ColorF(0.929f, 0.260f, 0.271f, 0.90f));
        }
        else
        {
            g_brush->SetColor(D2D1::ColorF(0.345f, 0.396f, 0.949f, 0.70f));
        }
        g_d2dRT->DrawRoundedRectangle(pillRounded, g_brush, 2.0f);

        std::wstring statusText;
        if (discordSpeaking)
        {
            statusText = L"● " + (discordSpeaker.empty() ? L"Voice" : discordSpeaker) + L" speaking";
            g_brush->SetColor(D2D1::ColorF(0.20f, 0.92f, 0.45f, 1.0f));
        }
        else if (discordMuted)
        {
            statusText = L"🔇 Muted";
            g_brush->SetColor(D2D1::ColorF(0.98f, 0.40f, 0.40f, 1.0f));
        }
        else if (discordDeafened)
        {
            statusText = L"🎧 Deafened";
            g_brush->SetColor(D2D1::ColorF(0.98f, 0.40f, 0.40f, 1.0f));
        }
        else
        {
            statusText = L"Discord: " + (discordChannel.empty() ? L"Voice Channel" : discordChannel);
            g_brush->SetColor(D2D1::ColorF(0.85f, 0.88f, 1.0f, 1.0f));
        }

        if (g_fmtLabel)
        {
            g_d2dRT->DrawText(statusText.c_str(), (UINT32)statusText.length(), g_fmtLabel, pillRect, g_brush);
        }
    };

    // =========================================================================
    // NAVIGATION SECTION (Split-Screen or Fullscreen Navigation)
    // =========================================================================
    if (showNav)
    {
        float navRight = isFullNav
            ? (W - 24.0f)
            : (floorf(W * std::clamp(state.splitRatio, 0.30f, 0.70f)) - 12.0f);

        D2D1_RECT_F navRect = D2D1::RectF(24.0f, 24.0f, navRight, H - 24.0f);
        D2D1_ROUNDED_RECT navRounded = D2D1::RoundedRect(navRect, pal.cardCornerRadius, pal.cardCornerRadius);

        // Card container fill & border
        g_brush->SetColor(pal.cardBg);
        g_d2dRT->FillRoundedRectangle(navRounded, g_brush);
        g_brush->SetColor(pal.cardBorder);
        g_d2dRT->DrawRoundedRectangle(navRounded, g_brush, 2.0f);

        float navInnerX = navRect.left + 36.0f;
        float navInnerW = (navRect.right - navRect.left) - 72.0f;

        if (isFullNav)
        {
            // =================================================================
            // FULLSCREEN NAVIGATION: TWO-COLUMN SPLIT-SCREEN LAYOUT
            // Left Column: Large Speed Limit Sign
            // Right Column: Navigation Header, Speedometer Card, Telemetry Pill
            // =================================================================
            float colGap = 40.0f;
            float leftColW = (navInnerW - colGap) * 0.45f;
            float rightColX = navInnerX + leftColW + colGap;
            float rightColW = navInnerW - leftColW - colGap;

            // Left Side: Speed Limit Sign (Shared with Discord Voice Card if discordPosition == 1)
            if (isDiscordLeft)
            {
                float discH = 80.0f;
                DrawDiscordPill(navInnerX, 44.0f, leftColW, discH);

                float remainingTop = 44.0f + discH + 24.0f;
                float remainingBottom = navRect.bottom - 44.0f;
                float signCenterX = navInnerX + leftColW * 0.5f;
                float signCenterY = (remainingTop + remainingBottom) * 0.5f;
                float signRadius = (std::min)(170.0f, (std::min)(leftColW * 0.44f, (remainingBottom - remainingTop) * 0.42f));
                DrawSpeedLimitSign(signCenterX, signCenterY, signRadius);
            }
            else
            {
                float signCenterX = navInnerX + leftColW * 0.5f;
                float signCenterY = navRect.top + (navRect.bottom - navRect.top) * 0.5f;
                float signRadius = (std::min)(220.0f, (std::min)(leftColW * 0.44f, (navRect.bottom - navRect.top) * 0.38f));
                DrawSpeedLimitSign(signCenterX, signCenterY, signRadius);
            }

            // Right Side: Top Header Row
            float pillW = (discordConnected && !isDiscordLeft)
                ? (std::min)(240.0f, rightColW * 0.30f)
                : (std::min)(280.0f, rightColW - 180.0f);
            D2D1_ROUNDED_RECT navPill = D2D1::RoundedRect(
                D2D1::RectF(rightColX, 44.0f, rightColX + pillW, 110.0f),
                pal.btnCornerRadius, pal.btnCornerRadius);
            g_brush->SetColor(pal.primaryContainer);
            g_d2dRT->FillRoundedRectangle(navPill, g_brush);

            g_brush->SetColor(pal.onPrimaryContainer);
            const wchar_t* navLabel = L"Navigation";
            if (g_fmtLabel)
            {
                g_d2dRT->DrawText(navLabel, (UINT32)wcslen(navLabel), g_fmtLabel, navPill.rect, g_brush);
            }

            if (discordConnected && !isDiscordLeft)
            {
                float discX = rightColX + pillW + 16.0f;
                float discW = (std::max)(0.0f, (rightColX + rightColW - 160.0f - 16.0f) - discX);
                DrawDiscordPill(discX, 44.0f, (std::min)(360.0f, discW), 66.0f);
            }

            DrawClockPill(rightColX + rightColW - 160.0f, 44.0f, 160.0f, 66.0f);

            // Right Side: Speedometer Hero Card
            D2D1_ROUNDED_RECT speedCard = D2D1::RoundedRect(
                D2D1::RectF(rightColX, 160.0f, rightColX + rightColW, 360.0f),
                pal.cardCornerRadius * 0.75f, pal.cardCornerRadius * 0.75f);
            g_brush->SetColor(pal.surfaceContainerHigh);
            g_d2dRT->FillRoundedRectangle(speedCard, g_brush);

            wchar_t speedStr[64]{};
            swprintf_s(speedStr, L"%d km/h", (int)roundf(state.telemetry.speedKmh));
            g_brush->SetColor(pal.textPrimary);
            if (g_fmtHeroSpeed)
            {
                g_fmtHeroSpeed->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
                g_fmtHeroSpeed->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
                g_d2dRT->DrawText(speedStr, (UINT32)wcslen(speedStr), g_fmtHeroSpeed, speedCard.rect, g_brush);
                g_fmtHeroSpeed->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
                g_fmtHeroSpeed->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
            }

            // Right Side: Telemetry Pill
            D2D1_ROUNDED_RECT bottomPill = D2D1::RoundedRect(
                D2D1::RectF(rightColX, 400.0f, rightColX + rightColW, 520.0f),
                pal.btnCornerRadius, pal.btnCornerRadius);
            g_brush->SetColor(D2D1::ColorF(pal.surfaceContainer.r, pal.surfaceContainer.g, pal.surfaceContainer.b, 0.92f));
            g_d2dRT->FillRoundedRectangle(bottomPill, g_brush);

            wchar_t routeInfo[128]{};
            float distKm = state.telemetry.navDistanceMeters / 1000.0f;
            int etaMin = (int)(state.telemetry.navTimeSeconds / 60.0f);
            if (distKm > 0.1f)
            {
                swprintf_s(routeInfo, L"%.1f km  •  %dh %02dm  •  Fuel %.0f%%", distKm, etaMin / 60, etaMin % 60, state.telemetry.fuelPct);
            }
            else
            {
                swprintf_s(routeInfo, L"Fuel %.0f%%  •  Gear %d", state.telemetry.fuelPct, state.telemetry.gear);
            }

            g_brush->SetColor(pal.textPrimary);
            if (g_fmtTitle)
            {
                g_fmtTitle->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
                g_fmtTitle->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
                g_d2dRT->DrawText(routeInfo, (UINT32)wcslen(routeInfo), g_fmtTitle, bottomPill.rect, g_brush);
                g_fmtTitle->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
                g_fmtTitle->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
            }
        }
        else
        {
            // =================================================================
            // SPLIT-SCREEN NAVIGATION: VERTICAL STACKED CARD
            // Top: Pill "Navigation"
            // Center: Speedometer Card & Large Speed Limit Sign
            // Bottom: Telemetry Pill
            // =================================================================
            if (isDiscordLeft)
            {
                // Discord Voice Infos oben links
                DrawDiscordPill(navInnerX, 44.0f, navInnerW, 76.0f);
            }
            else
            {
                float navPillW = (std::min)(280.0f, navInnerW);
                D2D1_ROUNDED_RECT navPill = D2D1::RoundedRect(
                    D2D1::RectF(navInnerX, 44.0f, navInnerX + navPillW, 110.0f),
                    pal.btnCornerRadius, pal.btnCornerRadius);
                g_brush->SetColor(pal.primaryContainer);
                g_d2dRT->FillRoundedRectangle(navPill, g_brush);

                g_brush->SetColor(pal.onPrimaryContainer);
                const wchar_t* navLabel = L"Navigation";
                if (g_fmtLabel)
                {
                    g_d2dRT->DrawText(navLabel, (UINT32)wcslen(navLabel), g_fmtLabel, navPill.rect, g_brush);
                }
            }

            // Speedometer Card
            D2D1_ROUNDED_RECT speedCard = D2D1::RoundedRect(
                D2D1::RectF(navInnerX, 136.0f, navInnerX + navInnerW, 300.0f),
                pal.cardCornerRadius * 0.75f, pal.cardCornerRadius * 0.75f);
            g_brush->SetColor(pal.surfaceContainerHigh);
            g_d2dRT->FillRoundedRectangle(speedCard, g_brush);

            wchar_t speedStr[64]{};
            swprintf_s(speedStr, L"%d km/h", (int)roundf(state.telemetry.speedKmh));
            g_brush->SetColor(pal.textPrimary);
            if (g_fmtHeroSpeed)
            {
                g_fmtHeroSpeed->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
                g_fmtHeroSpeed->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
                g_d2dRT->DrawText(speedStr, (UINT32)wcslen(speedStr), g_fmtHeroSpeed, speedCard.rect, g_brush);
                g_fmtHeroSpeed->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
                g_fmtHeroSpeed->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
            }

            // Large European Speed Limit Sign (Centered between Speedometer and bottom pill)
            float bottomPillTop = navRect.bottom - 116.0f;
            float midY = (speedCard.rect.bottom + bottomPillTop) * 0.5f;
            float signCenterX = navInnerX + navInnerW * 0.5f;
            float signRadius = std::clamp((bottomPillTop - speedCard.rect.bottom) * 0.28f, 70.0f, 96.0f);
            DrawSpeedLimitSign(signCenterX, midY, signRadius);

            // Bottom Telemetry Pill
            D2D1_ROUNDED_RECT bottomPill = D2D1::RoundedRect(
                D2D1::RectF(navInnerX, navRect.bottom - 116.0f, navInnerX + navInnerW, navRect.bottom - 24.0f),
                pal.btnCornerRadius, pal.btnCornerRadius);
            g_brush->SetColor(D2D1::ColorF(pal.surfaceContainer.r, pal.surfaceContainer.g, pal.surfaceContainer.b, 0.92f));
            g_d2dRT->FillRoundedRectangle(bottomPill, g_brush);

            wchar_t routeInfo[128]{};
            float distKm = state.telemetry.navDistanceMeters / 1000.0f;
            int etaMin = (int)(state.telemetry.navTimeSeconds / 60.0f);
            if (distKm > 0.1f)
            {
                swprintf_s(routeInfo, L"%.1f km  •  %dh %02dm", distKm, etaMin / 60, etaMin % 60);
            }
            else
            {
                swprintf_s(routeInfo, L"Fuel %.0f%%", state.telemetry.fuelPct);
            }

            g_brush->SetColor(pal.textPrimary);
            if (g_fmtTitle)
            {
                g_fmtTitle->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
                g_fmtTitle->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
                g_d2dRT->DrawText(routeInfo, (UINT32)wcslen(routeInfo), g_fmtTitle, bottomPill.rect, g_brush);
                g_fmtTitle->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
                g_fmtTitle->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
            }
        }
    }

    // =========================================================================
    // MMI MEDIA & RADIO HUB (Split-Screen or Fullscreen MMI)
    // =========================================================================
    if (showMmi)
    {
        float mmiStartX = isFullMmi
            ? 24.0f
            : (floorf(W * std::clamp(state.splitRatio, 0.30f, 0.70f)) + 12.0f);
        float mmiWidth = W - mmiStartX - 24.0f;

        D2D1_RECT_F mmiCardRect = D2D1::RectF(mmiStartX, 24.0f, mmiStartX + mmiWidth, H - 24.0f);
        D2D1_ROUNDED_RECT mmiCardRounded = D2D1::RoundedRect(mmiCardRect, pal.cardCornerRadius, pal.cardCornerRadius);

        g_brush->SetColor(pal.cardBg);
        g_d2dRT->FillRoundedRectangle(mmiCardRounded, g_brush);
        g_brush->SetColor(pal.cardBorder);
        g_d2dRT->DrawRoundedRectangle(mmiCardRounded, g_brush, 2.0f);

        float innerX = mmiCardRect.left + 36.0f;
        float innerW = (mmiCardRect.right - mmiCardRect.left) - 72.0f;
        bool isRadio = (state.activeSource == active_media_source_t::INGAME_RADIO);

        // Helper: Render Cover Art Image Box
        auto DrawCoverBox = [&](float boxX, float boxY, float boxSize)
        {
            D2D1_RECT_F artRect = D2D1::RectF(boxX, boxY, boxX + boxSize, boxY + boxSize);
            D2D1_ROUNDED_RECT artRounded = D2D1::RoundedRect(artRect, pal.cardCornerRadius, pal.cardCornerRadius);

            // Halo shadow
            D2D1_ROUNDED_RECT haloRounded = D2D1::RoundedRect(
                D2D1::RectF(boxX - 6.0f, boxY - 4.0f, boxX + boxSize + 6.0f, boxY + boxSize + 8.0f),
                pal.cardCornerRadius + 4.0f, pal.cardCornerRadius + 4.0f);
            g_brush->SetColor(D2D1::ColorF(pal.primary.r, pal.primary.g, pal.primary.b, 0.20f));
            g_d2dRT->FillRoundedRectangle(haloRounded, g_brush);

            g_brush->SetColor(pal.surfaceContainerHigh);
            g_d2dRT->FillRoundedRectangle(artRounded, g_brush);

            if (heroPixels && heroW > 0 && heroH > 0)
            {
                ID2D1RoundedRectangleGeometry* artClip = nullptr;
                ID2D1Layer* artLayer = nullptr;
                if (SUCCEEDED(g_d2dFactory->CreateRoundedRectangleGeometry(artRounded, &artClip)) && artClip &&
                    SUCCEEDED(g_d2dRT->CreateLayer(nullptr, &artLayer)) && artLayer)
                {
                    g_d2dRT->PushLayer(D2D1::LayerParameters(artRect, artClip), artLayer);
                    ID2D1Bitmap* artBmp = CreateD2DBitmapFromRgba(g_d2dRT, heroPixels, heroW, heroH);
                    if (artBmp)
                    {
                        g_d2dRT->DrawBitmap(artBmp, artRect, 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
                        artBmp->Release();
                    }
                    g_d2dRT->PopLayer();
                }
                if (state.oledMode)
                {
                    g_brush->SetColor(pal.cardBorder);
                    g_d2dRT->DrawRoundedRectangle(artRounded, g_brush, 1.5f);
                }
                if (artLayer) artLayer->Release();
                if (artClip) artClip->Release();

                // Floating Station Logo badge at bottom-right of track cover
                if (isRadio && state.radioStation.hasTrackCover && state.radioStation.logoLoaded && !state.radioStation.logoRgba.empty())
                {
                    float badgeSize = boxSize * 0.28f;
                    D2D1_RECT_F badgeRect = D2D1::RectF(artRect.right - badgeSize - 12.0f, artRect.bottom - badgeSize - 12.0f, artRect.right - 12.0f, artRect.bottom - 12.0f);
                    D2D1_ROUNDED_RECT badgeRounded = D2D1::RoundedRect(badgeRect, 22.0f, 22.0f);
                    g_brush->SetColor(pal.surfaceContainer);
                    g_d2dRT->FillRoundedRectangle(badgeRounded, g_brush);

                    ID2D1Bitmap* stBmp = CreateD2DBitmapFromRgba(g_d2dRT, state.radioStation.logoRgba.data(), state.radioStation.logoWidth, state.radioStation.logoHeight);
                    if (stBmp)
                    {
                        D2D1_RECT_F innerBadge = D2D1::RectF(badgeRect.left + 4.0f, badgeRect.top + 4.0f, badgeRect.right - 4.0f, badgeRect.bottom - 4.0f);
                        g_d2dRT->DrawBitmap(stBmp, innerBadge, 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
                        stBmp->Release();
                    }
                }
            }
            else
            {
                // Placeholder Icon
                g_brush->SetColor(pal.primary);
                if (g_fmtHeroSpeed)
                {
                    g_fmtHeroSpeed->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
                    g_fmtHeroSpeed->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
                    g_d2dRT->DrawText(isRadio ? L"((o))" : L"♫", isRadio ? 5 : 1, g_fmtHeroSpeed, artRect, g_brush);
                    g_fmtHeroSpeed->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
                    g_fmtHeroSpeed->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
                }
            }
        };

        // Helper: Render Radio Live Button Array [ ◀ Station ] ● LIVE • [Genre] • [Bitrate]k [ Station ▶ ]
        auto DrawRadioArray = [&](float startX, float startY, float width)
        {
            float arrayH = 64.0f;
            D2D1_ROUNDED_RECT barRounded = D2D1::RoundedRect(
                D2D1::RectF(startX, startY, startX + width, startY + arrayH),
                pal.btnCornerRadius, pal.btnCornerRadius);
            g_brush->SetColor(pal.surfaceContainerHigh);
            g_d2dRT->FillRoundedRectangle(barRounded, g_brush);

            // Left Pill: [ ◀ Station ]
            float subBtnW = (std::min)(160.0f, width * 0.28f);
            D2D1_ROUNDED_RECT leftPill = D2D1::RoundedRect(
                D2D1::RectF(startX + 8.0f, startY + 6.0f, startX + 8.0f + subBtnW, startY + arrayH - 6.0f),
                pal.btnCornerRadius * 0.8f, pal.btnCornerRadius * 0.8f);
            g_brush->SetColor(pal.surfaceContainerHighest);
            g_d2dRT->FillRoundedRectangle(leftPill, g_brush);
            g_brush->SetColor(pal.textPrimary);
            if (g_fmtBody)
            {
                g_fmtBody->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
                g_fmtBody->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
                const wchar_t* prevStationLabel = L"◀ Station";
                g_d2dRT->DrawText(prevStationLabel, (UINT32)wcslen(prevStationLabel), g_fmtBody, leftPill.rect, g_brush);
            }

            // Right Pill: [ Station ▶ ]
            D2D1_ROUNDED_RECT rightPill = D2D1::RoundedRect(
                D2D1::RectF(startX + width - 8.0f - subBtnW, startY + 6.0f, startX + width - 8.0f, startY + arrayH - 6.0f),
                pal.btnCornerRadius * 0.8f, pal.btnCornerRadius * 0.8f);
            g_brush->SetColor(pal.surfaceContainerHighest);
            g_d2dRT->FillRoundedRectangle(rightPill, g_brush);
            g_brush->SetColor(pal.textPrimary);
            if (g_fmtBody)
            {
                const wchar_t* nextStationLabel = L"Station ▶";
                g_d2dRT->DrawText(nextStationLabel, (UINT32)wcslen(nextStationLabel), g_fmtBody, rightPill.rect, g_brush);
            }

            // Center Text: ● LIVE • [Genre] • [Bitrate]k
            std::wstring liveInfo = L"● LIVE • " + Utf8ToWide(state.radioStation.genre.empty() ? "Radio" : state.radioStation.genre);
            if (state.radioStation.bitrate > 0)
            {
                liveInfo += L" • " + std::to_wstring(state.radioStation.bitrate) + L"k";
            }
            g_brush->SetColor(pal.primary);
            if (g_fmtBody)
            {
                D2D1_RECT_F centerRect = D2D1::RectF(startX + subBtnW + 12.0f, startY, startX + width - subBtnW - 12.0f, startY + arrayH);
                g_d2dRT->DrawText(liveInfo.c_str(), (UINT32)liveInfo.size(), g_fmtBody, centerRect, g_brush);
                g_fmtBody->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
                g_fmtBody->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
            }
        };

        // Headline & Subtitle text preparation
        std::wstring headlineW;
        std::wstring subtitleW;
        if (isRadio)
        {
            if (!state.radioStation.currentTrackTitle.empty())
            {
                headlineW = Utf8ToWide(state.radioStation.currentTrackTitle);
                std::string sub = state.radioStation.currentTrackArtist.empty()
                    ? state.radioStation.stationName
                    : (state.radioStation.currentTrackArtist + "  •  " + state.radioStation.stationName);
                subtitleW = Utf8ToWide(sub);
            }
            else
            {
                headlineW = Utf8ToWide(state.radioStation.stationName.empty() ? "Live Radio" : state.radioStation.stationName);
                subtitleW = Utf8ToWide(state.radioStation.genre + "  •  " + std::to_string(state.radioStation.bitrate) + " kbps");
            }
        }
        else
        {
            headlineW = Utf8ToWide(state.mediaTrack.title.empty() ? "No Media Playing" : state.mediaTrack.title);
            std::string sub = state.mediaTrack.artist;
            if (!state.mediaTrack.album.empty())
                sub += "  •  " + state.mediaTrack.album;
            subtitleW = Utf8ToWide(sub.empty() ? "Windows Media / Spotify" : sub);
        }

        if (isFullMmi)
        {
            // =================================================================
            // FULLSCREEN MMI: TWO-COLUMN SPLIT-SCREEN LAYOUT
            // Left Column: Large Cover Image (Radio Logo or Media Art)
            // Right Column: Source Pill & Clock, Typography, Controls
            // =================================================================
            float colGap = 40.0f;
            float leftColW = (innerW - colGap) * 0.45f;
            float rightColX = innerX + leftColW + colGap;
            float rightColW = innerW - leftColW - colGap;

            // Left Side: Hero Artwork (Shared with Discord Voice Card if discordPosition == 1)
            if (isDiscordLeft)
            {
                float discH = 80.0f;
                DrawDiscordPill(innerX, 44.0f, leftColW, discH);

                float remainingTop = 44.0f + discH + 24.0f;
                float remainingBottom = mmiCardRect.bottom - 44.0f;
                float artSize = (std::min)(360.0f, (std::min)(leftColW - 10.0f, remainingBottom - remainingTop));
                float artX = innerX + (leftColW - artSize) * 0.5f;
                float artY = (remainingTop + remainingBottom - artSize) * 0.5f;
                DrawCoverBox(artX, artY, artSize);
            }
            else
            {
                float artSize = (std::min)(480.0f, (std::min)(leftColW - 10.0f, (mmiCardRect.bottom - mmiCardRect.top) - 80.0f));
                float artX = innerX + (leftColW - artSize) * 0.5f;
                float artY = mmiCardRect.top + ((mmiCardRect.bottom - mmiCardRect.top) - artSize) * 0.5f;
                DrawCoverBox(artX, artY, artSize);
            }

            // Right Side: Top Header Row
            float pillW = (discordConnected && !isDiscordLeft)
                ? (std::min)(280.0f, rightColW * 0.35f)
                : (std::min)(380.0f, rightColW - 180.0f);
            D2D1_ROUNDED_RECT sourcePill = D2D1::RoundedRect(
                D2D1::RectF(rightColX, 44.0f, rightColX + pillW, 110.0f),
                pal.btnCornerRadius, pal.btnCornerRadius);
            g_brush->SetColor(pal.primaryContainer);
            g_d2dRT->FillRoundedRectangle(sourcePill, g_brush);

            g_brush->SetColor(pal.onPrimaryContainer);
            const wchar_t* sourceLabel = isRadio ? L"♫  Game Radio" : L"♫  MEDIA";
            if (g_fmtLabel)
            {
                g_d2dRT->DrawText(sourceLabel, (UINT32)wcslen(sourceLabel), g_fmtLabel, sourcePill.rect, g_brush);
            }

            if (discordConnected && !isDiscordLeft)
            {
                float discX = rightColX + pillW + 16.0f;
                float discW = (std::max)(0.0f, (rightColX + rightColW - 160.0f - 16.0f) - discX);
                DrawDiscordPill(discX, 44.0f, (std::min)(360.0f, discW), 66.0f);
            }

            DrawClockPill(rightColX + rightColW - 160.0f, 44.0f, 160.0f, 66.0f);

            // Right Side: Typography Block
            float textTopY = 160.0f;
            float headlineH = 74.0f;
            float subtitleH = 52.0f;

            g_brush->SetColor(pal.textPrimary);
            if (g_fmtHeadline)
            {
                D2D1_RECT_F hRect = D2D1::RectF(rightColX, textTopY, rightColX + rightColW, textTopY + headlineH);
                g_d2dRT->DrawText(headlineW.c_str(), (UINT32)headlineW.size(), g_fmtHeadline, hRect, g_brush);
            }

            g_brush->SetColor(pal.textSecondary);
            if (g_fmtTitle)
            {
                D2D1_RECT_F sRect = D2D1::RectF(rightColX, textTopY + headlineH + 8.0f, rightColX + rightColW, textTopY + headlineH + 8.0f + subtitleH);
                g_d2dRT->DrawText(subtitleW.c_str(), (UINT32)subtitleW.size(), g_fmtTitle, sRect, g_brush);
            }

            // Controls Block
            float ctrlY = textTopY + headlineH + subtitleH + 40.0f;
            if (isRadio)
            {
                // In Radio mode: Display the unified radio array.
                // Buttons underneath are completely hidden!
                DrawRadioArray(rightColX, ctrlY, rightColW);
            }
            else
            {
                // In Media mode: Display progress bar + transport buttons
                float progress = (state.mediaTrack.durationSec > 0.1)
                    ? (float)(state.mediaTrack.positionSec / state.mediaTrack.durationSec)
                    : 0.0f;
                bool isPlaying = state.mediaTrack.isPlaying;

                DrawProgressBar(
                    g_d2dRT, g_brush, g_roundStroke,
                    rightColX, ctrlY + 16.0f, rightColW,
                    progress, isPlaying, m_animTime, pal);

                int curMin = (int)state.mediaTrack.positionSec / 60;
                int curSec = (int)state.mediaTrack.positionSec % 60;
                int totMin = (int)state.mediaTrack.durationSec / 60;
                int totSec = (int)state.mediaTrack.durationSec % 60;
                wchar_t curBuf[16]{}, totBuf[16]{};
                swprintf_s(curBuf, L"%d:%02d", curMin, curSec);
                swprintf_s(totBuf, L"%d:%02d", totMin, totSec);

                g_brush->SetColor(pal.textSecondary);
                if (g_fmtBody)
                {
                    D2D1_RECT_F leftT = D2D1::RectF(rightColX, ctrlY + 36.0f, rightColX + 160.0f, ctrlY + 86.0f);
                    g_d2dRT->DrawText(curBuf, (UINT32)wcslen(curBuf), g_fmtBody, leftT, g_brush);

                    g_fmtBody->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
                    D2D1_RECT_F rightT = D2D1::RectF(rightColX + rightColW - 160.0f, ctrlY + 36.0f, rightColX + rightColW, ctrlY + 86.0f);
                    g_d2dRT->DrawText(totBuf, (UINT32)wcslen(totBuf), g_fmtBody, rightT, g_brush);
                    g_fmtBody->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
                }

                // Transport controls
                float btnRowY = ctrlY + 115.0f;
                float centerX = rightColX + rightColW * 0.5f;

                D2D1_ROUNDED_RECT prevBtn = D2D1::RoundedRect(
                    D2D1::RectF(centerX - 240.0f, btnRowY - 44.0f, centerX - 100.0f, btnRowY + 44.0f),
                    pal.btnCornerRadius, pal.btnCornerRadius);
                g_brush->SetColor(pal.surfaceContainerHighest);
                g_d2dRT->FillRoundedRectangle(prevBtn, g_brush);
                g_brush->SetColor(pal.textPrimary);
                if (g_fmtTitle)
                {
                    g_fmtTitle->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
                    g_fmtTitle->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
                    g_d2dRT->DrawText(L"|◀", 2, g_fmtTitle, prevBtn.rect, g_brush);
                }

                D2D1_ROUNDED_RECT playFab = D2D1::RoundedRect(
                    D2D1::RectF(centerX - 84.0f, btnRowY - 50.0f, centerX + 84.0f, btnRowY + 50.0f),
                    isPlaying ? 32.0f : 50.0f, isPlaying ? 32.0f : 50.0f);
                g_brush->SetColor(pal.primary);
                g_d2dRT->FillRoundedRectangle(playFab, g_brush);
                g_brush->SetColor(pal.onPrimary);
                if (g_fmtTitle)
                {
                    const wchar_t* playIcon = isPlaying ? L"❚❚" : L"▶";
                    g_d2dRT->DrawText(playIcon, (UINT32)wcslen(playIcon), g_fmtTitle, playFab.rect, g_brush);
                }

                D2D1_ROUNDED_RECT nextBtn = D2D1::RoundedRect(
                    D2D1::RectF(centerX + 100.0f, btnRowY - 44.0f, centerX + 240.0f, btnRowY + 44.0f),
                    pal.btnCornerRadius, pal.btnCornerRadius);
                g_brush->SetColor(pal.surfaceContainerHighest);
                g_d2dRT->FillRoundedRectangle(nextBtn, g_brush);
                g_brush->SetColor(pal.textPrimary);
                if (g_fmtTitle)
                {
                    g_d2dRT->DrawText(L"▶|", 2, g_fmtTitle, nextBtn.rect, g_brush);
                    g_fmtTitle->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
                    g_fmtTitle->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
                }
            }
        }
        else
        {
            // =================================================================
            // SPLIT-SCREEN MMI: VERTICAL STACKED CARD
            // Top: Pill Badge & Live Clock
            // Center: Hero Artwork Squircle
            // Typography: Title & Artist
            // Controls: Radio Array OR (Progress Bar + Transport Controls)
            // =================================================================
            float pillW = (discordConnected && !isDiscordLeft)
                ? (std::min)(260.0f, innerW * 0.32f)
                : (std::min)(380.0f, innerW - 180.0f);
            D2D1_ROUNDED_RECT sourcePill = D2D1::RoundedRect(
                D2D1::RectF(innerX, 44.0f, innerX + pillW, 110.0f),
                pal.btnCornerRadius, pal.btnCornerRadius);
            g_brush->SetColor(pal.primaryContainer);
            g_d2dRT->FillRoundedRectangle(sourcePill, g_brush);

            g_brush->SetColor(pal.onPrimaryContainer);
            const wchar_t* sourceLabel = isRadio ? L"♫  Game Radio" : L"♫  MEDIA";
            if (g_fmtLabel)
            {
                g_d2dRT->DrawText(sourceLabel, (UINT32)wcslen(sourceLabel), g_fmtLabel, sourcePill.rect, g_brush);
            }

            if (discordConnected && !isDiscordLeft)
            {
                float discX = innerX + pillW + 16.0f;
                float discW = (std::max)(0.0f, (innerX + innerW - 160.0f - 16.0f) - discX);
                DrawDiscordPill(discX, 44.0f, (std::min)(340.0f, discW), 66.0f);
            }

            DrawClockPill(innerX + innerW - 160.0f, 44.0f, 160.0f, 66.0f);

            // Center Hero Artwork
            float headerBottom = 120.0f;
            float playerBottomLimit = mmiCardRect.bottom - 32.0f;
            float availableH = playerBottomLimit - headerBottom;

            float artSize = (std::min)(300.0f, (std::min)(innerW * 0.52f, availableH * 0.38f));
            float gapArtToText = 20.0f;
            float headlineH = 68.0f;
            float gapHeadToSub = 6.0f;
            float subtitleH = 48.0f;
            float gapSubToWave = 24.0f;
            float progressH = 56.0f;
            float gapWaveToCtrl = 36.0f;
            float transportHalfH = 46.0f;

            float totalPlayerH = artSize + gapArtToText + headlineH + gapHeadToSub + subtitleH + gapSubToWave + progressH + gapWaveToCtrl + transportHalfH;
            float vertPadding = (std::max)(10.0f, (availableH - totalPlayerH) * 0.5f);

            float artX = innerX + (innerW - artSize) * 0.5f;
            float artY = headerBottom + vertPadding;
            DrawCoverBox(artX, artY, artSize);

            // Typography Block
            float textTopY = artY + artSize + gapArtToText;
            g_brush->SetColor(pal.textPrimary);
            if (g_fmtHeadline)
            {
                D2D1_RECT_F hRect = D2D1::RectF(innerX, textTopY, innerX + innerW, textTopY + headlineH);
                g_d2dRT->DrawText(headlineW.c_str(), (UINT32)headlineW.size(), g_fmtHeadline, hRect, g_brush);
            }

            g_brush->SetColor(pal.textSecondary);
            if (g_fmtTitle)
            {
                D2D1_RECT_F sRect = D2D1::RectF(innerX, textTopY + headlineH + gapHeadToSub, innerX + innerW, textTopY + headlineH + gapHeadToSub + subtitleH);
                g_d2dRT->DrawText(subtitleW.c_str(), (UINT32)subtitleW.size(), g_fmtTitle, sRect, g_brush);
            }

            float waveY = textTopY + headlineH + gapHeadToSub + subtitleH + gapSubToWave;

            if (isRadio)
            {
                // Unified Radio Button Array: [ ◀ Station ] ● LIVE • [Genre] • [Bitrate]k [ Station ▶ ]
                // Underneath buttons are hidden!
                DrawRadioArray(innerX, waveY, innerW);
            }
            else
            {
                // Media progress bar + timestamps + transport bar
                float progress = (state.mediaTrack.durationSec > 0.1)
                    ? (float)(state.mediaTrack.positionSec / state.mediaTrack.durationSec)
                    : 0.0f;
                bool isPlaying = state.mediaTrack.isPlaying;

                DrawProgressBar(
                    g_d2dRT, g_brush, g_roundStroke,
                    innerX, waveY, innerW,
                    progress, isPlaying, m_animTime, pal);

                int curMin = (int)state.mediaTrack.positionSec / 60;
                int curSec = (int)state.mediaTrack.positionSec % 60;
                int totMin = (int)state.mediaTrack.durationSec / 60;
                int totSec = (int)state.mediaTrack.durationSec % 60;
                wchar_t curBuf[16]{}, totBuf[16]{};
                swprintf_s(curBuf, L"%d:%02d", curMin, curSec);
                swprintf_s(totBuf, L"%d:%02d", totMin, totSec);

                g_brush->SetColor(pal.textSecondary);
                if (g_fmtBody)
                {
                    D2D1_RECT_F leftT = D2D1::RectF(innerX, waveY + 22.0f, innerX + 160.0f, waveY + 72.0f);
                    g_d2dRT->DrawText(curBuf, (UINT32)wcslen(curBuf), g_fmtBody, leftT, g_brush);

                    g_fmtBody->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
                    D2D1_RECT_F rightT = D2D1::RectF(innerX + innerW - 160.0f, waveY + 22.0f, innerX + innerW, waveY + 72.0f);
                    g_d2dRT->DrawText(totBuf, (UINT32)wcslen(totBuf), g_fmtBody, rightT, g_brush);
                    g_fmtBody->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
                }

                // Transport Controls
                float maxAllowedCtrlY = mmiCardRect.bottom - 78.0f;
                float desiredCtrlY = waveY + progressH + gapWaveToCtrl + 35.0f;
                float ctrlCenterY = (std::min)(desiredCtrlY, maxAllowedCtrlY);
                float centerX = innerX + innerW * 0.5f;

                D2D1_ROUNDED_RECT prevBtn = D2D1::RoundedRect(
                    D2D1::RectF(centerX - 240.0f, ctrlCenterY - 44.0f, centerX - 100.0f, ctrlCenterY + 44.0f),
                    pal.btnCornerRadius, pal.btnCornerRadius);
                g_brush->SetColor(pal.surfaceContainerHighest);
                g_d2dRT->FillRoundedRectangle(prevBtn, g_brush);
                g_brush->SetColor(pal.textPrimary);
                if (g_fmtTitle)
                {
                    g_fmtTitle->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
                    g_fmtTitle->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
                    g_d2dRT->DrawText(L"|◀", 2, g_fmtTitle, prevBtn.rect, g_brush);
                }

                D2D1_ROUNDED_RECT playFab = D2D1::RoundedRect(
                    D2D1::RectF(centerX - 84.0f, ctrlCenterY - 50.0f, centerX + 84.0f, ctrlCenterY + 50.0f),
                    isPlaying ? 32.0f : 50.0f, isPlaying ? 32.0f : 50.0f);
                g_brush->SetColor(pal.primary);
                g_d2dRT->FillRoundedRectangle(playFab, g_brush);
                g_brush->SetColor(pal.onPrimary);
                if (g_fmtTitle)
                {
                    const wchar_t* playIcon = isPlaying ? L"❚❚" : L"▶";
                    g_d2dRT->DrawText(playIcon, (UINT32)wcslen(playIcon), g_fmtTitle, playFab.rect, g_brush);
                }

                D2D1_ROUNDED_RECT nextBtn = D2D1::RoundedRect(
                    D2D1::RectF(centerX + 100.0f, ctrlCenterY - 44.0f, centerX + 240.0f, ctrlCenterY + 44.0f),
                    pal.btnCornerRadius, pal.btnCornerRadius);
                g_brush->SetColor(pal.surfaceContainerHighest);
                g_d2dRT->FillRoundedRectangle(nextBtn, g_brush);
                g_brush->SetColor(pal.textPrimary);
                if (g_fmtTitle)
                {
                    g_d2dRT->DrawText(L"▶|", 2, g_fmtTitle, nextBtn.rect, g_brush);
                    g_fmtTitle->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
                    g_fmtTitle->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
                }
            }
        }
    }

    if (state.oledMode)
    {
        // OLED screen bezel edge integration (blends seamlessly into the dashboard frame)
        D2D1_RECT_F outerScreen = D2D1::RectF(0.0f, 0.0f, W, H);
        g_brush->SetColor(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.75f));
        g_d2dRT->DrawRectangle(outerScreen, g_brush, 2.0f);
    }

    g_d2dRT->EndDraw();

    // Copy rendered WIC Bitmap (BGRA) into outRgbaBuffer (RGBA)
    IWICBitmapLock* pLock = nullptr;
    WICRect lockRect = { 0, 0, (INT)m_width, (INT)m_height };
    if (SUCCEEDED(g_wicBitmap->Lock(&lockRect, WICBitmapLockRead, &pLock)) && pLock)
    {
        UINT stride = 0;
        UINT bufSize = 0;
        BYTE* pData = nullptr;
        if (SUCCEEDED(pLock->GetStride(&stride)) &&
            SUCCEEDED(pLock->GetDataPointer(&bufSize, &pData)) && pData)
        {
            for (uint32_t y = 0; y < m_height; ++y)
            {
                const uint8_t* srcRow = pData + (size_t)y * stride;
                uint8_t* dstRow = outRgbaBuffer.data() + (size_t)y * m_width * 4;
                for (uint32_t x = 0; x < m_width; ++x)
                {
                    dstRow[x * 4 + 0] = srcRow[x * 4 + 2]; // R
                    dstRow[x * 4 + 1] = srcRow[x * 4 + 1]; // G
                    dstRow[x * 4 + 2] = srcRow[x * 4 + 0]; // B
                    dstRow[x * 4 + 3] = 255;               // A
                }
            }
        }
        pLock->Release();
    }
}
