#include "mmi_manager.h"
#include "../media/windows_media.h"
#include "../media/radio_detector.h"
#include "../media/radio_logo_fetcher.h"

MmiManager& MmiManager::Instance()
{
    static MmiManager instance;
    return instance;
}

MmiManager::MmiManager()
{
}

MmiManager::~MmiManager()
{
    Shutdown();
}

void MmiManager::Init()
{
    g_mmi_config.load();
    WindowsMediaReader::Instance().Init();
    RadioDetector::Instance().Init();
    RadioLogoFetcher::Instance().Init();
}

void MmiManager::Shutdown()
{
    g_mmi_config.save();
    WindowsMediaReader::Instance().Shutdown();
    RadioDetector::Instance().Shutdown();
    RadioLogoFetcher::Instance().Shutdown();
}

void MmiManager::UpdateTelemetry(const TruckTelemetryInfo& tele)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_telemetry = tele;
}

MmiRenderState MmiManager::GetRenderState()
{
    MmiRenderState state;
    state.layoutMode = g_mmi_config.layout_mode;
    state.splitRatio = g_mmi_config.split_ratio;
    state.preserveNavAspect = g_mmi_config.preserve_nav_aspect;
    state.useCustomColor = g_mmi_config.use_custom_color;
    state.customColorRgb[0] = g_mmi_config.custom_color_rgb[0];
    state.customColorRgb[1] = g_mmi_config.custom_color_rgb[1];
    state.customColorRgb[2] = g_mmi_config.custom_color_rgb[2];
    state.oledMode = g_mmi_config.oled_mode;
    state.trueColorMode = g_mmi_config.true_color_mode;

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        state.telemetry = m_telemetry;
    }

    state.mediaTrack = WindowsMediaReader::Instance().GetCurrentTrack();
    state.radioStation = RadioDetector::Instance().GetCurrentStation();

    bool radioActive = RadioDetector::Instance().IsRadioPlaying() || g_mmi_config.radio_manual_override;
    bool mediaActive = state.mediaTrack.isPlaying;
    bool mediaHasTrack = !state.mediaTrack.title.empty() && state.mediaTrack.title != "Waiting for Media...";
    bool hasActiveAudio = radioActive || mediaActive || mediaHasTrack;

    // Automatic fallback: If enabled and no music or radio is actively playing, show full navigation!
    if (g_mmi_config.auto_fallback_when_idle && !hasActiveAudio)
    {
        state.layoutMode = mmi_layout_mode_t::FULL_NAV;
    }

    // Media prioritization:
    if (radioActive)
    {
        // In-game radio is actively playing
        if (g_mmi_config.priority_mode == media_priority_t::MEDIA_FIRST && mediaActive)
        {
            state.activeSource = active_media_source_t::WINDOWS_MEDIA;
        }
        else
        {
            state.activeSource = active_media_source_t::INGAME_RADIO;
        }
    }
    else
    {
        // In-game radio is INACTIVE:
        // If Spotify / media has a track or is playing, ALWAYS show media!
        if (mediaActive || mediaHasTrack)
        {
            state.activeSource = active_media_source_t::WINDOWS_MEDIA;
        }
        else
        {
            state.activeSource = active_media_source_t::INGAME_RADIO;
        }
    }

    // Fetch or load station logo only if radio is the active source
    if (state.activeSource == active_media_source_t::INGAME_RADIO)
    {
        DecodedImage logo;
        if (RadioLogoFetcher::Instance().GetStationLogo(state.radioStation.stationName, logo))
        {
            state.radioStation.logoRgba = logo.rgba;
            state.radioStation.logoWidth = logo.width;
            state.radioStation.logoHeight = logo.height;
            state.radioStation.logoLoaded = true;
        }
    }

    return state;
}
