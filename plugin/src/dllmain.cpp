#include <Windows.h>
#include <scs_sdk/scssdk_telemetry.h>
#include <scs_sdk/common/scssdk_telemetry_truck_common_channels.h>
#include <scs_sdk/eurotrucks2/scssdk_eut2.h>
#include <scs_sdk/eurotrucks2/scssdk_telemetry_eut2.h>
#include "scs_logging.h"
#include "version.h"
#include "bmem.h"
#include <MinHook/MinHook.h>

#include "config/mmi_config.h"
#include "mmi/mmi_manager.h"
#include "win32/win32.h"
#include "dinput8/dinput8.h"
#include "dx11/dx11.h"
#include "prism/memserver_texture_queue.h"
#include "prism/screen_assets.h"
#include "dx11/screen_fit.h"
#include "menu/menu.h"

using namespace scs_logging;

#pragma comment(lib, "minhook.x64.lib")

static TruckTelemetryInfo g_liveTelemetry;

// Native size of ETS2's "BareMapWindow" (map streets/route/icons), defined in dx11/CreateTexture2D.cpp
extern volatile uint32_t g_bareMapTargetWidth;
extern volatile uint32_t g_bareMapTargetHeight;

// Hook for Prism3D UI Drawable Renderer (sub_140537450) to observe "GPSWindow" / "BareMapWindow"
typedef void* (__fastcall* render_ui_drawable_t)(void* out_tex_id, void* ui_window, uint8_t* tobj_drawable, const char** window_name_ptr, void* arg5, void* arg6);
static render_ui_drawable_t g_orig_render_ui_drawable = nullptr;

static void* __fastcall HookedRenderUiDrawable(void* out_tex_id, void* ui_window, uint8_t* tobj_drawable, const char** window_name_ptr, void* arg5, void* arg6)
{
    if (window_name_ptr && *window_name_ptr && tobj_drawable)
    {
        static bool s_loggedGps = false;
        static bool s_loggedMap = false;

        if (strcmp(*window_name_ptr, "GPSWindow") == 0 && !s_loggedGps)
        {
            uint32_t w = *reinterpret_cast<uint32_t*>(tobj_drawable + 8);
            uint32_t h = *reinterpret_cast<uint32_t*>(tobj_drawable + 0xC);
            scs_log(0, "[prism::gps_capture] GPSWindow RenderTarget size: %ux%u", w, h);
            s_loggedGps = true;
        }
        else if (strcmp(*window_name_ptr, "BareMapWindow") == 0)
        {
            uint32_t w = *reinterpret_cast<uint32_t*>(tobj_drawable + 8);
            uint32_t h = *reinterpret_cast<uint32_t*>(tobj_drawable + 0xC);
            if (w >= 64 && h >= 64 && w <= 4096 && h <= 4096)
            {
                g_bareMapTargetWidth = w;
                g_bareMapTargetHeight = h;
            }
            if (!s_loggedMap)
            {
                scs_log(0, "[prism::gps_capture] BareMapWindow RenderTarget size: %ux%u", w, h);
                s_loggedMap = true;
            }
        }
    }
    return g_orig_render_ui_drawable(out_tex_id, ui_window, tobj_drawable, window_name_ptr, arg5, arg6);
}

static void SetupOriginalGpsCaptureHook()
{
    // Pattern for the GPSWindow rendering block in eurotrucks2.exe:
    // +0x00: 49 8B 96 C8 00 00 00  mov rdx, [r14+0C8h]
    // +0x07: 48 85 D2              test rdx, rdx
    // +0x0A: 0F 84 CA 00 00 00     je +0xDA
    // ...
    // +0x4C: E8 xx xx xx xx        call render_ui_drawable (renders "GPSWindow"!)
    // +0x51: 49 8B 86 28 01 00 00  mov rax, [r14+128h] (binds GPSWindow RT over gps.tobj)
    uint64_t gps_block_base = bmem::patternScan("49 8B 96 ?? ?? ?? ?? 48 85 D2 0F 84 ?? ?? ?? ?? 4D 8B 86");
    if (!gps_block_base)
    {
        scs_log(2, "[prism::gps_capture] Could not find GPSWindow block pattern!");
        return;
    }

    // 1. Hook render_ui_drawable called at gps_block_base + 0x4C
    uint8_t* callInstr = reinterpret_cast<uint8_t*>(gps_block_base + 0x4C);
    if (callInstr[0] == 0xE8)
    {
        int32_t relOffset = *reinterpret_cast<int32_t*>(callInstr + 1);
        uint64_t targetFunc = (gps_block_base + 0x4C + 5) + relOffset;
        MH_CreateHook(reinterpret_cast<LPVOID>(targetFunc), &HookedRenderUiDrawable, reinterpret_cast<LPVOID*>(&g_orig_render_ui_drawable));
        MH_EnableHook(reinterpret_cast<LPVOID>(targetFunc));
        scs_log(0, "[prism::gps_capture] Hooked ETS2 GPSWindow renderer at 0x%llX", targetFunc);
    }

    // 2. Patch gps_block_base + 0x51 (right AFTER call render_ui_drawable) to jump to gps_block_base + 0xDA.
    // This allows ETS2 to render its navigation map every frame,
    // while preventing ETS2 from overwriting our composite g_liveTexture on the cabin screen material!
    uint8_t* postCallAddr = reinterpret_cast<uint8_t*>(gps_block_base + 0x51);
    DWORD oldProtect = 0;
    if (VirtualProtect(postCallAddr, 7, PAGE_EXECUTE_READWRITE, &oldProtect))
    {
        postCallAddr[0] = 0xE9; // JMP rel32 (+0x84 -> gps_block_base + 0xDA)
        postCallAddr[1] = 0x84;
        postCallAddr[2] = 0x00;
        postCallAddr[3] = 0x00;
        postCallAddr[4] = 0x00;
        postCallAddr[5] = 0x90; // NOP
        postCallAddr[6] = 0x90; // NOP
        VirtualProtect(postCallAddr, 7, oldProtect, &oldProtect);
        scs_log(0, "[prism::gps_capture] Patched post-GPSWindow material override jump at 0x%llX", (uint64_t)postCallAddr);
    }
}

// SCS Telemetry channel callback
SCSAPI_VOID telemetry_channel_callback(const scs_string_t name, const scs_u32_t index, const scs_value_t *const value, const scs_context_t context)
{
    if (!name || !value) return;

    std::string_view ch(name);

    if (ch == SCS_TELEMETRY_TRUCK_CHANNEL_speed)
    {
        float speedMs = value->value_float.value;
        g_liveTelemetry.speedKmh = fabsf(speedMs * 3.6f);
    }
    else if (ch == SCS_TELEMETRY_TRUCK_CHANNEL_navigation_speed_limit)
    {
        float limitMs = value->value_float.value;
        g_liveTelemetry.speedLimitKmh = (limitMs > 0.0f) ? (limitMs * 3.6f) : 0.0f;
    }
    else if (ch == SCS_TELEMETRY_TRUCK_CHANNEL_navigation_distance)
    {
        g_liveTelemetry.navDistanceMeters = value->value_float.value;
    }
    else if (ch == SCS_TELEMETRY_TRUCK_CHANNEL_navigation_time)
    {
        g_liveTelemetry.navTimeSeconds = value->value_float.value;
    }
    else if (ch == SCS_TELEMETRY_TRUCK_CHANNEL_engine_enabled)
    {
        g_liveTelemetry.engineOn = (value->value_bool.value != 0);
    }
    else if (ch == SCS_TELEMETRY_TRUCK_CHANNEL_electric_enabled)
    {
        g_liveTelemetry.electricOn = (value->value_bool.value != 0);
    }
    else if (ch == SCS_TELEMETRY_TRUCK_CHANNEL_displayed_gear)
    {
        g_liveTelemetry.gear = value->value_s32.value;
    }
    else if (ch == SCS_TELEMETRY_TRUCK_CHANNEL_fuel)
    {
        g_liveTelemetry.fuelPct = value->value_float.value;
    }

    MmiManager::Instance().UpdateTelemetry(g_liveTelemetry);
}

SCSAPI_VOID telemetry_tick(const scs_event_t event, const void* const event_info, scs_context_t context)
{
    // Frame tick event
}


SCSAPI_VOID telemetry_configuration(const scs_event_t event, const void* const event_info, scs_context_t context)
{
    const auto* conf = static_cast<const scs_telemetry_configuration_t*>(event_info);
    if (conf && conf->id && strcmp(conf->id, "truck") == 0)
    {
        mmi::screen_fit::FitReset("New truck configuration received");
    }
}
#pragma comment( linker, "/export:scs_telemetry_init=scs_telemetry_init" )
SCSAPI_RESULT scs_telemetry_init(const scs_u32_t version, const scs_telemetry_init_params_t* const params)
{
    scs_logging::init(params, "[ETS2_MMI] v" + std::string(g_mmi_version));
    scs_log(0, "Starting ETS2 MMI Infotainment Plugin (Material 3 Expressive)...");

    const auto* version_params = reinterpret_cast<const scs_telemetry_init_params_v101_t*>(params);
    version_params->register_for_event(SCS_TELEMETRY_EVENT_frame_start, telemetry_tick, nullptr);
    version_params->register_for_event(SCS_TELEMETRY_EVENT_configuration, telemetry_configuration, nullptr);

    // Register live telemetry channels
    version_params->register_for_channel(SCS_TELEMETRY_TRUCK_CHANNEL_speed, SCS_U32_NIL, SCS_VALUE_TYPE_float, SCS_TELEMETRY_CHANNEL_FLAG_none, telemetry_channel_callback, nullptr);
    version_params->register_for_channel(SCS_TELEMETRY_TRUCK_CHANNEL_navigation_speed_limit, SCS_U32_NIL, SCS_VALUE_TYPE_float, SCS_TELEMETRY_CHANNEL_FLAG_none, telemetry_channel_callback, nullptr);
    version_params->register_for_channel(SCS_TELEMETRY_TRUCK_CHANNEL_navigation_distance, SCS_U32_NIL, SCS_VALUE_TYPE_float, SCS_TELEMETRY_CHANNEL_FLAG_none, telemetry_channel_callback, nullptr);
    version_params->register_for_channel(SCS_TELEMETRY_TRUCK_CHANNEL_navigation_time, SCS_U32_NIL, SCS_VALUE_TYPE_float, SCS_TELEMETRY_CHANNEL_FLAG_none, telemetry_channel_callback, nullptr);
    version_params->register_for_channel(SCS_TELEMETRY_TRUCK_CHANNEL_engine_enabled, SCS_U32_NIL, SCS_VALUE_TYPE_bool, SCS_TELEMETRY_CHANNEL_FLAG_none, telemetry_channel_callback, nullptr);
    version_params->register_for_channel(SCS_TELEMETRY_TRUCK_CHANNEL_electric_enabled, SCS_U32_NIL, SCS_VALUE_TYPE_bool, SCS_TELEMETRY_CHANNEL_FLAG_none, telemetry_channel_callback, nullptr);
    version_params->register_for_channel(SCS_TELEMETRY_TRUCK_CHANNEL_displayed_gear, SCS_U32_NIL, SCS_VALUE_TYPE_s32, SCS_TELEMETRY_CHANNEL_FLAG_none, telemetry_channel_callback, nullptr);
    version_params->register_for_channel(SCS_TELEMETRY_TRUCK_CHANNEL_fuel, SCS_U32_NIL, SCS_VALUE_TYPE_float, SCS_TELEMETRY_CHANNEL_FLAG_none, telemetry_channel_callback, nullptr);

    if (MH_Initialize() != MH_OK) {
        scs_log(0, "Failed to initialize MinHook!");
        return SCS_RESULT_generic_error;
    }

    scs_log(0, "Ensuring screen placeholder assets in Documents folder...");
    mmi::EnsureScreenAssets();

    scs_log(0, "Initializing MMI Subsystem...");
    MmiManager::Instance().Init();

    scs_log(0, "Starting DX11 hooks...");
    dx11::init();

    scs_log(0, "Starting Prism3D memserver & GPSWindow capture hooks...");
    prism::memserver_texture_queue::init();
    SetupOriginalGpsCaptureHook();

    scs_log(0, "Starting DirectInput8 mouse hooks...");
    dinput8::init();

    scs_log(0, "Starting Menu GUI (Ctrl+F8)...");
    Gui::init();

    scs_log(0, "ETS2 MMI Plugin started successfully!");
    return SCS_RESULT_ok;
}

#pragma comment( linker, "/export:scs_telemetry_shutdown=scs_telemetry_shutdown" )
SCSAPI_VOID scs_telemetry_shutdown()
{
    MmiManager::Instance().Shutdown();
    dx11::shutdown();
    dinput8::shutdown();
    win32::shutdown();

    MH_DisableHook(MH_ALL_HOOKS);
    MH_RemoveHook(MH_ALL_HOOKS);
    MH_Uninitialize();

    scs_log(0, "ETS2 MMI Plugin shutdown complete.");
}
