#include "pch.h"
#include "Wnd.h"
#include "resource.h"

#include "Resources/AOBList.h"

namespace Wnd {

	bool FixWindowMode(Rosemary& r) {
		// Window mode is needed to run old client with recent displays
		// or change display settings 59.9 fps to 60.1 fps, 60.1 fps may allow to use full screen mode
		ULONG_PTR uAddress = r.Scan(AOB_Scan_Window_Mode);
		if (uAddress == 0) {
			return false;
		}
		ULONG_PTR Window_Mode = uAddress + 0x03;
		return r.WriteByte(Window_Mode, 0x00);
	}

	void FixMinimizeButton(DWORD& dwStyle) {
		// TMS113-TMS118 don't show the minimize button when using window mode
		dwStyle |= WS_MINIMIZEBOX;
	}

	HICON GetIcon(bool isSmall) {
		HMODULE hModule = nullptr;
		if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
			reinterpret_cast<LPCWSTR>(&GetIcon), &hModule)) {
			return NULL;
		}
		int cx = GetSystemMetrics(isSmall ? SM_CXSMICON : SM_CXICON);
		int cy = GetSystemMetrics(isSmall ? SM_CYSMICON : SM_CYICON);
		return static_cast<HICON>(LoadImageW(hModule, MAKEINTRESOURCEW(IDI_GAME_ICON), IMAGE_ICON, cx, cy, LR_SHARED));
	}

	void SetIcon(HWND hWnd) {
		for (bool isSmall : { false, true }) {
			HICON hIcon = GetIcon(isSmall);
			if (hIcon == NULL) {
				DEBUG(L"Unable to load the window icon");
				continue;
			}
			// Not SendMessage: the client's window procedure doesn't need to see this message
			DefWindowProcA(hWnd, WM_SETICON, isSmall ? ICON_SMALL : ICON_BIG, reinterpret_cast<LPARAM>(hIcon));
		}
	}
}