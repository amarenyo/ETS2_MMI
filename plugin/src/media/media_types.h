#pragma once
#include <string>
#include <vector>
#include <cstdint>

enum class active_media_source_t : uint8_t
{
    NONE = 0,
    INGAME_RADIO = 1,
    WINDOWS_MEDIA = 2
};

struct MediaTrackInfo
{
    std::string title = "No Media Playing";
    std::string artist = "Unknown Artist";
    std::string album = "";
    bool isPlaying = false;

    double positionSec = 0.0;
    double durationSec = 0.0;

    // RGBA 32-bit decoded thumbnail / album art
    std::vector<uint8_t> thumbnailRgba;
    uint32_t thumbWidth = 0;
    uint32_t thumbHeight = 0;
    bool hasThumbnail = false;

    uint64_t lastUpdateMs = 0;
};

struct RadioStationInfo
{
    std::string stationName = "No Radio Active";
    std::string streamUrl = "";
    std::string genre = "General";
    std::string language = "";
    int bitrate = 128;
    bool isPlaying = false;

    // Live ICY metadata from radio stream ("Artist - Title")
    std::string currentTrackTitle = "";
    std::string currentTrackArtist = "";

    // Online station logo fetched from Radio-Browser / web cache
    std::string logoUrl = "";
    std::vector<uint8_t> logoRgba;
    uint32_t logoWidth = 0;
    uint32_t logoHeight = 0;
    bool logoLoaded = false;

    // Online song cover art fetched from iTunes Search API when ICY title is active
    std::vector<uint8_t> trackCoverRgba;
    uint32_t trackCoverWidth = 0;
    uint32_t trackCoverHeight = 0;
    bool hasTrackCover = false;
};

struct TruckTelemetryInfo
{
    float speedKmh = 0.0f;
    float speedLimitKmh = 0.0f;
    int gear = 0;
    float fuelPct = 100.0f;
    float engineRpm = 0.0f;
    bool engineOn = true;
    bool electricOn = true;
    
    // Navigation info from SCS SDK
    float navDistanceMeters = 0.0f;
    float navTimeSeconds = 0.0f;
};
