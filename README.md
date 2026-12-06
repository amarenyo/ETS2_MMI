# ETS2 MMI Infotainment

> [!IMPORTANT]
> **100% Vibe-Coded — 100% AI-Programmed**
> Every single line of code in this repository — the C++ DirectX 11 / Prism3D in-game plugin, the standalone telemetry DLL, the native Windows WebSocket & Discord Voice bridge server, and the Android Jetpack Compose companion app — was 100% vibe-coded and written entirely by AI.

An in-cabin **DirectX 11 MMI Infotainment & Split-Screen Display** for **Euro Truck Simulator 2** and **American Truck Simulator**, paired with an optional native Windows companion server and Android dashboard app. Compatible with **ETS2 1.62+** and **TruckersMP** without modifying any game files (`.scs` archives).

---

## Key Features

- **In-Cabin DirectX 11 Dashboard Replacement**
  - Intercepts the Prism3D Resource Manager lookup (`/vehicle/truck/share/gps.tobj`) and Direct3D 11 texture creation to render a live 60 FPS interactive dashboard directly onto the truck's built-in GPS screen.
  - **Self-Generating Pure-Black Fallback Assets:** Automatically creates the required 64×2048 BC3 `.dds` and `.tobj` placeholder files in your Documents folder at startup (`Documents\Euro Truck Simulator 2\ETS_MMI\`), eliminating manual asset copying and preventing the legacy red-frame fallback.
- **Material 3 Expressive + OLED Deep Black & Hardware sRGB True Color**
  - Dynamic Material You accent color palette extracted live from active album covers or radio station logos.
  - **OLED Deep Black Mode:** True `#000000` background with dark smoked-glass cards, crisp contrast, and edge bezel blending.
  - **Hardware sRGB True Color Pipeline:** Allocates `DXGI_FORMAT_R8G8B8A8_UNORM_SRGB` when the engine requests sRGB for accurate album art and logo color reproduction.
- **Auto-Aspect Screen Fit**
  - Reads back vertex and UV geometry from each truck's dashboard draw call to dynamically adapt layout proportions to ultrawide smart dashes, standard 16:9 screens, or older 4:3 cab displays—no hardcoded truck list required.
- **Flexible Screen Layouts**
  - **Split-Screen:** Live ETS2 navigation render target on the left (aspect-preserved) + MMI media/radio hub on the right.
  - **Fullscreen MMI:** Dedicated full-screen media and radio player with album artwork, waveform/progress bar, speed sign, and digital clock.
  - **Fullscreen Navigation:** Pure navigation view with automatic idle fallback when no audio is active.
- **Windows Media (GSMTC) & In-Game Radio Integration**
  - Live Spotify / Windows Media track title, artist, album art, and playback timeline via Windows Runtime GSMTC.
  - In-game FMOD radio stream detection paired with `live_streams.sii` station parsing, real-time ICY stream metadata, station logos (Radio-Browser + iTunes fallback), and live song cover lookups (iTunes + Deezer fallback).
- **Discord Voice Overlay (CarPlay / Android Auto Style)**
  - Optional bridge via `ETS2_MMI_Server` monitors Discord IPC & WASAPI audio peak meters to show channel name, mute/deafen status, and active speaker indicator on both the in-truck screen and the companion app.
- **Companion Server & Android App (Optional)**
  - Shared-memory IPC broadcasts live truck speed, speed limit, gear, fuel, ETA/distance, and artwork to `ETS2_MMI_Server.exe`, serving a built-in WebSocket/HTTP web dashboard and the Android Jetpack Compose companion app over LAN.

---

## Repository Structure

```text
ETS2_MMI/
├── .gitignore
├── README.md
├── ETS2_MMI.sln                          # Unified Visual Studio solution (x64)
├── shared/
│   ├── mmi_telemetry_shared.h            # Shared memory IPC structs & artwork protocol
│   └── include/
│       └── scs_sdk/                      # SCS Telemetry SDK headers
├── plugin/                               # Main in-game C++ DLL (ETS2_MMI_Plugin.dll)
│   ├── ETS2_MMI_Plugin.vcxproj
│   ├── include/                          # Dear ImGui (DX11/Win32) & MinHook headers
│   ├── lib/                              # minhook.x64.lib
│   └── src/
│       ├── dllmain.cpp                   # SCS Telemetry init/shutdown & UI map RT capture
│       ├── config/                       # Persistent INI configuration (mmi_settings.ini)
│       ├── dinput8/                      # Mouse/camera isolation while ImGui overlay is open
│       ├── dx11/                         # D3D11 hooks, Present/ResizeBuffers, Auto Screen Fit
│       ├── media/                        # Windows GSMTC, FMOD radio hooks, logo & cover fetchers
│       ├── menu/                         # Ctrl+F8 ImGui overlay menu
│       ├── mmi/                          # MMI state manager, D2D renderer, shared mem broadcaster
│       ├── prism/                        # Prism3D texture lookup/queue hooks & asset generator
│       └── win32/                        # Window procedure hook for ImGui input
├── telemetry/                            # Standalone telemetry-only DLL (optional fallback)
│   ├── ETS2_MMI_Telemetry.vcxproj
│   └── src/main.cpp
├── server/                               # Windows WebSocket/HTTP server & Discord Voice bridge
│   ├── ETS2_MMI_Server.vcxproj
│   ├── start_server.bat
│   └── src/
│       ├── main.cpp
│       ├── discord_voice_manager.h/.cpp
│       └── sha1_base64.h
└── android/                              # Jetpack Compose Android companion dashboard app
    ├── build.gradle.kts
    ├── settings.gradle.kts
    └── app/
```

---

## Quick Installation

### Option A: Standalone In-Game Display Only
1. Build `ETS2_MMI_Plugin` (Release `x64`) or obtain `ETS2_MMI_Plugin.dll`.
2. Copy `ETS2_MMI_Plugin.dll` to your game's 64-bit plugins folder:
   ```text
   <SteamLibrary>\steamapps\common\Euro Truck Simulator 2\bin\win_x64\plugins\
   ```
   *(Create the `plugins` folder if it does not exist. Works identically for American Truck Simulator.)*
3. Launch ETS2/ATS in **64-bit DirectX 11** mode. The plugin automatically creates the required black placeholder files in `Documents\Euro Truck Simulator 2\ETS_MMI\`. No manual `.dds`/`.tobj` copying is needed.

### Option B: Full Companion Setup (Windows Server + Android / Browser)
1. Install `ETS2_MMI_Plugin.dll` as described above (note: `ETS2_MMI_Plugin.dll` already broadcasts shared telemetry and artwork—`ETS2_MMI_Telemetry.dll` is only needed if you want telemetry without the in-game DX11 display plugin).
2. Run `ETS2_MMI_Server.exe` (or `server\start_server.bat`). Note the LAN IP and port (`<LAN-IP>:8080`) printed in the console.
3. Open `http://<LAN-IP>:8080/` in any browser, or install the Android APK built from `android/` and enter `<LAN-IP>:8080` in Settings.

---

## In-Game Controls & Configuration

- **Open / Close Overlay Menu:** Press **`Ctrl + F8`** while in-game to configure:
  - Screen layout mode (*Split Screen*, *Fullscreen MMI*, *Fullscreen Navigation*)
  - OLED Deep Black mode, sRGB True Color engine, Auto-Aspect Screen Fit
  - Split ratio, navigation aspect preservation, auto-fallback when idle
  - Media source priority (*Radio First* vs. *Windows Media*) and manual presets
- **Settings File:** Saved automatically to:
  ```text
  Documents\Euro Truck Simulator 2\ETS_MMI\mmi_settings.ini
  ```

---

## Building from Source

### Windows C++ Components (Visual Studio 2022+ / Build Tools, MSVC v143/v145, Windows 10/11 SDK)
Open `ETS2_MMI.sln` in Visual Studio and build **Release | x64**, or use MSBuild from the developer command prompt:

```powershell
msbuild ETS2_MMI.sln -p:Configuration=Release -p:Platform=x64 -t:Rebuild
```

Build outputs (`ETS2_MMI.sln` unified build):
- `x64\Release\ETS2_MMI_Plugin.dll`
- `x64\Release\ETS2_MMI_Telemetry.dll`
- `x64\Release\ETS2_MMI_Server.exe`

### Android Companion App (JDK 17 + Android SDK 34)
Open `android/` in Android Studio or build via Gradle wrapper:

```powershell
cd android
.\gradlew.bat assembleDebug
```

---

## Planned Feature Ideas

- **In-Cabin Touchscreen Control:** Allow clicking MMI playback/station/source buttons directly on the 3D truck dashboard screen inside the cab.
- **Ambient Cabin Light-Sensor Day/Night Mode:** Dynamic light/dark switching driven by real measured cabin lighting around the dashboard display rather than time-of-day heuristics.

---

## Credits & Disclaimer

- **SCS Telemetry SDK** — SCS Software
- **Dear ImGui** — Omar Cornut
- **MinHook** — Tsuda Kageyu
- **Android Companion UI** — Jetpack Compose, Material 3, OkHttp, Gson, Coil

> This is an unofficial, experimental AI-generated project and is not affiliated with or endorsed by SCS Software, TruckersMP, Spotify, or Discord.
