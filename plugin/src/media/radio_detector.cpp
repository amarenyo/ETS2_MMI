#include "radio_detector.h"
#include "radio_logo_fetcher.h"
#include "../scs_logging.h"
#include <Windows.h>
#include <ShlObj.h>
#include <winhttp.h>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <chrono>
#include <MinHook/MinHook.h>

#pragma comment(lib, "winhttp.lib")

using namespace scs_logging;

static std::wstring Utf8ToW(const std::string& str)
{
    if (str.empty()) return L"";
    int sz = MultiByteToWideChar(CP_UTF8, 0, str.data(), (int)str.size(), nullptr, 0);
    std::wstring res(sz, 0);
    MultiByteToWideChar(CP_UTF8, 0, str.data(), (int)str.size(), &res[0], sz);
    return res;
}

static std::string WToUtf8(const std::wstring& wstr)
{
    if (wstr.empty()) return "";
    int sz = WideCharToMultiByte(CP_UTF8, 0, wstr.data(), (int)wstr.size(), nullptr, 0, nullptr, nullptr);
    std::string res(sz, 0);
    WideCharToMultiByte(CP_UTF8, 0, wstr.data(), (int)wstr.size(), &res[0], sz, nullptr, nullptr);
    return res;
}

static bool FetchIcyMetadataFromUrl(const std::string& streamUrl, std::string& outStreamTitle, std::string& outIcyName)
{
    if (streamUrl.empty()) return false;
    std::wstring wurl = Utf8ToW(streamUrl);
    URL_COMPONENTS urlComp{};
    urlComp.dwStructSize = sizeof(urlComp);
    wchar_t hostName[256]{};
    wchar_t urlPath[1024]{};
    urlComp.lpszHostName = hostName;
    urlComp.dwHostNameLength = _countof(hostName);
    urlComp.lpszUrlPath = urlPath;
    urlComp.dwUrlPathLength = _countof(urlPath);

    if (!WinHttpCrackUrl(wurl.c_str(), (DWORD)wurl.size(), 0, &urlComp))
        return false;

    HINTERNET hSession = WinHttpOpen(L"ETS2_MMI_Radio/2.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return false;

    WinHttpSetTimeouts(hSession, 2500, 2500, 2500, 2500);
    DWORD redirectPolicy = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(hSession, WINHTTP_OPTION_REDIRECT_POLICY, &redirectPolicy, sizeof(redirectPolicy));

    HINTERNET hConnect = WinHttpConnect(hSession, hostName, urlComp.nPort, 0);
    if (!hConnect)
    {
        WinHttpCloseHandle(hSession);
        return false;
    }

    DWORD flags = (urlComp.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", urlPath, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hRequest)
    {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return false;
    }

    WinHttpAddRequestHeaders(hRequest, L"Icy-MetaData: 1\r\n", (DWORD)-1L, WINHTTP_ADDREQ_FLAG_ADD);

    bool found = false;
    if (WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(hRequest, nullptr))
    {
        wchar_t nameBuf[256]{};
        DWORD nameLen = sizeof(nameBuf);
        if (WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_CUSTOM, L"icy-name", nameBuf, &nameLen, WINHTTP_NO_HEADER_INDEX))
        {
            outIcyName = WToUtf8(nameBuf);
        }

        wchar_t metaIntBuf[64]{};
        DWORD metaIntLen = sizeof(metaIntBuf);
        if (WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_CUSTOM, L"icy-metaint", metaIntBuf, &metaIntLen, WINHTTP_NO_HEADER_INDEX))
        {
            int metaint = _wtoi(metaIntBuf);
            if (metaint > 0 && metaint <= 131072)
            {
                std::vector<uint8_t> skipBuf(metaint);
                size_t totalRead = 0;
                while (totalRead < (size_t)metaint)
                {
                    DWORD dwRead = 0;
                    if (!WinHttpReadData(hRequest, skipBuf.data() + totalRead, (DWORD)(metaint - totalRead), &dwRead) || dwRead == 0)
                        break;
                    totalRead += dwRead;
                }
                if (totalRead == (size_t)metaint)
                {
                    uint8_t lenByte = 0;
                    DWORD dwRead = 0;
                    if (WinHttpReadData(hRequest, &lenByte, 1, &dwRead) && dwRead == 1 && lenByte > 0)
                    {
                        int metaLen = lenByte * 16;
                        std::string metaStr(metaLen, '\0');
                        size_t metaRead = 0;
                        while (metaRead < (size_t)metaLen)
                        {
                            if (!WinHttpReadData(hRequest, &metaStr[metaRead], (DWORD)(metaLen - metaRead), &dwRead) || dwRead == 0)
                                break;
                            metaRead += dwRead;
                        }
                        size_t pos = metaStr.find("StreamTitle='");
                        if (pos != std::string::npos)
                        {
                            pos += 13;
                            size_t endPos = metaStr.find("';", pos);
                            if (endPos != std::string::npos)
                            {
                                outStreamTitle = metaStr.substr(pos, endPos - pos);
                                found = !outStreamTitle.empty();
                            }
                        }
                    }
                }
            }
        }
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    return found || !outIcyName.empty();
}

RadioDetector& RadioDetector::Instance()
{
    static RadioDetector instance;
    return instance;
}

RadioDetector::RadioDetector()
{
    RadioStationInfo tfm;
    tfm.stationName = "TruckersFM";
    tfm.streamUrl = "https://radio.truckers.fm/";
    tfm.genre = "Sim Radio";
    tfm.bitrate = 320;
    m_stations.push_back(tfm);

    RadioStationInfo simRadio;
    simRadio.stationName = "Simulator Radio";
    simRadio.streamUrl = "https://simulatorradio.stream/stream";
    simRadio.genre = "Dance & Electronic";
    simRadio.bitrate = 320;
    m_stations.push_back(simRadio);

    m_activeStation = tfm;
}

RadioDetector::~RadioDetector()
{
    Shutdown();
}

void RadioDetector::Init()
{
    ParseLiveStreamsSii();
    HookFmod();

    if (!m_running.load())
    {
        m_running.store(true);
        m_metaThread = std::thread(&RadioDetector::MetadataWorkerLoop, this);
    }
}

void RadioDetector::Shutdown()
{
    m_isRadioPlaying = false;
    if (m_running.load())
    {
        m_running.store(false);
        if (m_metaThread.joinable())
        {
            m_metaThread.join();
        }
    }
}

bool RadioDetector::IsRadioPlaying()
{
    if (!m_fmodHooked)
    {
        HookFmod();
    }
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_isRadioPlaying;
}

RadioStationInfo RadioDetector::GetCurrentStation()
{
    RadioStationInfo copy;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        copy = m_activeStation;
    }

    // Refresh station logo from cache (in case async download just finished)
    DecodedImage logo;
    if (RadioLogoFetcher::Instance().GetStationLogo(copy.stationName, logo))
    {
        copy.logoRgba = std::move(logo.rgba);
        copy.logoWidth = logo.width;
        copy.logoHeight = logo.height;
        copy.logoLoaded = true;
    }

    // Refresh song cover art from cache if live ICY track title is active
    if (!copy.currentTrackTitle.empty())
    {
        std::string query = copy.currentTrackArtist.empty()
            ? copy.currentTrackTitle
            : (copy.currentTrackArtist + " " + copy.currentTrackTitle);
        DecodedImage songCover;
        if (RadioLogoFetcher::Instance().GetSongCoverArt(query, songCover))
        {
            copy.trackCoverRgba = std::move(songCover.rgba);
            copy.trackCoverWidth = songCover.width;
            copy.trackCoverHeight = songCover.height;
            copy.hasTrackCover = true;
        }
    }

    return copy;
}

std::vector<RadioStationInfo> RadioDetector::GetAvailableStations()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_stations;
}

void RadioDetector::NextStation()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_stations.empty()) return;

    size_t curIdx = 0;
    for (size_t i = 0; i < m_stations.size(); ++i)
    {
        if (m_stations[i].stationName == m_activeStation.stationName)
        {
            curIdx = i;
            break;
        }
    }

    size_t nextIdx = (curIdx + 1) % m_stations.size();
    m_activeStation = m_stations[nextIdx];
    m_activeStation.isPlaying = true;
    m_isRadioPlaying = true;
    m_activeStation.currentTrackTitle.clear();
    m_activeStation.currentTrackArtist.clear();
    m_activeStation.hasTrackCover = false;

    DecodedImage logo;
    if (RadioLogoFetcher::Instance().GetStationLogo(m_activeStation.stationName, logo))
    {
        m_activeStation.logoRgba = std::move(logo.rgba);
        m_activeStation.logoWidth = logo.width;
        m_activeStation.logoHeight = logo.height;
        m_activeStation.logoLoaded = true;
    }
}

void RadioDetector::PreviousStation()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_stations.empty()) return;

    size_t curIdx = 0;
    for (size_t i = 0; i < m_stations.size(); ++i)
    {
        if (m_stations[i].stationName == m_activeStation.stationName)
        {
            curIdx = i;
            break;
        }
    }

    size_t prevIdx = (curIdx == 0) ? (m_stations.size() - 1) : (curIdx - 1);
    m_activeStation = m_stations[prevIdx];
    m_activeStation.isPlaying = true;
    m_isRadioPlaying = true;
    m_activeStation.currentTrackTitle.clear();
    m_activeStation.currentTrackArtist.clear();
    m_activeStation.hasTrackCover = false;

    DecodedImage logo;
    if (RadioLogoFetcher::Instance().GetStationLogo(m_activeStation.stationName, logo))
    {
        m_activeStation.logoRgba = std::move(logo.rgba);
        m_activeStation.logoWidth = logo.width;
        m_activeStation.logoHeight = logo.height;
        m_activeStation.logoLoaded = true;
    }
}

void RadioDetector::SetManualRadio(bool isPlaying, const std::string& stationName)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_isRadioPlaying = isPlaying;
    if (isPlaying)
    {
        for (const auto& st : m_stations)
        {
            if (st.stationName == stationName)
            {
                m_activeStation = st;
                m_activeStation.isPlaying = true;
                break;
            }
        }
    }
}

void RadioDetector::ParseLiveStreamsSii()
{
    char docPath[MAX_PATH]{};
    if (!SUCCEEDED(SHGetFolderPathA(NULL, CSIDL_MYDOCUMENTS, NULL, 0, docPath)))
    {
        return;
    }

    m_liveStreamsPath = std::string(docPath) + "\\Euro Truck Simulator 2\\live_streams.sii";
    std::ifstream file(m_liveStreamsPath);
    if (!file.is_open())
    {
        scs_log(0, "[RadioDetector] live_streams.sii not found at %s", m_liveStreamsPath.c_str());
        return;
    }

    scs_log(0, "[RadioDetector] Parsing live_streams.sii from %s", m_liveStreamsPath.c_str());

    std::string line;
    while (std::getline(file, line))
    {
        size_t quoteStart = line.find('"');
        size_t quoteEnd = line.rfind('"');
        if (quoteStart != std::string::npos && quoteEnd != std::string::npos && quoteEnd > quoteStart)
        {
            std::string content = line.substr(quoteStart + 1, quoteEnd - quoteStart - 1);
            std::vector<std::string> parts;
            std::stringstream ss(content);
            std::string part;
            while (std::getline(ss, part, '|'))
            {
                parts.push_back(part);
            }

            if (parts.size() >= 2)
            {
                RadioStationInfo station;
                station.streamUrl = parts[0];
                station.stationName = parts[1];
                if (parts.size() >= 3) station.genre = parts[2];
                if (parts.size() >= 4) station.language = parts[3];
                if (parts.size() >= 5)
                {
                    try { station.bitrate = std::stoi(parts[4]); } catch (...) { station.bitrate = 128; }
                }

                while (!station.streamUrl.empty() && (station.streamUrl.back() == ' ' || station.streamUrl.back() == '\r'))
                {
                    station.streamUrl.pop_back();
                }

                m_stations.push_back(station);
            }
        }
    }
    scs_log(0, "[RadioDetector] Loaded %zu radio stations from live_streams.sii", m_stations.size());
}

// =======================================================================
// FMOD Hooks (Capturing in-game radio streams via createStream & createSound)
// =======================================================================
static void* g_activeRadioSound = nullptr;
static void* g_activeRadioChannel = nullptr;
static std::string g_pendingRadioUrl;

typedef int(__fastcall* fmod_create_stream_t)(void* pSystem, const char* name_or_data, unsigned int mode, void* exinfo, void** sound);
static fmod_create_stream_t g_orig_fmod_create_stream = nullptr;
static fmod_create_stream_t g_orig_fmod_create_sound = nullptr;

typedef int(__fastcall* fmod_play_sound_t)(void* pSystem, void* pSound, void* pChannelGroup, bool paused, void** ppChannel);
static fmod_play_sound_t g_orig_fmod_play_sound = nullptr;

typedef int(__fastcall* fmod_stop_t)(void* pChannelControl);
static fmod_stop_t g_orig_fmod_stop = nullptr;

typedef int(__fastcall* fmod_set_paused_t)(void* pChannelControl, bool paused);
static fmod_set_paused_t g_orig_fmod_set_paused = nullptr;

typedef int(__fastcall* fmod_release_t)(void* pSound);
static fmod_release_t g_orig_fmod_release = nullptr;

static bool IsHttpUrl(const char* str)
{
    if (!str) return false;
    return (strncmp(str, "http://", 7) == 0 || strncmp(str, "https://", 8) == 0);
}

static int __fastcall HookedFmodCreateStream(void* pSystem, const char* name_or_data, unsigned int mode, void* exinfo, void** sound)
{
    bool isUrl = IsHttpUrl(name_or_data);
    std::string urlCopy = isUrl ? std::string(name_or_data) : "";

    int result = g_orig_fmod_create_stream(pSystem, name_or_data, mode, exinfo, sound);

    if (isUrl)
    {
        if (sound && *sound) g_activeRadioSound = *sound;
        scs_log(0, "[RadioDetector] FMOD createStream URL: %s (res=%d)", urlCopy.c_str(), result);
        RadioDetector::Instance().OnFmodStreamStarted(urlCopy.c_str());
    }

    return result;
}

static int __fastcall HookedFmodCreateSound(void* pSystem, const char* name_or_data, unsigned int mode, void* exinfo, void** sound)
{
    bool isUrl = IsHttpUrl(name_or_data);
    std::string urlCopy = isUrl ? std::string(name_or_data) : "";

    int result = g_orig_fmod_create_sound(pSystem, name_or_data, mode, exinfo, sound);

    if (isUrl)
    {
        if (sound && *sound) g_activeRadioSound = *sound;
        scs_log(0, "[RadioDetector] FMOD createSound URL: %s (res=%d)", urlCopy.c_str(), result);
        RadioDetector::Instance().OnFmodStreamStarted(urlCopy.c_str());
    }

    return result;
}

static int __fastcall HookedFmodPlaySound(void* pSystem, void* pSound, void* pChannelGroup, bool paused, void** ppChannel)
{
    int result = g_orig_fmod_play_sound(pSystem, pSound, pChannelGroup, paused, ppChannel);

    if (result == 0 && pSound && pSound == g_activeRadioSound && ppChannel && *ppChannel)
    {
        g_activeRadioChannel = *ppChannel;
        scs_log(0, "[RadioDetector] FMOD radio channel active!");
    }

    return result;
}

static int __fastcall HookedFmodStop(void* pChannelControl)
{
    if (pChannelControl && pChannelControl == g_activeRadioChannel)
    {
        scs_log(0, "[RadioDetector] FMOD radio channel stopped.");
        g_activeRadioChannel = nullptr;
        RadioDetector::Instance().OnFmodStreamStopped();
    }
    return g_orig_fmod_stop(pChannelControl);
}

static int __fastcall HookedFmodSetPaused(void* pChannelControl, bool paused)
{
    if (pChannelControl && pChannelControl == g_activeRadioChannel)
    {
        if (paused)
            RadioDetector::Instance().OnFmodStreamStopped();
    }
    return g_orig_fmod_set_paused(pChannelControl, paused);
}

static int __fastcall HookedFmodRelease(void* pSound)
{
    if (pSound && pSound == g_activeRadioSound)
    {
        scs_log(0, "[RadioDetector] FMOD radio sound released.");
        g_activeRadioSound = nullptr;
        g_activeRadioChannel = nullptr;
        RadioDetector::Instance().OnFmodStreamStopped();
    }
    return g_orig_fmod_release(pSound);
}

void RadioDetector::HookFmod()
{
    if (m_fmodHooked) return;

    HMODULE hFmod = GetModuleHandleA("fmod.dll");
    if (!hFmod) hFmod = GetModuleHandleA("fmod64.dll");
    if (!hFmod) return;

    // 1. Hook createStream
    void* pCreateStream = GetProcAddress(hFmod, "?createStream@System@FMOD@@QEAA?AW4FMOD_RESULT@@PEBDIPEAUFMOD_CREATESOUNDEXINFO@@PEAPEAVSound@2@@Z");
    if (!pCreateStream) pCreateStream = GetProcAddress(hFmod, "FMOD_System_CreateStream");
    if (pCreateStream)
    {
        MH_CreateHook(pCreateStream, &HookedFmodCreateStream, reinterpret_cast<LPVOID*>(&g_orig_fmod_create_stream));
        MH_EnableHook(pCreateStream);
    }

    // 2. Hook createSound (ETS2 often passes FMOD_CREATESTREAM | FMOD_NONBLOCKING to createSound!)
    void* pCreateSound = GetProcAddress(hFmod, "?createSound@System@FMOD@@QEAA?AW4FMOD_RESULT@@PEBDIPEAUFMOD_CREATESOUNDEXINFO@@PEAPEAVSound@2@@Z");
    if (!pCreateSound) pCreateSound = GetProcAddress(hFmod, "FMOD_System_CreateSound");
    if (pCreateSound)
    {
        MH_CreateHook(pCreateSound, &HookedFmodCreateSound, reinterpret_cast<LPVOID*>(&g_orig_fmod_create_sound));
        MH_EnableHook(pCreateSound);
    }

    // 3. Hook playSound
    void* pPlaySound = GetProcAddress(hFmod, "?playSound@System@FMOD@@QEAA?AW4FMOD_RESULT@@PEAVSound@2@PEAVChannelGroup@2@_NPEAPEAVChannel@2@@Z");
    if (!pPlaySound) pPlaySound = GetProcAddress(hFmod, "FMOD_System_PlaySound");
    if (pPlaySound)
    {
        MH_CreateHook(pPlaySound, &HookedFmodPlaySound, reinterpret_cast<LPVOID*>(&g_orig_fmod_play_sound));
        MH_EnableHook(pPlaySound);
    }

    // 4. Hook stop
    void* pStop = GetProcAddress(hFmod, "?stop@ChannelControl@FMOD@@QEAA?AW4FMOD_RESULT@@XZ");
    if (!pStop) pStop = GetProcAddress(hFmod, "FMOD_Channel_Stop");
    if (pStop)
    {
        MH_CreateHook(pStop, &HookedFmodStop, reinterpret_cast<LPVOID*>(&g_orig_fmod_stop));
        MH_EnableHook(pStop);
    }

    // 5. Hook setPaused
    void* pSetPaused = GetProcAddress(hFmod, "?setPaused@ChannelControl@FMOD@@QEAA?AW4FMOD_RESULT@@_N@Z");
    if (pSetPaused)
    {
        MH_CreateHook(pSetPaused, &HookedFmodSetPaused, reinterpret_cast<LPVOID*>(&g_orig_fmod_set_paused));
        MH_EnableHook(pSetPaused);
    }

    // 6. Hook release
    void* pRelease = GetProcAddress(hFmod, "?release@Sound@FMOD@@QEAA?AW4FMOD_RESULT@@XZ");
    if (pRelease)
    {
        MH_CreateHook(pRelease, &HookedFmodRelease, reinterpret_cast<LPVOID*>(&g_orig_fmod_release));
        MH_EnableHook(pRelease);
    }

    m_fmodHooked = true;
    scs_log(0, "[RadioDetector] Hooked FMOD radio stream functions in fmod.dll");
}

void RadioDetector::OnFmodStreamStarted(const char* streamUrl)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!streamUrl) return;

    std::string urlStr(streamUrl);
    m_isRadioPlaying = true;
    m_activeStation = RadioStationInfo{};
    m_activeStation.streamUrl = urlStr;
    m_activeStation.isPlaying = true;
    m_activeStation.stationName = "Live Radio";
    m_activeStation.genre = "Web Stream";
    m_activeStation.bitrate = 128;

    bool found = false;
    for (const auto& st : m_stations)
    {
        if (!st.streamUrl.empty() &&
            (urlStr.find(st.streamUrl) != std::string::npos || st.streamUrl.find(urlStr) != std::string::npos))
        {
            m_activeStation = st;
            m_activeStation.streamUrl = urlStr;
            m_activeStation.isPlaying = true;
            found = true;
            break;
        }
    }

    if (!found)
    {
        for (const auto& st : m_stations)
        {
            std::string nameLower = st.stationName;
            std::transform(nameLower.begin(), nameLower.end(), nameLower.begin(), ::tolower);
            nameLower.erase(std::remove_if(nameLower.begin(), nameLower.end(), ::isspace), nameLower.end());

            std::string urlLower = urlStr;
            std::transform(urlLower.begin(), urlLower.end(), urlLower.begin(), ::tolower);

            if (nameLower.size() >= 3 && urlLower.find(nameLower) != std::string::npos)
            {
                m_activeStation = st;
                m_activeStation.streamUrl = urlStr;
                m_activeStation.isPlaying = true;
                found = true;
                break;
            }
        }
    }

    scs_log(0, "[RadioDetector] Active radio station: %s (%s)",
            m_activeStation.stationName.c_str(), m_activeStation.genre.c_str());

    DecodedImage logo;
    if (RadioLogoFetcher::Instance().GetStationLogo(m_activeStation.stationName, logo))
    {
        m_activeStation.logoRgba = std::move(logo.rgba);
        m_activeStation.logoWidth = logo.width;
        m_activeStation.logoHeight = logo.height;
        m_activeStation.logoLoaded = true;
    }
}

void RadioDetector::OnFmodStreamStopped()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_isRadioPlaying = false;
    m_activeStation.isPlaying = false;
    m_activeStation.currentTrackTitle.clear();
    m_activeStation.currentTrackArtist.clear();
    m_activeStation.hasTrackCover = false;
    scs_log(0, "[RadioDetector] Radio stopped. Switching to Windows Media.");
}

void RadioDetector::MetadataWorkerLoop()
{
    uint64_t lastPollMs = 0;
    while (m_running.load())
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(500));

        std::string activeUrl;
        bool playing = false;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            playing = m_isRadioPlaying;
            activeUrl = m_activeStation.streamUrl;
        }

        if (!playing || activeUrl.empty())
            continue;

        uint64_t nowMs = GetTickCount64();
        if (nowMs - lastPollMs < 8000)
            continue;
        lastPollMs = nowMs;

        std::string streamTitle;
        std::string icyName;
        if (FetchIcyMetadataFromUrl(activeUrl, streamTitle, icyName))
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (!m_isRadioPlaying || m_activeStation.streamUrl != activeUrl)
                continue;

            if (!icyName.empty() && (m_activeStation.stationName == "Live Radio" || m_activeStation.stationName.empty()))
            {
                m_activeStation.stationName = icyName;
            }

            if (!streamTitle.empty())
            {
                // Split "Artist - Title" if separator is present
                size_t sep = streamTitle.find(" - ");
                if (sep != std::string::npos)
                {
                    m_activeStation.currentTrackArtist = streamTitle.substr(0, sep);
                    m_activeStation.currentTrackTitle = streamTitle.substr(sep + 3);
                }
                else
                {
                    m_activeStation.currentTrackArtist.clear();
                    m_activeStation.currentTrackTitle = streamTitle;
                }

                // Trigger song cover art fetch via iTunes Search API
                DecodedImage songCover;
                if (RadioLogoFetcher::Instance().GetSongCoverArt(streamTitle, songCover))
                {
                    m_activeStation.trackCoverRgba = std::move(songCover.rgba);
                    m_activeStation.trackCoverWidth = songCover.width;
                    m_activeStation.trackCoverHeight = songCover.height;
                    m_activeStation.hasTrackCover = true;
                }
            }
        }
    }
}
