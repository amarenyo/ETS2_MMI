#include <Windows.h>
#include <string_view>
#include <scs_sdk/scssdk_telemetry.h>
#include <scs_sdk/common/scssdk_telemetry_truck_common_channels.h>
#include <scs_sdk/eurotrucks2/scssdk_eut2.h>
#include <scs_sdk/eurotrucks2/scssdk_telemetry_eut2.h>
#include <cstring>
#include <cmath>
#include <atomic>
#include "mmi_telemetry_shared.h"

static HANDLE g_hMapFile = nullptr;
static MmiTelemetryPacket* g_pPacket = nullptr;
static std::atomic<uint64_t> g_sequence{ 0 };

static void InitSharedMemory()
{
    if (g_pPacket) return;

    g_hMapFile = CreateFileMappingA(
        INVALID_HANDLE_VALUE,
        nullptr,
        PAGE_READWRITE,
        0,
        sizeof(MmiTelemetryPacket),
        MMI_SHARED_MEM_NAME);

    if (g_hMapFile)
    {
        g_pPacket = reinterpret_cast<MmiTelemetryPacket*>(
            MapViewOfFile(g_hMapFile, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(MmiTelemetryPacket)));

        if (g_pPacket && g_pPacket->magic != MMI_SHARED_MEM_MAGIC)
        {
            memset(g_pPacket, 0, sizeof(MmiTelemetryPacket));
            g_pPacket->magic = MMI_SHARED_MEM_MAGIC;
            g_pPacket->version = MMI_SHARED_MEM_VERSION;
            g_pPacket->gameConnected = 1;
            g_pPacket->engineOn = 1;
            g_pPacket->electricOn = 1;
            g_pPacket->splitRatio = 0.50f;
            g_pPacket->fuelPct = 100.0f;
            g_pPacket->activeSource = 1; // Ingame Radio default priority
            g_pPacket->layoutMode = 0;
            g_pPacket->reserved_theme = 0;
            strcpy_s(g_pPacket->title, "Euro Truck Simulator 2");
            strcpy_s(g_pPacket->artist, "MMI Infotainment Mirror");
        }
    }
}

static void ShutdownSharedMemory()
{
    if (g_pPacket)
    {
        g_pPacket->gameConnected = 0;
        UnmapViewOfFile(g_pPacket);
        g_pPacket = nullptr;
    }
    if (g_hMapFile)
    {
        CloseHandle(g_hMapFile);
        g_hMapFile = nullptr;
    }
}

// SCS Telemetry Channel Callback
SCSAPI_VOID telemetry_channel_callback(const scs_string_t name, const scs_u32_t index, const scs_value_t *const value, const scs_context_t context)
{
    if (!name || !value || !g_pPacket) return;

    std::string_view ch(name);

    if (ch == SCS_TELEMETRY_TRUCK_CHANNEL_speed)
    {
        float speedMs = value->value_float.value;
        g_pPacket->speedKmh = fabsf(speedMs * 3.6f);
    }
    else if (ch == SCS_TELEMETRY_TRUCK_CHANNEL_navigation_speed_limit)
    {
        float limitMs = value->value_float.value;
        g_pPacket->speedLimitKmh = (limitMs > 0.0f) ? (limitMs * 3.6f) : 0.0f;
    }
    else if (ch == SCS_TELEMETRY_TRUCK_CHANNEL_navigation_distance)
    {
        g_pPacket->navDistanceMeters = value->value_float.value;
    }
    else if (ch == SCS_TELEMETRY_TRUCK_CHANNEL_navigation_time)
    {
        g_pPacket->navTimeSeconds = value->value_float.value;
    }
    else if (ch == SCS_TELEMETRY_TRUCK_CHANNEL_engine_enabled)
    {
        g_pPacket->engineOn = (value->value_bool.value != 0) ? 1 : 0;
    }
    else if (ch == SCS_TELEMETRY_TRUCK_CHANNEL_electric_enabled)
    {
        g_pPacket->electricOn = (value->value_bool.value != 0) ? 1 : 0;
    }
    else if (ch == SCS_TELEMETRY_TRUCK_CHANNEL_displayed_gear)
    {
        g_pPacket->gear = value->value_s32.value;
    }
    else if (ch == SCS_TELEMETRY_TRUCK_CHANNEL_fuel)
    {
        g_pPacket->fuelPct = value->value_float.value;
    }
    else if (ch == SCS_TELEMETRY_TRUCK_CHANNEL_engine_rpm)
    {
        g_pPacket->engineRpm = value->value_float.value;
    }

    g_pPacket->sequence = ++g_sequence;
    g_pPacket->timestampMs = GetTickCount64();
    g_pPacket->gameConnected = 1;
}

SCSAPI_VOID telemetry_frame_start(const scs_event_t event, const void* const event_info, scs_context_t context)
{
    if (g_pPacket)
    {
        g_pPacket->sequence = ++g_sequence;
        g_pPacket->timestampMs = GetTickCount64();
        g_pPacket->gameConnected = 1;
    }
}

#pragma comment( linker, "/export:scs_telemetry_init=scs_telemetry_init" )
SCSAPI_RESULT scs_telemetry_init(const scs_u32_t version, const scs_telemetry_init_params_t* const params)
{
    InitSharedMemory();

    const auto* version_params = reinterpret_cast<const scs_telemetry_init_params_v101_t*>(params);
    version_params->register_for_event(SCS_TELEMETRY_EVENT_frame_start, telemetry_frame_start, nullptr);

    // Register live telemetry channels
    version_params->register_for_channel(SCS_TELEMETRY_TRUCK_CHANNEL_speed, SCS_U32_NIL, SCS_VALUE_TYPE_float, SCS_TELEMETRY_CHANNEL_FLAG_none, telemetry_channel_callback, nullptr);
    version_params->register_for_channel(SCS_TELEMETRY_TRUCK_CHANNEL_navigation_speed_limit, SCS_U32_NIL, SCS_VALUE_TYPE_float, SCS_TELEMETRY_CHANNEL_FLAG_none, telemetry_channel_callback, nullptr);
    version_params->register_for_channel(SCS_TELEMETRY_TRUCK_CHANNEL_navigation_distance, SCS_U32_NIL, SCS_VALUE_TYPE_float, SCS_TELEMETRY_CHANNEL_FLAG_none, telemetry_channel_callback, nullptr);
    version_params->register_for_channel(SCS_TELEMETRY_TRUCK_CHANNEL_navigation_time, SCS_U32_NIL, SCS_VALUE_TYPE_float, SCS_TELEMETRY_CHANNEL_FLAG_none, telemetry_channel_callback, nullptr);
    version_params->register_for_channel(SCS_TELEMETRY_TRUCK_CHANNEL_engine_enabled, SCS_U32_NIL, SCS_VALUE_TYPE_bool, SCS_TELEMETRY_CHANNEL_FLAG_none, telemetry_channel_callback, nullptr);
    version_params->register_for_channel(SCS_TELEMETRY_TRUCK_CHANNEL_electric_enabled, SCS_U32_NIL, SCS_VALUE_TYPE_bool, SCS_TELEMETRY_CHANNEL_FLAG_none, telemetry_channel_callback, nullptr);
    version_params->register_for_channel(SCS_TELEMETRY_TRUCK_CHANNEL_displayed_gear, SCS_U32_NIL, SCS_VALUE_TYPE_s32, SCS_TELEMETRY_CHANNEL_FLAG_none, telemetry_channel_callback, nullptr);
    version_params->register_for_channel(SCS_TELEMETRY_TRUCK_CHANNEL_fuel, SCS_U32_NIL, SCS_VALUE_TYPE_float, SCS_TELEMETRY_CHANNEL_FLAG_none, telemetry_channel_callback, nullptr);
    version_params->register_for_channel(SCS_TELEMETRY_TRUCK_CHANNEL_engine_rpm, SCS_U32_NIL, SCS_VALUE_TYPE_float, SCS_TELEMETRY_CHANNEL_FLAG_none, telemetry_channel_callback, nullptr);

    return SCS_RESULT_ok;
}

#pragma comment( linker, "/export:scs_telemetry_shutdown=scs_telemetry_shutdown" )
SCSAPI_VOID scs_telemetry_shutdown()
{
    ShutdownSharedMemory();
}
