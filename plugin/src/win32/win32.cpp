#include "win32.h"

#include <Windows.h>
#include <ImGui/imgui_impl_win32.h>
#include "../menu/menu.h"

// Forward declare message handler from imgui_impl_win32.cpp
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

static HWND newHwnd{};
static WNDPROC originalWindowProc{};

LRESULT CALLBACK hookedWindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    if (ImGui_ImplWin32_WndProcHandler(hwnd, uMsg, wParam, lParam))
        return TRUE; // handled by ImGui

    if (Gui::IsMenuVisible())
    {
        switch (uMsg)
        {
        case WM_MOUSEMOVE:
        case WM_LBUTTONDOWN:
        case WM_LBUTTONUP:
        case WM_RBUTTONDOWN:
        case WM_RBUTTONUP:
        case WM_MBUTTONDOWN:
        case WM_MBUTTONUP:
        case WM_MOUSEWHEEL:
        case WM_INPUT:
            return TRUE; // Prevent ETS2 from moving the in-game cursor or camera while menu is open
        }
    }

    return CallWindowProc(originalWindowProc, hwnd, uMsg, wParam, lParam);
}

namespace win32 {
	void init(void* hwnd)
	{
		newHwnd = (HWND)hwnd;
		originalWindowProc = (WNDPROC)SetWindowLongPtr(newHwnd, GWLP_WNDPROC, (LONG_PTR)hookedWindowProc);
	}

	void shutdown()
	{
		if (originalWindowProc)
			SetWindowLongPtr(newHwnd, GWLP_WNDPROC, (LONG_PTR)originalWindowProc);
	}
}
