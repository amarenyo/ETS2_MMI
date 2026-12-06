#pragma once
#include <cstdint>

#define MMI_SHARED_MEM_NAME "Local\\ETS2_MMI_SharedTelemetry"
#define MMI_SHARED_MEM_MAGIC 0x4D4D4932 // "MMI2"
#define MMI_SHARED_MEM_VERSION 3

#define MMI_SHARED_ART_NAME "Local\\ETS2_MMI_SharedArtwork"
#define MMI_SHARED_ART_MAGIC 0x41525432 // "ART2"
#define MMI_SHARED_ART_MAX_SIZE (4 * 1024 * 1024) // 4 MB (fits up to 1024x1024 RGBA32 / JPEG)

#pragma pack(push, 1)
struct MmiSharedArtworkHeader
{
    uint32_t magic;      // MMI_SHARED_ART_MAGIC
    uint32_t version;    // 1
    uint64_t artId;      // Incremented whenever artwork changes
    uint32_t width;      // Pixel width
    uint32_t height;     // Pixel height
    uint32_t dataSize;   // Size of payload in bytes
    uint8_t  format;     // 1 = RGBA32 raw, 2 = JPEG, 3 = PNG
    uint8_t  reserved[7];
    uint8_t  data[1];    // Variable length image payload
};

struct MmiTelemetryPacket
{
    uint32_t magic;          // MMI_SHARED_MEM_MAGIC
    uint32_t version;        // MMI_SHARED_MEM_VERSION
    uint64_t sequence;       // Monotonically increasing frame counter
    uint64_t timestampMs;    // Windows GetTickCount64()

    // Game state
    uint8_t gameConnected;   // 1 if ETS2 telemetry SDK is active, 0 otherwise
    uint8_t gamePaused;      // 1 if game is paused
    uint8_t engineOn;        // 1 if truck engine is running
    uint8_t electricOn;      // 1 if electrics/dashboard are on

    // Truck Telemetry (SCS SDK)
    float speedKmh;          // Current truck speed in km/h
    float speedLimitKmh;     // Active speed limit in km/h (0 if none)
    int32_t gear;            // Current forward/reverse gear
    float fuelPct;           // Remaining fuel percentage (0.0 to 100.0)
    float engineRpm;         // Engine RPM

    // Navigation info (SCS SDK)
    float navDistanceMeters; // Distance to navigation target in meters
    float navTimeSeconds;    // Estimated time of arrival in seconds

    // Media & Ingame Radio
    uint8_t activeSource;    // 0 = NONE, 1 = INGAME_RADIO, 2 = WINDOWS_MEDIA
    uint8_t isPlaying;       // 1 if playing, 0 if paused
    float positionSec;       // Current track position in seconds
    float durationSec;       // Total track duration in seconds
    char title[256];         // Song title or radio station name
    char artist[256];        // Song artist or stream genre/bitrate
    char album[256];         // Album name or live ICY track info
    char stationName[128];   // Radio station name
    char genre[64];          // Radio genre
    int32_t bitrate;         // Stream bitrate (kbps)

    // Layout Preferences (mirrored from in-game config)
    uint8_t layoutMode;      // 0 = SPLIT_SCREEN, 1 = FULL_MMI, 2 = FULL_NAV
    float splitRatio;        // Default 0.50f
    uint8_t reserved_theme;  // Unused (Themes removed)
    float seedHue;           // Dynamic seed hue extracted from artwork (0.0 to 360.0)

    // Artwork synchronization
    uint64_t artId;          // ID of current artwork in Local\ETS2_MMI_SharedArtwork

    // Bi-directional Command Queue (Server/Phone -> Game Plugin)
    uint32_t cmdSequence;    // Incremented by Server when a command is sent
    uint8_t  cmdAction;      // 1 = RADIO_TOGGLE, 2 = MEDIA_NEXT, 3 = MEDIA_PREV, 4 = MEDIA_PLAY_PAUSE, 5 = RADIO_NEXT, 6 = RADIO_PREV, 7 = DISCORD_MUTE_TOGGLE, 8 = DISCORD_DEAFEN_TOGGLE, 9 = DISCORD_POS_TOGGLE

    // Discord Voice Integration (CarPlay / Android Auto style live voice overlay)
    uint8_t  discordConnected;         // 1 if Discord is active / connected, 0 otherwise
    uint8_t  discordMuted;             // 1 if microphone is muted
    uint8_t  discordDeafened;          // 1 if deafened
    uint8_t  discordSpeaking;          // 1 if someone is speaking
    uint8_t  discordPosition;          // 0 = TOP/HEADER, 1 = LEFT_SIDE (shares left half with nav/art in 100% mode)
    char     discordChannelName[64];   // Voice channel or server name (e.g. "Convoy Voice")
    char     discordActiveSpeaker[64]; // Current speaker name (e.g. "Driver")
    char     discordLocalUser[64];     // Local user display name
    char     discordUserId[32];        // Discord snowflake user ID
    char     discordAvatarHash[64];    // User avatar hash for CDN image
};
#pragma pack(pop)
