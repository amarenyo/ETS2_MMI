#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define _WINSOCK_DEPRECATED_NO_WARNINGS
#include <Windows.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <iostream>
#include <string>
#include <vector>
#include <thread>
#include <mutex>
#include <chrono>
#include <sstream>
#include <iomanip>
#include <cmath>
#include <algorithm>
#include "sha1_base64.h"
#include "discord_voice_manager.h"
#include "mmi_telemetry_shared.h"

#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "iphlpapi.lib")

namespace
{
    struct RadioStationPreset
    {
        std::string name;
        std::string genre;
        int bitrate;
        std::string sampleTrack;
        std::string sampleArtist;
    };

    const std::vector<RadioStationPreset> g_radioPresets = {
        { "TruckersFM", "Hit Radio / Pop", 192, "Flowers", "Miley Cyrus" },
        { "Simulator Radio", "Dance & Electronic", 320, "Titanium", "David Guetta ft. Sia" },
        { "BigRig FM", "Country & Rock", 128, "On The Road Again", "Willie Nelson" },
        { "Euro Truck Radio", "80s & 90s Classics", 192, "Take On Me", "a-ha" },
        { "Classic Rock FM", "Classic Rock & Metal", 192, "Back In Black", "AC/DC" },
        { "Synthwave FM", "Synthwave & Outrun", 192, "Blinding Lights", "The Weeknd" },
        { "Chillout Lounge", "Ambient & Chill", 128, "Midnight City", "M83" },
        { "Roadhouse Radio", "Highway Hits & Pop", 192, "Save Your Tears", "The Weeknd" }
    };

    size_t g_currentRadioIndex = 0;
    std::mutex g_clientMutex;
    std::vector<SOCKET> g_wsClients;
    bool g_running = true;
    bool g_forceDemoMode = false;
    uint8_t g_overrideActiveSource = 1; // 1 = Radio (default priority), 2 = Windows Media
    uint8_t g_discordPosition = 0;      // 0 = TOP/HEADER, 1 = LEFT_SIDE (shares left half with nav in 100% mode)

    HANDLE g_hMapFile = nullptr;
    MmiTelemetryPacket* g_pSharedPacket = nullptr;
    HANDLE g_hArtMapFile = nullptr;
    MmiSharedArtworkHeader* g_pSharedArtwork = nullptr;
    std::mutex g_sharedMemMutex;

    std::string GetPrimaryLocalIp()
    {
        ULONG bufLen = 15000;
        std::vector<uint8_t> buffer(bufLen);
        PIP_ADAPTER_ADDRESSES pAddresses = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data());

        if (GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_PREFIX, nullptr, pAddresses, &bufLen) == NO_ERROR)
        {
            for (auto pCurr = pAddresses; pCurr; pCurr = pCurr->Next)
            {
                if (pCurr->OperStatus != IfOperStatusUp) continue;
                if (pCurr->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;

                for (auto pUnicast = pCurr->FirstUnicastAddress; pUnicast; pUnicast = pUnicast->Next)
                {
                    auto sockaddr_in_ptr = reinterpret_cast<sockaddr_in*>(pUnicast->Address.lpSockaddr);
                    if (sockaddr_in_ptr && sockaddr_in_ptr->sin_family == AF_INET)
                    {
                        char ipStr[INET_ADDRSTRLEN]{};
                        inet_ntop(AF_INET, &(sockaddr_in_ptr->sin_addr), ipStr, sizeof(ipStr));
                        std::string s(ipStr);
                        if (s.rfind("192.168.", 0) == 0 || s.rfind("10.", 0) == 0)
                        {
                            return s;
                        }
                    }
                }
            }
        }
        return "127.0.0.1";
    }

    bool SendWebSocketFrame(SOCKET sock, const std::string& text)
    {
        std::vector<uint8_t> frame;
        frame.push_back(0x81); // Text frame, FIN bit set

        size_t len = text.size();
        if (len <= 125)
        {
            frame.push_back(static_cast<uint8_t>(len));
        }
        else if (len <= 65535)
        {
            frame.push_back(126);
            frame.push_back(static_cast<uint8_t>((len >> 8) & 0xFF));
            frame.push_back(static_cast<uint8_t>(len & 0xFF));
        }
        else
        {
            frame.push_back(127);
            for (int i = 7; i >= 0; --i)
                frame.push_back(static_cast<uint8_t>((len >> (i * 8)) & 0xFF));
        }

        frame.insert(frame.end(), text.begin(), text.end());
        int res = send(sock, reinterpret_cast<const char*>(frame.data()), static_cast<int>(frame.size()), 0);
        return (res != SOCKET_ERROR);
    }

    void TriggerMediaKey(WORD vkKey)
    {
        keybd_event(static_cast<BYTE>(vkKey), 0, 0, 0);
        Sleep(10);
        keybd_event(static_cast<BYTE>(vkKey), 0, KEYEVENTF_KEYUP, 0);
    }

    void SwitchToNextRadioStation()
    {
        g_overrideActiveSource = 1;
        g_currentRadioIndex = (g_currentRadioIndex + 1) % g_radioPresets.size();
        std::cout << "[Radio] Next station: " << g_radioPresets[g_currentRadioIndex].name
                  << " (" << g_radioPresets[g_currentRadioIndex].genre << ")" << std::endl;
    }

    void SwitchToPrevRadioStation()
    {
        g_overrideActiveSource = 1;
        g_currentRadioIndex = (g_currentRadioIndex == 0) ? (g_radioPresets.size() - 1) : (g_currentRadioIndex - 1);
        std::cout << "[Radio] Previous station: " << g_radioPresets[g_currentRadioIndex].name
                  << " (" << g_radioPresets[g_currentRadioIndex].genre << ")" << std::endl;
    }

    inline float SafeFloat(float v, float defaultVal = 0.0f)
    {
        return std::isfinite(v) ? v : defaultVal;
    }

    std::string EscapeJson(const std::string& str)
    {
        std::string res;
        for (char c : str)
        {
            if (c == '"') res += "\\\"";
            else if (c == '\\') res += "\\\\";
            else if (c == '\n') res += "\\n";
            else if (c == '\r') res += "\\r";
            else if (c == '\t') res += "\\t";
            else if (static_cast<unsigned char>(c) >= 32) res += c;
        }
        return res;
    }

    std::string BuildTelemetryJson(const MmiTelemetryPacket& pkt, bool isDemo)
    {
        float speed = SafeFloat(pkt.speedKmh, 0.0f);
        float speedLimit = SafeFloat(pkt.speedLimitKmh, 0.0f);
        float fuel = SafeFloat(pkt.fuelPct, 100.0f);
        float rpm = SafeFloat(pkt.engineRpm, 0.0f);
        float navDist = SafeFloat(pkt.navDistanceMeters, 0.0f);
        float navTime = SafeFloat(pkt.navTimeSeconds, 0.0f);
        float posSec = SafeFloat(pkt.positionSec, 0.0f);
        float durSec = SafeFloat(pkt.durationSec, 0.0f);
        float split = SafeFloat(pkt.splitRatio, 0.50f);
        if (split < 0.1f || split > 0.9f) split = 0.50f;

        std::string titleStr = (pkt.title[0] != '\0') ? pkt.title : "Euro Truck Simulator 2";
        std::string artistStr = (pkt.artist[0] != '\0') ? pkt.artist : "MMI Infotainment Mirror";
        std::string albumStr = pkt.album;
        std::string stationStr = pkt.stationName;
        std::string genreStr = (pkt.genre[0] != '\0') ? pkt.genre : "Radio";

        float seedHue = SafeFloat(pkt.seedHue, (pkt.activeSource == 1) ? 198.0f : 210.0f);
        uint64_t artId = pkt.artId;
        std::string artworkUrl = (artId > 0) ? ("/api/artwork?id=" + std::to_string(artId)) : "";

        std::string discChan = (pkt.discordChannelName[0] != '\0') ? pkt.discordChannelName : "Convoy Voice";
        std::string discSpeaker = pkt.discordActiveSpeaker;
        std::string discLocal = pkt.discordLocalUser;
        std::string discUserId = pkt.discordUserId;
        std::string discAvatar = pkt.discordAvatarHash;
        std::string discAvatarUrl = "";
        if (!discUserId.empty() && !discAvatar.empty())
        {
            discAvatarUrl = "https://cdn.discordapp.com/avatars/" + discUserId + "/" + discAvatar + ".png?size=128";
        }

        std::ostringstream ss;
        ss << std::fixed << std::setprecision(2);
        ss << "{"
           << "\"type\":\"telemetry\","
           << "\"isDemo\":" << (isDemo ? "true" : "false") << ","
           << "\"gameConnected\":" << (pkt.gameConnected ? "true" : "false") << ","
           << "\"engineOn\":" << (pkt.engineOn ? "true" : "false") << ","
           << "\"electricOn\":" << (pkt.electricOn ? "true" : "false") << ","
           << "\"speedKmh\":" << speed << ","
           << "\"speedLimitKmh\":" << speedLimit << ","
           << "\"gear\":" << pkt.gear << ","
           << "\"fuelPct\":" << fuel << ","
           << "\"engineRpm\":" << rpm << ","
           << "\"navDistanceMeters\":" << navDist << ","
           << "\"navTimeSeconds\":" << navTime << ","
           << "\"activeSource\":" << static_cast<int>(pkt.activeSource) << ","
           << "\"isPlaying\":" << (pkt.isPlaying ? "true" : "false") << ","
           << "\"positionSec\":" << posSec << ","
           << "\"durationSec\":" << durSec << ","
           << "\"title\":\"" << EscapeJson(titleStr) << "\","
           << "\"artist\":\"" << EscapeJson(artistStr) << "\","
           << "\"album\":\"" << EscapeJson(albumStr) << "\","
           << "\"stationName\":\"" << EscapeJson(stationStr) << "\","
           << "\"genre\":\"" << EscapeJson(genreStr) << "\","
           << "\"bitrate\":" << (pkt.bitrate > 0 ? pkt.bitrate : 128) << ","
           << "\"layoutMode\":" << static_cast<int>(pkt.layoutMode) << ","
           << "\"splitRatio\":" << split << ","
           << "\"theme\":" << static_cast<int>(pkt.reserved_theme) << ","
           << "\"seedHue\":" << seedHue << ","
           << "\"artId\":" << artId << ","
           << "\"artworkUrl\":\"" << artworkUrl << "\","
           << "\"discord\":{"
           << "\"connected\":" << (pkt.discordConnected ? "true" : "false") << ","
           << "\"muted\":" << (pkt.discordMuted ? "true" : "false") << ","
           << "\"deafened\":" << (pkt.discordDeafened ? "true" : "false") << ","
           << "\"speaking\":" << (pkt.discordSpeaking ? "true" : "false") << ","
           << "\"position\":" << static_cast<int>(pkt.discordPosition) << ","
           << "\"channelName\":\"" << EscapeJson(discChan) << "\","
           << "\"activeSpeaker\":\"" << EscapeJson(discSpeaker) << "\","
           << "\"localUser\":\"" << EscapeJson(discLocal) << "\","
           << "\"userId\":\"" << EscapeJson(discUserId) << "\","
           << "\"avatarHash\":\"" << EscapeJson(discAvatar) << "\","
           << "\"avatarUrl\":\"" << EscapeJson(discAvatarUrl) << "\""
           << "},"
           << "\"discordPosition\":" << static_cast<int>(pkt.discordPosition)
           << "}";
        return ss.str();
    }

    const char* g_webDashboardHtml = R"html(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0, maximum-scale=1.0, user-scalable=no">
<title>ETS2 MMI In-Game Infotainment Mirror</title>
<style>
  :root {
    --bg: #0d1217;
    --card: #141c24;
    --primary: #52a7ff;
    --on-primary: #002c53;
    --primary-cont: rgba(82, 167, 255, 0.22);
    --surf-high: #1c2632;
    --surf-highest: #283748;
    --text-primary: #f2f5f8;
    --text-secondary: #9cb1c5;
  }
  * { box-sizing: border-box; margin: 0; padding: 0; user-select: none; font-family: 'Segoe UI', Roboto, sans-serif; }
  body { background: var(--bg); color: var(--text-primary); height: 100vh; overflow: hidden; display: flex; flex-direction: column; }
  .screen-container { display: flex; flex: 1; padding: 18px; gap: 16px; height: calc(100vh - 48px); }
  .card { background: var(--card); border: 1.5px solid rgba(255,255,255,0.12); border-radius: 36px; padding: 24px; display: flex; flex-direction: column; flex: 1; box-shadow: 0 16px 40px rgba(0,0,0,0.5); position: relative; }
  .pill-header { align-self: flex-start; background: var(--primary-cont); color: var(--primary); font-weight: 700; font-size: 16px; padding: 10px 24px; border-radius: 40px; cursor: pointer; }
  .clock-pill { position: absolute; top: 24px; right: 24px; background: var(--surf-high); font-size: 16px; font-weight: 700; padding: 10px 22px; border-radius: 40px; color: var(--text-primary); }
  
  .speed-card { background: var(--surf-high); border-radius: 26px; margin-top: 18px; height: 110px; display: flex; align-items: center; justify-content: center; font-size: 48px; font-weight: 900; }
  .speed-limit-wrap { flex: 1; display: flex; align-items: center; justify-content: center; }
  .speed-limit-sign { width: 140px; height: 140px; aspect-ratio: 1 / 1; flex-shrink: 0; border-radius: 50%; background: #eb2b2b; display: flex; align-items: center; justify-content: center; box-shadow: 0 8px 24px rgba(235, 43, 43, 0.4); }
  .speed-limit-inner { width: 104px; height: 104px; aspect-ratio: 1 / 1; border-radius: 50%; background: #fdfdfd; display: flex; align-items: center; justify-content: center; font-size: 52px; font-weight: 900; color: #111; }
  .bottom-nav-pill { background: var(--surf-high); padding: 14px 20px; border-radius: 40px; text-align: center; font-size: 18px; font-weight: 700; color: var(--text-primary); }

  .art-wrap { display: flex; justify-content: center; margin-top: 16px; }
  .artwork { width: 170px; height: 170px; border-radius: 34px; background: var(--surf-high); display: flex; align-items: center; justify-content: center; font-size: 64px; color: var(--primary); box-shadow: 0 12px 30px rgba(82, 167, 255, 0.25); }
  .title-block { margin-top: 18px; text-align: left; }
  .title-text { font-size: 26px; font-weight: 800; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
  .sub-text { font-size: 16px; font-weight: 600; color: var(--text-secondary); margin-top: 4px; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }

  /* Media Progress Bar (Hidden during Radio) */
  .progress-wrap { margin-top: 22px; }
  .progress-bar-bg { height: 10px; background: var(--surf-highest); border-radius: 8px; position: relative; overflow: visible; }
  .progress-bar-fill { height: 100%; background: var(--primary); border-radius: 8px; width: 45%; }
  .time-row { display: flex; justify-content: space-between; margin-top: 8px; font-size: 14px; font-weight: 600; color: var(--text-secondary); }

  /* Radio Info Badge (Shown instead of progress bar during Radio) */
  .radio-info-badge { display: none; margin-top: 24px; background: var(--surf-high); padding: 14px 20px; border-radius: 20px; text-align: center; font-size: 15px; font-weight: 700; color: var(--primary); }

  .controls-row { display: flex; justify-content: center; align-items: center; gap: 20px; margin-top: 18px; }
  .btn-ctrl { background: var(--surf-highest); border: none; color: var(--text-primary); min-width: 70px; height: 50px; border-radius: 26px; font-size: 15px; font-weight: 700; cursor: pointer; display: flex; align-items: center; justify-content: center; padding: 0 16px; }
  .btn-fab { background: var(--primary); color: var(--on-primary); width: 80px; height: 60px; border-radius: 30px; font-size: 24px; font-weight: 900; }
  .footer-status { height: 48px; background: #0a0d10; display: flex; align-items: center; justify-content: space-between; padding: 0 24px; font-size: 13px; font-weight: 600; color: #768798; border-top: 1px solid rgba(255,255,255,0.06); }
  .badge-live { background: #16a34a; color: #fff; padding: 3px 10px; border-radius: 12px; font-size: 11px; margin-right: 8px; }
  .badge-demo { background: #d97706; color: #fff; padding: 3px 10px; border-radius: 12px; font-size: 11px; margin-right: 8px; }
</style>
</head>
<body>
  <div class="screen-container">
    <div class="card">
      <div class="pill-header">Navigation</div>
      <div class="speed-card" id="speedText">84 km/h</div>
      <div class="speed-limit-wrap">
        <div class="speed-limit-sign">
          <div class="speed-limit-inner" id="speedLimitText">80</div>
        </div>
      </div>
      <div class="bottom-nav-pill" id="routeText">142.5 km • 1h 45m</div>
    </div>

    <div class="card">
      <div class="pill-header" id="sourcePill" onclick="sendCmd('toggle_source')" title="Click to switch between Radio and Media">♫ MEDIA</div>
      <div class="clock-pill" id="clockText">12:00</div>
      <div class="art-wrap">
        <div class="artwork" id="artThumb">
          <img id="artThumbImg" style="width:100%; height:100%; border-radius:34px; object-fit:cover; display:none;" />
          <span id="artPlaceholder">♫</span>
        </div>
      </div>
      <div class="title-block">
        <div class="title-text" id="trackTitle">Euro Truck Simulator 2</div>
        <div class="sub-text" id="trackArtist">MMI Infotainment Mirror</div>
      </div>

      <!-- Progress bar (Active ONLY in Media Player mode) -->
      <div class="progress-wrap" id="progressWrap">
        <div class="progress-bar-bg">
          <div class="progress-bar-fill" id="progressFill" style="width: 35%;"></div>
        </div>
        <div class="time-row">
          <span id="timeCur">01:15</span>
          <span id="timeTot">03:40</span>
        </div>
      </div>

      <!-- Radio Info Badge (Active ONLY in Radio mode, replacing the useless progress bar) -->
      <div class="radio-info-badge" id="radioBadge">
        <span id="radioMetaText">● LIVE DIGITAL STREAM</span>
      </div>

      <div class="controls-row">
        <button class="btn-ctrl" id="prevBtn" onclick="handlePrev()">|◀</button>
        <button class="btn-ctrl btn-fab" id="playBtn" onclick="sendCmd('play_pause')">❚❚</button>
        <button class="btn-ctrl" id="nextBtn" onclick="handleNext()">▶|</button>
      </div>
    </div>
  </div>

  <div class="footer-status">
    <div>
      <span id="statusBadge" class="badge-live">CONNECTED</span>
      <span id="connDetails">WebSocket Mirror Ready</span>
    </div>
    <div style="display:flex; gap:10px;">
      <button style="background:transparent; border:1px solid #334; color:#9ab; padding:4px 10px; border-radius:8px; cursor:pointer;" onclick="sendCmd('toggle_source')">Switch Source</button>
      <button style="background:transparent; border:1px solid #334; color:#9ab; padding:4px 10px; border-radius:8px; cursor:pointer;" onclick="sendCmd('toggle_demo')">Demo Mode</button>
    </div>
  </div>

<script>
  let ws = null;
  let isRadioActive = false;

  function connect() {
    const loc = window.location;
    const wsUri = (loc.protocol === 'https:' ? 'wss:' : 'ws:') + '//' + loc.host + '/ws';
    ws = new WebSocket(wsUri);

    ws.onopen = () => {
      document.getElementById('statusBadge').textContent = 'CONNECTED';
      document.getElementById('statusBadge').className = 'badge-live';
      document.getElementById('connDetails').textContent = 'Live telemetry active (' + loc.host + ')';
    };

    ws.onmessage = (e) => {
      try {
        const d = JSON.parse(e.data);
        if (d.type === 'telemetry') {
          updateUi(d);
        }
      } catch (err) {}
    };

    ws.onclose = () => {
      document.getElementById('statusBadge').textContent = 'RECONNECTING';
      document.getElementById('statusBadge').className = 'badge-demo';
      setTimeout(connect, 1500);
    };
  }

  function updateUi(d) {
    isRadioActive = (d.activeSource === 1);

    if (d.isDemo) {
      document.getElementById('statusBadge').textContent = 'DEMO MODE';
      document.getElementById('statusBadge').className = 'badge-demo';
    }
    document.getElementById('speedText').textContent = Math.round(d.speedKmh) + ' km/h';
    document.getElementById('speedLimitText').textContent = d.speedLimitKmh > 0 ? Math.round(d.speedLimitKmh) : '--';
    
    const distKm = (d.navDistanceMeters / 1000).toFixed(1);
    const etaMin = Math.round(d.navTimeSeconds / 60);
    if (d.navDistanceMeters > 100) {
      document.getElementById('routeText').textContent = distKm + ' km • ' + Math.floor(etaMin/60) + 'h ' + (etaMin%60).toString().padStart(2, '0') + 'm';
    } else {
      document.getElementById('routeText').textContent = 'Fuel ' + Math.round(d.fuelPct) + '% • Gear ' + d.gear;
    }

    document.getElementById('sourcePill').textContent = isRadioActive ? '● INGAME RADIO' : '♫ MEDIA';
    document.getElementById('trackTitle').textContent = d.title || 'Euro Truck Simulator 2';
    document.getElementById('trackArtist').textContent = d.artist || 'MMI Infotainment';

    if (d.seedHue) {
      document.documentElement.style.setProperty('--primary', 'hsl(' + d.seedHue + ', 90%, 66%)');
      document.documentElement.style.setProperty('--primary-cont', 'hsla(' + d.seedHue + ', 80%, 60%, 0.22)');
    }
    if (d.artworkUrl) {
      const img = document.getElementById('artThumbImg');
      if (img.getAttribute('data-src') !== d.artworkUrl) {
        img.src = d.artworkUrl;
        img.setAttribute('data-src', d.artworkUrl);
      }
      img.style.display = 'block';
      document.getElementById('artPlaceholder').style.display = 'none';
    } else {
      document.getElementById('artThumbImg').style.display = 'none';
      const pl = document.getElementById('artPlaceholder');
      pl.style.display = 'inline';
      pl.textContent = isRadioActive ? '((o))' : '♫';
    }

    if (isRadioActive) {
      // Progress bar hidden during radio playback
      document.getElementById('progressWrap').style.display = 'none';
      document.getElementById('radioBadge').style.display = 'block';
      document.getElementById('radioMetaText').textContent = '● LIVE • ' + (d.genre || 'Web Radio') + ' • ' + (d.bitrate || 128) + ' kbps';
      
      document.getElementById('prevBtn').textContent = '◀ Station';
      document.getElementById('nextBtn').textContent = 'Station ▶';
    } else {
      document.getElementById('progressWrap').style.display = 'block';
      document.getElementById('radioBadge').style.display = 'none';

      if (d.durationSec > 0.1) {
        const pct = Math.min(100, (d.positionSec / d.durationSec) * 100);
        document.getElementById('progressFill').style.width = pct + '%';
        document.getElementById('timeCur').textContent = fmtTime(d.positionSec);
        document.getElementById('timeTot').textContent = fmtTime(d.durationSec);
      } else {
        document.getElementById('progressFill').style.width = '0%';
        document.getElementById('timeCur').textContent = '0:00';
        document.getElementById('timeTot').textContent = '0:00';
      }

      document.getElementById('prevBtn').textContent = '|◀';
      document.getElementById('nextBtn').textContent = '▶|';
    }

    document.getElementById('playBtn').textContent = d.isPlaying ? '❚❚' : '▶';

    const now = new Date();
    document.getElementById('clockText').textContent = 
      now.getHours().toString().padStart(2, '0') + ':' + now.getMinutes().toString().padStart(2, '0');
  }

  function fmtTime(sec) {
    const s = Math.floor(sec % 60);
    const m = Math.floor(sec / 60);
    return m + ':' + s.toString().padStart(2, '0');
  }

  function handlePrev() {
    if (isRadioActive) {
      sendCmd('radio_prev');
    } else {
      sendCmd('prev');
    }
  }

  function handleNext() {
    if (isRadioActive) {
      sendCmd('radio_next');
    } else {
      sendCmd('next');
    }
  }

  function sendCmd(action) {
    if (ws && ws.readyState === WebSocket.OPEN) {
      ws.send(JSON.stringify({ action: action }));
    }
  }

  setInterval(() => {
    const now = new Date();
    document.getElementById('clockText').textContent = 
      now.getHours().toString().padStart(2, '0') + ':' + now.getMinutes().toString().padStart(2, '0');
  }, 1000);

  connect();
</script>
</body>
</html>)html";

    void HandleClientCommunication(SOCKET clientSock)
    {
        char buffer[4096]{};
        int bytes = recv(clientSock, buffer, sizeof(buffer) - 1, 0);
        if (bytes <= 0)
        {
            closesocket(clientSock);
            return;
        }

        std::string request(buffer, bytes);

        // Check for WebSocket Upgrade request
        if (request.find("Upgrade: websocket") != std::string::npos || request.find("Upgrade: WebSocket") != std::string::npos)
        {
            std::string keyHeader = "Sec-WebSocket-Key: ";
            size_t pos = request.find(keyHeader);
            if (pos != std::string::npos)
            {
                size_t endPos = request.find("\r\n", pos);
                std::string clientKey = request.substr(pos + keyHeader.length(), endPos - (pos + keyHeader.length()));

                std::string acceptKey = ws_util::ComputeWebSocketAcceptKey(clientKey);

                std::ostringstream response;
                response << "HTTP/1.1 101 Switching Protocols\r\n"
                         << "Upgrade: websocket\r\n"
                         << "Connection: Upgrade\r\n"
                         << "Sec-WebSocket-Accept: " << acceptKey << "\r\n\r\n";

                std::string respStr = response.str();
                send(clientSock, respStr.c_str(), static_cast<int>(respStr.length()), 0);

                {
                    std::lock_guard<std::mutex> lock(g_clientMutex);
                    g_wsClients.push_back(clientSock);
                }

                // WebSocket receive loop for incoming commands from Android app
                while (g_running)
                {
                    uint8_t hdr[2];
                    int r = recv(clientSock, reinterpret_cast<char*>(hdr), 2, 0);
                    if (r <= 0) break;

                    bool isMasked = (hdr[1] & 0x80) != 0;
                    uint64_t payloadLen = hdr[1] & 0x7F;

                    if (payloadLen == 126)
                    {
                        uint16_t extLen = 0;
                        recv(clientSock, reinterpret_cast<char*>(&extLen), 2, 0);
                        payloadLen = ntohs(extLen);
                    }

                    uint8_t maskKey[4]{};
                    if (isMasked)
                    {
                        recv(clientSock, reinterpret_cast<char*>(maskKey), 4, 0);
                    }

                    std::vector<char> payload(static_cast<size_t>(payloadLen) + 1, 0);
                    if (payloadLen > 0)
                    {
                        recv(clientSock, payload.data(), static_cast<int>(payloadLen), 0);
                        if (isMasked)
                        {
                            for (size_t i = 0; i < payloadLen; ++i)
                                payload[i] ^= maskKey[i % 4];
                        }
                    }

                    std::string msg(payload.data());
                    
                    // Handle command actions from Android App
                    bool isRadioNow = (g_overrideActiveSource == 1);
                    {
                        std::lock_guard<std::mutex> lock(g_sharedMemMutex);
                        if (g_pSharedPacket && g_pSharedPacket->magic == MMI_SHARED_MEM_MAGIC && g_pSharedPacket->gameConnected != 0)
                        {
                            isRadioNow = (g_pSharedPacket->activeSource == 1);
                        }
                    }

                    if (msg.find("radio_next") != std::string::npos || (isRadioNow && msg.find("next") != std::string::npos))
                    {
                        std::cout << "[Action] Radio Next Station!" << std::endl;
                        {
                            std::lock_guard<std::mutex> lock(g_sharedMemMutex);
                            if (g_pSharedPacket && g_pSharedPacket->magic == MMI_SHARED_MEM_MAGIC)
                            {
                                g_pSharedPacket->cmdAction = 5; // RADIO_NEXT
                                g_pSharedPacket->cmdSequence++;
                            }
                        }
                        SwitchToNextRadioStation();
                    }
                    else if (msg.find("radio_prev") != std::string::npos || (isRadioNow && msg.find("prev") != std::string::npos))
                    {
                        std::cout << "[Action] Radio Prev Station!" << std::endl;
                        {
                            std::lock_guard<std::mutex> lock(g_sharedMemMutex);
                            if (g_pSharedPacket && g_pSharedPacket->magic == MMI_SHARED_MEM_MAGIC)
                            {
                                g_pSharedPacket->cmdAction = 6; // RADIO_PREV
                                g_pSharedPacket->cmdSequence++;
                            }
                        }
                        SwitchToPrevRadioStation();
                    }
                    else if (msg.find("radio_toggle") != std::string::npos || (isRadioNow && msg.find("play_pause") != std::string::npos))
                    {
                        std::cout << "[Action] Radio Toggle Play/Pause!" << std::endl;
                        {
                            std::lock_guard<std::mutex> lock(g_sharedMemMutex);
                            if (g_pSharedPacket && g_pSharedPacket->magic == MMI_SHARED_MEM_MAGIC)
                            {
                                g_pSharedPacket->cmdAction = 1; // RADIO_TOGGLE
                                g_pSharedPacket->cmdSequence++;
                            }
                        }
                    }
                    else if (msg.find("play_pause") != std::string::npos)
                    {
                        std::cout << "[Action] Windows Media Play/Pause!" << std::endl;
                        {
                            std::lock_guard<std::mutex> lock(g_sharedMemMutex);
                            if (g_pSharedPacket && g_pSharedPacket->magic == MMI_SHARED_MEM_MAGIC)
                            {
                                g_pSharedPacket->cmdAction = 4; // MEDIA_PLAY_PAUSE
                                g_pSharedPacket->cmdSequence++;
                            }
                        }
                        TriggerMediaKey(VK_MEDIA_PLAY_PAUSE);
                    }
                    else if (msg.find("next") != std::string::npos)
                    {
                        std::cout << "[Action] Skipping to Next Track!" << std::endl;
                        {
                            std::lock_guard<std::mutex> lock(g_sharedMemMutex);
                            if (g_pSharedPacket && g_pSharedPacket->magic == MMI_SHARED_MEM_MAGIC)
                            {
                                g_pSharedPacket->cmdAction = 2; // MEDIA_NEXT
                                g_pSharedPacket->cmdSequence++;
                            }
                        }
                        TriggerMediaKey(VK_MEDIA_NEXT_TRACK);
                    }
                    else if (msg.find("prev") != std::string::npos)
                    {
                        std::cout << "[Action] Skipping to Previous Track!" << std::endl;
                        {
                            std::lock_guard<std::mutex> lock(g_sharedMemMutex);
                            if (g_pSharedPacket && g_pSharedPacket->magic == MMI_SHARED_MEM_MAGIC)
                            {
                                g_pSharedPacket->cmdAction = 3; // MEDIA_PREV
                                g_pSharedPacket->cmdSequence++;
                            }
                        }
                        TriggerMediaKey(VK_MEDIA_PREV_TRACK);
                    }
                    else if (msg.find("toggle_source") != std::string::npos)
                    {
                        g_overrideActiveSource = (g_overrideActiveSource == 1) ? 2 : 1;
                        std::cout << "[Action] Switched media source to: " << ((g_overrideActiveSource == 1) ? "INGAME RADIO" : "WINDOWS MEDIA") << std::endl;
                    }
                    else if (msg.find("toggle_demo") != std::string::npos)
                    {
                        g_forceDemoMode = !g_forceDemoMode;
                        std::cout << "[Action] Demo Mode is now: " << (g_forceDemoMode ? "ON" : "OFF") << std::endl;
                    }
                    else if (msg.find("discord_mute") != std::string::npos)
                    {
                        DiscordVoiceManager::Instance().ToggleMute();
                    }
                    else if (msg.find("discord_deafen") != std::string::npos)
                    {
                        DiscordVoiceManager::Instance().ToggleDeafen();
                    }
                    else if (msg.find("discord_pos_toggle") != std::string::npos)
                    {
                        g_discordPosition = (g_discordPosition == 0) ? 1 : 0;
                        std::cout << "[Action] Switched Discord position to: " << (g_discordPosition == 1 ? "LEFT (100% Split)" : "TOP") << std::endl;
                    }
                    else if (msg.find("set_discord_pos_left") != std::string::npos)
                    {
                        g_discordPosition = 1;
                        std::cout << "[Action] Set Discord position to: LEFT (100% Split)" << std::endl;
                    }
                    else if (msg.find("set_discord_pos_top") != std::string::npos)
                    {
                        g_discordPosition = 0;
                        std::cout << "[Action] Set Discord position to: TOP" << std::endl;
                    }
                }

                // Cleanup disconnected client
                {
                    std::lock_guard<std::mutex> lock(g_clientMutex);
                    auto it = std::find(g_wsClients.begin(), g_wsClients.end(), clientSock);
                    if (it != g_wsClients.end()) g_wsClients.erase(it);
                }
                closesocket(clientSock);
                return;
            }
        }

        // Serve artwork image
        if (request.rfind("GET /api/artwork", 0) == 0)
        {
            std::vector<uint8_t> bmpData;
            {
                std::lock_guard<std::mutex> lock(g_sharedMemMutex);
                if (g_pSharedArtwork && g_pSharedArtwork->magic == MMI_SHARED_ART_MAGIC &&
                    g_pSharedArtwork->dataSize > 0 && g_pSharedArtwork->width > 0 && g_pSharedArtwork->height > 0)
                {
                    uint32_t w = g_pSharedArtwork->width;
                    uint32_t h = g_pSharedArtwork->height;
                    uint32_t pixSize = w * h * 4;

                    #pragma pack(push, 1)
                    struct BmpHdr {
                        uint16_t type = 0x4D42; // "BM"
                        uint32_t size;
                        uint16_t res1 = 0;
                        uint16_t res2 = 0;
                        uint32_t offBits = 54;
                        uint32_t dibSize = 40;
                        int32_t  width;
                        int32_t  height;
                        uint16_t planes = 1;
                        uint16_t bitCount = 32;
                        uint32_t compression = 0;
                        uint32_t sizeImage;
                        int32_t  xPels = 2835;
                        int32_t  yPels = 2835;
                        uint32_t clrUsed = 0;
                        uint32_t clrImportant = 0;
                    };
                    #pragma pack(pop)

                    BmpHdr hdr{};
                    hdr.size = 54 + pixSize;
                    hdr.width = static_cast<int32_t>(w);
                    hdr.height = -static_cast<int32_t>(h); // Top-down
                    hdr.sizeImage = pixSize;

                    bmpData.resize(54 + pixSize);
                    memcpy(bmpData.data(), &hdr, 54);

                    const uint8_t* src = g_pSharedArtwork->data;
                    uint8_t* dst = bmpData.data() + 54;
                    for (uint32_t i = 0; i < w * h; ++i)
                    {
                        dst[i * 4 + 0] = src[i * 4 + 2]; // B
                        dst[i * 4 + 1] = src[i * 4 + 1]; // G
                        dst[i * 4 + 2] = src[i * 4 + 0]; // R
                        dst[i * 4 + 3] = src[i * 4 + 3]; // A
                    }
                }
            }

            if (!bmpData.empty())
            {
                std::ostringstream resp;
                resp << "HTTP/1.1 200 OK\r\n"
                     << "Content-Type: image/bmp\r\n"
                     << "Content-Length: " << bmpData.size() << "\r\n"
                     << "Cache-Control: public, max-age=31536000\r\n"
                     << "Access-Control-Allow-Origin: *\r\n\r\n";
                std::string head = resp.str();
                send(clientSock, head.c_str(), static_cast<int>(head.size()), 0);
                send(clientSock, reinterpret_cast<const char*>(bmpData.data()), static_cast<int>(bmpData.size()), 0);
            }
            else
            {
                std::string notFound = "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n\r\n";
                send(clientSock, notFound.c_str(), static_cast<int>(notFound.size()), 0);
            }
            closesocket(clientSock);
            return;
        }

        // Standard HTTP REST or HTML request
        if (request.rfind("GET /api/telemetry", 0) == 0)
        {
            MmiTelemetryPacket pkt{};
            pkt.speedKmh = 84.0f;
            pkt.speedLimitKmh = 80.0f;
            std::string json = BuildTelemetryJson(pkt, true);

            std::ostringstream resp;
            resp << "HTTP/1.1 200 OK\r\n"
                 << "Content-Type: application/json; charset=utf-8\r\n"
                 << "Access-Control-Allow-Origin: *\r\n"
                 << "Content-Length: " << json.size() << "\r\n\r\n"
                 << json;
            std::string s = resp.str();
            send(clientSock, s.c_str(), static_cast<int>(s.size()), 0);
        }
        else
        {
            std::string html = g_webDashboardHtml;
            std::ostringstream resp;
            resp << "HTTP/1.1 200 OK\r\n"
                 << "Content-Type: text/html; charset=utf-8\r\n"
                 << "Content-Length: " << html.size() << "\r\n\r\n"
                 << html;
            std::string s = resp.str();
            send(clientSock, s.c_str(), static_cast<int>(s.size()), 0);
        }

        closesocket(clientSock);
    }

    void BroadcastLoop()
    {
        float demoSimTime = 0.0f;
        float demoDistance = 145200.0f;

        while (g_running)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(33));
            demoSimTime += 0.033f;

            {
                std::lock_guard<std::mutex> lock(g_sharedMemMutex);
                if (!g_pSharedPacket)
                {
                    g_hMapFile = OpenFileMappingA(FILE_MAP_ALL_ACCESS, FALSE, MMI_SHARED_MEM_NAME);
                    if (g_hMapFile)
                    {
                        g_pSharedPacket = reinterpret_cast<MmiTelemetryPacket*>(
                            MapViewOfFile(g_hMapFile, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(MmiTelemetryPacket)));
                    }
                }

                if (!g_pSharedArtwork)
                {
                    g_hArtMapFile = OpenFileMappingA(FILE_MAP_READ, FALSE, MMI_SHARED_ART_NAME);
                    if (g_hArtMapFile)
                    {
                        g_pSharedArtwork = reinterpret_cast<MmiSharedArtworkHeader*>(
                            MapViewOfFile(g_hArtMapFile, FILE_MAP_READ, 0, 0, 0));
                    }
                }
            }

            bool hasGameTelemetry = false;
            {
                std::lock_guard<std::mutex> lock(g_sharedMemMutex);
                hasGameTelemetry = (g_pSharedPacket != nullptr && g_pSharedPacket->magic == MMI_SHARED_MEM_MAGIC && g_pSharedPacket->gameConnected != 0);
            }
            bool useDemo = g_forceDemoMode;

            MmiTelemetryPacket packetToSend{};
            if (useDemo)
            {
                // Explicit Demo Mode (only active when enabled by user)
                float targetSpeed = 83.5f + 4.5f * sinf(demoSimTime * 0.15f);
                demoDistance = (demoDistance > (targetSpeed / 3.6f) * 0.033f) ? (demoDistance - (targetSpeed / 3.6f) * 0.033f) : 0.0f;

                packetToSend.magic = MMI_SHARED_MEM_MAGIC;
                packetToSend.version = MMI_SHARED_MEM_VERSION;
                packetToSend.gameConnected = 1;
                packetToSend.engineOn = 1;
                packetToSend.electricOn = 1;
                packetToSend.speedKmh = targetSpeed;
                packetToSend.speedLimitKmh = 80.0f;
                packetToSend.gear = 11;
                packetToSend.fuelPct = 82.0f;
                packetToSend.engineRpm = 1180.0f;
                packetToSend.navDistanceMeters = demoDistance;
                packetToSend.navTimeSeconds = demoDistance / (80.0f / 3.6f);

                packetToSend.activeSource = g_overrideActiveSource;
                packetToSend.isPlaying = 1;

                if (g_overrideActiveSource == 1) // Ingame Radio
                {
                    const auto& station = g_radioPresets[g_currentRadioIndex];
                    strcpy_s(packetToSend.stationName, station.name.c_str());
                    strcpy_s(packetToSend.genre, station.genre.c_str());
                    packetToSend.bitrate = station.bitrate;
                    strcpy_s(packetToSend.title, station.sampleTrack.c_str());
                    std::string art = station.sampleArtist + "  •  " + station.name;
                    strcpy_s(packetToSend.artist, art.c_str());
                    packetToSend.positionSec = 0.0f;
                    packetToSend.durationSec = 0.0f;
                    packetToSend.seedHue = 198.0f;
                }
                else // Windows Media
                {
                    packetToSend.durationSec = 225.0f;
                    packetToSend.positionSec = fmodf(demoSimTime * 1.5f, 225.0f);
                    strcpy_s(packetToSend.title, "Blinding Lights");
                    strcpy_s(packetToSend.artist, "The Weeknd  •  After Hours");
                    strcpy_s(packetToSend.album, "After Hours");
                    strcpy_s(packetToSend.stationName, "");
                    strcpy_s(packetToSend.genre, "Pop");
                    packetToSend.bitrate = 320;
                    packetToSend.seedHue = 210.0f;
                }

                packetToSend.layoutMode = 0; // Split screen
                packetToSend.splitRatio = 0.50f;
                packetToSend.reserved_theme = 0;
            }
            else if (hasGameTelemetry)
            {
                // LIVE TELEMETRY FROM ETS2
                {
                    std::lock_guard<std::mutex> lock(g_sharedMemMutex);
                    if (g_pSharedPacket) packetToSend = *g_pSharedPacket;
                }
                if (packetToSend.splitRatio < 0.1f || packetToSend.splitRatio > 0.9f)
                {
                    packetToSend.splitRatio = 0.50f;
                }
                if (packetToSend.title[0] == '\0')
                {
                    strcpy_s(packetToSend.title, "Euro Truck Simulator 2");
                }
                if (packetToSend.artist[0] == '\0')
                {
                    strcpy_s(packetToSend.artist, "MMI Infotainment Mirror");
                }
                // If user toggled radio from mobile app
                if (g_overrideActiveSource == 1 && packetToSend.activeSource != 1)
                {
                    packetToSend.activeSource = 1;
                    const auto& station = g_radioPresets[g_currentRadioIndex];
                    strcpy_s(packetToSend.stationName, station.name.c_str());
                    strcpy_s(packetToSend.genre, station.genre.c_str());
                    packetToSend.bitrate = station.bitrate;
                    strcpy_s(packetToSend.title, station.sampleTrack.c_str());
                    std::string art = station.sampleArtist + "  •  " + station.name;
                    strcpy_s(packetToSend.artist, art.c_str());
                    packetToSend.positionSec = 0.0f;
                    packetToSend.durationSec = 0.0f;
                }
            }
            else
            {
                // REAL LIVE IDLE: ETS2 not yet connected (NO fake driving/music simulation!)
                packetToSend.magic = MMI_SHARED_MEM_MAGIC;
                packetToSend.version = MMI_SHARED_MEM_VERSION;
                packetToSend.gameConnected = 0;
                packetToSend.engineOn = 0;
                packetToSend.electricOn = 0;
                packetToSend.speedKmh = 0.0f;
                packetToSend.speedLimitKmh = 0.0f;
                packetToSend.gear = 0;
                packetToSend.fuelPct = 0.0f;
                packetToSend.engineRpm = 0.0f;
                packetToSend.navDistanceMeters = 0.0f;
                packetToSend.navTimeSeconds = 0.0f;

                packetToSend.activeSource = (g_overrideActiveSource == 2) ? 2 : 1;
                packetToSend.isPlaying = 0;
                packetToSend.positionSec = 0.0f;
                packetToSend.durationSec = 0.0f;
                if (packetToSend.activeSource == 1)
                {
                    const auto& station = g_radioPresets[g_currentRadioIndex];
                    strcpy_s(packetToSend.stationName, station.name.c_str());
                    strcpy_s(packetToSend.genre, station.genre.c_str());
                    packetToSend.bitrate = station.bitrate;
                    strcpy_s(packetToSend.title, station.sampleTrack.c_str());
                    std::string art = station.sampleArtist + "  •  " + station.name;
                    strcpy_s(packetToSend.artist, art.c_str());
                    strcpy_s(packetToSend.album, "Waiting for ETS2...");
                }
                else
                {
                    strcpy_s(packetToSend.title, "Euro Truck Simulator 2");
                    strcpy_s(packetToSend.artist, "MMI Infotainment Mirror");
                    strcpy_s(packetToSend.album, "Waiting for ETS2...");
                    packetToSend.stationName[0] = '\0';
                    packetToSend.genre[0] = '\0';
                    packetToSend.bitrate = 0;
                }

                packetToSend.layoutMode = 0; // Split screen
                packetToSend.splitRatio = 0.50f;
                packetToSend.reserved_theme = 0;
            }

            // Update Discord Voice integration state
            if (useDemo)
            {
                DiscordVoiceManager::Instance().UpdateDemoState(demoSimTime);
            }

            DiscordVoiceState dState = DiscordVoiceManager::Instance().GetState();
            packetToSend.discordConnected = dState.connected ? 1 : 0;
            packetToSend.discordMuted = dState.muted ? 1 : 0;
            packetToSend.discordDeafened = dState.deafened ? 1 : 0;
            packetToSend.discordSpeaking = dState.speaking ? 1 : 0;
            packetToSend.discordPosition = g_discordPosition;
            strncpy_s(packetToSend.discordChannelName, dState.channelName.c_str(), _TRUNCATE);
            strncpy_s(packetToSend.discordActiveSpeaker, dState.activeSpeaker.c_str(), _TRUNCATE);
            strncpy_s(packetToSend.discordLocalUser, dState.localUser.c_str(), _TRUNCATE);
            strncpy_s(packetToSend.discordUserId, dState.userId.c_str(), _TRUNCATE);
            strncpy_s(packetToSend.discordAvatarHash, dState.avatarHash.c_str(), _TRUNCATE);

            // Mirror Discord status into Shared Memory for the In-Game MMI Display Plugin
            {
                std::lock_guard<std::mutex> lock(g_sharedMemMutex);
                if (g_pSharedPacket && g_pSharedPacket->magic == MMI_SHARED_MEM_MAGIC)
                {
                    g_pSharedPacket->discordConnected = packetToSend.discordConnected;
                    g_pSharedPacket->discordMuted = packetToSend.discordMuted;
                    g_pSharedPacket->discordDeafened = packetToSend.discordDeafened;
                    g_pSharedPacket->discordSpeaking = packetToSend.discordSpeaking;
                    g_pSharedPacket->discordPosition = packetToSend.discordPosition;
                    memcpy(g_pSharedPacket->discordChannelName, packetToSend.discordChannelName, sizeof(packetToSend.discordChannelName));
                    memcpy(g_pSharedPacket->discordActiveSpeaker, packetToSend.discordActiveSpeaker, sizeof(packetToSend.discordActiveSpeaker));
                    memcpy(g_pSharedPacket->discordLocalUser, packetToSend.discordLocalUser, sizeof(packetToSend.discordLocalUser));
                    memcpy(g_pSharedPacket->discordUserId, packetToSend.discordUserId, sizeof(packetToSend.discordUserId));
                    memcpy(g_pSharedPacket->discordAvatarHash, packetToSend.discordAvatarHash, sizeof(packetToSend.discordAvatarHash));
                }
            }

            std::string jsonStr = BuildTelemetryJson(packetToSend, useDemo);

            std::vector<SOCKET> deadClients;
            {
                std::lock_guard<std::mutex> lock(g_clientMutex);
                for (SOCKET s : g_wsClients)
                {
                    if (!SendWebSocketFrame(s, jsonStr))
                    {
                        deadClients.push_back(s);
                    }
                }
                for (SOCKET dead : deadClients)
                {
                    auto it = std::find(g_wsClients.begin(), g_wsClients.end(), dead);
                    if (it != g_wsClients.end()) g_wsClients.erase(it);
                    closesocket(dead);
                }
            }
        }

        std::lock_guard<std::mutex> lock(g_sharedMemMutex);
        if (g_pSharedPacket) { UnmapViewOfFile(g_pSharedPacket); g_pSharedPacket = nullptr; }
        if (g_hMapFile) { CloseHandle(g_hMapFile); g_hMapFile = nullptr; }
        if (g_pSharedArtwork) { UnmapViewOfFile(g_pSharedArtwork); g_pSharedArtwork = nullptr; }
        if (g_hArtMapFile) { CloseHandle(g_hArtMapFile); g_hArtMapFile = nullptr; }
    }
}

int main(int argc, char* argv[])
{
    SetConsoleOutputCP(CP_UTF8);
    int port = 8080;
    if (argc > 1)
    {
        port = std::stoi(argv[1]);
    }

    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
    {
        std::cerr << "WSAStartup failed." << std::endl;
        return 1;
    }

    SOCKET listenSock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listenSock == INVALID_SOCKET)
    {
        std::cerr << "Failed to create socket." << std::endl;
        WSACleanup();
        return 1;
    }

    int opt = 1;
    setsockopt(listenSock, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));

    sockaddr_in serverAddr{};
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_addr.s_addr = INADDR_ANY;
    serverAddr.sin_port = htons(static_cast<u_short>(port));

    if (bind(listenSock, reinterpret_cast<sockaddr*>(&serverAddr), sizeof(serverAddr)) == SOCKET_ERROR)
    {
        std::cerr << "Failed to bind to port " << port << ". Is the port already in use?" << std::endl;
        closesocket(listenSock);
        WSACleanup();
        return 1;
    }

    if (listen(listenSock, SOMAXCONN) == SOCKET_ERROR)
    {
        std::cerr << "Listen failed." << std::endl;
        closesocket(listenSock);
        WSACleanup();
        return 1;
    }

    std::string localIp = GetPrimaryLocalIp();

    std::cout << "\n";
    std::cout << "========================================================================\n";
    std::cout << "  ETS2 MMI Infotainment Dashboard Server (Material 3 Expressive)\n";
    std::cout << "========================================================================\n";
    std::cout << "  Status:             READY & ACTIVE\n";
    std::cout << "  Web Dashboard:      http://" << localIp << ":" << port << "/\n";
    std::cout << "  Android WebSocket:  ws://" << localIp << ":" << port << "/ws\n";
    std::cout << "  Shared Memory Hook: " << MMI_SHARED_MEM_NAME << "\n";
    std::cout << "========================================================================\n";
    std::cout << "  >>> ENTER THIS IP IN YOUR ANDROID APP: <<<\n";
    std::cout << "      " << localIp << ":" << port << "\n";
    std::cout << "========================================================================\n";
    std::cout << "  [Features] Radio controls active: station skip & live radio badge.\n";
    std::cout << "  [Features] Discord Voice Overlay active (CarPlay / Android Auto style).\n";
    std::cout << "  Server listening for connections... Press Ctrl+C to stop.\n\n";

    DiscordVoiceManager::Instance().Start();
    std::thread broadcastThread(BroadcastLoop);

    while (g_running)
    {
        sockaddr_in clientAddr{};
        int clientLen = sizeof(clientAddr);
        SOCKET clientSock = accept(listenSock, reinterpret_cast<sockaddr*>(&clientAddr), &clientLen);

        if (clientSock == INVALID_SOCKET)
        {
            if (!g_running) break;
            continue;
        }

        char clientIp[INET_ADDRSTRLEN]{};
        inet_ntop(AF_INET, &(clientAddr.sin_addr), clientIp, sizeof(clientIp));
        std::cout << "[Connect] Client connected from " << clientIp << std::endl;

        std::thread([clientSock]() {
            HandleClientCommunication(clientSock);
        }).detach();
    }

    g_running = false;
    DiscordVoiceManager::Instance().Stop();
    if (broadcastThread.joinable()) broadcastThread.join();
    closesocket(listenSock);
    WSACleanup();
    return 0;
}
