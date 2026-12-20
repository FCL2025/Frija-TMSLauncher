#include "pch.h"
#include "QuickSlot.h"
#include "Resolution.h"

namespace {
	// The status bar is 800 pixels wide and centered, the quick slots need 149 more on the right side
	const int kDockMinWidth = 1280;

	// TMS113 singletons
	void*& gConfig = *reinterpret_cast<void**>(0x00BF16EC);
	void*& gScreenMsg = *reinterpret_cast<void**>(0x00BF3310);

	const size_t kConfigShownOffset = 0x58; // TMS113 CConfig

	// TMS113 CUIStatusBar
	const size_t kLayerOffset = 0x924; // Background and icons, the layers of the labels hang on it
	const size_t kBlinkLayerOffset = 0x93C;
	const int kBlinkCount = 4;
	const size_t kShownOffset = 0x970;
	const int kKeyCount = 8;

	// Two coordinates are used. Layers start at the 800x600 block of the status bar, everything else
	// at its window, which is 22 pixels lower
	const int kWindowTop = 22;
	const int kBarWidth = 800;
	const int kBarHeight = 578; // Of the window

	// The art is 151x80 with a shadow on every side. Its white frame is in column 2-148 and row 2-77. The art is never
	// changed: the frame touches the status bar and the bottom of the screen
	const int kFrameLeft = 2;
	const int kFrameRight = 149;
	const int kFrameTop = 2;
	const int kFrameBottom = 78;

	const int kLayerX = 0x287;
	const int kLayerY = 0x1C5;
	const int kHiddenLayerY = 0x215;
	const int kDockedX = kBarWidth - kFrameLeft;
	const int kDockedY = kBarHeight - kFrameBottom;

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

	// UI/StatusBar.img/base/box has two frames. The left one is for the memo icon. Nothing is ever drawn in the right one,
	// the client covers it with the equip button, so it is only visible after the buttons have moved
	const size_t kBoxLayerOffset = 0x930; // Drawn once, when the status bar is created
	const int kBoxX = 0x251;
	const int kBoxY = 0x203;
	const int kEmptyFrameLeft = 22;
	const int kEmptyFrameWidth = 20;
	const int kEmptyFrameHeight = 19;
	const DWORD kCopyBoxCall = 0x008E4F87; // call dword ptr [ecx+80h], IWzCanvas::Copy
	const DWORD kClearColor = 0x00FFFFFF; // The only color that erases, the others are blended

	const DWORD kBlinkX = 0x008F0D0E; // add edi, 26Ah
	// and eax, -78, how much higher the messages at the lower right are because of the quick slots
	const DWORD kMessageOffsets[] = { 0x008B13D9, 0x008B1536 };
	const signed char kMessageOffset = -78;
	const signed char kDockedMessageOffset = -9; // The same distance to the frame
	const size_t kRelMoveIndex = 0x90 / sizeof(void*); // IWzVector2D
	const size_t kCopyIndex = 0x80 / sizeof(void*); // IWzCanvas
	const size_t kCopyExIndex = 0x84 / sizeof(void*);
	const size_t kDrawRectangleIndex = 0x8C / sizeof(void*);

	static bool bHooked = false;
	static bool bDocked = false;
	// The client's canvas, kept for the whole session. Never released, because the client's COM DLLs are unloaded
	// before this one at exit
	static IUnknown* pBox = nullptr;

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

	HRESULT __stdcall CopyBox_Hook(IUnknown* pCanvas, int x, int y, IUnknown* pSource, VARIANT vAlpha) {
		if (pBox == nullptr && pSource != nullptr) {
			pSource->AddRef();
			pBox = pSource;
		}
		typedef HRESULT(__stdcall* Copy_t)(IUnknown* pThis, int x, int y, IUnknown* pSource, VARIANT vAlpha);
		return (*(Copy_t**)pCanvas)[kCopyIndex](pCanvas, x, y, pSource, vAlpha);
	}

	// TMS113 IWzGr2DLayer::Getcanvas, adds a reference
	static auto IWzGr2DLayer__Getcanvas = reinterpret_cast<IUnknown** (__thiscall*)(void* ecx, IUnknown** ppCanvas, const VARIANT* pIndex)>(0x00427ABF);

	void ShowEmptyFrame(void* pStatusBar, bool bShow) {
		void* pLayer = Field<void*>(pStatusBar, kBoxLayerOffset);
		if (pLayer == nullptr || pBox == nullptr) {
			return;
		}
		VARIANT vIndex;
		vIndex.vt = VT_I4;
		vIndex.lVal = 0;
		IUnknown* pCanvas = nullptr;
		IWzGr2DLayer__Getcanvas(pLayer, &pCanvas, &vIndex);
		if (pCanvas == nullptr) {
			return;
		}
		const int x = kBoxX + kEmptyFrameLeft;
		typedef HRESULT(__stdcall* DrawRectangle_t)(IUnknown* pThis, int x, int y, int w, int h, DWORD color);
		(*(DrawRectangle_t**)pCanvas)[kDrawRectangleIndex](pCanvas, x, kBoxY, kEmptyFrameWidth, kEmptyFrameHeight, kClearColor);
		if (bShow) {
			VARIANT vMissing;
			vMissing.vt = VT_ERROR;
			vMissing.scode = DISP_E_PARAMNOTFOUND;
			typedef HRESULT(__stdcall* CopyEx_t)(IUnknown* pThis, int x, int y, IUnknown* pSource, int alpha, int w, int h, int sx, int sy, int sw, int sh, VARIANT vAdjust);
			(*(CopyEx_t**)pCanvas)[kCopyExIndex](pCanvas, x, kBoxY, pBox, -1, kEmptyFrameWidth, kEmptyFrameHeight,
				kEmptyFrameLeft, 0, kEmptyFrameWidth, kEmptyFrameHeight, vMissing);
		}
		pCanvas->Release();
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
		if (!bDocked) {
			return _CUIStatusBar__HitTest(ecx, x, y, ppCtrl);
		}
		// Hidden quick slots don't take the mouse at the old place
		int& bShown = Field<int>(ecx, kShownOffset);
		const int bOldShown = bShown;
		bShown = FALSE;
		const int nResult = _CUIStatusBar__HitTest(ecx, x, y, ppCtrl);
		bShown = bOldShown;
		if (nResult == 0 && x >= kBarWidth && x < kDockedX + kFrameRight && y >= kDockedY + kFrameTop && y < kBarHeight) {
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

	static auto CUIScreenMsg__AdjustPosition = reinterpret_cast<void(__thiscall*)(void* ecx)>(0x008B13B0);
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
			{ kMessageOffsets[0] - 4, { 0x1B, 0xC0, 0x83, 0xE0, 0xB2, 0x05 } },
			{ kMessageOffsets[1] - 4, { 0x1B, 0xC0, 0x83, 0xE0, 0xB2, 0x05 } },
			{ kCopyBoxCall, { 0xFF, 0x91, 0x80, 0x00, 0x00, 0x00 } },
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
		*(DWORD*)(call + 1) = (DWORD)CopyBox_Hook - (kCopyBoxCall + 5);
		if (!WriteCode(kCopyBoxCall, call, sizeof(call))) {
			return false;
		}
		SADDR(&_CUIStatusBar__GetShortCutIndexByPos, 0x008EF738);
		SADDR(&_CUIStatusBar__HitTest, 0x008EF63D);
		SADDR(&_CUIStatusBar__ToggleQuickSlot, 0x008F01F9);
		bHooked = SHOOK(true, &_CUIStatusBar__GetShortCutIndexByPos, CUIStatusBar__GetShortCutIndexByPos_Hook) &&
			SHOOK(true, &_CUIStatusBar__HitTest, CUIStatusBar__HitTest_Hook) &&
			SHOOK(true, &_CUIStatusBar__ToggleQuickSlot, CUIStatusBar__ToggleQuickSlot_Hook);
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
		ShowEmptyFrame(pStatusBar, !bDocked);
		// The animation on a button is a layer, for example when there are skill points left
		for (int i = 0; i < kBlinkCount; i++) {
			RelMove(Field<void*>(pStatusBar, kBlinkLayerOffset + i * sizeof(void*)), nButtonX + i * kButtonSpacing, kButtonY);
		}
		WriteCode(kBlinkX, &nButtonX, sizeof(nButtonX));

		CWnd__InvalidateRect(pStatusBar, nullptr);

		const signed char nMessageOffset = bDocked ? kDockedMessageOffset : kMessageOffset;
		for (DWORD address : kMessageOffsets) {
			WriteCode(address, &nMessageOffset, sizeof(nMessageOffset));
		}
		if (gScreenMsg != nullptr) {
			CUIScreenMsg__AdjustPosition(gScreenMsg);
		}
	}
}
