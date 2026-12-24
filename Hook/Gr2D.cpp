#include "pch.h"
#include "Gr2D.h"

#include <unordered_map>
#include <vector>

namespace {
	// IWzGr2D object
	const size_t kWidthOffset = 0x20;
	const size_t kHeightOffset = 0x24;
	const size_t kBackBufferWidthOffset = 0x30; // D3DPRESENT_PARAMETERS
	const size_t kBackBufferHeightOffset = 0x34;
	const size_t kWindowedOffset = 0x4C;
	const size_t kDesktopWidthOffset = 0x7C; // D3DDISPLAYMODE of the desktop
	const size_t kDesktopHeightOffset = 0x80;
	const size_t kDeviceStatusOffset = 0x94;
	const size_t kWindowOffset = 0x98;
	const size_t kFpsModeOffset = 0x240;
	const size_t kCenterXOffset = 0xC4; // The camera, updated in every frame before the layers are drawn
	const size_t kCenterYOffset = 0xC8;
	const HRESULT kDeviceNotReset = 0x88760869; // D3DERR_DEVICENOTRESET

	const DWORD kFindDisplayModeRVA = 0x2DCC;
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

	// The result of FindDisplayMode, the same as the fields of the object from kWidthOffset on
	struct DisplayMode {
		int nWidth;
		int nHeight;
		int nRefreshRate;
		DWORD dwFormat;
		int nBackBufferWidth; // D3DPRESENT_PARAMETERS
		int nBackBufferHeight;
		DWORD others[17];
	};
	static_assert(sizeof(DisplayMode) == 0x5C);

	// int __thiscall IWzGr2D::FindDisplayMode(void *this, DisplayMode *pResult, int nColorDepth, int nWidth, int nHeight, int nRefreshRate)
	// For a window (color depth 0) it also wants a mode of this size with the refresh rate of the desktop. Many monitors have no
	// 800x600 at 144 or 165 Hz, and the client closes itself then. A window doesn't need such a mode, so the one of the desktop is used
	static int(__thiscall* _FindDisplayMode)(void* ecx, DisplayMode* pResult, int nColorDepth, int nWidth, int nHeight, int nRefreshRate) = nullptr;
	int __fastcall FindDisplayMode_Hook(void* ecx, void* edx, DisplayMode* pResult, int nColorDepth, int nWidth, int nHeight, int nRefreshRate) {
		int ret = _FindDisplayMode(ecx, pResult, nColorDepth, nWidth, nHeight, nRefreshRate);
		if (ret == 0 && nColorDepth == 0) {
			ret = _FindDisplayMode(ecx, pResult, nColorDepth, Field<int>(ecx, kDesktopWidthOffset), Field<int>(ecx, kDesktopHeightOffset), nRefreshRate);
			if (ret != 0) {
				pResult->nWidth = pResult->nBackBufferWidth = nWidth;
				pResult->nHeight = pResult->nBackBufferHeight = nHeight;
			}
		}
		return ret;
	}

	// TMS113 void __cdecl PcCreateObject(const wchar_t *sName, IWzGr2D **ppGr2D, IUnknown *pOuter)
	static auto PcCreateObject_Gr2D = reinterpret_cast<void(__cdecl*)(const wchar_t* sName, void** ppGr2D, void* pOuter)>(0x00A17251);
	void __cdecl PcCreateObject_Gr2D_Hook(const wchar_t* sName, void** ppGr2D, void* pOuter) {
		PcCreateObject_Gr2D(sName, ppGr2D, pOuter);
		if (*ppGr2D != nullptr && !Gr2D::HookDisplayMode(*ppGr2D)) {
			DEBUG(L"Unable to hook the search for a display mode");
		}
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
	static std::unordered_map<void*, bool>& scaledLayers = *new std::unordered_map<void*, bool>();
	static DWORD dwLayerVTable = 0;
	static DWORD dwLayerVisible = 0;
	static DWORD dwLayerHidden = 0;

	// void __thiscall IWzGr2DLayer::~IWzGr2DLayer(void *this), called with the second base class
	static void(__thiscall* _Layer__dtor)(void* ecx) = nullptr;
	void __fastcall Layer__dtor_Hook(void* ecx, void* edx) {
		layers.erase((BYTE*)ecx - sizeof(void*));
		scaledLayers.erase((BYTE*)ecx - sizeof(void*));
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

#pragma region Scale
	// In the function that draws a layer. The position, the size of the picture and the clipping are all made from these arguments
	const DWORD kSetVerticesCallRVA = 0xDADC;
	const DWORD kSetVerticesRVA = 0xCDC2;
	const size_t kGetOriginIndex = 0x60 / sizeof(void*); // IWzVector2D
	const size_t kGetOverlayIndex = 0xF8 / sizeof(void*); // IWzGr2DLayer
	const int kMaxOrigins = 32;
	const GUID kIID_IWzVector2D = { 0xF28BD1ED, 0x3DEB, 0x4F92, { 0x9E, 0xEC, 0x10, 0xEF, 0x5A, 0x1C, 0x3F, 0xB4 } };

	static void* pScaledGr2D = nullptr;
	static std::vector<void*>& scaledOrigins = *new std::vector<void*>();
	static int nScale = 1;

	// The same object can have more than one pointer. The caller owns the reference
	IUnknown* GetVector(IUnknown* pUnknown) {
		IUnknown* pVector = nullptr;
		if (pUnknown == nullptr || FAILED(pUnknown->QueryInterface(kIID_IWzVector2D, (void**)&pVector))) {
			return nullptr;
		}
		return pVector;
	}

	IUnknown* GetVectorProperty(IUnknown* pObject, size_t index) {
		typedef HRESULT(__stdcall* Get_t)(IUnknown* pThis, VARIANT* pValue);
		VARIANT value;
		VariantInit(&value);
		IUnknown* pVector = nullptr;
		if (SUCCEEDED((*(Get_t**)pObject)[index](pObject, &value)) && (value.vt == VT_UNKNOWN || value.vt == VT_DISPATCH)) {
			pVector = GetVector(value.punkVal);
		}
		VariantClear(&value);
		return pVector;
	}

	bool IsLayer(void* pObject) {
		return *(DWORD*)pObject == dwLayerVTable;
	}

	bool FindScaledOrigin(IUnknown* pLayer) {
		bool bScaled = false;
		IUnknown* pOrigin = GetVectorProperty(pLayer, kGetOriginIndex);
		for (int i = 0; pOrigin != nullptr && i < kMaxOrigins; i++) {
			bool bFound = false;
			for (void* pScaled : scaledOrigins) {
				bFound |= pScaled == pOrigin;
			}
			// The layer below already knows it
			if (bFound || IsLayer(pOrigin)) {
				bScaled = bFound || Gr2D::IsLayerScaled(pOrigin);
				pOrigin->Release();
				pOrigin = nullptr;
				break;
			}
			IUnknown* pNext = GetVectorProperty(pOrigin, kGetOriginIndex);
			pOrigin->Release();
			pOrigin = pNext;
		}
		if (pOrigin != nullptr) {
			pOrigin->Release();
		}
		if (!bScaled) {
			// Some effects are placed on the screen and only drawn above another layer
			IUnknown* pOverlay = GetVectorProperty(pLayer, kGetOverlayIndex);
			if (pOverlay != nullptr) {
				bScaled = pOverlay != pLayer && IsLayer(pOverlay) && Gr2D::IsLayerScaled(pOverlay);
				pOverlay->Release();
			}
		}
		return bScaled;
	}

	// The texture coordinates are a quarter of a texel too high. That doesn't matter at the original size, but in twice the size
	// every other pixel would be exactly between two texels and get a random one of them. So the vertices move a bit less
	// than half a pixel in the direction of the texture, which keeps the edges. This is right for a scale of 2 and 3
	const size_t kVerticesOffset = 0x74; // Layer, two floats each
	const size_t kRowSizeOffset = 0x7C; // Two for each vertex of a row
	const float kVertexShift = 0.4f;
	float GetShift(float from, float to) {
		return to > from ? kVertexShift : to < from ? -kVertexShift : 0.0f;
	}
	void ShiftVertices(void* pLayer, const int* pCanvasSize) {
		float* pVertices = Field<float*>(pLayer, kVerticesOffset);
		const int nRowSize = Field<int>(pLayer, kRowSizeOffset);
		const int nRows = (pCanvasSize[1] + pCanvasSize[3] - 1) / pCanvasSize[3] + 1;
		if (pVertices == nullptr || nRowSize < 4 || nRows < 2) {
			return;
		}
		const float* pNextRow = pVertices + nRowSize;
		const float x = GetShift(pVertices[0], pVertices[2]) + GetShift(pVertices[0], pNextRow[0]);
		const float y = GetShift(pVertices[1], pVertices[3]) + GetShift(pVertices[1], pNextRow[1]);
		for (int i = 0; i < nRowSize * nRows; i += 2) {
			pVertices[i] += x;
			pVertices[i + 1] += y;
		}
	}

	// int __thiscall IWzGr2DLayer::SetVertices(void *this, int nRotation, int nWidth, int nHeight, RECT *pRect, int *pCanvasSize, int nFlipX)
	// It keeps the last arguments, does nothing if they are the same and returns 1 then. The caller compares its own size with the
	// picture to choose the filter, so a picture which wasn't stretched before is enlarged without a blur
	static int(__thiscall* _Layer__SetVertices)(void* ecx, int nRotation, int nWidth, int nHeight, const RECT* pRect, const int* pCanvasSize, int nFlipX) = nullptr;
	int __fastcall Layer__SetVertices_Hook(void* ecx, void* edx, int nRotation, int nWidth, int nHeight, const RECT* pRect, const int* pCanvasSize, int nFlipX) {
		if (nScale == 1 || !Gr2D::IsLayerScaled(ecx)) {
			return _Layer__SetVertices(ecx, nRotation, nWidth, nHeight, pRect, pCanvasSize, nFlipX);
		}
		// The position is one in the map, the camera decides which part of it is on the screen
		const int x = Field<int>(pScaledGr2D, kCenterXOffset) - Field<int>(pScaledGr2D, kWidthOffset) / 2;
		const int y = Field<int>(pScaledGr2D, kCenterYOffset) - Field<int>(pScaledGr2D, kHeightOffset) / 2;
		const RECT rect = { x + (pRect->left - x) * nScale, y + (pRect->top - y) * nScale,
			x + (pRect->right - x) * nScale, y + (pRect->bottom - y) * nScale };
		const int ret = _Layer__SetVertices(ecx, nRotation, nWidth * nScale, nHeight * nScale, &rect, pCanvasSize, nFlipX * nScale);
		if (ret == 0) {
			ShiftVertices(ecx, pCanvasSize);
		}
		return ret;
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
	bool FixDisplayMode() {
		// CWvsApp::InitializeGr2D, the only place where the object is created. Its next call to the object looks for the display mode
		const DWORD kCreateCall = 0x00A13EE2;
		const DWORD dwOffset = (DWORD)PcCreateObject_Gr2D - (kCreateCall + 5);
		BYTE code[5] = { 0xE8 };
		*(DWORD*)(code + 1) = dwOffset;
		if (memcmp((const void*)kCreateCall, code, sizeof(code)) != 0) {
			return false;
		}
		DWORD dwProtect;
		if (!VirtualProtect((void*)kCreateCall, sizeof(code), PAGE_EXECUTE_READWRITE, &dwProtect)) {
			return false;
		}
		*(DWORD*)(kCreateCall + 1) = (DWORD)PcCreateObject_Gr2D_Hook - (kCreateCall + 5);
		VirtualProtect((void*)kCreateCall, sizeof(code), dwProtect, &dwProtect);
		FlushInstructionCache(GetCurrentProcess(), (const void*)kCreateCall, sizeof(code));
		return true;
	}

	bool HookDisplayMode(void* pGr2D) {
		static bool bHooked = false;
		if (bHooked) {
			return true;
		}
		const BYTE* pBase = GetBase(pGr2D);
		if (pBase == nullptr) {
			return false;
		}
		// After mov eax, imm32, whose value depends on the address of the dll
		const BYTE findCode[] = { 0xE8, 0x5A, 0x70, 0x02, 0x00, 0x83, 0xEC, 0x68, 0x53, 0x57, 0x8B, 0xD9, 0x33, 0xFF, 0x39, 0x7B, 0x1C };
		if (pBase[kFindDisplayModeRVA] != 0xB8 || memcmp(pBase + kFindDisplayModeRVA + 5, findCode, sizeof(findCode)) != 0) {
			DEBUG(L"Unknown Gr2D_DX8.dll");
			return false;
		}
		SADDR(&_FindDisplayMode, (ULONG_PTR)pBase + kFindDisplayModeRVA);
		bHooked = SHOOK(true, &_FindDisplayMode, FindDisplayMode_Hook);
		return bHooked;
	}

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

	bool HookScale(void* pGr2D) {
		static bool bTried = false;
		static bool bHooked = false;
		if (bTried) {
			return bHooked;
		}
		bTried = true;
		if (!HookLayer(pGr2D)) {
			return false;
		}
		BYTE* pBase = GetBase(pGr2D);
		BYTE* pCall = pBase + kSetVerticesCallRVA;
		pScaledGr2D = pGr2D;
		BYTE* pSetVertices = pBase + kSetVerticesRVA;
		const BYTE functionCode[] = { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x5C, 0x53, 0x56, 0x8B, 0xD9, 0x33, 0xF6 };
		if (memcmp(pSetVertices, functionCode, sizeof(functionCode)) != 0 || pCall[0] != 0xE8 ||
			*(DWORD*)(pCall + 1) != (DWORD)pSetVertices - ((DWORD)pCall + 5)) {
			DEBUG(L"Unknown Gr2D_DX8.dll");
			return false;
		}
		SADDR(&_Layer__SetVertices, (ULONG_PTR)pSetVertices);
		DWORD dwProtect;
		if (!VirtualProtect(pCall, 5, PAGE_EXECUTE_READWRITE, &dwProtect)) {
			return false;
		}
		*(DWORD*)(pCall + 1) = (DWORD)Layer__SetVertices_Hook - ((DWORD)pCall + 5);
		VirtualProtect(pCall, 5, dwProtect, &dwProtect);
		FlushInstructionCache(GetCurrentProcess(), pCall, 5);
		bHooked = true;
		return true;
	}

	void SetScale(int nNewScale) {
		nScale = nNewScale;
	}

	void AddScaledOrigin(void* pVector) {
		IUnknown* pUnknown = GetVector((IUnknown*)pVector);
		if (pUnknown != nullptr) {
			scaledOrigins.push_back(pUnknown);
			pUnknown->Release();
		}
	}

	void SetLayerScaled(void* pLayer, bool bScaled) {
		// Before the hook is installed nothing would remove the layer from the list
		if (dwLayerVTable != 0 && pLayer != nullptr && IsLayer(pLayer)) {
			scaledLayers[pLayer] = bScaled;
		}
	}

	bool IsLayerScaled(void* pLayer) {
		if (dwLayerVTable == 0 || pLayer == nullptr || !IsLayer(pLayer)) {
			return false;
		}
		const auto it = scaledLayers.find(pLayer);
		if (it != scaledLayers.end()) {
			return it->second;
		}
		const bool bScaled = FindScaledOrigin((IUnknown*)pLayer);
		scaledLayers[pLayer] = bScaled;
		return bScaled;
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
