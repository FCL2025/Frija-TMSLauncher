#include "pch.h"
#include "NpcDialog.h"
#include "Resolution.h"

namespace {
	// TMS113 int __thiscall CUtilDlgEx::GetCTHeight_Max(CUtilDlgEx *this), the highest text without a scroll bar.
	// Only CUtilDlgEx::Layout_GEN calls it. Everything else in the dialog is placed from the height chosen there
	const DWORD kGetMaxTextHeight = 0x009C37DF;
	static auto CUtilDlgEx__GetCTHeight_Max = reinterpret_cast<int(__thiscall*)(void* ecx)>(kGetMaxTextHeight);
	const BYTE kGetMaxTextHeightCode[] = {
		0x8B, 0x41, 0x74, // mov eax, [ecx+74h], the type of the dialog
		0x83, 0xF8, 0x08, // cmp eax, 8
		0x77, 0x17, // ja 009C37FE
		0xFF, 0x24, 0x85, 0x01, 0x38, 0x9C, 0x00, // jmp ds:009C3801[eax*4]
		0xB8, 0xF0, 0x00, 0x00, 0x00, // mov eax, 240
		0xC3 // ret
	};
	// Layout_GEN adds the frame and the row of buttons to the height of the text
	const DWORD kAddFrame = 0x009CBACF;
	const BYTE kAddFrameCode[] = { 0x83, 0xC0, 0x56 }; // add eax, 86

	const int kOldMaxTextHeight = 240; // Text, yes or no, and list. The other types have limits of their own
	const int kFrameHeight = 86;

	static int nPercent = 0;

	int __fastcall CUtilDlgEx__GetCTHeight_Max_Hook(void* ecx, void* edx) {
		const int height = CUtilDlgEx__GetCTHeight_Max(ecx);
		if (height != kOldMaxTextHeight) {
			return height;
		}
		// The resolution can change between two dialogs
		const int newHeight = Resolution::GetWindowAreaHeight() * nPercent / 100 - kFrameHeight;
		return newHeight > kOldMaxTextHeight ? newHeight : kOldMaxTextHeight;
	}

	// TMS113 void __thiscall CCtrlScrollBar::DoPrevNext(CCtrlScrollBar *this, int delta)
	const DWORD kDoPrevNext = 0x004E57FD;
	static auto CCtrlScrollBar__DoPrevNext = reinterpret_cast<void(__thiscall*)(void* ecx, int delta)>(kDoPrevNext);
	// The call in CCtrlScrollBar::OnMouseWheel. The arrows of the scroll bar have calls of their own
	const DWORD kWheelCall = 0x004E566C;
	const size_t kParentOffset = 0x24; // CCtrlWnd, the window of the scroll bar

	// TMS113 void __thiscall CUtilDlgEx::OnChildNotify(CUtilDlgEx *this, unsigned int nId, unsigned int param1, unsigned int param2)
	const DWORD kOnChildNotify = 0x009CB284;
	const size_t kOnChildNotifyIndex = 7; // Virtual function
	const DWORD kOnChildNotifySlot = 0x00B22EF0 + kOnChildNotifyIndex * sizeof(DWORD); // CUtilDlgEx::`vftable'
	const DWORD kStep = 0x009CB2A8;
	const BYTE kStepCode[] = { 0xC1, 0xE0, 0x03 }; // shl eax, 3
	const int kStepSize = 8;

	static int nWheelSteps = 1;

	// Every scroll bar of the client gets here. A step can be a whole row in other windows, so they stay as they are
	void __fastcall CCtrlScrollBar__DoPrevNext_Hook(void* ecx, void* edx, int delta) {
		const DWORD* const* pParent = *(const DWORD* const* const*)((const BYTE*)ecx + kParentOffset);
		if (pParent != nullptr && (*pParent)[kOnChildNotifyIndex] == kOnChildNotify) {
			delta *= nWheelSteps;
		}
		CCtrlScrollBar__DoPrevNext(ecx, delta); // Stops at both ends
	}

	bool IsCallTo(DWORD dwCall, DWORD dwTarget) {
		return *(const BYTE*)dwCall == 0xE8 && dwCall + 5 + *(const DWORD*)(dwCall + 1) == dwTarget;
	}

	bool WriteCall(DWORD dwCall, void* pTarget) {
		DWORD dwProtect;
		if (!VirtualProtect((void*)dwCall, 5, PAGE_EXECUTE_READWRITE, &dwProtect)) {
			return false;
		}
		*(DWORD*)(dwCall + 1) = (DWORD)pTarget - (dwCall + 5);
		VirtualProtect((void*)dwCall, 5, dwProtect, &dwProtect);
		FlushInstructionCache(GetCurrentProcess(), (void*)dwCall, 5);
		return true;
	}
}

namespace NpcDialog {
	bool RaiseHeight(int percent) {
		if (memcmp((const void*)kGetMaxTextHeight, kGetMaxTextHeightCode, sizeof(kGetMaxTextHeightCode)) != 0 ||
			memcmp((const void*)kAddFrame, kAddFrameCode, sizeof(kAddFrameCode)) != 0) {
			DEBUG(L"Unable to match the NPC dialog of the client");
			return false;
		}
		nPercent = percent;
		return SHOOK(true, &CUtilDlgEx__GetCTHeight_Max, CUtilDlgEx__GetCTHeight_Max_Hook);
	}

	bool HookWheel(int distance) {
		if (!IsCallTo(kWheelCall, kDoPrevNext) || *(const DWORD*)kOnChildNotifySlot != kOnChildNotify ||
			memcmp((const void*)kStep, kStepCode, sizeof(kStepCode)) != 0) {
			DEBUG(L"Unable to match the scroll bar of the NPC dialog");
			return false;
		}
		nWheelSteps = max(1, distance / kStepSize);
		return WriteCall(kWheelCall, CCtrlScrollBar__DoPrevNext_Hook);
	}
}
