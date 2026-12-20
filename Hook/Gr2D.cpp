#include "pch.h"
#include "Gr2D.h"

#include <unordered_map>

namespace {
	// IWzGr2D object
	const size_t kWidthOffset = 0x20;
	const size_t kHeightOffset = 0x24;
	const size_t kBackBufferWidthOffset = 0x30; // D3DPRESENT_PARAMETERS
	const size_t kBackBufferHeightOffset = 0x34;
	const size_t kWindowedOffset = 0x4C;
	const size_t kDeviceStatusOffset = 0x94;
	const size_t kWindowOffset = 0x98;
	const size_t kFpsModeOffset = 0x240;
	const HRESULT kDeviceNotReset = 0x88760869; // D3DERR_DEVICENOTRESET

	const DWORD kToggleWindowModeRVA = 0x3CC2;
	const DWORD kFitWindowRVA = 0x3D72;
	const DWORD kGetSnapshotRVA = 0x3FD8;
	const VARTYPE kSnapshotType = 0x4013; // VT_BYREF | VT_UI4

	static int nWidth = 800;
	static int nHeight = 600;

	template <typename T>
	T& Field(void* pObject, size_t offset) {
		return *reinterpret_cast<T*>((BYTE*)pObject + offset);
	}

	int Clamp(int value, int low, int high) {
		return value < low ? low : value > high ? high : value;
	}

	// Fullscreen needs a display mode of the same size
	bool HasDisplayMode(int width, int height) {
		DEVMODEW mode = {};
		mode.dmSize = sizeof(mode);
		for (DWORD i = 0; EnumDisplaySettingsW(nullptr, i, &mode); i++) {
			if (mode.dmPelsWidth == (DWORD)width && mode.dmPelsHeight == (DWORD)height) {
				return true;
			}
		}
		return false;
	}

	// The picture always fills the client area, Direct3D stretches it when the sizes are different
	void FitWindow(HWND hWnd, int width, int height) {
		MONITORINFO monitor = { sizeof(monitor) };
		if (!GetMonitorInfoW(MonitorFromWindow(hWnd, MONITOR_DEFAULTTONEAREST), &monitor)) {
			return;
		}
		const DWORD dwExStyle = GetWindowLongW(hWnd, GWL_EXSTYLE);
		DWORD dwStyle = GetWindowLongW(hWnd, GWL_STYLE) & ~(WS_POPUP | WS_MAXIMIZE) | WS_CAPTION | WS_SYSMENU;
		RECT rect = { 0, 0, width, height };
		AdjustWindowRectEx(&rect, dwStyle, FALSE, dwExStyle);
		int w = rect.right - rect.left;
		int h = rect.bottom - rect.top;
		int x;
		int y;
		const RECT& work = monitor.rcWork;
		if (w <= work.right - work.left && h <= work.bottom - work.top) {
			// Keep the center, but the whole window must be visible
			RECT old;
			GetWindowRect(hWnd, &old);
			x = Clamp((old.left + old.right - w) / 2, work.left, work.right - w);
			y = Clamp((old.top + old.bottom - h) / 2, work.top, work.bottom - h);
		}
		else {
			// No room for the frame: a window without it, made smaller if the monitor is still too small
			const RECT& screen = monitor.rcMonitor;
			const int screenWidth = screen.right - screen.left;
			const int screenHeight = screen.bottom - screen.top;
			w = width;
			h = height;
			if (w > screenWidth) {
				h = MulDiv(h, screenWidth, w);
				w = screenWidth;
			}
			if (h > screenHeight) {
				w = MulDiv(w, screenHeight, h);
				h = screenHeight;
			}
			x = screen.left + (screenWidth - w) / 2;
			y = screen.top + (screenHeight - h) / 2;
			dwStyle = dwStyle & ~WS_CAPTION | WS_POPUP;
		}
		SetWindowLongW(hWnd, GWL_STYLE, dwStyle);
		SetWindowPos(hWnd, HWND_NOTOPMOST, x, y, w, h, SWP_NOACTIVATE | SWP_FRAMECHANGED | SWP_SHOWWINDOW);
	}

	// void __thiscall IWzGr2D::ToggleWindowMode(void *this), does nothing without a matching display mode
	static void(__thiscall* _ToggleWindowMode)(void* ecx) = nullptr;

	// void __thiscall IWzGr2D::FitWindow(void *this), called after every device reset
	static void(__thiscall* _FitWindow)(void* ecx) = nullptr;
	void __fastcall FitWindow_Hook(void* ecx, void* edx) {
		HWND hWnd = Field<HWND>(ecx, kWindowOffset);
		if (!Field<BOOL>(ecx, kWindowedOffset) || IsIconic(hWnd)) {
			_FitWindow(ecx);
			return;
		}
		FitWindow(hWnd, Field<int>(ecx, kWidthOffset), Field<int>(ecx, kHeightOffset));
	}

	// HRESULT __stdcall IWzGr2D::GetSnapshot(this, VARIANT vBuffer, int nSize, int x, int y)
	// The original one copies the screen from the window position and reads out of bounds if the
	// window isn't entirely on the screen
	static HRESULT(__stdcall* _GetSnapshot)(void* pThis, VARIANT vBuffer, DWORD nSize, int x, int y) = nullptr;
	HRESULT __stdcall GetSnapshot_Hook(void* pThis, VARIANT vBuffer, DWORD nSize, int x, int y) {
		HWND hWnd = Field<HWND>(pThis, kWindowOffset);
		const int width = Field<int>(pThis, kWidthOffset);
		const int height = Field<int>(pThis, kHeightOffset);
		const DWORD nNeeded = width * height * sizeof(DWORD);
		RECT client;
		if (!Field<BOOL>(pThis, kWindowedOffset) || vBuffer.vt != kSnapshotType || vBuffer.byref == nullptr ||
			nSize < nNeeded || !GetClientRect(hWnd, &client)) {
			return _GetSnapshot(pThis, vBuffer, nSize, x, y);
		}
		POINT origin = { 0, 0 };
		ClientToScreen(hWnd, &origin);

		BITMAPINFO info = {};
		info.bmiHeader.biSize = sizeof(info.bmiHeader);
		info.bmiHeader.biWidth = width;
		info.bmiHeader.biHeight = -height; // Top to bottom
		info.bmiHeader.biPlanes = 1;
		info.bmiHeader.biBitCount = 32;
		info.bmiHeader.biCompression = BI_RGB;

		HRESULT hr = E_FAIL;
		HDC hScreen = GetDC(nullptr);
		HDC hMemory = CreateCompatibleDC(hScreen);
		void* pBits = nullptr;
		HBITMAP hBitmap = CreateDIBSection(hScreen, &info, DIB_RGB_COLORS, &pBits, nullptr, 0);
		if (hMemory != nullptr && hBitmap != nullptr) {
			HGDIOBJ hOld = SelectObject(hMemory, hBitmap);
			SetStretchBltMode(hMemory, HALFTONE);
			SetBrushOrgEx(hMemory, 0, 0, nullptr);
			if (StretchBlt(hMemory, 0, 0, width, height, hScreen, origin.x, origin.y, client.right, client.bottom, SRCCOPY)) {
				GdiFlush();
				const DWORD* pSource = (const DWORD*)pBits;
				DWORD* pDest = (DWORD*)vBuffer.byref;
				for (DWORD i = 0; i < nNeeded / sizeof(DWORD); i++) {
					pDest[i] = pSource[i] | 0xFF000000;
				}
				hr = S_OK;
			}
			SelectObject(hMemory, hOld);
		}
		if (hBitmap != nullptr) {
			DeleteObject(hBitmap);
		}
		if (hMemory != nullptr) {
			DeleteDC(hMemory);
		}
		ReleaseDC(nullptr, hScreen);
		return hr;
	}

#pragma region Layer
	const DWORD kLayerVTableRVA = 0x2D3C8;
	const DWORD kLayerDestructorRVA = 0x6B09;
	const DWORD kLayerAlphaRVA = 0xD848; // In the function that draws a layer, the alpha has just been read
	const DWORD kLayerHiddenDistance = 0x5FD;

	// Layers with an opacity. Never freed, because the client may still use the hooks while this dll is unloaded
	static std::unordered_map<void*, const int*>& layers = *new std::unordered_map<void*, const int*>();
	static DWORD dwLayerVTable = 0;
	static DWORD dwLayerVisible = 0;
	static DWORD dwLayerHidden = 0;

	// void __thiscall IWzGr2DLayer::~IWzGr2DLayer(void *this), called with the second base class
	static void(__thiscall* _Layer__dtor)(void* ecx) = nullptr;
	void __fastcall Layer__dtor_Hook(void* ecx, void* edx) {
		layers.erase((BYTE*)ecx - sizeof(void*));
		_Layer__dtor(ecx);
	}

	// Fading and the alpha of every picture change the same value, so it can only be scaled while drawing
	int __cdecl ScaleLayerAlpha(void* pLayer, int alpha) {
		if (alpha <= 0) {
			return alpha;
		}
		const auto it = layers.find(pLayer);
		if (it == layers.end() || *it->second >= 100) {
			return alpha;
		}
		return (alpha > 0xFF ? 0xFF : alpha) * *it->second / 100;
	}

	// The layer is in ebx, the alpha at [ebp - 28h] and edi is 0. eax, ecx and edx aren't in use
	__declspec(naked) void LayerAlpha_Hook() {
		__asm {
			push dword ptr [ebp - 28h]
			push ebx
			call ScaleLayerAlpha
			add esp, 8
			mov dword ptr [ebp - 28h], eax
			cmp eax, edi
			jle hidden
			jmp dword ptr [dwLayerVisible]
		hidden:
			jmp dword ptr [dwLayerHidden]
		}
	}

	bool WriteJump(BYTE* pCode, void* pTarget, size_t size) {
		DWORD dwProtect;
		if (!VirtualProtect(pCode, size, PAGE_EXECUTE_READWRITE, &dwProtect)) {
			return false;
		}
		memset(pCode, 0x90, size);
		pCode[0] = 0xE9;
		*(DWORD*)(pCode + 1) = (DWORD)pTarget - ((DWORD)pCode + 5);
		VirtualProtect(pCode, size, dwProtect, &dwProtect);
		FlushInstructionCache(GetCurrentProcess(), pCode, size);
		return true;
	}
#pragma endregion

	// The first entry of the vtable is in the dll, whatever its file name is
	BYTE* GetBase(void* pGr2D) {
		HMODULE hModule = nullptr;
		if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
			(LPCWSTR)**(void***)pGr2D, &hModule)) {
			return nullptr;
		}
		return (BYTE*)hModule;
	}

	bool GetScale(HWND hWnd, RECT& client) {
		return GetClientRect(hWnd, &client) && client.right > 0 && client.bottom > 0 &&
			(client.right != nWidth || client.bottom != nHeight);
	}
}

namespace Gr2D {
	bool Hook(void* pGr2D) {
		static bool bHooked = false;
		if (bHooked) {
			return true;
		}
		const BYTE* pBase = GetBase(pGr2D);
		if (pBase == nullptr) {
			return false;
		}
		const BYTE toggleCode[] = { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x5C, 0x53, 0x56, 0x57, 0x8B, 0xD9, 0x6A, 0xF0, 0xFF, 0xB3, 0x98 };
		const BYTE fitCode[] = { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x20, 0x56, 0x57, 0x8B, 0xF1, 0x6A, 0xF0, 0xFF, 0xB6, 0x98, 0x00 };
		const BYTE snapshotCode[] = { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x2C, 0x66, 0x81, 0x7D, 0x0C, 0x13, 0x40 };
		if (memcmp(pBase + kToggleWindowModeRVA, toggleCode, sizeof(toggleCode)) != 0 ||
			memcmp(pBase + kFitWindowRVA, fitCode, sizeof(fitCode)) != 0 ||
			memcmp(pBase + kGetSnapshotRVA, snapshotCode, sizeof(snapshotCode)) != 0) {
			DEBUG(L"Unknown Gr2D_DX8.dll");
			return false;
		}
		SADDR(&_ToggleWindowMode, (ULONG_PTR)pBase + kToggleWindowModeRVA);
		SADDR(&_FitWindow, (ULONG_PTR)pBase + kFitWindowRVA);
		SADDR(&_GetSnapshot, (ULONG_PTR)pBase + kGetSnapshotRVA);
		bHooked = SHOOK(true, &_FitWindow, FitWindow_Hook) && SHOOK(true, &_GetSnapshot, GetSnapshot_Hook);
		return bHooked;
	}

	bool SetScreenSize(void* pGr2D, int width, int height) {
		// Leave fullscreen with the old size, its present parameters are different
		const bool bFullScreen = !Field<BOOL>(pGr2D, kWindowedOffset);
		const int nFpsMode = Field<int>(pGr2D, kFpsModeOffset);
		if (bFullScreen) {
			_ToggleWindowMode(pGr2D);
			if (!Field<BOOL>(pGr2D, kWindowedOffset)) {
				DEBUG(L"Unable to leave fullscreen");
				return false;
			}
		}
		Field<int>(pGr2D, kWidthOffset) = width;
		Field<int>(pGr2D, kHeightOffset) = height;
		Field<int>(pGr2D, kBackBufferWidthOffset) = width;
		Field<int>(pGr2D, kBackBufferHeightOffset) = height;
		if (bFullScreen && HasDisplayMode(width, height)) {
			_ToggleWindowMode(pGr2D);
		}
		Field<int>(pGr2D, kFpsModeOffset) = nFpsMode; // The switch also changes it
		Field<HRESULT>(pGr2D, kDeviceStatusOffset) = kDeviceNotReset;
		nWidth = width;
		nHeight = height;
		return true;
	}

	bool HookLayer(void* pGr2D) {
		static bool bTried = false;
		static bool bHooked = false;
		if (bTried) {
			return bHooked;
		}
		bTried = true;
		BYTE* pBase = GetBase(pGr2D);
		if (pBase == nullptr) {
			return false;
		}
		const BYTE alphaCode[] = { 0x39, 0x7D, 0xD8, 0x0F, 0x8E, 0xFD, 0x05, 0x00, 0x00 }; // cmp [ebp - 28h], edi; jle hidden
		const BYTE destructorCode[] = { 0x56, 0x8B, 0xF1, 0xC7, 0x46, 0xFC }; // The vtable is the next value
		BYTE* pAlpha = pBase + kLayerAlphaRVA;
		BYTE* pDestructor = pBase + kLayerDestructorRVA;
		dwLayerVTable = (DWORD)pBase + kLayerVTableRVA;
		if (memcmp(pAlpha, alphaCode, sizeof(alphaCode)) != 0 || memcmp(pDestructor, destructorCode, sizeof(destructorCode)) != 0 ||
			*(DWORD*)(pDestructor + sizeof(destructorCode)) != dwLayerVTable) {
			DEBUG(L"Unknown Gr2D_DX8.dll");
			return false;
		}
		dwLayerVisible = (DWORD)pAlpha + sizeof(alphaCode);
		dwLayerHidden = dwLayerVisible + kLayerHiddenDistance;
		SADDR(&_Layer__dtor, (ULONG_PTR)pDestructor);
		// Without the destructor a new layer could get the opacity of an old one at the same address
		bHooked = SHOOK(true, &_Layer__dtor, Layer__dtor_Hook) && WriteJump(pAlpha, LayerAlpha_Hook, sizeof(alphaCode));
		return bHooked;
	}

	void SetLayerOpacity(void* pLayer, const int* pPercent) {
		if (*(DWORD*)pLayer == dwLayerVTable) {
			layers[pLayer] = pPercent;
		}
	}

	void WindowToScreen(HWND hWnd, POINT& point) {
		RECT client;
		if (GetScale(hWnd, client)) {
			point.x = MulDiv(point.x, nWidth, client.right);
			point.y = MulDiv(point.y, nHeight, client.bottom);
		}
	}

	void ScreenToWindow(HWND hWnd, POINT& point) {
		RECT client;
		if (GetScale(hWnd, client)) {
			point.x = MulDiv(point.x, client.right, nWidth);
			point.y = MulDiv(point.y, client.bottom, nHeight);
		}
	}
}
