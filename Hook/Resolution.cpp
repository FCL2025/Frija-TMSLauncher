#include "pch.h"
#include "Gr2D.h"
#include "QuickSlot.h"
#include "Resolution.h"
#include "UiScale.h"

#include "Resources/Config.h"
#include "Resources/ResolutionTable.h"

#include <windowsx.h>

namespace {
	struct ScreenSize {
		const char* name;
		int width;
		int height;
		int scale; // Of the status bar, a whole number so that the pictures stay sharp. The height divided by it must be at least 600
	};

	// The server sends map objects up to the diagonal of the largest one, see MapConstants.java of Frija-v113
	const ScreenSize kScreenSizes[] = {
		{ "800*600", 800, 600, 1 },
		{ "1024*720", 1024, 720, 1 },
		{ "1280*768", 1280, 768, 1 },
		{ "1600*900", 1600, 900, 1 },
		{ "1920*1080 (FHD)", 1920, 1080, 1 },
		{ "2560*1440 (2K)", 2560, 1440, 2 },
		{ "3840*2160 (4K)", 3840, 2160, 2 },
	};
	const int kDefaultIndex = 0;

	// Saved next to the other options of the client, the value is the width
	const char* const kRegistryName = "soScreenWidth";
	const size_t kConfigKeyOffset = 0x114; // TMS113 CConfig

	// TMS113 singletons
	void*& gGr2D = *reinterpret_cast<void**>(0x00BF66FC);
	void*& gWndMan = *reinterpret_cast<void**>(0x00BF194C);
	void*& gInputSystem = *reinterpret_cast<void**>(0x00BF1AAC);
	void*& gConfig = *reinterpret_cast<void**>(0x00BF16EC);
	void*& gStage = *reinterpret_cast<void**>(0x00BF34EC);
	void*& gWvsContext = *reinterpret_cast<void**>(0x00BED280);
	void*& gStatusBar = *reinterpret_cast<void**>(0x00BF1948);
	void*& gGameMenu = *reinterpret_cast<void**>(0x00BF6140);
	void*& gShortCutMenu = *reinterpret_cast<void**>(0x00BF6144);
	void*& gScreenMsg = *reinterpret_cast<void**>(0x00BF3310);
	void*& gSlideNotice = *reinterpret_cast<void**>(0x00BF5FF0);
	void*& gStateWindow = *reinterpret_cast<void**>(0x00BF1C44);
	// The center of a dialog position, the only reader is at 0x00805A81
	int& gDialogCenterX = *reinterpret_cast<int*>(0x00BE5230);
	// The center of the NPC dialog (CUtilDlgEx). The client writes it when one is closed, so the next one
	// opens where the player has dragged it
	int& gNpcDialogCenterX = *reinterpret_cast<int*>(0x00BE7398);
	int& gNpcDialogCenterY = *reinterpret_cast<int*>(0x00BE739C);

	// TMS113 CWnd
	const size_t kWndLayerOffset = 0x18;
	const size_t kWndWidthOffset = 0x1C;
	const size_t kWndHeightOffset = 0x20;
	// TMS113 CWndMan
	const size_t kOrgWindowOffset = 0xD4;
	const size_t kWindowHandleOffset = 0xA4;
	// TMS113 ZList<CWnd *> of every window, the last one is on top
	const DWORD kWindowListTail = 0x00BF6830;
	const size_t kNodeSize = 0x10;
	const size_t kNodePrevOffset = 0x08;
	// TMS113 CWvsContext
	const size_t kTemporaryStatViewOffset = 0x2D74;
	const size_t kStateIconOffsets[] = { 0x2F24, 0x2F28 };
	// TMS113 CConfig, the saved position of windows
	const size_t kSavedXOffset = 0x120;
	const size_t kSavedYOffset = 0x1A8;
	const int kSavedCount = 34;
	// TMS113 CInputSystem
	const size_t kMouseDeviceOffset = 0x0C; // Only in fullscreen
	const size_t kCursorXOffset = 0x938;
	const size_t kCursorYOffset = 0x93C;
	// TMS113 CMapLoadable
	const size_t kPropFieldOffset = 0x30;

	// TMS113 CStage, the message handler has the run time type
	const size_t kMsgHandlerOffset = 0x04;
	const size_t kIsKindOfIndex = 0x48 / sizeof(void*);
	const DWORD kInterStageRTTI = 0x00BF2FB4;
	const DWORD kFieldRTTI = 0x00BF2EA4;
	const DWORD kLimitedViewVTable = 0x00B1842C;

	static int nIndex = kDefaultIndex; // Chosen
	static const ScreenSize* pCurrent = &kScreenSizes[0]; // In use
	static const ScreenSize* pField = nullptr; // The last one in a map, the windows are placed for it
	static int nFieldScale = 1;
	static bool bLoaded = false;
	static bool bPending = false;
	static int nScale = 1; // In use

	ScreenSize GetUiSize(const ScreenSize& size, int scale) {
		return { size.name, size.width / scale, size.height / scale, 1 };
	}

	// The area for windows
	ScreenSize GetWindowArea(const ScreenSize& size, int scale) {
		return GetUiSize(size, Config::IsScaleWindows ? scale : 1);
	}

	template <typename T>
	T& Field(void* pObject, size_t offset) {
		return *reinterpret_cast<T*>((BYTE*)pObject + offset);
	}

	bool IsKindOf(void* pStage, DWORD dwRTTI) {
		void* pHandler = (BYTE*)pStage + kMsgHandlerOffset;
		typedef int(__thiscall* IsKindOf_t)(void* ecx, DWORD dwRTTI);
		return (*(IsKindOf_t**)pHandler)[kIsKindOfIndex](pHandler, dwRTTI) != 0;
	}

#pragma region Code
	static double dCenterX = 400.0;
	static double dCenterY = 300.0;
	static int nHoleY = 110;

	// Values of windows and layers that are as large as the status bar: notices that rise above it, the two menus of
	// its buttons, the messages at the lower right and the flashes of HP and MP
	const DWORD kUiValues[][2] = {
		{ 0x00531A6F, 0x005331EB },
		{ 0x0085664D, 0x00856F23 },
		{ 0x008B13DB, 0x008B17A5 },
		{ 0x008EFA15, 0x008EFCB6 },
	};
	// Values that belong to the map or the whole screen: fades, limited view, mouse cursor, weather, camera and
	// screenshots. Everything else is placed on the origin of the windows
	const DWORD kMapValues[][2] = {
		{ 0x00437647, 0x00437782 },
		{ 0x0057DB4C, 0x0057E4D8 },
		{ 0x005CEE56, 0x005CFB90 },
		{ 0x0066F214, 0x00670F21 },
		{ 0x0074E132, 0x0074E245 },
	};
	// The limits of tooltips and of the IME window of a text box, only while one that belongs to them is placed
	const DWORD kUiLimits[][2] = {
		{ 0x004D9453, 0x004D9469 },
		{ 0x008FF888, 0x008FFEB9 },
		{ 0x009076C7, 0x009076DA },
	};
	// The lowest position of the camera. A larger status bar would hide a player at the bottom of the map
	const DWORD kCameraBottom = 0x00670F21;
	const int kBarHeight = 71;

	template <size_t N>
	bool IsInRange(DWORD address, const DWORD(&ranges)[N][2]) {
		for (const DWORD(&range)[2] : ranges) {
			if (address >= range[0] && address <= range[1]) {
				return true;
			}
		}
		return false;
	}

	int GetScreenValue(const ScreenValue& value, int width, int height) {
		return (value.w * width + value.h * height) / 2 + value.offset + value.area * width * height;
	}

	// Every value is compared first, so another client version is never changed
	bool CheckScreenValues() {
		for (const ScreenValue& value : kScreenValues) {
			__try {
				if (*(const int*)value.address != value.old) {
					return false;
				}
			}
			__except (EXCEPTION_EXECUTE_HANDLER) {
				return false;
			}
		}
		return gDialogCenterX == 400 && gNpcDialogCenterX == 400 && gNpcDialogCenterY == 300;
	}

	bool UnprotectScreenValues() {
		const DWORD kPageSize = 0x1000;
		DWORD dwLastPage = 0;
		for (const ScreenValue& value : kScreenValues) {
			// A value can be on two pages
			for (DWORD address : { value.address, value.address + (DWORD)sizeof(int) - 1 }) {
				DWORD dwPage = address / kPageSize * kPageSize;
				if (dwPage == dwLastPage) {
					continue;
				}
				DWORD dwProtect;
				if (!VirtualProtect((void*)dwPage, kPageSize, PAGE_EXECUTE_READWRITE, &dwProtect)) {
					return false;
				}
				dwLastPage = dwPage;
			}
		}
		return true;
	}

	bool WriteCode(DWORD address, DWORD value) {
		DWORD dwProtect;
		if (!VirtualProtect((void*)address, sizeof(value), PAGE_EXECUTE_READWRITE, &dwProtect)) {
			return false;
		}
		*(DWORD*)address = value;
		return VirtualProtect((void*)address, sizeof(value), dwProtect, &dwProtect) != FALSE;
	}

	void WriteScreenValues(int width, int height) {
		// Another patch on the same page may have restored its protection
		UnprotectScreenValues();
		for (const ScreenValue& value : kScreenValues) {
			const bool bUi = Config::IsScaleWindows ? !IsInRange(value.address, kMapValues) : IsInRange(value.address, kUiValues);
			const int scale = bUi ? nScale : 1;
			*(int*)value.address = GetScreenValue(value, width / scale, height / scale);
		}
		*(int*)kCameraBottom -= kBarHeight * (nScale - 1);
		FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
		const ScreenSize area = GetWindowArea(*pCurrent, nScale);
		gDialogCenterX = area.width / 2;
		gNpcDialogCenterX = area.width / 2;
		gNpcDialogCenterY = area.height / 2;
		dCenterX = width / 2.0;
		dCenterY = height / 2.0;
		nHoleY = height / 2 - 190;
	}

	// Weather reads its position from double constants which other code also uses
	const DWORD kWeatherCenterX[] = { 0x0066F341, 0x0066F3B2 }; // fadd qword ptr [400.0]
	const DWORD kWeatherCenterY[] = { 0x0066F362 }; // fadd qword ptr [300.0]

	bool PatchFadd(DWORD address, double& value) {
		if (*(const WORD*)address != 0x05DC || **(const double**)(address + 2) != value) {
			return false;
		}
		return WriteCode(address + 2, (DWORD)&value);
	}

	// The light hole of CField_LimitedView, its y is a byte in the code and doesn't fit
	static DWORD dwHoleReturn1 = 0x0057E1FE;
	static DWORD dwHoleReturn2 = 0x0057E390;
	static DWORD dwHoleReturn3 = 0x0057E4D7;
	__declspec(naked) void LimitedViewHole1() {
		__asm {
			add ecx, nHoleY
			mov dword ptr [ebp - 0x28], edx
			mov edx, dword ptr [eax]
			jmp dword ptr [dwHoleReturn1]
		}
	}
	__declspec(naked) void LimitedViewHole2() {
		__asm {
			add eax, nHoleY
			push eax
			mov eax, dword ptr [ebp - 0x3C]
			jmp dword ptr [dwHoleReturn2]
		}
	}
	__declspec(naked) void LimitedViewHole3() {
		__asm {
			add eax, nHoleY
			push edi
			push eax
			mov eax, dword ptr [ebp - 0x3C]
			jmp dword ptr [dwHoleReturn3]
		}
	}

	bool PatchJump(DWORD address, const BYTE* pOld, size_t size, void* pTarget) {
		if (memcmp((const void*)address, pOld, size) != 0) {
			return false;
		}
		DWORD dwProtect;
		if (!VirtualProtect((void*)address, size, PAGE_EXECUTE_READWRITE, &dwProtect)) {
			return false;
		}
		memset((void*)address, 0x90, size);
		*(BYTE*)address = 0xE9;
		*(DWORD*)(address + 1) = (DWORD)pTarget - (address + 5);
		VirtualProtect((void*)address, size, dwProtect, &dwProtect);
		return true;
	}

	bool PatchSpecialFields() {
		for (DWORD address : kWeatherCenterX) {
			if (!PatchFadd(address, dCenterX)) {
				return false;
			}
		}
		for (DWORD address : kWeatherCenterY) {
			if (!PatchFadd(address, dCenterY)) {
				return false;
			}
		}
		const BYTE hole1[] = { 0x83, 0xC1, 0x6E, 0x89, 0x55, 0xD8, 0x8B, 0x10 };
		const BYTE hole2[] = { 0x83, 0xC0, 0x6E, 0x50, 0x8B, 0x45, 0xC4 };
		const BYTE hole3[] = { 0x83, 0xC0, 0x6E, 0x57, 0x50, 0x8B, 0x45, 0xC4 };
		return PatchJump(0x0057E1F6, hole1, sizeof(hole1), LimitedViewHole1) &&
			PatchJump(0x0057E389, hole2, sizeof(hole2), LimitedViewHole2) &&
			PatchJump(0x0057E4CF, hole3, sizeof(hole3), LimitedViewHole3);
	}
#pragma endregion

#pragma region Relocate
	// TMS113 IWzVector2D, a layer is one too
	namespace Vector {
		const size_t kPutOriginIndex = 0x64 / sizeof(void*);
		const size_t kGetRelXIndex = 0x68 / sizeof(void*);
		const size_t kGetRelYIndex = 0x70 / sizeof(void*);
		const size_t kRelMoveIndex = 0x90 / sizeof(void*);

		template <typename T>
		T Method(void* pVector, size_t index) {
			return reinterpret_cast<T>((*(void***)pVector)[index]);
		}

		void RelMove(void* pVector, int x, int y) {
			VARIANT vMissing;
			vMissing.vt = VT_ERROR;
			vMissing.scode = DISP_E_PARAMNOTFOUND;
			Method<HRESULT(__stdcall*)(void*, int, int, VARIANT, VARIANT)>(pVector, kRelMoveIndex)(pVector, x, y, vMissing, vMissing);
		}

		bool GetRelPos(void* pVector, int& x, int& y) {
			typedef HRESULT(__stdcall* Get_t)(void* pThis, int* pValue);
			return SUCCEEDED(Method<Get_t>(pVector, kGetRelXIndex)(pVector, &x)) &&
				SUCCEEDED(Method<Get_t>(pVector, kGetRelYIndex)(pVector, &y));
		}

		void SetOrigin(void* pVector, void* pOrigin) {
			int x = 0;
			int y = 0;
			if (!GetRelPos(pVector, x, y)) {
				return;
			}
			VARIANT vOrigin;
			vOrigin.vt = VT_UNKNOWN;
			vOrigin.punkVal = (IUnknown*)pOrigin;
			Method<HRESULT(__stdcall*)(void*, VARIANT)>(pVector, kPutOriginIndex)(pVector, vOrigin);
			RelMove(pVector, x, y);
		}
	}

	// The status bar is one 800x600 block at the bottom center. Its layers hang on this vector instead of
	// the window origin, so the positions inside the block never change. Kept for the whole session
	static void* pBarOrigin = nullptr;
	const size_t kStatusBarLayerOffsets[] = { kWndLayerOffset, 0x818, 0x81C, 0x820, 0x824, 0x918, 0x924, 0x92C, 0x930, 0x934 };
	static auto PcCreateObject_Vector2D = reinterpret_cast<void(__cdecl*)(const wchar_t* sName, void** ppVector, void* pOuter)>(0x00448DE9);
	// TMS113 IWzGr2D::Getcenter, adds a reference
	static auto IWzGr2D__Getcenter = reinterpret_cast<void** (__thiscall*)(void* ecx, void** ppCenter)>(0x004379AC);

	// The block is placed in the UI size, but the origin is the center of the screen
	void ResetBarOrigin() {
		if (pBarOrigin != nullptr) {
			const ScreenSize ui = GetUiSize(*pCurrent, nScale);
			Vector::RelMove(pBarOrigin, (ui.width - kScreenSizes[0].width - pCurrent->width) / 2,
				ui.height - kScreenSizes[0].height - pCurrent->height / 2);
		}
	}

	// A vector that hangs on the center of the screen
	void* CreateOrigin() {
		void* pCenter = nullptr;
		void* pVector = nullptr;
		IWzGr2D__Getcenter(gGr2D, &pCenter);
		PcCreateObject_Vector2D(L"Shape2D#Vector2D", &pVector, nullptr);
		if (pCenter == nullptr || pVector == nullptr) {
			return nullptr;
		}
		Vector::SetOrigin(pVector, pCenter);
		((IUnknown*)pCenter)->Release();
		return pVector;
	}

	// The buff icons hang on the center of the screen, which also is the camera. Windows and icons are larger, the camera
	// isn't, so the icons get their own center. The weather is the opposite: it belongs to the map, but hangs on the
	// origin of the windows. Both are kept for the whole session
	static void* pUiCenter = nullptr;
	static void* pScreenOrigin = nullptr;

	void ResetOrigins() {
		if (pUiCenter != nullptr && pScreenOrigin != nullptr) {
			const ScreenSize area = GetWindowArea(*pCurrent, nScale);
			Vector::RelMove(pUiCenter, (area.width - pCurrent->width) / 2, (area.height - pCurrent->height) / 2);
			Vector::RelMove(pScreenOrigin, -pCurrent->width / 2, -pCurrent->height / 2);
		}
	}

	void CreateOrigins() {
		void* pOrgWindow = gWndMan == nullptr ? nullptr : Field<void*>(gWndMan, kOrgWindowOffset);
		if (pUiCenter != nullptr || pOrgWindow == nullptr) {
			return;
		}
		pUiCenter = CreateOrigin();
		pScreenOrigin = CreateOrigin();
		ResetOrigins();
		if (Config::IsScaleWindows) {
			((IUnknown*)pOrgWindow)->AddRef(); // It is compared by its address, so it must never be freed
			Gr2D::AddScaledOrigin(pOrgWindow);
			Gr2D::AddScaledOrigin(pUiCenter);
		}
	}

	void** GetOrigin(void* pVector, void** ppResult) {
		((IUnknown*)pVector)->AddRef();
		*ppResult = pVector;
		return ppResult;
	}

	// TMS113 the getter of CWndMan for the origin of the windows, adds a reference
	static auto CWndMan__GetOrgWindow = reinterpret_cast<void** (__thiscall*)(void* ecx, void** ppOrgWindow)>(0x0048E3BD);
	void** __fastcall GetBuffOrigin(void* ecx, void* edx, void** ppResult) {
		return pUiCenter != nullptr ? GetOrigin(pUiCenter, ppResult) : IWzGr2D__Getcenter(ecx, ppResult);
	}
	void** __fastcall GetWeatherOrigin(void* ecx, void* edx, void** ppResult) {
		return pScreenOrigin != nullptr ? GetOrigin(pScreenOrigin, ppResult) : CWndMan__GetOrgWindow(ecx, ppResult);
	}

	bool RedirectCall(DWORD address, void* pOld, void* pNew) {
		if (*(const BYTE*)address != 0xE8 || *(const DWORD*)(address + 1) != (DWORD)pOld - (address + 5)) {
			return false;
		}
		return WriteCode(address + 1, (DWORD)pNew - (address + 5));
	}

	bool RedirectOrigins() {
		return RedirectCall(0x007B7BED, IWzGr2D__Getcenter, GetBuffOrigin) && RedirectCall(0x007B7E98, IWzGr2D__Getcenter, GetBuffOrigin) &&
			RedirectCall(0x00670074, CWndMan__GetOrgWindow, GetWeatherOrigin) && RedirectCall(0x006701C4, CWndMan__GetOrgWindow, GetWeatherOrigin);
	}

	void AttachStatusBar(void* pStatusBar) {
		if (pBarOrigin == nullptr) {
			pBarOrigin = CreateOrigin();
			if (pBarOrigin == nullptr) {
				return;
			}
			ResetBarOrigin();
			Gr2D::AddScaledOrigin(pBarOrigin);
		}
		for (size_t offset : kStatusBarLayerOffsets) {
			void* pLayer = Field<void*>(pStatusBar, offset);
			if (pLayer != nullptr) {
				Vector::SetOrigin(pLayer, pBarOrigin);
				Gr2D::SetLayerScaled(pLayer, true); // The client may have looked for a window before the origin was set
			}
		}
	}

	// TMS113 CUIStatusBar::CUIStatusBar
	static void* (__thiscall* _CUIStatusBar__ctor)(void* ecx) = nullptr;
	void* __fastcall CUIStatusBar__ctor_Hook(void* ecx, void* edx) {
		void* pStatusBar = _CUIStatusBar__ctor(ecx);
		AttachStatusBar(pStatusBar);
		QuickSlot::AdjustPosition(pStatusBar);
		return pStatusBar;
	}

	// Windows with a position in one byte of the code, or which are a picture of the 800x600 screen
	struct FixedWindow {
		int left; // -1 if it is already in the table of screen values
		int top;
		int width;
		int height;
	};
	const FixedWindow kFixedWindows[] = {
		{ 0, 0, 800, 600 }, // Aran skill guide
		{ 12, 100, 775, 425 },
		{ 67, 0, 666, 524 },
		{ 111, 107, 578, 386 }, // Family chart
		{ -1, 25, 290, 541 },
		{ -1, 48, 406, 424 },
		{ -1, 97, 286, 146 },
	};

	// TMS113 void __thiscall CWnd::CreateWnd(void *this, int l, int t, int w, int h, int z, int bScreenCoord, void *pData, int bSetFocus)
	static void(__thiscall* _CWnd__CreateWnd)(void* ecx, int l, int t, int w, int h, int z, int bScreenCoord, void* pData, int bSetFocus) = nullptr;
	void __fastcall CWnd__CreateWnd_Hook(void* ecx, void* edx, int l, int t, int w, int h, int z, int bScreenCoord, void* pData, int bSetFocus) {
		const ScreenSize area = GetWindowArea(*pCurrent, nScale);
		for (const FixedWindow& window : kFixedWindows) {
			if (w == window.width && h == window.height && t == window.top && (l == window.left || window.left < 0)) {
				if (window.left >= 0) {
					l += (area.width - kScreenSizes[0].width) / 2;
				}
				t += (area.height - kScreenSizes[0].height) / 2;
				break;
			}
		}
		_CWnd__CreateWnd(ecx, l, t, w, h, z, bScreenCoord, pData, bSetFocus);
	}

	// Every window hangs on this vector, its origin is the center of the screen
	void ResetOrgWindow() {
		void* pOrgWindow = Field<void*>(gWndMan, kOrgWindowOffset);
		if (pOrgWindow != nullptr) {
			Vector::RelMove(pOrgWindow, -pCurrent->width / 2, -pCurrent->height / 2);
		}
	}

	template <typename F>
	void ForEachWindow(F function) {
		for (BYTE* pData = *(BYTE**)kWindowListTail; pData != nullptr;) {
			void* pWnd = *(void**)pData;
			BYTE* pPrev = *(BYTE**)(pData - kNodeSize + kNodePrevOffset);
			pData = pPrev == nullptr ? nullptr : pPrev + kNodeSize;
			// CWndMan is a window too
			if (pWnd != nullptr && pWnd != gWndMan && Field<void*>(pWnd, kWndLayerOffset) != nullptr) {
				function(pWnd);
			}
		}
	}

	// A vector calculates its position once per frame and doesn't notice that its origin has moved. Moving
	// a window to where it is makes it calculate again, or the client reads and saves a wrong position
	void RefreshWindows() {
		ForEachWindow([](void* pWnd) {
			void* pLayer = Field<void*>(pWnd, kWndLayerOffset);
			int x = 0;
			int y = 0;
			if (Vector::GetRelPos(pLayer, x, y)) {
				Vector::RelMove(pLayer, x, y);
			}
		});
	}

	// The notice at the top gets its width when it is created. The text is kept to create it again
	static char* pNoticeText = nullptr; // The client's ZXString, only a pointer with a reference count
	static auto ZXString__Assign = reinterpret_cast<char** (__thiscall*)(char** ecx, char* const* pSource)>(0x00419048);
	static auto CreateSlideNotice = reinterpret_cast<void(__cdecl*)()>(0x00A490FB);
	static auto CWnd__CloseWnd = reinterpret_cast<void(__thiscall*)(void* ecx)>(0x009FBFE0);

	// TMS113 void __thiscall CSlideNotice::SetText(void *this, ZXString<char> sText), releases the text
	static void(__thiscall* _CSlideNotice__SetText)(void* ecx, char* sText) = nullptr;
	void __fastcall CSlideNotice__SetText_Hook(void* ecx, void* edx, char* sText) {
		ZXString__Assign(&pNoticeText, &sText);
		_CSlideNotice__SetText(ecx, sText);
	}

	void ResizeSlideNotice() {
		if (gSlideNotice == nullptr || pNoticeText == nullptr || Field<int>(gSlideNotice, kWndWidthOffset) == GetWindowArea(*pCurrent, nScale).width) {
			return;
		}
		// The same calls as the client, the destructor clears the pointer
		CWnd__CloseWnd(gSlideNotice);
		if (gSlideNotice != nullptr) {
			void* pRefCount = (BYTE*)gSlideNotice + 2 * sizeof(void*);
			(*(void(__thiscall***)(void* ecx, int bDelete))pRefCount)[0](pRefCount, TRUE);
		}
		CreateSlideNotice();
		if (gSlideNotice != nullptr) {
			char* sText = nullptr;
			ZXString__Assign(&sText, &pNoticeText);
			_CSlideNotice__SetText(gSlideNotice, sText);
		}
	}

	static auto CTemporaryStatView__AdjustPosition = reinterpret_cast<void(__thiscall*)(void* ecx)>(0x007B66C3);
	static auto CUIScreenMsg__AdjustPosition = reinterpret_cast<void(__thiscall*)(void* ecx)>(0x008B13B0);
	static auto StateWindow__Show = reinterpret_cast<void(__thiscall*)(void* ecx, int bShow)>(0x00738474);
	static auto CWnd__GetAbsLeft = reinterpret_cast<int(__thiscall*)(void* pMsgHandler)>(0x009FC2E4);
	static auto CWnd__GetAbsTop = reinterpret_cast<int(__thiscall*)(void* pMsgHandler)>(0x009FC366);
	static auto CWnd__MoveWnd = reinterpret_cast<void(__thiscall*)(void* ecx, int l, int t)>(0x00498412);

	// The buff icons are drawn and clicked at the same place: both use the screen width
	void AdjustBuffs() {
		if (gWvsContext != nullptr) {
			CTemporaryStatView__AdjustPosition((BYTE*)gWvsContext + kTemporaryStatViewOffset);
		}
	}

	int Clamp(int value, int low, int high) {
		return value > high ? max(low, high) : max(low, value);
	}

	void RelocateWindow(void* pWnd, const ScreenSize& from, const ScreenSize& to) {
		const int kEdge = 40; // The client keeps up to 40 pixels between a window and the right edge
		const int w = Field<int>(pWnd, kWndWidthOffset);
		const int h = Field<int>(pWnd, kWndHeightOffset);
		void* pMsgHandler = (BYTE*)pWnd + sizeof(void*);
		const int oldX = CWnd__GetAbsLeft(pMsgHandler);
		const int oldY = CWnd__GetAbsTop(pMsgHandler);
		const int right = from.width - oldX - w;
		int x = oldX;
		int y = oldY;
		if (pWnd == gGameMenu || pWnd == gShortCutMenu) {
			// They open above the buttons of the status bar
			x += (to.width - from.width) / 2;
			y += to.height - from.height;
		}
		else {
			if (abs(oldX - right) <= 2) {
				x = (to.width - w) / 2;
				if (oldY > kEdge) {
					y += (to.height - from.height) / 2;
				}
			}
			else if (right <= kEdge && oldX > kEdge) {
				x = to.width - w - right;
			}
			x = Clamp(x, 0, to.width - w);
			y = Clamp(y, 0, to.height - h);
		}
		if (x != oldX || y != oldY) {
			CWnd__MoveWnd(pWnd, x, y);
		}
	}

	// The client opens a window where it was closed, without a check. The size of the window isn't known before it is open,
	// so the first time after a change it is moved into the screen in the next update, before it is drawn. After that the
	// player may put it partly outside again. The positions in the registry can be from another screen size as well
	static bool isPositionChecked[kSavedCount] = {};
	struct OpenedPosition {
		int index;
		int x;
		int y;
	};
	static std::vector<OpenedPosition> openedPositions;

	void AddOpenedPosition(int index, int x, int y) {
		if (index >= 0 && index < kSavedCount && !isPositionChecked[index]) {
			openedPositions.push_back({ index, x, y });
		}
	}

	// TMS113 void __thiscall CConfig::GetUIWndPos(void *this, int index, int *pX, int *pY, int *pOption)
	static void(__thiscall* _CConfig__GetUIWndPos)(void* ecx, int index, int* pX, int* pY, int* pOption) = nullptr;
	void __fastcall CConfig__GetUIWndPos_Hook(void* ecx, void* edx, int index, int* pX, int* pY, int* pOption) {
		_CConfig__GetUIWndPos(ecx, index, pX, pY, pOption);
		AddOpenedPosition(index, *pX, *pY);
	}

	// TMS113, the same with a text, only for index 6. It writes nothing for any other
	static void(__thiscall* _CConfig__GetUIWndPosText)(void* ecx, int index, int* pX, int* pY, int* pOption, void* pText) = nullptr;
	void __fastcall CConfig__GetUIWndPosText_Hook(void* ecx, void* edx, int index, int* pX, int* pY, int* pOption, void* pText) {
		_CConfig__GetUIWndPosText(ecx, index, pX, pY, pOption, pText);
		if (index == 6) {
			AddOpenedPosition(index, *pX, *pY);
		}
	}

	void CheckOpenedWindows() {
		if (openedPositions.empty()) {
			return;
		}
		const ScreenSize area = GetWindowArea(*pCurrent, nScale);
		ForEachWindow([&](void* pWnd) {
			if (pWnd == gStatusBar || pWnd == gSlideNotice) {
				return;
			}
			void* pMsgHandler = (BYTE*)pWnd + sizeof(void*);
			const int x = CWnd__GetAbsLeft(pMsgHandler);
			const int y = CWnd__GetAbsTop(pMsgHandler);
			for (const OpenedPosition& position : openedPositions) {
				if (position.x != x || position.y != y) {
					continue;
				}
				isPositionChecked[position.index] = true;
				const int newX = Clamp(x, 0, area.width - Field<int>(pWnd, kWndWidthOffset));
				const int newY = Clamp(y, 0, area.height - Field<int>(pWnd, kWndHeightOffset));
				if (newX != x || newY != y) {
					CWnd__MoveWnd(pWnd, newX, newY);
				}
				break;
			}
		});
		openedPositions.clear();
	}

	void RelocateWindows(const ScreenSize& from, const ScreenSize& to) {
		std::fill(std::begin(isPositionChecked), std::end(isPositionChecked), false);
		openedPositions.clear();
		ForEachWindow([&](void* pWnd) {
			if (pWnd != gStatusBar && pWnd != gSlideNotice) {
				if (Gr2D::IsLayerScaled(Field<void*>(pWnd, kWndLayerOffset))) {
					RelocateWindow(pWnd, GetUiSize(from, nFieldScale), GetUiSize(to, nScale));
				}
				else {
					RelocateWindow(pWnd, from, to);
				}
			}
		});
		const ScreenSize oldArea = GetWindowArea(from, nFieldScale);
		const ScreenSize area = GetWindowArea(to, nScale);
		if (gConfig != nullptr) {
			// Closed windows, CheckOpenedWindows does the rest when they are opened
			for (int i = 0; i < kSavedCount; i++) {
				int& x = Field<int>(gConfig, kSavedXOffset + i * sizeof(int));
				int& y = Field<int>(gConfig, kSavedYOffset + i * sizeof(int));
				x = min(x, area.width - 20);
				y = min(y, area.height - 20);
			}
		}
		if (gWvsContext != nullptr) {
			for (size_t offset : kStateIconOffsets) {
				void* pLayer = Field<void*>(gWvsContext, offset);
				int x = 0;
				int y = 0;
				if (pLayer != nullptr && Vector::GetRelPos(pLayer, x, y)) {
					Vector::RelMove(pLayer, x + area.width - oldArea.width, y);
				}
			}
		}
		if (gScreenMsg != nullptr) {
			CUIScreenMsg__AdjustPosition(gScreenMsg);
		}
		// The client makes this window again in the same way after it changes
		if (gStateWindow != nullptr && Field<void*>(gStateWindow, 0x08) != nullptr) {
			StateWindow__Show(gStateWindow, FALSE);
			StateWindow__Show(gStateWindow, TRUE);
		}
	}

	static auto CMapLoadable__RestoreViewRange = reinterpret_cast<void(__thiscall*)(void* ecx)>(0x00670D82);
	static auto CMapLoadable__ReloadBack = reinterpret_cast<void(__thiscall*)(void* ecx)>(0x0067308F);
	static auto CMapLoadable__TransientLayer_Clear = reinterpret_cast<void(__thiscall*)(void* ecx)>(0x00670B06);

	// Camera limits and the number of background tiles depend on the screen size
	void ReloadField(void* pStage) {
		if (Field<void*>(pStage, kPropFieldOffset) == nullptr) {
			return;
		}
		CMapLoadable__TransientLayer_Clear(pStage);
		CMapLoadable__RestoreViewRange(pStage);
		CMapLoadable__ReloadBack(pStage);
	}
#pragma endregion

#pragma region Mouse
	// TMS113 int __thiscall CInputSystem::GetCursorPos(void *this, POINT *pPoint). Without a mouse device it is the position
	// in the window, which is smaller than the screen size if the monitor is too small
	static int(__thiscall* _CInputSystem__GetCursorPos)(void* ecx, POINT* pPoint) = nullptr;
	int __fastcall CInputSystem__GetCursorPos_Hook(void* ecx, void* edx, POINT* pPoint) {
		const int ret = _CInputSystem__GetCursorPos(ecx, pPoint);
		if (ret != 0 && Field<void*>(ecx, kMouseDeviceOffset) == nullptr) {
			Gr2D::WindowToScreen(Field<HWND>(ecx, 0), *pPoint);
		}
		return ret;
	}

	// TMS113 int __thiscall CInputSystem::SetCursorPos(void *this, int x, int y)
	static int(__thiscall* _CInputSystem__SetCursorPos)(void* ecx, int x, int y) = nullptr;
	static auto CInputSystem__SetCursorVectorPos = reinterpret_cast<void(__thiscall*)(void* ecx, int x, int y)>(0x005CEFE7);
	int __fastcall CInputSystem__SetCursorPos_Hook(void* ecx, void* edx, int x, int y) {
		if (Field<void*>(ecx, kMouseDeviceOffset) != nullptr) {
			return _CInputSystem__SetCursorPos(ecx, x, y);
		}
		x = max(0, min(x, pCurrent->width));
		y = max(0, min(y, pCurrent->height));
		CInputSystem__SetCursorVectorPos(ecx, x, y);
		HWND hWnd = Field<HWND>(ecx, 0);
		POINT point = { x, y };
		Gr2D::ScreenToWindow(hWnd, point);
		return ClientToScreen(hWnd, &point) && SetCursorPos(point.x, point.y);
	}

	// TMS113 int __thiscall CWndMan::TranslateMessage(void *this, unsigned int *msg, unsigned int *wParam, int *lParam, int *plResult)
	static int(__thiscall* _CWndMan__TranslateMessage)(void* ecx, UINT* msg, WPARAM* wParam, LPARAM* lParam, LRESULT* plResult) = nullptr;
	int __fastcall CWndMan__TranslateMessage_Hook(void* ecx, void* edx, UINT* msg, WPARAM* wParam, LPARAM* lParam, LRESULT* plResult) {
		if (*msg >= WM_MOUSEFIRST && *msg <= WM_MOUSEWHEEL) {
			HWND hWnd = Field<HWND>(ecx, kWindowHandleOffset);
			POINT point = { GET_X_LPARAM(*lParam), GET_Y_LPARAM(*lParam) };
			if (*msg == WM_MOUSEWHEEL) {
				// The only one with a screen position, the client reads all of them as a window position
				ScreenToClient(hWnd, &point);
			}
			Gr2D::WindowToScreen(hWnd, point);
			// The client reads unsigned values
			point.x = max(0, min(point.x, pCurrent->width));
			point.y = max(0, min(point.y, pCurrent->height));
			*lParam = MAKELPARAM(point.x, point.y);
		}
		return _CWndMan__TranslateMessage(ecx, msg, wParam, lParam, plResult);
	}
#pragma endregion

#pragma region Apply
	void Load() {
		if (bLoaded || gConfig == nullptr) {
			return;
		}
		bLoaded = true;
		HKEY hKey = Field<HKEY>(gConfig, kConfigKeyOffset);
		DWORD dwWidth = 0;
		DWORD dwType = 0;
		DWORD dwSize = sizeof(dwWidth);
		if (hKey == nullptr || RegQueryValueExA(hKey, kRegistryName, nullptr, &dwType, (BYTE*)&dwWidth, &dwSize) != ERROR_SUCCESS || dwType != REG_DWORD) {
			return;
		}
		for (int i = 0; i < _countof(kScreenSizes); i++) {
			if ((DWORD)kScreenSizes[i].width == dwWidth) {
				nIndex = i;
			}
		}
	}

	bool SetScreenSize(const ScreenSize& size) {
		if (pCurrent == &size) {
			return true;
		}
		if (gGr2D == nullptr || gWndMan == nullptr || !Gr2D::Hook(gGr2D) || !Gr2D::SetScreenSize(gGr2D, size.width, size.height)) {
			return false;
		}
		const ScreenSize old = *pCurrent;
		pCurrent = &size;
		nScale = UiScale::IsHooked() && Gr2D::HookScale(gGr2D) ? size.scale : 1;
		Gr2D::SetScale(nScale);
		WriteScreenValues(size.width, size.height);
		Field<int>(gWndMan, kWndWidthOffset) = size.width;
		Field<int>(gWndMan, kWndHeightOffset) = size.height;
		ResetOrgWindow();
		ResetOrigins();
		ResetBarOrigin();
		QuickSlot::AdjustPosition(gStatusBar);
		RefreshWindows();
		AdjustBuffs();
		if (gInputSystem != nullptr) {
			// Same relative position, the old one may be outside
			CInputSystem__SetCursorVectorPos(gInputSystem, MulDiv(Field<int>(gInputSystem, kCursorXOffset), size.width, old.width),
				MulDiv(Field<int>(gInputSystem, kCursorYOffset), size.height, old.height));
		}
		return true;
	}

	bool SetFieldScreenSize(const ScreenSize& size) {
		if (!SetScreenSize(size)) {
			return false;
		}
		ResizeSlideNotice();
		if (pField != nullptr && pField != &size) {
			RelocateWindows(*pField, size);
		}
		pField = &size;
		nFieldScale = nScale;
		return true;
	}

	// TMS113 void __cdecl set_stage(void *pStage, void *pParam)
	static void(__cdecl* _set_stage)(void* pStage, void* pParam) = nullptr;
	void __cdecl set_stage_Hook(void* pStage, void* pParam) {
		if (pStage != nullptr && !IsKindOf(pStage, kInterStageRTTI)) {
			Load();
			bPending = false;
			if (gGr2D != nullptr && UiScale::IsHooked()) {
				Gr2D::HookScale(gGr2D); // Before the first window, so that every one of them is known
			}
			if (gGr2D != nullptr) {
				CreateOrigins();
			}
			// The artwork of login, cash shop and auction is made for 800x600
			if (!(IsKindOf(pStage, kFieldRTTI) ? SetFieldScreenSize(kScreenSizes[nIndex]) : SetScreenSize(kScreenSizes[0]))) {
				DEBUG(L"Unable to change the resolution");
			}
		}
		_set_stage(pStage, pParam);
	}

	// TMS113 void __thiscall CWvsApp::CallUpdate(void *this, int tCurTime)
	static void(__thiscall* _CWvsApp__CallUpdate)(void* ecx, int tCurTime) = nullptr;
	void __fastcall CWvsApp__CallUpdate_Hook(void* ecx, void* edx, int tCurTime) {
		UiScale::InputScope scope(false); // A dialog runs its own loop inside of a click
		// Not in the combo box event, because the windows are moved
		if (bPending) {
			void* pStage = gStage;
			bPending = false;
			// The darkness of CField_LimitedView is made only when the player enters, so it waits for the next map
			if (pStage != nullptr && IsKindOf(pStage, kFieldRTTI) && *(DWORD*)pStage != kLimitedViewVTable && pCurrent != &kScreenSizes[nIndex]) {
				if (SetFieldScreenSize(kScreenSizes[nIndex])) {
					ReloadField(pStage);
				}
				else {
					DEBUG(L"Unable to change the resolution");
				}
			}
		}
		CheckOpenedWindows();
		_CWvsApp__CallUpdate(ecx, tCurTime);
	}
#pragma endregion
}

namespace Resolution {
	bool Hook() {
		if (!CheckScreenValues()) {
			DEBUG(L"Unable to match the screen size values of the client");
			return false;
		}
		const BYTE positionCode[] = { 0x8B, 0x44, 0x24, 0x04, 0x8B, 0x94, 0x81, 0x20, 0x01, 0x00, 0x00 };
		const BYTE positionTextCode[] = { 0x55, 0x8B, 0xEC, 0x83, 0x7D, 0x08, 0x06 };
		if (memcmp((void*)0x004A693C, positionCode, sizeof(positionCode)) != 0 ||
			memcmp((void*)0x004A696C, positionTextCode, sizeof(positionTextCode)) != 0) {
			return false;
		}
		if (!UnprotectScreenValues() || !PatchSpecialFields() || !RedirectOrigins()) {
			return false;
		}
		SADDR(&_set_stage, 0x0077CE89);
		SADDR(&_CWvsApp__CallUpdate, 0x00A143D4);
		SADDR(&_CWndMan__TranslateMessage, 0x00A0327E);
		SADDR(&_CInputSystem__SetCursorPos, 0x005CF7AD);
		SADDR(&_CInputSystem__GetCursorPos, 0x005CF2AE);
		SADDR(&_CUIStatusBar__ctor, 0x008E090C);
		SADDR(&_CWnd__CreateWnd, 0x009FA403);
		SADDR(&_CSlideNotice__SetText, 0x007E32E7);
		SADDR(&_CConfig__GetUIWndPos, 0x004A693C);
		SADDR(&_CConfig__GetUIWndPosText, 0x004A696C);
		return SHOOK(true, &_set_stage, set_stage_Hook) &&
			SHOOK(true, &_CUIStatusBar__ctor, CUIStatusBar__ctor_Hook) &&
			SHOOK(true, &_CWnd__CreateWnd, CWnd__CreateWnd_Hook) &&
			SHOOK(true, &_CSlideNotice__SetText, CSlideNotice__SetText_Hook) &&
			SHOOK(true, &_CConfig__GetUIWndPos, CConfig__GetUIWndPos_Hook) &&
			SHOOK(true, &_CConfig__GetUIWndPosText, CConfig__GetUIWndPosText_Hook) &&
			SHOOK(true, &_CWvsApp__CallUpdate, CWvsApp__CallUpdate_Hook) &&
			SHOOK(true, &_CWndMan__TranslateMessage, CWndMan__TranslateMessage_Hook) &&
			SHOOK(true, &_CInputSystem__SetCursorPos, CInputSystem__SetCursorPos_Hook) &&
			SHOOK(true, &_CInputSystem__GetCursorPos, CInputSystem__GetCursorPos_Hook);
	}

	int GetCount() {
		return _countof(kScreenSizes);
	}

	const char* GetName(int index) {
		return kScreenSizes[index].name;
	}

	int GetIndex() {
		Load();
		return nIndex;
	}

	int GetWidth() {
		return pCurrent->width;
	}

	int GetHeight() {
		return pCurrent->height;
	}

	int GetScale() {
		return nScale;
	}

	int GetUiWidth() {
		return pCurrent->width / nScale;
	}

	int GetUiHeight() {
		return pCurrent->height / nScale;
	}

	bool IsWindowsScaled() {
		return Config::IsScaleWindows && nScale > 1;
	}

	int GetWindowAreaWidth() {
		return GetWindowArea(*pCurrent, nScale).width;
	}

	int GetWindowAreaHeight() {
		return GetWindowArea(*pCurrent, nScale).height;
	}

	void SetUiLimits(bool bUi) {
		const int scale = bUi || Config::IsScaleWindows ? nScale : 1;
		for (const ScreenValue& value : kScreenValues) {
			if (IsInRange(value.address, kUiLimits)) {
				*(int*)value.address = GetScreenValue(value, pCurrent->width / scale, pCurrent->height / scale);
			}
		}
	}

	void Select(int index) {
		if (index < 0 || index >= GetCount() || index == nIndex) {
			return;
		}
		nIndex = index;
		bPending = true;
	}

	void Save() {
		HKEY hKey = gConfig == nullptr ? nullptr : Field<HKEY>(gConfig, kConfigKeyOffset);
		const DWORD dwWidth = kScreenSizes[nIndex].width;
		if (hKey == nullptr || RegSetValueExA(hKey, kRegistryName, 0, REG_DWORD, (const BYTE*)&dwWidth, sizeof(dwWidth)) != ERROR_SUCCESS) {
			DEBUG(L"Unable to save the resolution");
		}
	}
}
