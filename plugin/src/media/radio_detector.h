#pragma once
#include "media_types.h"
#include <vector>
#include <string>
#include <mutex>
#include <atomic>
#include <thread>

class RadioDetector
{
public:
    static RadioDetector& Instance();

    void Init();
    void Shutdown();

    // Check if in-game radio is currently active
    bool IsRadioPlaying();

    // Get metadata of current station (including live ICY song title & cover art)
    RadioStationInfo GetCurrentStation();

    // Manual test toggle (e.g. from Ctrl+F8 menu)
    void SetManualRadio(bool isPlaying, const std::string& stationName = "TruckersFM");
    void NextStation();
    void PreviousStation();

    // All available stations parsed from live_streams.sii
    std::vector<RadioStationInfo> GetAvailableStations();

    // Hook entrypoints when FMOD stream is opened/closed
    void OnFmodStreamStarted(const char* streamUrl);
    void OnFmodStreamStopped();

private:
    RadioDetector();
    ~RadioDetector();

    void ParseLiveStreamsSii();
    void HookFmod();
    void MetadataWorkerLoop();

    std::mutex m_mutex;
    std::atomic<bool> m_running{false};
    std::thread m_metaThread;
    bool m_fmodHooked = false;
    bool m_isRadioPlaying = false;
    RadioStationInfo m_activeStation;
    std::vector<RadioStationInfo> m_stations;
    std::string m_liveStreamsPath;
};
