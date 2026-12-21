#include "pch.h"
#include "Gr2D.h"
#include "Resolution.h"
#include "UiScale.h"

namespace {
	// TMS113 singletons
	void*& gWndMan = *reinterpret_cast<void**>(0x00BF194C);

	// TMS113 CWnd and CCtrlWnd. The message handler is the second base class of both
	const size_t kMsgHandlerOffset = 0x04;
	const size_t kWndLayerOffset = 0x18;
	const size_t kCtrlParentOffset = 0x24;
	const size_t kHitTestIndex = 0x24 / sizeof(void*); // CWnd
	const size_t kIsEnabledIndex = 0x20 / sizeof(void*); // Message handler
	const size_t kIsShownIndex = 0x28 / sizeof(void*);
	const size_t kGetAbsLeftIndex = 0x2C / sizeof(void*);
	const size_t kGetAbsTopIndex = 0x30 / sizeof(void*);
	const DWORD kWndGetAbsLeft = 0x009FC2E4;
	const DWORD kCtrlGetAbsLeft = 0x00427753;

	// TMS113 CWndMan
	const size_t kCaptureCountOffset = 0x6C; // ZList<IUIMsgHandler *>
	const size_t kCaptureTailOffset = 0x74;
	const size_t kCursorOffset = 0x94;
	// TMS113 ZList<CWnd *> of every window, the last one is on top
	const DWORD kWindowListTail = 0x00BF6830;
	const size_t kNodeSize = 0x10;
	const size_t kNodeNextOffset = 0x04;
	const size_t kNodePrevOffset = 0x08;

	const size_t kDraggableLayerOffset = 0x0C; // IDraggable
	const size_t kToolTipLayerOffset = 0x10; // CUIToolTip
	const size_t kMessagesOffset = 0x14; // CUIScreenMsg, ZList<IWzGr2DLayerPtr>
	const size_t kImeWindowOffset = 0xA8; // CCtrlEdit

	const size_t kGetRelXIndex = 0x68 / sizeof(void*); // IWzVector2D
	const size_t kGetRelYIndex = 0x70 / sizeof(void*);
	const size_t kRelMoveIndex = 0x90 / sizeof(void*);

	static bool bHooked = false;
	static bool bUiInput = false;
	static POINT screenCursor = {}; // The last one, not converted

	template <typename T>
	T& Field(void* pObject, size_t offset) {
		return *reinterpret_cast<T*>((BYTE*)pObject + offset);
	}

	template <typename T>
	T Method(void* pObject, size_t index) {
		return reinterpret_cast<T>((*(void***)pObject)[index]);
	}

	// The cursor can be on the left or above the window
	int ToUi(int value) {
		const int nScale = Resolution::GetScale();
		return value >= 0 ? value / nScale : -((-value + nScale - 1) / nScale);
	}

	POINT ToUi(const POINT& point) {
		return { ToUi(point.x), ToUi(point.y) };
	}

	bool IsWindowScaled(void* pWnd) {
		return Resolution::GetScale() > 1 && Gr2D::IsLayerScaled(Field<void*>(pWnd, kWndLayerOffset));
	}

	enum HandlerKind {
		kNoWindow, // The map, also through CWndMan. It has no position
		kNormalWindow,
		kScaledWindow,
	};

	// Controls belong to a window
	HandlerKind GetHandlerKind(void* pHandler) {
		while (pHandler != nullptr && pHandler != (BYTE*)gWndMan + kMsgHandlerOffset) {
			void* pObject = (BYTE*)pHandler - kMsgHandlerOffset;
			const DWORD dwGetAbsLeft = Method<DWORD>(pHandler, kGetAbsLeftIndex);
			if (dwGetAbsLeft == kWndGetAbsLeft) {
				return IsWindowScaled(pObject) ? kScaledWindow : kNormalWindow;
			}
			if (dwGetAbsLeft != kCtrlGetAbsLeft) {
				return kNoWindow;
			}
			void* pParent = Field<void*>(pObject, kCtrlParentOffset);
			pHandler = pParent == nullptr ? nullptr : (BYTE*)pParent + kMsgHandlerOffset;
		}
		return kNoWindow;
	}

	bool IsHandlerScaled(void* pHandler) {
		return Resolution::GetScale() > 1 && GetHandlerKind(pHandler) == kScaledWindow;
	}

	int GetAbsLeft(void* pHandler) {
		return Method<int(__thiscall*)(void* ecx)>(pHandler, kGetAbsLeftIndex)(pHandler);
	}

	int GetAbsTop(void* pHandler) {
		return Method<int(__thiscall*)(void* ecx)>(pHandler, kGetAbsTopIndex)(pHandler);
	}

	void MarkWindow(void* pWnd) {
		if (pWnd != nullptr) {
			Gr2D::SetLayerScaled(Field<void*>(pWnd, kWndLayerOffset), true);
		}
	}

	class LimitScope {
	public:
		LimitScope(bool bUi) : bUi(bUi && nDepth == 0) {
			if (this->bUi) {
				nDepth++;
				Resolution::SetUiLimits(true);
			}
		}
		~LimitScope() {
			if (bUi) {
				nDepth--;
				Resolution::SetUiLimits(false);
			}
		}
		LimitScope(const LimitScope&) = delete;
		LimitScope& operator=(const LimitScope&) = delete;
	private:
		static int nDepth;
		bool bUi;
	};
	int LimitScope::nDepth = 0;

#pragma region Mouse
	// TMS113 void __thiscall CWndMan::GetCursorPos(void *this, POINT *pPoint, int bAddOrigin). With the origin it is a position in the
	// map. Without it, the client only compares it with windows and places windows at it, so it is in their size
	static void(__thiscall* _CWndMan__GetCursorPos)(void* ecx, POINT* pPoint, int bAddOrigin) = nullptr;
	void __fastcall CWndMan__GetCursorPos_Hook(void* ecx, void* edx, POINT* pPoint, int bAddOrigin) {
		_CWndMan__GetCursorPos(ecx, pPoint, bAddOrigin);
		if (!bAddOrigin) {
			screenCursor = *pPoint;
			if (Resolution::IsWindowsScaled()) {
				*pPoint = ToUi(*pPoint);
			}
		}
	}

	// TMS113 void __thiscall CWndMan::SetCursorPos(void *this, int x, int y, int bSubtractOrigin)
	static void(__thiscall* _CWndMan__SetCursorPos)(void* ecx, int x, int y, int bSubtractOrigin) = nullptr;
	void __fastcall CWndMan__SetCursorPos_Hook(void* ecx, void* edx, int x, int y, int bSubtractOrigin) {
		if (!bSubtractOrigin && Resolution::IsWindowsScaled()) {
			x *= Resolution::GetScale();
			y *= Resolution::GetScale();
		}
		_CWndMan__SetCursorPos(ecx, x, y, bSubtractOrigin);
	}

	// TMS113 int __thiscall CInputSystem::GetCursorPos(void *this, POINT *pPoint). One window places its tooltip with it
	static auto CInputSystem__GetCursorPos = reinterpret_cast<int(__thiscall*)(void* ecx, POINT* pPoint)>(0x005CF2AE);
	const DWORD kInputCall = 0x007F7B93;
	int __fastcall CInputSystem__GetCursorPos_Window(void* ecx, void* edx, POINT* pPoint) {
		const int ret = CInputSystem__GetCursorPos(ecx, pPoint);
		if (Resolution::IsWindowsScaled()) {
			*pPoint = ToUi(*pPoint);
		}
		return ret;
	}

	// TMS113 IUIMsgHandler* __thiscall CWndMan::GetHandlerFromPoint(void *this, int x, int y)
	static void* (__thiscall* _CWndMan__GetHandlerFromPoint)(void* ecx, int x, int y) = nullptr;
	void* __fastcall CWndMan__GetHandlerFromPoint_Hook(void* ecx, void* edx, int x, int y) {
		if (Resolution::GetScale() == 1) {
			return _CWndMan__GetHandlerFromPoint(ecx, x, y);
		}
		// Every caller has just asked for the cursor
		const POINT screen = Resolution::IsWindowsScaled() ? screenCursor : POINT{ x, y };
		const POINT ui = ToUi(screen);
		if (Field<int>(ecx, kCaptureCountOffset) != 0) {
			void* pCapture = *Field<void**>(ecx, kCaptureTailOffset);
			if (pCapture != nullptr) {
				const POINT& point = IsHandlerScaled(pCapture) ? ui : screen;
				return _CWndMan__GetHandlerFromPoint(ecx, point.x, point.y);
			}
		}
		// The same as the client, but every window gets the position in its own size
		for (BYTE* pData = *(BYTE**)kWindowListTail; pData != nullptr;) {
			void* pWnd = *(void**)pData;
			BYTE* pPrev = *(BYTE**)(pData - kNodeSize + kNodePrevOffset);
			pData = pPrev == nullptr ? nullptr : pPrev + kNodeSize;
			void* pHandler = (BYTE*)pWnd + kMsgHandlerOffset;
			const POINT& point = IsWindowScaled(pWnd) ? ui : screen;
			void* pCtrl = nullptr;
			typedef int(__thiscall* HitTest_t)(void* ecx, int x, int y, void** ppCtrl);
			const int nResult = Method<HitTest_t>(pWnd, kHitTestIndex)(pWnd, point.x - GetAbsLeft(pHandler), point.y - GetAbsTop(pHandler), &pCtrl);
			if (nResult == 0) {
				continue;
			}
			if (pCtrl == nullptr) {
				return pHandler;
			}
			void* pCtrlHandler = (BYTE*)pCtrl + kMsgHandlerOffset;
			typedef int(__thiscall* Get_t)(void* ecx);
			return Method<Get_t>(pCtrlHandler, kIsEnabledIndex)(pCtrlHandler) != 0 &&
				Method<Get_t>(pCtrlHandler, kIsShownIndex)(pCtrlHandler) != 0 ? pCtrlHandler : nullptr;
		}
		return nullptr;
	}

	// In CWndMan::ProcessMouse, the position in the window that gets the message. The cursor of CWndMan is in the size of
	// normal windows, because windows and icons that are dragged follow its movement
	const DWORD kPositionCode = 0x009FF159;
	const DWORD kPositionEnd = 0x009FF174;
	void __cdecl GetPosition(void* pHandler, int x, int y, POINT* pPosition) {
		POINT point = { x, y };
		const HandlerKind kind = Resolution::GetScale() == 1 ? kNoWindow : GetHandlerKind(pHandler);
		bUiInput = kind == kScaledWindow;
		if (kind != kNoWindow) {
			point = bUiInput ? ToUi(screenCursor) : screenCursor;
		}
		pPosition->x = point.x - GetAbsLeft(pHandler);
		pPosition->y = point.y - GetAbsTop(pHandler);
	}

	// TMS113 int __thiscall CWndMan::ProcessMouse(void *this, unsigned int msg, unsigned int wParam, int lParam)
	static int(__thiscall* _CWndMan__ProcessMouse)(void* ecx, UINT msg, WPARAM wParam, LPARAM lParam) = nullptr;
	int __fastcall CWndMan__ProcessMouse_Hook(void* ecx, void* edx, UINT msg, WPARAM wParam, LPARAM lParam) {
		UiScale::InputScope scope(false); // GetPosition changes it
		return _CWndMan__ProcessMouse(ecx, msg, wParam, lParam);
	}

	// Calls that compare the cursor with the position of their own object: a scroll bar that is held, and the tooltips of the status bar
	const DWORD kScrollBarCalls[] = { 0x004E4BF6, 0x004E56A3 };
	const DWORD kStatusBarCall = 0x008EF7F8;
	void __cdecl GetCursorPos_Object(void* pObject, POINT* pPoint, int bAddOrigin) {
		_CWndMan__GetCursorPos(gWndMan, pPoint, bAddOrigin);
		if (IsHandlerScaled((BYTE*)pObject + kMsgHandlerOffset)) {
			*pPoint = ToUi(*pPoint);
		}
	}
	__declspec(naked) void ScrollBarCursorPos() {
		__asm {
			push dword ptr [esp + 8]
			push dword ptr [esp + 8]
			push ebx
			call GetCursorPos_Object
			add esp, 12
			ret 8
		}
	}
	__declspec(naked) void StatusBarCursorPos() {
		__asm {
			push dword ptr [esp + 8]
			push dword ptr [esp + 8]
			push esi
			call GetCursorPos_Object
			add esp, 12
			ret 8
		}
	}

	// TMS113 void __thiscall CUIStatusBar::Update(void *this), it moves the tooltips even if the mouse doesn't
	static void(__thiscall* _CUIStatusBar__Update)(void* ecx) = nullptr;
	void __fastcall CUIStatusBar__Update_Hook(void* ecx, void* edx) {
		UiScale::InputScope scope(IsWindowScaled(ecx));
		_CUIStatusBar__Update(ecx);
	}

	// TMS113 void __thiscall CWndMan::BeginDragDrop(void *this, IUIMsgHandler *pContainer, IDraggable *pObject). The icon hangs on its
	// window before and on the screen afterwards. It isn't scaled, but it must be under the cursor
	static void(__thiscall* _CWndMan__BeginDragDrop)(void* ecx, void* pContainer, void* pObject) = nullptr;
	void __fastcall CWndMan__BeginDragDrop_Hook(void* ecx, void* edx, void* pContainer, void* pObject) {
		if (Resolution::IsWindowsScaled()) {
			_CWndMan__BeginDragDrop(ecx, pContainer, pObject); // The cursor, the window and the icon have the same size
			return;
		}
		const bool bUiContainer = IsHandlerScaled(pContainer);
		void* pLayer = pObject == nullptr ? nullptr : Field<void*>(pObject, kDraggableLayerOffset);
		const bool bUiLayer = Resolution::GetScale() > 1 && Gr2D::IsLayerScaled(pLayer);
		POINT& cursor = Field<POINT>(ecx, kCursorOffset);
		const POINT screen = cursor;
		const POINT ui = ToUi(screen);
		if (bUiContainer) {
			cursor = ui; // The client compares it with the position of the container
		}
		_CWndMan__BeginDragDrop(ecx, pContainer, pObject);
		if (bUiContainer) {
			cursor = screen;
		}
		if (bUiLayer) {
			Gr2D::SetLayerScaled(pLayer, false);
			typedef HRESULT(__stdcall* Get_t)(void* pThis, int* pValue);
			typedef HRESULT(__stdcall* RelMove_t)(void* pThis, int x, int y, VARIANT vTime, VARIANT vType);
			int x = 0;
			int y = 0;
			if (SUCCEEDED(Method<Get_t>(pLayer, kGetRelXIndex)(pLayer, &x)) && SUCCEEDED(Method<Get_t>(pLayer, kGetRelYIndex)(pLayer, &y))) {
				VARIANT vMissing;
				vMissing.vt = VT_ERROR;
				vMissing.scode = DISP_E_PARAMNOTFOUND;
				Method<RelMove_t>(pLayer, kRelMoveIndex)(pLayer, x - ui.x + screen.x, y - ui.y + screen.y, vMissing, vMissing);
			}
		}
	}
#pragma endregion

#pragma region Windows
	// TMS113 IWzCanvasPtr* __thiscall CUIToolTip::MakeLayer(void *this, IWzCanvasPtr *result, int x, int y, ...), every tooltip is made here
	static void* (__thiscall* _CUIToolTip__MakeLayer)(void* ecx, void* result, int x, int y, DWORD, DWORD, DWORD, DWORD) = nullptr;
	void* __fastcall CUIToolTip__MakeLayer_Hook(void* ecx, void* edx, void* result, int x, int y, DWORD a4, DWORD a5, DWORD a6, DWORD a7) {
		LimitScope limits(bUiInput);
		void* ret = _CUIToolTip__MakeLayer(ecx, result, x, y, a4, a5, a6, a7);
		if (bUiInput) {
			Gr2D::SetLayerScaled(Field<void*>(ecx, kToolTipLayerOffset), true);
		}
		return ret;
	}

	// TMS113, places the tooltips of equipment next to each other
	static DWORD(__thiscall* _CUIToolTip__Arrange)(void* ecx, DWORD, DWORD, DWORD, DWORD) = nullptr;
	DWORD __fastcall CUIToolTip__Arrange_Hook(void* ecx, void* edx, DWORD a1, DWORD a2, DWORD a3, DWORD a4) {
		LimitScope limits(bUiInput);
		return _CUIToolTip__Arrange(ecx, a1, a2, a3, a4);
	}

	// TMS113, compares an item of the chat with the equipment and moves both tooltips afterwards
	static DWORD(__thiscall* _CUIToolTip__ShowItems)(void* ecx, DWORD, DWORD, DWORD, DWORD, DWORD) = nullptr;
	DWORD __fastcall CUIToolTip__ShowItems_Hook(void* ecx, void* edx, DWORD a1, DWORD a2, DWORD a3, DWORD a4, DWORD a5) {
		LimitScope limits(bUiInput);
		return _CUIToolTip__ShowItems(ecx, a1, a2, a3, a4, a5);
	}

	// TMS113 void __thiscall CUIFade::CreateUIFade(void *this, ...). The notices above the status bar and the two menus of
	// its buttons use it. Other windows do too, they aren't scaled
	const DWORD kNotices[] = { 0x00531926, 0x005332F0 };
	const DWORD kMenus[] = { 0x008565F5, 0x00857000 };
	static void(__thiscall* _CUIFade__CreateUIFade)(void* ecx, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD) = nullptr;
	void __fastcall CUIFade__CreateUIFade_Hook(void* ecx, void* edx, DWORD a1, DWORD a2, DWORD a3, DWORD a4, DWORD a5, DWORD a6) {
		const DWORD dwReturn = (DWORD)_ReturnAddress();
		_CUIFade__CreateUIFade(ecx, a1, a2, a3, a4, a5, a6);
		if ((dwReturn >= kNotices[0] && dwReturn < kNotices[1]) || (dwReturn >= kMenus[0] && dwReturn < kMenus[1])) {
			MarkWindow(ecx);
		}
	}

	// TMS113 void __thiscall CUIScreenMsg::MoveUp(void *this), called for every new message at the lower right
	static void(__thiscall* _CUIScreenMsg__MoveUp)(void* ecx) = nullptr;
	void __fastcall CUIScreenMsg__MoveUp_Hook(void* ecx, void* edx) {
		_CUIScreenMsg__MoveUp(ecx);
		for (BYTE* pData = Field<BYTE*>(ecx, kMessagesOffset); pData != nullptr;) {
			Gr2D::SetLayerScaled(*(void**)pData, true);
			BYTE* pNext = *(BYTE**)(pData - kNodeSize + kNodeNextOffset);
			pData = pNext == nullptr ? nullptr : pNext + kNodeSize;
		}
	}

	// TMS113 void __thiscall CCtrlEdit::CreateIMECandWnd(void *this, ...)
	static void(__thiscall* _CCtrlEdit__CreateIMECandWnd)(void* ecx, DWORD, DWORD, DWORD, DWORD, DWORD) = nullptr;
	void __fastcall CCtrlEdit__CreateIMECandWnd_Hook(void* ecx, void* edx, DWORD a1, DWORD a2, DWORD a3, DWORD a4, DWORD a5) {
		const bool bUi = IsHandlerScaled((BYTE*)ecx + kMsgHandlerOffset);
		LimitScope limits(bUi);
		_CCtrlEdit__CreateIMECandWnd(ecx, a1, a2, a3, a4, a5);
		if (bUi) {
			MarkWindow(Field<void*>(ecx, kImeWindowOffset));
		}
	}
#pragma endregion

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

	bool WriteCall(DWORD address, void* pTarget) {
		const DWORD dwOffset = (DWORD)pTarget - (address + 5);
		return WriteCode(address + 1, &dwOffset, sizeof(dwOffset));
	}

	bool WritePositionCode() {
		BYTE code[] = {
			0x8D, 0x45, 0xEC, // lea eax, [ebp - 14h], the result is there and at [ebp - 10h]
			0x50, // push eax
			0xFF, 0x75, 0xD8, // push dword ptr [ebp - 28h], y
			0x57, // push edi, x
			0x56, // push esi, the handler
			0xE8, 0, 0, 0, 0, // call GetPosition
			0x83, 0xC4, 0x10, // add esp, 10h
			0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90,
		};
		static_assert(sizeof(code) == kPositionEnd - kPositionCode, "The code must have the same size");
		const DWORD kCall = 9;
		*(DWORD*)(code + kCall + 1) = (DWORD)GetPosition - (kPositionCode + kCall + 5);
		return WriteCode(kPositionCode, code, sizeof(code));
	}

	// Every address that is patched, so another client version is never changed
	bool CheckCode() {
		struct Code {
			DWORD address;
			size_t size;
			BYTE bytes[27];
		};
		const Code kCodes[] = {
			{ kPositionCode, 27, { 0x8B, 0x06, 0x8B, 0xCE, 0xFF, 0x50, 0x2C, 0x2B, 0xF8, 0x8B, 0x06, 0x8B, 0xCE, 0x89, 0x7D, 0xEC,
				0xFF, 0x50, 0x30, 0x8B, 0x4D, 0xD8, 0x2B, 0xC8, 0x89, 0x4D, 0xF0 } },
			{ 0x009FE7B7, 8, { 0x56, 0x57, 0x8B, 0xF9, 0x8B, 0x0D, 0xAC, 0x1A } },
			{ 0x009FE81C, 8, { 0x55, 0x8B, 0xEC, 0x83, 0x3D, 0xAC, 0x1A, 0xBF } },
			{ kInputCall, 5, { 0xE8, 0x16, 0x77, 0xDD, 0xFF } },
			{ 0x009FF105, 5, { 0xB8, 0x7C, 0xB9, 0xB0, 0x00 } },
			{ 0x009FF88C, 8, { 0x55, 0x8B, 0xEC, 0x51, 0x51, 0x83, 0x79, 0x6C } },
			{ 0x009FEBC7, 5, { 0xB8, 0xFC, 0xB8, 0xB0, 0x00 } },
			{ kScrollBarCalls[0], 5, { 0xE8, 0xBC, 0x9B, 0x51, 0x00 } },
			{ kScrollBarCalls[1], 5, { 0xE8, 0x0F, 0x91, 0x51, 0x00 } },
			{ kStatusBarCall, 5, { 0xE8, 0xBA, 0xEF, 0x10, 0x00 } },
			{ 0x008EF7C7, 8, { 0x55, 0x8B, 0xEC, 0x51, 0x51, 0x53, 0x56, 0x8B } },
			{ 0x0090753B, 5, { 0xB8, 0xB8, 0xA0, 0xAF, 0x00 } },
			{ 0x008FF76D, 5, { 0xB8, 0x08, 0x93, 0xAF, 0x00 } },
			{ 0x008FFCC0, 5, { 0xB8, 0x44, 0x93, 0xAF, 0x00 } },
			{ 0x0052E7DA, 5, { 0xB8, 0xC8, 0x35, 0xAB, 0x00 } },
			{ 0x008B1510, 5, { 0xB8, 0x17, 0x20, 0xAF, 0x00 } },
			{ 0x004D9169, 5, { 0xB8, 0x2A, 0xF8, 0xAA, 0x00 } },
		};
		for (const Code& code : kCodes) {
			__try {
				if (memcmp((const void*)code.address, code.bytes, code.size) != 0) {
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

namespace UiScale {
	InputScope::InputScope(bool bUi) : bOld(bUiInput) {
		bUiInput = bUi;
	}

	InputScope::~InputScope() {
		bUiInput = bOld;
	}

	bool Hook() {
		if (!CheckCode()) {
			DEBUG(L"Unable to match the window code of the client");
			return false;
		}
		SADDR(&_CWndMan__GetCursorPos, 0x009FE7B7);
		SADDR(&_CWndMan__SetCursorPos, 0x009FE81C);
		SADDR(&_CWndMan__ProcessMouse, 0x009FF105);
		SADDR(&_CWndMan__GetHandlerFromPoint, 0x009FF88C);
		SADDR(&_CWndMan__BeginDragDrop, 0x009FEBC7);
		SADDR(&_CUIStatusBar__Update, 0x008EF7C7);
		SADDR(&_CUIToolTip__MakeLayer, 0x0090753B);
		SADDR(&_CUIToolTip__Arrange, 0x008FF76D);
		SADDR(&_CUIToolTip__ShowItems, 0x008FFCC0);
		SADDR(&_CUIFade__CreateUIFade, 0x0052E7DA);
		SADDR(&_CUIScreenMsg__MoveUp, 0x008B1510);
		SADDR(&_CCtrlEdit__CreateIMECandWnd, 0x004D9169);
		bHooked = SHOOK(true, &_CWndMan__GetCursorPos, CWndMan__GetCursorPos_Hook) &&
			SHOOK(true, &_CWndMan__SetCursorPos, CWndMan__SetCursorPos_Hook) &&
			SHOOK(true, &_CWndMan__ProcessMouse, CWndMan__ProcessMouse_Hook) &&
			SHOOK(true, &_CWndMan__GetHandlerFromPoint, CWndMan__GetHandlerFromPoint_Hook) &&
			SHOOK(true, &_CWndMan__BeginDragDrop, CWndMan__BeginDragDrop_Hook) &&
			SHOOK(true, &_CUIStatusBar__Update, CUIStatusBar__Update_Hook) &&
			SHOOK(true, &_CUIToolTip__MakeLayer, CUIToolTip__MakeLayer_Hook) &&
			SHOOK(true, &_CUIToolTip__Arrange, CUIToolTip__Arrange_Hook) &&
			SHOOK(true, &_CUIToolTip__ShowItems, CUIToolTip__ShowItems_Hook) &&
			SHOOK(true, &_CUIFade__CreateUIFade, CUIFade__CreateUIFade_Hook) &&
			SHOOK(true, &_CUIScreenMsg__MoveUp, CUIScreenMsg__MoveUp_Hook) &&
			SHOOK(true, &_CCtrlEdit__CreateIMECandWnd, CCtrlEdit__CreateIMECandWnd_Hook) &&
			WritePositionCode() &&
			WriteCall(kScrollBarCalls[0], ScrollBarCursorPos) &&
			WriteCall(kScrollBarCalls[1], ScrollBarCursorPos) &&
			WriteCall(kStatusBarCall, StatusBarCursorPos) &&
			WriteCall(kInputCall, CInputSystem__GetCursorPos_Window);
		return bHooked;
	}

	bool IsHooked() {
		return bHooked;
	}
}
