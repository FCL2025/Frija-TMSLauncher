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
}
