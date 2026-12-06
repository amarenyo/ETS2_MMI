#pragma once
#include <string>
#include <mutex>
#include <atomic>
#include <thread>
#include <vector>

struct DiscordVoiceState
{
    bool connected = false;
    bool muted = false;
    bool deafened = false;
    bool speaking = false;
    std::string channelName = "Convoy Voice";
    std::string activeSpeaker;
    std::string localUser;
    std::string userId;
    std::string avatarHash;
};

class DiscordVoiceManager
{
public:
    static DiscordVoiceManager& Instance();

    void Start();
    void Stop();

    DiscordVoiceState GetState();

    void ToggleMute();
    void ToggleDeafen();

    // Simulation for Demo Mode when user enables demo in app / server
    void UpdateDemoState(float simTime);

private:
    DiscordVoiceManager();
    ~DiscordVoiceManager();

    void WorkerLoop();
    bool TryConnectPipe();
    void QueryPipeUser();
    void PollAudioMeters();

    std::atomic<bool> m_running{ false };
    std::thread m_workerThread;
    std::mutex m_mutex;

    DiscordVoiceState m_state;
    void* m_hPipe = nullptr; // HANDLE
    uint64_t m_lastPipeCheckMs = 0;
    uint64_t m_lastSpeechMs = 0;

    std::vector<uint32_t> m_discordPids;
    uint64_t m_lastPidRefreshMs = 0;
};
