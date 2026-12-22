#include "pch.h"
#include "SameSexMarriage.h"

namespace {
	// TMS113 void __thiscall CWvsContext::SendEngagementRequest(CWvsContext *this, int nPOS, int nItemID), used by an engagement ring box.
	// It does nothing at all unless the player is a man: cmp [ebx+0x2024], esi (m_nGender) and jne to the end.
	// The gender of the other character isn't checked by the client, the server answers that one
	const DWORD kGenderCheck = 0x00A2AE9E;
	const BYTE kCompareGender[] = { 0x39, 0xB3, 0x24, 0x20, 0x00, 0x00 };
	const DWORD kJump = kGenderCheck + sizeof(kCompareGender);
	const BYTE kJne[] = { 0x0F, 0x85, 0xAF, 0x01, 0x00, 0x00 };
	const BYTE kNop[] = { 0x90, 0x90, 0x90, 0x90, 0x90, 0x90 };
	static_assert(sizeof(kJne) == sizeof(kNop), "The jump is replaced in place");

	// The place matches the client, so it can be switched
	static bool bMatched = false;

	bool Write(DWORD dwAddress, const BYTE* pBytes, size_t size) {
		DWORD dwProtect;
		if (!VirtualProtect((void*)dwAddress, size, PAGE_EXECUTE_READWRITE, &dwProtect)) {
			return false;
		}
		memcpy((void*)dwAddress, pBytes, size);
		VirtualProtect((void*)dwAddress, size, dwProtect, &dwProtect);
		FlushInstructionCache(GetCurrentProcess(), (void*)dwAddress, size);
		return true;
	}
}

namespace SameSexMarriage {
	bool Hook() {
		if (memcmp((const void*)kGenderCheck, kCompareGender, sizeof(kCompareGender)) != 0 ||
			memcmp((const void*)kJump, kJne, sizeof(kJne)) != 0) {
			DEBUG(L"Unable to match the gender check of the engagement");
			return false;
		}
		bMatched = true;
		return true;
	}

	// Comes from the packet handler on the main thread, the same thread that runs the code
	bool Enable(bool bEnable) {
		if (!bMatched) {
			return !bEnable;
		}
		return bEnable ? Write(kJump, kNop, sizeof(kNop)) : Write(kJump, kJne, sizeof(kJne));
	}
}
