#include "discord_voice_manager.h"
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <tlhelp32.h>
#include <mmdeviceapi.h>
#include <audiopolicy.h>
#include <endpointvolume.h>
#include <iostream>
#include <chrono>
#include <cmath>

#pragma comment(lib, "ole32.lib")

namespace
{
    // RAII COM smart pointer for zero leak guarantee
    template <typename T>
    class ComPtr
    {
    public:
        ComPtr() : m_p(nullptr) {}
        ~ComPtr() { Reset(); }
        void Reset() { if (m_p) { m_p->Release(); m_p = nullptr; } }
        T** operator&() { Reset(); return &m_p; }
        T* operator->() const { return m_p; }
        T* Get() const { return m_p; }
        operator bool() const { return m_p != nullptr; }
        ComPtr(const ComPtr&) = delete;
        ComPtr& operator=(const ComPtr&) = delete;
    private:
        T* m_p;
    };

    // Simple JSON value extractor helper
    std::string ExtractJsonString(const std::string& json, const std::string& key)
    {
        std::string pattern = "\"" + key + "\":\"";
        size_t pos = json.find(pattern);
        if (pos == std::string::npos) return "";
        pos += pattern.length();
        size_t endPos = json.find("\"", pos);
        if (endPos == std::string::npos) return "";
        return json.substr(pos, endPos - pos);
    }
}

DiscordVoiceManager& DiscordVoiceManager::Instance()
{
    static DiscordVoiceManager instance;
    return instance;
}

DiscordVoiceManager::DiscordVoiceManager()
{
    m_state.channelName = "Convoy Voice";
}

DiscordVoiceManager::~DiscordVoiceManager()
{
    Stop();
}

void DiscordVoiceManager::Start()
{
    if (m_running.exchange(true)) return;
    m_workerThread = std::thread(&DiscordVoiceManager::WorkerLoop, this);
}

void DiscordVoiceManager::Stop()
{
    if (!m_running.exchange(false)) return;
    if (m_workerThread.joinable())
    {
        m_workerThread.join();
    }
    if (m_hPipe && m_hPipe != INVALID_HANDLE_VALUE)
    {
        CloseHandle(reinterpret_cast<HANDLE>(m_hPipe));
        m_hPipe = nullptr;
    }
}

DiscordVoiceState DiscordVoiceManager::GetState()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_state;
}

void DiscordVoiceManager::ToggleMute()
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_state.muted = !m_state.muted;
        std::cout << "[Discord] Microphone " << (m_state.muted ? "MUTED" : "ACTIVE") << std::endl;
    }
    // Simulate Discord global mute hotkey (Ctrl + Shift + M)
    keybd_event(VK_CONTROL, 0, 0, 0);
    keybd_event(VK_SHIFT, 0, 0, 0);
    keybd_event('M', 0, 0, 0);
    keybd_event('M', 0, KEYEVENTF_KEYUP, 0);
    keybd_event(VK_SHIFT, 0, KEYEVENTF_KEYUP, 0);
    keybd_event(VK_CONTROL, 0, KEYEVENTF_KEYUP, 0);
}

void DiscordVoiceManager::ToggleDeafen()
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_state.deafened = !m_state.deafened;
        std::cout << "[Discord] Audio " << (m_state.deafened ? "DEAFENED" : "ACTIVE") << std::endl;
    }
    // Simulate Discord global deafen hotkey (Ctrl + Shift + D)
    keybd_event(VK_CONTROL, 0, 0, 0);
    keybd_event(VK_SHIFT, 0, 0, 0);
    keybd_event('D', 0, 0, 0);
    keybd_event('D', 0, KEYEVENTF_KEYUP, 0);
    keybd_event(VK_SHIFT, 0, KEYEVENTF_KEYUP, 0);
    keybd_event(VK_CONTROL, 0, KEYEVENTF_KEYUP, 0);
}

void DiscordVoiceManager::UpdateDemoState(float simTime)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    // In demo mode, simulate live speech rhythm every few seconds
    float cycle = fmodf(simTime, 8.0f);
    m_state.connected = true;
    m_state.channelName = "Convoy Voice";
    m_state.localUser = m_state.localUser.empty() ? "Driver" : m_state.localUser;

    if (cycle > 1.5f && cycle < 4.5f)
    {
        m_state.speaking = true;
        m_state.activeSpeaker = m_state.localUser;
    }
    else if (cycle > 5.5f && cycle < 7.2f)
    {
        m_state.speaking = true;
        m_state.activeSpeaker = "Trucker_99";
    }
    else
    {
        m_state.speaking = false;
        m_state.activeSpeaker.clear();
    }
}

bool DiscordVoiceManager::TryConnectPipe()
{
    if (m_hPipe && m_hPipe != INVALID_HANDLE_VALUE)
    {
        return true;
    }

    for (int i = 0; i < 5; ++i)
    {
        std::string pipeName = "\\\\.\\pipe\\discord-ipc-" + std::to_string(i);
        HANDLE hPipe = CreateFileA(
            pipeName.c_str(),
            GENERIC_READ | GENERIC_WRITE,
            0,
            nullptr,
            OPEN_EXISTING,
            0,
            nullptr);

        if (hPipe != INVALID_HANDLE_VALUE)
        {
            m_hPipe = hPipe;
            QueryPipeUser();
            return true;
        }
    }

    return false;
}

void DiscordVoiceManager::QueryPipeUser()
{
    if (!m_hPipe || m_hPipe == INVALID_HANDLE_VALUE) return;
    HANDLE hPipe = reinterpret_cast<HANDLE>(m_hPipe);

    // Opcode 0 = HANDSHAKE: {"v": 1, "client_id": "207646673902501888"}
    std::string handshake = "{\"v\": 1, \"client_id\": \"207646673902501888\"}";
    int32_t op = 0;
    int32_t len = static_cast<int32_t>(handshake.length());

    DWORD written = 0;
    if (!WriteFile(hPipe, &op, sizeof(op), &written, nullptr) ||
        !WriteFile(hPipe, &len, sizeof(len), &written, nullptr) ||
        !WriteFile(hPipe, handshake.c_str(), len, &written, nullptr))
    {
        CloseHandle(hPipe);
        m_hPipe = nullptr;
        return;
    }

    // Wait up to 300ms for data using PeekNamedPipe to prevent blocking thread
    DWORD bytesAvail = 0;
    for (int retry = 0; retry < 30; ++retry)
    {
        if (!PeekNamedPipe(hPipe, nullptr, 0, nullptr, &bytesAvail, nullptr))
        {
            CloseHandle(hPipe);
            m_hPipe = nullptr;
            return;
        }
        if (bytesAvail >= sizeof(int32_t) * 2) break;
        Sleep(10);
    }

    if (bytesAvail < sizeof(int32_t) * 2)
    {
        // Response not ready in time
        return;
    }

    // Read response
    int32_t respOp = 0;
    int32_t respLen = 0;
    DWORD read = 0;
    if (ReadFile(hPipe, &respOp, sizeof(respOp), &read, nullptr) && read == sizeof(respOp) &&
        ReadFile(hPipe, &respLen, sizeof(respLen), &read, nullptr) && read == sizeof(respLen) &&
        respLen > 0 && respLen < 65536)
    {
        std::vector<char> buffer(respLen + 1, 0);
        if (ReadFile(hPipe, buffer.data(), respLen, &read, nullptr))
        {
            std::string resp(buffer.data());
            std::string username = ExtractJsonString(resp, "username");
            std::string globalName = ExtractJsonString(resp, "global_name");
            std::string id = ExtractJsonString(resp, "id");
            std::string avatar = ExtractJsonString(resp, "avatar");

            std::lock_guard<std::mutex> lock(m_mutex);
            m_state.connected = true;
            m_state.userId = id;
            m_state.avatarHash = avatar;
            m_state.localUser = !globalName.empty() ? globalName : username;
            if (m_state.channelName.empty()) m_state.channelName = "Convoy Voice";

            std::cout << "[Discord] Connected via IPC! User: " << m_state.localUser << " (ID: " << id << ")" << std::endl;
        }
    }
}

void DiscordVoiceManager::PollAudioMeters()
{
    ComPtr<IMMDeviceEnumerator> pEnum;
    HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), (void**)&pEnum);
    if (FAILED(hr) || !pEnum) return;

    bool localSpeaking = false;
    bool remoteSpeaking = false;

    // 1. Check Default Microphone (Capture endpoint)
    ComPtr<IMMDevice> pMicDevice;
    if (SUCCEEDED(pEnum->GetDefaultAudioEndpoint(eCapture, eConsole, &pMicDevice)) && pMicDevice)
    {
        ComPtr<IAudioMeterInformation> pMicMeter;
        if (SUCCEEDED(pMicDevice->Activate(__uuidof(IAudioMeterInformation), CLSCTX_ALL, nullptr, (void**)&pMicMeter)) && pMicMeter)
        {
            float peak = 0.0f;
            if (SUCCEEDED(pMicMeter->GetPeakValue(&peak)) && peak > 0.02f)
            {
                localSpeaking = true;
            }
        }
    }

    // 2. Check Discord process audio output (Render endpoint)
    ComPtr<IMMDevice> pRenderDevice;
    if (SUCCEEDED(pEnum->GetDefaultAudioEndpoint(eRender, eConsole, &pRenderDevice)) && pRenderDevice)
    {
        ComPtr<IAudioSessionManager2> pSessionMgr;
        if (SUCCEEDED(pRenderDevice->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, (void**)&pSessionMgr)) && pSessionMgr)
        {
            ComPtr<IAudioSessionEnumerator> pSessionEnum;
            if (SUCCEEDED(pSessionMgr->GetSessionEnumerator(&pSessionEnum)) && pSessionEnum)
            {
                int sessionCount = 0;
                pSessionEnum->GetCount(&sessionCount);

                for (int i = 0; i < sessionCount; ++i)
                {
                    ComPtr<IAudioSessionControl> pControl;
                    if (SUCCEEDED(pSessionEnum->GetSession(i, &pControl)) && pControl)
                    {
                        ComPtr<IAudioSessionControl2> pControl2;
                        if (SUCCEEDED(pControl->QueryInterface(__uuidof(IAudioSessionControl2), (void**)&pControl2)) && pControl2)
                        {
                            DWORD pid = 0;
                            pControl2->GetProcessId(&pid);

                            // Check if this pid is in Discord PIDs
                            bool isDiscord = false;
                            for (uint32_t dPid : m_discordPids)
                            {
                                if (dPid == pid) { isDiscord = true; break; }
                            }

                            if (isDiscord)
                            {
                                ComPtr<IAudioMeterInformation> pMeter;
                                if (SUCCEEDED(pControl->QueryInterface(__uuidof(IAudioMeterInformation), (void**)&pMeter)) && pMeter)
                                {
                                    float peak = 0.0f;
                                    if (SUCCEEDED(pMeter->GetPeakValue(&peak)) && peak > 0.015f)
                                    {
                                        remoteSpeaking = true;
                                    }
                                }
                            }
                        }
                    }
                    if (remoteSpeaking) break;
                }
            }
        }
    }

    // Update speaking state
    uint64_t now = GetTickCount64();
    std::lock_guard<std::mutex> lock(m_mutex);

    if (localSpeaking && !m_state.muted)
    {
        m_state.speaking = true;
        m_state.activeSpeaker = !m_state.localUser.empty() ? m_state.localUser : "You";
        m_lastSpeechMs = now;
    }
    else if (remoteSpeaking && !m_state.deafened)
    {
        m_state.speaking = true;
        m_state.activeSpeaker = "Discord Voice";
        m_lastSpeechMs = now;
    }
    else
    {
        // 500ms release time to keep speaking display smooth during natural sentence pauses
        if (now - m_lastSpeechMs > 500)
        {
            m_state.speaking = false;
            m_state.activeSpeaker.clear();
        }
    }
}

void DiscordVoiceManager::WorkerLoop()
{
    HRESULT hrCo = CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    while (m_running)
    {
        uint64_t now = GetTickCount64();

        // 1. Refresh Discord process PIDs every 3 seconds
        if (now - m_lastPidRefreshMs > 3000)
        {
            m_lastPidRefreshMs = now;
            m_discordPids.clear();
            HANDLE hSnap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
            if (hSnap != INVALID_HANDLE_VALUE)
            {
                PROCESSENTRY32 pe{};
                pe.dwSize = sizeof(pe);
                if (Process32First(hSnap, &pe))
                {
                    do {
                        if (_wcsicmp(pe.szExeFile, L"Discord.exe") == 0)
                        {
                            m_discordPids.push_back(pe.th32ProcessID);
                        }
                    } while (Process32Next(hSnap, &pe));
                }
                CloseHandle(hSnap);
            }

            {
                std::lock_guard<std::mutex> lock(m_mutex);
                m_state.connected = !m_discordPids.empty();
            }
        }

        // 2. Check IPC Pipe connection every 4 seconds
        if (now - m_lastPipeCheckMs > 4000)
        {
            m_lastPipeCheckMs = now;
            if (m_hPipe && m_hPipe != INVALID_HANDLE_VALUE)
            {
                DWORD dummy = 0;
                if (!PeekNamedPipe(reinterpret_cast<HANDLE>(m_hPipe), nullptr, 0, nullptr, &dummy, nullptr))
                {
                    CloseHandle(reinterpret_cast<HANDLE>(m_hPipe));
                    m_hPipe = nullptr;
                }
            }

            if (!m_hPipe || m_hPipe == INVALID_HANDLE_VALUE)
            {
                TryConnectPipe();
            }
        }

        // 3. Poll WASAPI audio peak meters for real-time speech detection
        if (!m_discordPids.empty())
        {
            PollAudioMeters();
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(33)); // ~30 Hz polling
    }

    if (SUCCEEDED(hrCo))
    {
        CoUninitialize();
    }
}
