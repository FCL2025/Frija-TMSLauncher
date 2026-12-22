#include "pch.h"
#include "ActionLock.h"

namespace {
	// An attack, a skill or a hit sets CUser+0x394 to 5000, and the client clears it when the action is over.
	// While it is positive, these places show the message 0xCA of the string pool instead of doing their work.
	// Other places read it without a message, such as sitting down. They stay as they are
	const struct {
		DWORD dwJump; // jle, skips the message
		BYTE distance;
		DWORD dwMessage; // push 0xCA
	} kLocks[] = {
		{ 0x0050249A, 0x11, 0x005024A6 }, // Put on, take off and move equipment
		{ 0x00542B79, 0x11, 0x00542B85 }, // CField::SendTransferChannelRequest
		{ 0x00836F18, 0x14, 0x00836F24 }, // Enhance equipment with a scroll
		{ 0x00A2111B, 0x14, 0x00A21127 }, // CWvsContext::SendMigrateToShopRequest
		{ 0x00A2EE7F, 0x14, 0x00A2EE8B }, // CWvsContext::SendMigrateToITCRequest
		{ 0x00A406E8, 0x14, 0x00A406F4 }, // Call or dismiss a pet
		{ 0x00A4495C, 0x0D, 0x00A44961 }, // Manage the hired merchant
		{ 0x00A48909, 0x0D, 0x00A4890E }, // Manage the hired merchant
	};
	const BYTE kJle = 0x7E;
	const BYTE kJmp = 0xEB;
	const BYTE kPushMessage[] = { 0x68, 0xCA, 0x00, 0x00, 0x00 };

	// Nothing is changed unless every place is where it should be
	bool CheckClient() {
		for (const auto& lock : kLocks) {
			const BYTE* pJump = (const BYTE*)lock.dwJump;
			if (pJump[0] != kJle || pJump[1] != lock.distance ||
				memcmp((const void*)lock.dwMessage, kPushMessage, sizeof(kPushMessage)) != 0) {
				return false;
			}
		}
		return true;
	}

	// The places match the client, so they can be switched
	static bool bMatched = false;

	bool WriteJump(DWORD dwAddress, BYTE opcode) {
		DWORD dwProtect;
		if (!VirtualProtect((void*)dwAddress, 1, PAGE_EXECUTE_READWRITE, &dwProtect)) {
			return false;
		}
		*(BYTE*)dwAddress = opcode;
		VirtualProtect((void*)dwAddress, 1, dwProtect, &dwProtect);
		FlushInstructionCache(GetCurrentProcess(), (void*)dwAddress, 1);
		return true;
	}
}

namespace ActionLock {
	bool Hook() {
		if (!CheckClient()) {
			DEBUG(L"Unable to match the action locks of the client");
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
		bool ok = true;
		for (const auto& lock : kLocks) {
			ok = WriteJump(lock.dwJump, bEnable ? kJmp : kJle) && ok;
		}
		return ok;
	}
}
