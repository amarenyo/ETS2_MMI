#include "mmi_shared_broadcaster.h"
#include "../media/radio_detector.h"
#include "../media/windows_media.h"
#include <iostream>
#include <algorithm>

MmiSharedBroadcaster& MmiSharedBroadcaster::Instance()
{
    static MmiSharedBroadcaster instance;
    return instance;
}

MmiSharedBroadcaster::MmiSharedBroadcaster()
{
}

MmiSharedBroadcaster::~MmiSharedBroadcaster()
{
    Shutdown();
}

void MmiSharedBroadcaster::Init()
{
    if (m_pPacket && m_pArtwork) return;

    // 1. Shared Telemetry Map
    if (!m_hMapFile)
    {
        m_hMapFile = CreateFileMappingA(
            INVALID_HANDLE_VALUE,
            NULL,
            PAGE_READWRITE,
            0,
            sizeof(MmiTelemetryPacket),
            MMI_SHARED_MEM_NAME);

        if (m_hMapFile)
        {
            m_pPacket = reinterpret_cast<MmiTelemetryPacket*>(
                MapViewOfFile(m_hMapFile, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(MmiTelemetryPacket)));
            
            if (m_pPacket)
            {
                // Initialize if fresh
                if (m_pPacket->magic != MMI_SHARED_MEM_MAGIC)
                {
                    memset(m_pPacket, 0, sizeof(MmiTelemetryPacket));
                    m_pPacket->magic = MMI_SHARED_MEM_MAGIC;
                    m_pPacket->version = MMI_SHARED_MEM_VERSION;
                }
            }
        }
    }

    // 2. Shared Artwork Map (4 MB buffer)
    if (!m_hArtMapFile)
    {
        m_hArtMapFile = CreateFileMappingA(
            INVALID_HANDLE_VALUE,
            NULL,
            PAGE_READWRITE,
            0,
            MMI_SHARED_ART_MAX_SIZE,
            MMI_SHARED_ART_NAME);

        if (m_hArtMapFile)
        {
            m_pArtwork = reinterpret_cast<MmiSharedArtworkHeader*>(
                MapViewOfFile(m_hArtMapFile, FILE_MAP_ALL_ACCESS, 0, 0, MMI_SHARED_ART_MAX_SIZE));
            
            if (m_pArtwork)
            {
                m_pArtwork->magic = MMI_SHARED_ART_MAGIC;
                m_pArtwork->version = 1;
                m_pArtwork->artId = 0;
                m_pArtwork->dataSize = 0;
            }
        }
    }
}

void MmiSharedBroadcaster::Shutdown()
{
    if (m_pPacket)
    {
        UnmapViewOfFile(m_pPacket);
        m_pPacket = nullptr;
    }
    if (m_hMapFile)
    {
        CloseHandle(m_hMapFile);
        m_hMapFile = nullptr;
    }

    if (m_pArtwork)
    {
        UnmapViewOfFile(m_pArtwork);
        m_pArtwork = nullptr;
    }
    if (m_hArtMapFile)
    {
        CloseHandle(m_hArtMapFile);
        m_hArtMapFile = nullptr;
    }
}

void MmiSharedBroadcaster::Broadcast(const MmiRenderState& state, float seedHue, const uint8_t* heroPixels, uint32_t heroW, uint32_t heroH)
{
    if (!m_pPacket || !m_pArtwork)
    {
        Init();
        if (!m_pPacket) return;
    }

    // 1. Process Bi-directional incoming commands from Android / Server
    if (m_pPacket->cmdSequence != 0 && m_pPacket->cmdSequence != m_lastProcessedCmdSeq)
    {
        uint8_t action = m_pPacket->cmdAction;
        m_lastProcessedCmdSeq = m_pPacket->cmdSequence;

        if (action == 1) // RADIO_TOGGLE (Turn radio on/off)
        {
            bool cur = RadioDetector::Instance().IsRadioPlaying();
            RadioDetector::Instance().SetManualRadio(!cur, RadioDetector::Instance().GetCurrentStation().stationName);
        }
        else if (action == 5) // RADIO_NEXT (Next station)
        {
            RadioDetector::Instance().NextStation();
        }
        else if (action == 6) // RADIO_PREV (Previous station)
        {
            RadioDetector::Instance().PreviousStation();
        }
        else if (action == 4) // MEDIA_PLAY_PAUSE
        {
            if (state.activeSource == active_media_source_t::INGAME_RADIO)
            {
                bool cur = RadioDetector::Instance().IsRadioPlaying();
                RadioDetector::Instance().SetManualRadio(!cur, RadioDetector::Instance().GetCurrentStation().stationName);
            }
            else
            {
                WindowsMediaReader::Instance().TogglePlayPause();
            }
        }
        else if (action == 2) // MEDIA_NEXT
        {
            WindowsMediaReader::Instance().NextTrack();
        }
        else if (action == 3) // MEDIA_PREV
        {
            WindowsMediaReader::Instance().PreviousTrack();
        }
    }

    // 2. Process and share Artwork image to Shared Memory
    std::string currentArtKey = (state.activeSource == active_media_source_t::INGAME_RADIO)
        ? (state.radioStation.stationName + "|" + state.radioStation.currentTrackTitle + "|" +
           (state.radioStation.hasTrackCover ? "COV" : (state.radioStation.logoLoaded ? "LOGO" : "NONE")) + "|" +
           std::to_string(heroW) + "x" + std::to_string(heroH))
        : (state.mediaTrack.title + "|" + state.mediaTrack.artist + "|" +
           (state.mediaTrack.hasThumbnail ? "THUMB" : "NONE") + "|" +
           std::to_string(heroW) + "x" + std::to_string(heroH));

    if (heroPixels && heroW > 0 && heroH > 0 && m_pArtwork)
    {
        bool artChanged = (currentArtKey != m_lastArtKey) ||
                          (heroPixels != m_lastHeroPixels) ||
                          (heroW != m_lastHeroW) ||
                          (heroH != m_lastHeroH) ||
                          (m_currentArtId == 0);

        if (artChanged)
        {
            m_lastArtKey = currentArtKey;
            m_lastHeroPixels = heroPixels;
            m_lastHeroW = heroW;
            m_lastHeroH = heroH;
            m_currentArtId++;

            uint32_t maxPixBytes = MMI_SHARED_ART_MAX_SIZE - sizeof(MmiSharedArtworkHeader);
            uint32_t needed = heroW * heroH * 4;
            if (needed <= maxPixBytes)
            {
                m_pArtwork->magic = MMI_SHARED_ART_MAGIC;
                m_pArtwork->version = 1;
                m_pArtwork->artId = m_currentArtId;
                m_pArtwork->width = heroW;
                m_pArtwork->height = heroH;
                m_pArtwork->dataSize = needed;
                m_pArtwork->format = 1; // RGBA32
                memcpy(m_pArtwork->data, heroPixels, needed);
            }
        }
    }
    else if (!heroPixels || heroW == 0)
    {
        if (m_lastArtKey != "NONE")
        {
            m_lastArtKey = "NONE";
            m_lastHeroPixels = nullptr;
            m_lastHeroW = 0;
            m_lastHeroH = 0;
            m_currentArtId = 0;
            if (m_pArtwork)
            {
                m_pArtwork->artId = 0;
                m_pArtwork->dataSize = 0;
            }
        }
    }

    // 3. Assemble and broadcast telemetry packet
    m_sequence++;

    MmiTelemetryPacket packet{};
    packet.magic = MMI_SHARED_MEM_MAGIC;
    packet.version = MMI_SHARED_MEM_VERSION;
    packet.sequence = m_sequence;
    packet.timestampMs = GetTickCount64();

    packet.gameConnected = 1;
    packet.gamePaused = 0;
    packet.engineOn = state.telemetry.engineOn ? 1 : 0;
    packet.electricOn = state.telemetry.electricOn ? 1 : 0;

    packet.speedKmh = state.telemetry.speedKmh;
    packet.speedLimitKmh = state.telemetry.speedLimitKmh;
    packet.gear = state.telemetry.gear;
    packet.fuelPct = state.telemetry.fuelPct;
    packet.engineRpm = state.telemetry.engineRpm;

    packet.navDistanceMeters = state.telemetry.navDistanceMeters;
    packet.navTimeSeconds = state.telemetry.navTimeSeconds;

    packet.activeSource = static_cast<uint8_t>(state.activeSource);

    if (state.activeSource == active_media_source_t::INGAME_RADIO)
    {
        packet.isPlaying = state.radioStation.isPlaying ? 1 : 0;
        packet.positionSec = 0.0f;
        packet.durationSec = 0.0f;

        strncpy_s(packet.title, sizeof(packet.title),
            state.radioStation.currentTrackTitle.empty() ? state.radioStation.stationName.c_str() : state.radioStation.currentTrackTitle.c_str(), _TRUNCATE);
        
        strncpy_s(packet.artist, sizeof(packet.artist),
            state.radioStation.currentTrackArtist.empty() ? state.radioStation.genre.c_str() : state.radioStation.currentTrackArtist.c_str(), _TRUNCATE);

        strncpy_s(packet.stationName, sizeof(packet.stationName), state.radioStation.stationName.c_str(), _TRUNCATE);
        strncpy_s(packet.genre, sizeof(packet.genre), state.radioStation.genre.c_str(), _TRUNCATE);
        packet.bitrate = state.radioStation.bitrate;
    }
    else
    {
        packet.isPlaying = state.mediaTrack.isPlaying ? 1 : 0;
        packet.positionSec = static_cast<float>(state.mediaTrack.positionSec);
        packet.durationSec = static_cast<float>(state.mediaTrack.durationSec);

        strncpy_s(packet.title, sizeof(packet.title),
            state.mediaTrack.title.empty() ? "No Media Playing" : state.mediaTrack.title.c_str(), _TRUNCATE);
        
        strncpy_s(packet.artist, sizeof(packet.artist),
            state.mediaTrack.artist.empty() ? "Windows Media / Spotify" : state.mediaTrack.artist.c_str(), _TRUNCATE);

        strncpy_s(packet.album, sizeof(packet.album), state.mediaTrack.album.c_str(), _TRUNCATE);
    }

    packet.layoutMode = static_cast<uint8_t>(state.layoutMode);
    packet.splitRatio = (state.splitRatio >= 0.1f && state.splitRatio <= 0.9f) ? state.splitRatio : 0.50f;
    packet.reserved_theme = 0;
    packet.seedHue = seedHue;
    packet.artId = m_currentArtId;

    // Keep server's command sequence and action
    packet.cmdSequence = m_lastProcessedCmdSeq;
    packet.cmdAction = m_pPacket->cmdAction;

    // Preserve Discord voice integration fields populated by Server
    packet.discordConnected = m_pPacket->discordConnected;
    packet.discordMuted = m_pPacket->discordMuted;
    packet.discordDeafened = m_pPacket->discordDeafened;
    packet.discordSpeaking = m_pPacket->discordSpeaking;
    packet.discordPosition = m_pPacket->discordPosition;
    memcpy(packet.discordChannelName, m_pPacket->discordChannelName, sizeof(packet.discordChannelName));
    memcpy(packet.discordActiveSpeaker, m_pPacket->discordActiveSpeaker, sizeof(packet.discordActiveSpeaker));
    memcpy(packet.discordLocalUser, m_pPacket->discordLocalUser, sizeof(packet.discordLocalUser));
    memcpy(packet.discordUserId, m_pPacket->discordUserId, sizeof(packet.discordUserId));
    memcpy(packet.discordAvatarHash, m_pPacket->discordAvatarHash, sizeof(packet.discordAvatarHash));

    // Atomically or sequentially write into shared memory buffer
    memcpy(m_pPacket, &packet, sizeof(MmiTelemetryPacket));
}

void MmiSharedBroadcaster::GetDiscordVoiceState(bool& connected, bool& muted, bool& deafened, bool& speaking, uint8_t& position,
                                               std::wstring& channelName, std::wstring& activeSpeaker, std::wstring& localUser) const
{
    connected = false;
    muted = false;
    deafened = false;
    speaking = false;
    position = 0;
    channelName = L"Discord";
    activeSpeaker.clear();
    localUser.clear();

    if (!m_pPacket || m_pPacket->magic != MMI_SHARED_MEM_MAGIC)
        return;

    connected = (m_pPacket->discordConnected != 0);
    muted = (m_pPacket->discordMuted != 0);
    deafened = (m_pPacket->discordDeafened != 0);
    speaking = (m_pPacket->discordSpeaking != 0);
    position = m_pPacket->discordPosition;

    auto ToWide = [](const char* utf8) -> std::wstring {
        if (!utf8 || utf8[0] == '\0') return L"";
        int len = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, nullptr, 0);
        if (len <= 1) return L"";
        std::wstring out(len - 1, 0);
        MultiByteToWideChar(CP_UTF8, 0, utf8, -1, &out[0], len);
        return out;
    };

    if (m_pPacket->discordChannelName[0] != '\0')
        channelName = ToWide(m_pPacket->discordChannelName);
    if (m_pPacket->discordActiveSpeaker[0] != '\0')
        activeSpeaker = ToWide(m_pPacket->discordActiveSpeaker);
    if (m_pPacket->discordLocalUser[0] != '\0')
        localUser = ToWide(m_pPacket->discordLocalUser);
}
