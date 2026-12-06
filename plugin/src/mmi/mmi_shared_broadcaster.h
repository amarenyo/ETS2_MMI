#pragma once
#include <Windows.h>
#include <string>
#include <vector>
#include "mmi_manager.h"
#include "mmi_telemetry_shared.h"

class MmiSharedBroadcaster
{
public:
    static MmiSharedBroadcaster& Instance();

    void Init();
    void Shutdown();
    void Broadcast(const MmiRenderState& state, float seedHue, const uint8_t* heroPixels, uint32_t heroW, uint32_t heroH);

    // Discord Voice Info (updated by Server into Shared Memory)
    void GetDiscordVoiceState(bool& connected, bool& muted, bool& deafened, bool& speaking, uint8_t& position,
                              std::wstring& channelName, std::wstring& activeSpeaker, std::wstring& localUser) const;

private:
    MmiSharedBroadcaster();
    ~MmiSharedBroadcaster();

    HANDLE m_hMapFile = nullptr;
    MmiTelemetryPacket* m_pPacket = nullptr;
    HANDLE m_hArtMapFile = nullptr;
    MmiSharedArtworkHeader* m_pArtwork = nullptr;

    uint64_t m_sequence = 0;
    uint64_t m_currentArtId = 0;
    uint32_t m_lastProcessedCmdSeq = 0;
    std::string m_lastArtKey;
    const uint8_t* m_lastHeroPixels = nullptr;
    uint32_t m_lastHeroW = 0;
    uint32_t m_lastHeroH = 0;
};
