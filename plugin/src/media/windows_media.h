#pragma once
#include "media_types.h"
#include <mutex>
#include <atomic>
#include <thread>

class WindowsMediaReader
{
public:
    static WindowsMediaReader& Instance();

    void Init();
    void Shutdown();

    // Thread-safe snapshot of currently active track
    MediaTrackInfo GetCurrentTrack();

    // Manual controls (if MMI buttons or shortcuts are triggered)
    void TogglePlayPause();
    void NextTrack();
    void PreviousTrack();

    // Enable/disable demo mock data if no media player is open
    void SetMockMode(bool enable);
    bool IsMockMode() const { return m_mockMode; }

private:
    WindowsMediaReader();
    ~WindowsMediaReader();

    void WorkerLoop();
    void QueryWinRTMedia();
    void UpdateMockData();

    std::atomic<bool> m_running{false};
    std::thread m_workerThread;
    std::mutex m_mutex;

    MediaTrackInfo m_currentTrack;
    bool m_mockMode = false;
    double m_mockTimer = 0.0;
};
