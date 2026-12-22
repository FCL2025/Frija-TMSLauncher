#include "pch.h"
#include "PointAllocation.h"

namespace {
	// CWvsContext::CanSendExclRequest(interval, ignoreDead) is false while the last request has no answer,
	// while the player is dead, and until the interval since the last request or answer is over.
	// Only the interval of these callers becomes 0. The other checks stay
	const DWORD kCanSendExclRequest = 0x00487707;
	const BYTE kCanSendExclRequestCode[] = { 0x56, 0x8B, 0xF1, 0x83, 0xBE, 0x78, 0x20, 0x00, 0x00, 0x00, 0x75, 0x36 };

	const struct {
		DWORD dwInterval; // push 500
		DWORD dwCall; // call CanSendExclRequest
	} kRequests[] = {
		{ 0x00A3FFFC, 0x00A40004 }, // Add an ability point
		{ 0x00A40182, 0x00A4018A }, // Distribute the ability points automatically
		{ 0x008C41AA, 0x008C41B4 }, // Button of the skill window
		{ 0x00A40335, 0x00A4033A }, // Add a skill point, called by the button
	};
	const BYTE kPushInterval[] = { 0x68, 0xF4, 0x01, 0x00, 0x00 };
	const BYTE kCall = 0xE8;

	struct AP_ENTRY {
		int nStat; // 0x40 STR, 0x80 DEX, 0x100 INT, 0x200 LUK
		int nPoint;
	};

	// Fills paEntry, a ZArray, with the points that the secondary stat and then the primary stat still need. 0 if the job has no advice.
	// bKnuckle is only used for a pirate before the second job, who has one button for STR and one for DEX
	// TMS113 int __cdecl (BasicStat *pStat, int bKnuckle, ZArray<AP_ENTRY> *paEntry)
	const DWORD kGetAdvice = 0x0079609F;
	static auto GetAdvice = reinterpret_cast<int(__cdecl*)(void* pStat, int bKnuckle, AP_ENTRY** paEntry)>(kGetAdvice);

	// In the function of the buttons in CUIStat
	const DWORD kAdviceCall = 0x008D7B40;
	// add [ecx + edx * 8 - 4], eax: the last entry, the primary stat, gets every point that is left
	const DWORD kAddRest = 0x008D7BA7;
	const BYTE kAddRestCode[] = { 0x01, 0x44, 0xD1, 0xFC };

	// Switched by the server, see ServerOptions
	static bool bPrimaryStatOnly = false;

	// The secondary stat needs nothing, so the client gives all points to the primary stat
	int __cdecl GetAdvice_Hook(void* pStat, int bKnuckle, AP_ENTRY** paEntry) {
		const int nResult = GetAdvice(pStat, bKnuckle, paEntry);
		AP_ENTRY* aEntry = *paEntry;
		if (bPrimaryStatOnly && nResult != 0 && aEntry != nullptr) {
			const DWORD dwCount = ((const DWORD*)aEntry)[-1];
			for (DWORD i = 0; i < dwCount; i++) {
				aEntry[i].nPoint = 0;
			}
		}
		return nResult;
	}

	// Nothing is changed unless every place is where it should be
	bool CheckClient() {
		if (memcmp((const void*)kCanSendExclRequest, kCanSendExclRequestCode, sizeof(kCanSendExclRequestCode)) != 0) {
			return false;
		}
		for (const auto& request : kRequests) {
			if (memcmp((const void*)request.dwInterval, kPushInterval, sizeof(kPushInterval)) != 0 ||
				*(const BYTE*)request.dwCall != kCall ||
				request.dwCall + 5 + *(const DWORD*)(request.dwCall + 1) != kCanSendExclRequest) {
				return false;
			}
		}
		return true;
	}

	bool ClearInterval(DWORD dwPush) {
		DWORD* pInterval = (DWORD*)(dwPush + 1);
		DWORD dwProtect;
		if (!VirtualProtect(pInterval, sizeof(DWORD), PAGE_EXECUTE_READWRITE, &dwProtect)) {
			return false;
		}
		*pInterval = 0;
		VirtualProtect(pInterval, sizeof(DWORD), dwProtect, &dwProtect);
		FlushInstructionCache(GetCurrentProcess(), pInterval, sizeof(DWORD));
		return true;
	}
}

namespace PointAllocation {
	bool RemoveInterval() {
		if (!CheckClient()) {
			DEBUG(L"Unable to match the point allocation of the client");
			return false;
		}
		bool ok = true;
		for (const auto& request : kRequests) {
			ok = ClearInterval(request.dwInterval) && ok;
		}
		return ok;
	}

	bool HookPrimaryStat() {
		BYTE* pCall = (BYTE*)kAdviceCall;
		DWORD* pOffset = (DWORD*)(kAdviceCall + 1);
		const DWORD dwNext = kAdviceCall + 5;
		if (*pCall != kCall || dwNext + *pOffset != kGetAdvice ||
			memcmp((const void*)kAddRest, kAddRestCode, sizeof(kAddRestCode)) != 0) {
			DEBUG(L"Unable to match the automatic point allocation of the client");
			return false;
		}
		DWORD dwProtect;
		if (!VirtualProtect(pOffset, sizeof(DWORD), PAGE_EXECUTE_READWRITE, &dwProtect)) {
			return false;
		}
		*pOffset = (DWORD)GetAdvice_Hook - dwNext;
		VirtualProtect(pOffset, sizeof(DWORD), dwProtect, &dwProtect);
		FlushInstructionCache(GetCurrentProcess(), pCall, 5);
		return true;
	}

	void EnablePrimaryStat(bool bEnable) {
		bPrimaryStatOnly = bEnable;
	}
}
