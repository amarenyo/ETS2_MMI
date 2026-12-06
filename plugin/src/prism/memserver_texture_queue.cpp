#include "memserver_texture_queue.h"
#include "../bmem.h"
#include "../scs_logging.h"
#include "../config/mmi_config.h"
#include <atomic>
#include <intrin.h>

using namespace scs_logging;

namespace {

// 1. Texture Resource Manager Load/Find Hook
// In ETS2 1.62, the engine checks its resident cache before queuing any texture loads.
// If /vehicle/truck/share/gps.tobj is already resident/cached, it never reaches the queue.
// By hooking this "find or load" function, we swap the path at lookup time, forcing the engine
// to look up and load our custom MMI placeholder (/home/ETS_MMI/gps.tobj) instead!
const char* kLoadSignature =
    "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 41 54 41 55 41 56 41 57 48 81 EC ?? ?? ?? ?? F6 84 24 ?? ?? ?? ?? 01 4D 8B E9 49 8B D8";

using LoadFn = void*(__fastcall*)(void*, void*, const char**, void*, uint64_t);
static LoadFn g_origLoad = nullptr;
static std::atomic<int> g_loadRedirects{0};

static bool IsDashboardGpsTexture(const char* p)
{
    if (!p) return false;
    // Exactly match the truck cabin dashboard screen texture (do NOT match minimap flag/UI icons)
    if (strcmp(p, "/vehicle/truck/share/gps.tobj") == 0) return true;
    if (!g_mmi_config.original_texture.empty() && strcmp(p, g_mmi_config.original_texture.c_str()) == 0) return true;
    return false;
}

void* __fastcall HookLoad(void* self, void* out, const char** path, void* opts, uint64_t flags)
{
    const char* saved = nullptr;
    bool swapped = false;
    if (path)
    {
        __try
        {
            const char* p = *path;
            if (p)
            {
                if (IsDashboardGpsTexture(p))
                {
                    saved = p;
                    *path = g_mmi_config.override_texture.c_str(); // "/home/ETS_MMI/gps.tobj"
                    swapped = true;
                }
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            swapped = false;
        }
    }

    void* result = g_origLoad(self, out, path, opts, flags);

    if (swapped)
    {
        __try
        {
            *path = saved;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
        int n = g_loadRedirects.fetch_add(1) + 1;
        if (n <= 10)
        {
            scs_log(0, "[prism::engine_hooks] Redirected texture lookup for '%s' to '%s' (total %d)",
                    saved, g_mmi_config.override_texture.c_str(), n);
        }
    }

    return result;
}

// 2. Pending Texture Load Queue Hook (fallback for uncached loads)
// Processes the queue of pending texture loads:
// Layout of queue object (self): +0x170 first node, +0x180 end marker, +0x190 spin lock.
// Layout of list node: +0x00 next, +0x10 request. Request: +0x40 char* path, +0x48 int length.
const char* kQueueSignature = "48 8D 68 ?? 48 81 EC ?? ?? ?? ?? 48 8B F9 4C";

typedef char(__fastcall* memserver_texture_queue_processor_t)(uint8_t* memserver);
static memserver_texture_queue_processor_t original_memserver_texture_queue_processor{};
static std::atomic<int> g_queueRedirects{0};

char memserver_texture_queue_processor(uint8_t* memserver)
{
    if (memserver)
    {
        volatile char* lock = reinterpret_cast<volatile char*>(memserver + 0x190);
        bool locked = false;
        __try
        {
            while (_InterlockedExchange8(const_cast<char*>(lock), 1) != 0)
            {
                while (*lock) _mm_pause();
            }
            locked = true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            locked = false;
        }

        if (locked)
        {
            __try
            {
                uint8_t* end = memserver + 0x180;
                uint8_t* node = *reinterpret_cast<uint8_t**>(memserver + 0x170);
                for (int guard = 0; node && node != end && guard < 4096; ++guard, node = *reinterpret_cast<uint8_t**>(node))
                {
                    uint8_t* request = *reinterpret_cast<uint8_t**>(node + 0x10);
                    if (!request) continue;
                    char* path = *reinterpret_cast<char**>(request + 0x40);
                    if (!path) continue;

                    if (IsDashboardGpsTexture(path))
                    {
                        const std::string& overridePath = g_mmi_config.override_texture; // "/home/ETS_MMI/gps.tobj"
                        memcpy(path, overridePath.c_str(), overridePath.size() + 1);
                        *reinterpret_cast<int*>(request + 0x48) = static_cast<int>(overridePath.size());

                        int total = g_queueRedirects.fetch_add(1) + 1;
                        if (total <= 10)
                        {
                            scs_log(0, "[prism::engine_hooks] Queued texture request rewritten to '%s' (total %d)",
                                    overridePath.c_str(), total);
                        }
                    }
                }
            }
            __except (EXCEPTION_EXECUTE_HANDLER)
            {
            }
            _InterlockedExchange8(const_cast<char*>(lock), 0);
        }
    }

    return original_memserver_texture_queue_processor(memserver);
}

} // namespace

namespace prism::memserver_texture_queue {
    bool init() {
        // 1. Hook Resource Manager Texture Find/Load (catches cached & uncached lookups in ETS2 1.62)
        uintptr_t loadAddress = bmem::patternScan(kLoadSignature);
        if (loadAddress)
        {
            MH_STATUS st = MH_CreateHook(
                (LPVOID)loadAddress,
                &HookLoad,
                reinterpret_cast<void**>(&g_origLoad)
            );
            if (st == MH_OK)
            {
                st = MH_EnableHook((LPVOID)loadAddress);
                if (st == MH_OK)
                {
                    scs_log(0, "[prism::engine_hooks] Hooked resource manager texture lookup at 0x%p", (void*)loadAddress);
                }
                else
                {
                    scs_log(0, "[prism::engine_hooks] ERROR: MH_EnableHook for lookup failed: %d", st);
                }
            }
            else
            {
                scs_log(0, "[prism::engine_hooks] ERROR: MH_CreateHook for lookup failed: %d", st);
            }
        }
        else
        {
            scs_log(0, "[prism::engine_hooks] WARNING: Texture lookup pattern scan failed!");
        }

        // 2. Hook Pending Texture Queue Processor (fallback for uncached loads)
        uintptr_t queueScan = bmem::patternScan(kQueueSignature);
        if (queueScan)
        {
            uint64_t queueAddress = queueScan - 19;
            MH_STATUS status = MH_CreateHook(
                (LPVOID)queueAddress,
                &memserver_texture_queue_processor,
                reinterpret_cast<void**>(&original_memserver_texture_queue_processor)
            );
            if (status == MH_OK)
            {
                status = MH_EnableHook((LPVOID)queueAddress);
                if (status == MH_OK)
                {
                    scs_log(0, "[prism::engine_hooks] Hooked pending texture queue processor at 0x%p", (void*)queueAddress);
                }
            }
        }

        return true;
    }
}
