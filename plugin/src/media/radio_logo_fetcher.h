#pragma once
#include <string>
#include <vector>
#include <cstdint>
#include <map>
#include <set>
#include <mutex>
#include <thread>
#include <atomic>

struct DecodedImage
{
    std::vector<uint8_t> rgba;
    uint32_t width = 0;
    uint32_t height = 0;
    bool isValid = false;
};

class RadioLogoFetcher
{
public:
    static RadioLogoFetcher& Instance();

    void Init();
    void Shutdown();

    // Requests logo for station name; returns true and fills outImage if cached/ready,
    // otherwise triggers async background fetch from Radio-Browser API and returns procedural fallback.
    bool GetStationLogo(const std::string& stationName, DecodedImage& outImage);

    // Requests album cover art for a song playing on the radio ("Artist - Title") via iTunes Search API.
    bool GetSongCoverArt(const std::string& songQuery, DecodedImage& outImage);

private:
    RadioLogoFetcher();
    ~RadioLogoFetcher();

    void AsyncFetchStationLogo(std::string stationName);
    void AsyncFetchSongCover(std::string songQuery);

    std::string GetCacheDirectory();
    std::string SanitizeFilename(const std::string& name);

    // Creates procedural fallback icon (radio tower / wave badge)
    DecodedImage GenerateProceduralBadge(const std::string& stationName, uint32_t size = 256);

    std::mutex m_mutex;
    std::map<std::string, DecodedImage> m_memoryCache;
    std::set<std::string> m_pendingFetches;
    std::string m_cacheDir;
    std::atomic<bool> m_running{false};
};
