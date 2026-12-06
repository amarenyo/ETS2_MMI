#include "dinput8.h"

#include <MinHook/MinHook.h>

#include "../scs_logging.h"
using namespace scs_logging;

#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>
#pragma comment(lib, "Dinput8.lib")
#pragma comment(lib, "Dxguid.lib")

static bool mouse_visible = false;
static void* getDeviceDataFunc = nullptr;

typedef BOOL(WINAPI* SetCursorPosT)(int, int);
static SetCursorPosT originalSetCursorPos = nullptr;

static BOOL WINAPI hookSetCursorPos(int x, int y) {
    if (mouse_visible)
        return TRUE; // Stop windows/ETS2 from pinning the mouse position to center

    if (originalSetCursorPos)
        return originalSetCursorPos(x, y);

    return TRUE;
}

typedef HRESULT(__stdcall* GetDeviceDataT)(IDirectInputDevice8*, DWORD, LPDIDEVICEOBJECTDATA, LPDWORD, DWORD);
static GetDeviceDataT originalGetDeviceData = nullptr;

static HRESULT __stdcall hookedGetDeviceData(IDirectInputDevice8* pThis, DWORD cbObjectData, LPDIDEVICEOBJECTDATA rgdod, LPDWORD pdwInOut, DWORD dwFlags) {
    HRESULT result = originalGetDeviceData(pThis, cbObjectData, rgdod, pdwInOut, dwFlags);

    if (SUCCEEDED(result) && mouse_visible && pdwInOut && *pdwInOut > 0 && pThis) {
        // Protect steering wheel / pedals / joysticks: ONLY suppress data for MOUSE devices!
        DIDEVICEINSTANCEW inst{};
        inst.dwSize = sizeof(DIDEVICEINSTANCEW);
        if (SUCCEEDED(pThis->GetDeviceInfo(&inst))) {
            if ((inst.dwDevType & 0xFF) == DI8DEVTYPE_MOUSE) {
                *pdwInOut = 0; // zero mouse movement events so ETS2 camera does not move while menu is open!
            }
        }
    }

    return result;
}

namespace dinput8 {
    bool init() {
        IDirectInput8* pDirectInput = nullptr;
        if (FAILED(DirectInput8Create(GetModuleHandle(NULL), DIRECTINPUT_VERSION, IID_IDirectInput8, (LPVOID*)&pDirectInput, NULL)) || !pDirectInput) {
            scs_log(2, "[dinput8] DirectInput8Create failed");
            return false;
        }

        LPDIRECTINPUTDEVICE8 lpdiMouse = nullptr;
        if (SUCCEEDED(pDirectInput->CreateDevice(GUID_SysMouse, &lpdiMouse, NULL)) && lpdiMouse) {
            void** vtable = *reinterpret_cast<void***>(lpdiMouse);
            getDeviceDataFunc = vtable[10];

            MH_CreateHook(getDeviceDataFunc, reinterpret_cast<LPVOID>(&hookedGetDeviceData), reinterpret_cast<LPVOID*>(&originalGetDeviceData));
            MH_EnableHook(getDeviceDataFunc);
            lpdiMouse->Release();
        }
        pDirectInput->Release();

        // Hook SetCursorPos in user32.dll so ETS2 cannot pin the cursor to the center
        HMODULE user32 = GetModuleHandleW(L"user32.dll");
        if (user32) {
            LPVOID setCursorPosFunc = GetProcAddress(user32, "SetCursorPos");
            if (setCursorPosFunc) {
                MH_CreateHook(setCursorPosFunc, reinterpret_cast<LPVOID>(&hookSetCursorPos), reinterpret_cast<LPVOID*>(&originalSetCursorPos));
                MH_EnableHook(setCursorPosFunc);
            }
        }

        scs_log(0, "[dinput8] Mouse hooks initialized successfully");
        return true;
    }

    void shutdown() {
        if (getDeviceDataFunc) {
            MH_DisableHook(getDeviceDataFunc);
            MH_RemoveHook(getDeviceDataFunc);
            getDeviceDataFunc = nullptr;
        }

        HMODULE user32 = GetModuleHandleW(L"user32.dll");
        if (user32) {
            LPVOID setCursorPosFunc = GetProcAddress(user32, "SetCursorPos");
            if (setCursorPosFunc) {
                MH_DisableHook(setCursorPosFunc);
                MH_RemoveHook(setCursorPosFunc);
            }
        }
    }

    void hide_mouse() {
        mouse_visible = false;
    }
    void show_mouse() {
        mouse_visible = true;
    }
    void set_mouse(bool visible) {
        mouse_visible = visible;
    }
}
