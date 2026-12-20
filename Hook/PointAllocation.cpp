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
}
