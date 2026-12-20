#include "pch.h"
#include "QuickSlot.h"
#include "Resolution.h"

namespace {
	// The status bar is 800 pixels wide and centered, the quick slots need 145 more on the right side
	const int kDockMinWidth = 1280;

	// TMS113 singletons
	void*& gConfig = *reinterpret_cast<void**>(0x00BF16EC);
	void*& gStatusBar = *reinterpret_cast<void**>(0x00BF1948);
	void*& gScreenMsg = *reinterpret_cast<void**>(0x00BF3310);

	const size_t kConfigShownOffset = 0x58; // TMS113 CConfig

	// TMS113 CUIStatusBar
	const size_t kLayerOffset = 0x924; // Background and icons, the layers of the labels hang on it
	const size_t kBlinkLayerOffset = 0x93C;
	const int kBlinkCount = 4;
	const size_t kShownOffset = 0x970;
	const size_t kKeyOffset = 0x980; // The keys that are drawn
	const size_t kKeySize = 0x0C;
	const int kKeyCount = 8;

	// Two coordinates are used. Layers start at the 800x600 block of the status bar, everything else
	// at its window, which is 22 pixels lower
	const int kWindowTop = 22;
	const int kBarWidth = 800;
	const int kBarHeight = 578; // Of the window
	const int kBarTop = 0x1FB; // Of the visible part in the window

	// The art is 151x80. A slot with its frame is in column 5-145 and row 6-73, which is exactly as high as the bar
	// without its shadow. Two dark columns stay on both sides, everything else is cut off
	const int kCanvasWidth = 151;
	const int kCanvasHeight = 80;
	const int kPanelLeft = 3;
	const int kPanelRight = 148; // The first column that is cut off
	const int kPanelTop = 6;
	const int kPanelBottom = 74;
	const int kEdgeWidth = 2;
	const DWORD kEdgeColor = 0xFF444455;
	const DWORD kShadowColors[] = { 0x22000000, 0x55000000, 0x77000000 }; // The same 3 rows as above the bar
	const DWORD kClearColor = 0x00FFFFFF; // The only color that erases, the others are blended

	const int kLayerX = 0x287;
	const int kLayerY = 0x1C5;
	const int kHiddenLayerY = 0x215;
	const int kDockedX = kBarWidth - kPanelLeft;
	const int kDockedY = kBarHeight - kPanelBottom;

	// TMS113 int[8][2], the position of the slots in the art
	const int(&kSlots)[kKeyCount][2] = *reinterpret_cast<const int(*)[kKeyCount][2]>(0x00BE62D0);
	const int kSlotSize = 32;

	// Equip, inventory, stats, skill and keyboard. They move to the place of the button that hides the quick slots
	const size_t kButtonOffsets[] = { 0x754, 0x75C, 0x764, 0x76C, 0x73C };
	const size_t kToggleButtonOffset = 0x744;
	const int kButtonX = 0x26A;
	const int kButtonY = 0x203;
	const int kButtonSpacing = 30;
	const int kToggleButtonX = 0x300;
	// The client finds a hidden button too, and it would cover the keyboard button. Nothing reaches this position
	const int kRemovedY = -100;
	const size_t kCtrlPositionOffset = 0x18; // TMS113 CCtrlWnd

	const DWORD kBlinkX = 0x008F0D0E; // add edi, 26Ah
	const DWORD kCopyCall = 0x008EEDF8; // call dword ptr [ecx+80h], IWzCanvas::Copy of the art
	const size_t kRelMoveIndex = 0x90 / sizeof(void*); // IWzVector2D
	const size_t kCopyIndex = 0x80 / sizeof(void*); // IWzCanvas
	const size_t kDrawRectangleIndex = 0x8C / sizeof(void*);

	static bool bHooked = false;
	static bool bDocked = false;
	static bool bDockedArt = false; // The last art that was drawn

	template <typename T>
	T& Field(void* pObject, size_t offset) {
		return *reinterpret_cast<T*>((BYTE*)pObject + offset);
	}

	bool WriteCode(DWORD address, const void* pCode, size_t size) {
		DWORD dwProtect;
		if (!VirtualProtect((void*)address, size, PAGE_EXECUTE_READWRITE, &dwProtect)) {
			return false;
		}
		memcpy((void*)address, pCode, size);
		VirtualProtect((void*)address, size, dwProtect, &dwProtect);
		FlushInstructionCache(GetCurrentProcess(), (void*)address, size);
		return true;
	}

	void RelMove(void* pVector, int x, int y) {
		if (pVector == nullptr) {
			return;
		}
		VARIANT vMissing;
		vMissing.vt = VT_ERROR;
		vMissing.scode = DISP_E_PARAMNOTFOUND;
		typedef HRESULT(__stdcall* RelMove_t)(void* pThis, int x, int y, VARIANT vTime, VARIANT vType);
		(*(RelMove_t**)pVector)[kRelMoveIndex](pVector, x, y, vMissing, vMissing);
	}

	// The client acts as if the quick slots are hidden, so nothing above the bar is kept free for them
	class HiddenScope {
	public:
		HiddenScope(void* pStatusBar) : pStatusBar(bDocked ? pStatusBar : nullptr) {
			if (this->pStatusBar != nullptr) {
				nShown = Field<int>(pStatusBar, kShownOffset);
				Field<int>(pStatusBar, kShownOffset) = FALSE;
			}
		}
		~HiddenScope() {
			if (pStatusBar != nullptr) {
				Field<int>(pStatusBar, kShownOffset) = nShown;
			}
		}
	private:
		void* pStatusBar;
		int nShown = FALSE;
	};

	// The client draws the icons after this. They stay at the same place in the art
	HRESULT __stdcall CopyArt_Hook(void* pCanvas, int x, int y, void* pSource, VARIANT vAlpha) {
		typedef HRESULT(__stdcall* DrawRectangle_t)(void* pThis, int x, int y, int w, int h, DWORD color);
		typedef HRESULT(__stdcall* Copy_t)(void* pThis, int x, int y, void* pSource, VARIANT vAlpha);
		DrawRectangle_t DrawRectangle = (*(DrawRectangle_t**)pCanvas)[kDrawRectangleIndex];
		if (bDocked || bDockedArt) {
			DrawRectangle(pCanvas, 0, 0, kCanvasWidth, kCanvasHeight, kClearColor);
		}
		HRESULT hr = (*(Copy_t**)pCanvas)[kCopyIndex](pCanvas, x, y, pSource, vAlpha);
		bDockedArt = bDocked;
		if (!bDocked || FAILED(hr)) {
			return hr;
		}
		const int kPanelHeight = kPanelBottom - kPanelTop;
		const int kShadowHeight = _countof(kShadowColors);
		DrawRectangle(pCanvas, 0, 0, kCanvasWidth, kPanelTop, kClearColor);
		DrawRectangle(pCanvas, 0, kPanelBottom, kCanvasWidth, kCanvasHeight - kPanelBottom, kClearColor);
		DrawRectangle(pCanvas, 0, kPanelTop, kPanelLeft, kPanelHeight, kClearColor);
		DrawRectangle(pCanvas, kPanelRight, kPanelTop, kCanvasWidth - kPanelRight, kPanelHeight, kClearColor);
		DrawRectangle(pCanvas, kPanelLeft, kPanelTop, kEdgeWidth, kPanelHeight, kEdgeColor);
		DrawRectangle(pCanvas, kPanelRight - kEdgeWidth, kPanelTop, kEdgeWidth, kPanelHeight, kEdgeColor);
		for (int i = 0; i < kShadowHeight; i++) {
			DrawRectangle(pCanvas, kPanelLeft, kPanelTop - kShadowHeight + i, kPanelRight - kPanelLeft, 1, kShadowColors[i]);
		}
		return hr;
	}

	// TMS113 int __thiscall CUIStatusBar::GetShortCutIndexByPos(void *this, int x, int y), for tooltips and drag and drop
	static int(__thiscall* _CUIStatusBar__GetShortCutIndexByPos)(void* ecx, int x, int y) = nullptr;
	int __fastcall CUIStatusBar__GetShortCutIndexByPos_Hook(void* ecx, void* edx, int x, int y) {
		if (!bDocked) {
			return _CUIStatusBar__GetShortCutIndexByPos(ecx, x, y);
		}
		for (int i = 0; i < kKeyCount; i++) {
			const int left = kDockedX + kSlots[i][0];
			const int top = kDockedY + kSlots[i][1];
			if (x >= left && x < left + kSlotSize && y >= top && y < top + kSlotSize) {
				return i;
			}
		}
		return -1;
	}

	// TMS113 int __thiscall CUIStatusBar::HitTest(void *this, int x, int y, CCtrlWnd **ppCtrl), 2 is inside, 0 is outside.
	// The window is only 800 pixels wide. This is the only check before it gets the mouse
	static int(__thiscall* _CUIStatusBar__HitTest)(void* ecx, int x, int y, void** ppCtrl) = nullptr;
	int __fastcall CUIStatusBar__HitTest_Hook(void* ecx, void* edx, int x, int y, void** ppCtrl) {
		HiddenScope scope(ecx);
		int nResult = _CUIStatusBar__HitTest(ecx, x, y, ppCtrl);
		if (nResult == 0 && bDocked && x >= kBarWidth && x < kDockedX + kPanelRight && y >= kBarTop && y < kBarHeight) {
			return 2;
		}
		return nResult;
	}

	// TMS113 void __thiscall CUIStatusBar::ToggleQuickSlot(void *this), by the button or its key
	static void(__thiscall* _CUIStatusBar__ToggleQuickSlot)(void* ecx) = nullptr;
	void __fastcall CUIStatusBar__ToggleQuickSlot_Hook(void* ecx, void* edx) {
		if (!bDocked) {
			_CUIStatusBar__ToggleQuickSlot(ecx);
		}
	}

	// TMS113 CUIScreenMsg, the messages at the lower right are above the quick slots
	static void(__thiscall* _CUIScreenMsg__AdjustPosition)(void* ecx) = nullptr;
	void __fastcall CUIScreenMsg__AdjustPosition_Hook(void* ecx, void* edx) {
		HiddenScope scope(gStatusBar);
		_CUIScreenMsg__AdjustPosition(ecx);
	}

	static void(__thiscall* _CUIScreenMsg__MovePosition)(void* ecx) = nullptr;
	void __fastcall CUIScreenMsg__MovePosition_Hook(void* ecx, void* edx) {
		HiddenScope scope(gStatusBar);
		_CUIScreenMsg__MovePosition(ecx);
	}

	static auto CWnd__InvalidateRect = reinterpret_cast<void(__thiscall*)(void* ecx, const RECT* pRect)>(0x009FC3E8);

	void MoveButton(void* pStatusBar, size_t offset, int x, int y) {
		void* pButton = Field<void*>(pStatusBar, offset);
		if (pButton != nullptr) {
			RelMove(Field<void*>(pButton, kCtrlPositionOffset), x, y);
		}
	}

	// Every address that is patched, so another client version is never changed
	bool CheckCode() {
		struct Code {
			DWORD address;
			BYTE bytes[6];
		};
		const Code kCodes[] = {
			{ 0x008EF738, { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x10 } },
			{ 0x008EF63D, { 0x55, 0x8B, 0xEC, 0xA1, 0x4C, 0x19 } },
			{ 0x008F01F9, { 0xB8, 0x5E, 0x7D, 0xAF, 0x00, 0xE8 } },
			{ 0x008B13B0, { 0xB8, 0xA8, 0x1F, 0xAF, 0x00, 0xE8 } },
			{ 0x008B1510, { 0xB8, 0x17, 0x20, 0xAF, 0x00, 0xE8 } },
			{ kCopyCall, { 0xFF, 0x91, 0x80, 0x00, 0x00, 0x00 } },
			{ kBlinkX - 2, { 0x81, 0xC7, 0x6A, 0x02, 0x00, 0x00 } },
		};
		for (const Code& code : kCodes) {
			__try {
				if (memcmp((const void*)code.address, code.bytes, sizeof(code.bytes)) != 0) {
					return false;
				}
			}
			__except (EXCEPTION_EXECUTE_HANDLER) {
				return false;
			}
		}
		return true;
	}
}

namespace QuickSlot {
	bool Hook() {
		if (!CheckCode()) {
			DEBUG(L"Unable to match the quick slot code of the client");
			return false;
		}
		BYTE call[6] = { 0xE8, 0, 0, 0, 0, 0x90 };
		*(DWORD*)(call + 1) = (DWORD)CopyArt_Hook - (kCopyCall + 5);
		if (!WriteCode(kCopyCall, call, sizeof(call))) {
			return false;
		}
		SADDR(&_CUIStatusBar__GetShortCutIndexByPos, 0x008EF738);
		SADDR(&_CUIStatusBar__HitTest, 0x008EF63D);
		SADDR(&_CUIStatusBar__ToggleQuickSlot, 0x008F01F9);
		SADDR(&_CUIScreenMsg__AdjustPosition, 0x008B13B0);
		SADDR(&_CUIScreenMsg__MovePosition, 0x008B1510);
		bHooked = SHOOK(true, &_CUIStatusBar__GetShortCutIndexByPos, CUIStatusBar__GetShortCutIndexByPos_Hook) &&
			SHOOK(true, &_CUIStatusBar__HitTest, CUIStatusBar__HitTest_Hook) &&
			SHOOK(true, &_CUIStatusBar__ToggleQuickSlot, CUIStatusBar__ToggleQuickSlot_Hook) &&
			SHOOK(true, &_CUIScreenMsg__AdjustPosition, CUIScreenMsg__AdjustPosition_Hook) &&
			SHOOK(true, &_CUIScreenMsg__MovePosition, CUIScreenMsg__MovePosition_Hook);
		return bHooked;
	}

	void AdjustPosition(void* pStatusBar) {
		if (!bHooked || pStatusBar == nullptr) {
			return;
		}
		bDocked = Resolution::GetWidth() >= kDockMinWidth;

		// The client refuses to drop anything on hidden quick slots. The choice of the player stays in the config
		int& bShown = Field<int>(pStatusBar, kShownOffset);
		bShown = bDocked || gConfig == nullptr ? TRUE : Field<int>(gConfig, kConfigShownOffset);
		if (bDocked) {
			RelMove(Field<void*>(pStatusBar, kLayerOffset), kDockedX, kDockedY + kWindowTop);
		}
		else {
			RelMove(Field<void*>(pStatusBar, kLayerOffset), kLayerX, bShown ? kLayerY : kHiddenLayerY);
		}

		const int nButtonX = kButtonX + (bDocked ? kButtonSpacing : 0);
		for (int i = 0; i < _countof(kButtonOffsets); i++) {
			MoveButton(pStatusBar, kButtonOffsets[i], nButtonX + i * kButtonSpacing, kButtonY);
		}
		MoveButton(pStatusBar, kToggleButtonOffset, kToggleButtonX, bDocked ? kRemovedY : kButtonY);
		// The animation on a button is a layer, for example when there are skill points left
		for (int i = 0; i < kBlinkCount; i++) {
			RelMove(Field<void*>(pStatusBar, kBlinkLayerOffset + i * sizeof(void*)), nButtonX + i * kButtonSpacing, kButtonY);
		}
		WriteCode(kBlinkX, &nButtonX, sizeof(nButtonX));

		// The client draws the art again only if a key has changed
		for (int i = 0; i < kKeyCount; i++) {
			Field<BYTE>(pStatusBar, kKeyOffset + i * kKeySize) = 0xFF;
		}
		CWnd__InvalidateRect(pStatusBar, nullptr);
		if (gScreenMsg != nullptr) {
			CUIScreenMsg__AdjustPosition_Hook(gScreenMsg, nullptr);
		}
	}
}
