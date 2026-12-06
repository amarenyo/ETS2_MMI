#pragma once
#include "../media/media_types.h"
#include "../config/mmi_config.h"
#include <mutex>
#include <vector>

struct MmiRenderState
{
    active_media_source_t activeSource = active_media_source_t::INGAME_RADIO;
    MediaTrackInfo mediaTrack;
    RadioStationInfo radioStation;
    TruckTelemetryInfo telemetry;
    mmi_layout_mode_t layoutMode = mmi_layout_mode_t::SPLIT_SCREEN;
    float splitRatio = 0.50f;
    bool preserveNavAspect = true;
    bool useCustomColor = false;
    float customColorRgb[3] = { 0.15f, 0.65f, 1.0f };
    bool oledMode = true;
    bool trueColorMode = true;
};

class MmiManager
{
public:
    static MmiManager& Instance();

    void Init();
    void Shutdown();

    // Updates telemetry from SCS SDK callback
    void UpdateTelemetry(const TruckTelemetryInfo& tele);

    // Get current combined state for rendering
    MmiRenderState GetRenderState();

private:
    MmiManager();
    ~MmiManager();

    std::mutex m_mutex;
    TruckTelemetryInfo m_telemetry;
};
