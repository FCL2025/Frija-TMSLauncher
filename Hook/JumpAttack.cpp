#include "pch.h"
#include "JumpAttack.h"

namespace {
	// CVecCtrl, as in DoubleJump
	using CheckVecCtrl = int(__thiscall*)(void* ecx);
	const DWORD kIsSwimming = 0x0070882C;
	const DWORD kIsOnRope = 0x00709476;
	const DWORD kIsOnLadder = 0x007094B0;
	const size_t kIsUserFlyingIndex = 2;
	const size_t kFootholdOffset = 0x110;

	// These calls are reached only when the character has no foothold.
	// The client also checks swimming later to choose the actual attack action
	const DWORD kSwimmingChecks[] = {
		0x0096F17B, // Bow and crossbow shots
		0x00972914, // Magic attacks
		0x00988C54, // Battleship attacks
		0x0098993F, // Held and charged skills
		0x0098C289, // Smokescreen
	};
	const DWORD kMesoExplosionCheck = 0x0098A549;

	static bool bEnabled = false;
	static bool bInstalled = false;

	bool CanAttackInAir(void* pVecCtrl) {
		if (!bEnabled) {
			return false;
		}
		const auto pVTable = *reinterpret_cast<CheckVecCtrl**>(pVecCtrl);
		return !reinterpret_cast<CheckVecCtrl>(kIsOnRope)(pVecCtrl) &&
			!reinterpret_cast<CheckVecCtrl>(kIsOnLadder)(pVecCtrl) &&
			!pVTable[kIsUserFlyingIndex](pVecCtrl);
	}

	int __fastcall SwimmingOrJumping(void* ecx, void* edx) {
		return reinterpret_cast<CheckVecCtrl>(kIsSwimming)(ecx) || CanAttackInAir(ecx);
	}

	// These checks only need a yes or no. The foothold itself is never changed
	int __fastcall GroundedOrJumping(void* ecx, void* edx) {
		return *reinterpret_cast<void**>((BYTE*)ecx + kFootholdOffset) != nullptr ||
			(CanAttackInAir(ecx) && !reinterpret_cast<CheckVecCtrl>(kIsSwimming)(ecx));
	}

	// The caller pushes its CVecCtrl. Keep all registers and leave the zero flag
	// for the original conditional branch or setne
	__declspec(naked) void CompareGround() {
		__asm {
			push eax
			push ecx
			push edx
			mov ecx, [esp + 0x10]
			call GroundedOrJumping
			test eax, eax
			pop edx
			pop ecx
			pop eax
			ret 4
		}
	}

	// The same function handles portals. Only allow a skill without a portal
	__declspec(naked) void CompareTeleport() {
		__asm {
			cmp dword ptr [ebp + 8], 0
			je original
			cmp dword ptr [ebp + 0x14], 0
			jne original
			jmp CompareGround
		original:
			cmp dword ptr [eax + 0x110], 0
			ret 4
		}
	}

	const struct {
		DWORD dwAddress;
		BYTE original[13]; // The comparison and the following condition
		BYTE pushVecCtrl;
		size_t size;
	} kGroundChecks[] = {
		// Melee skills, eax
		{ 0x0096A466, { 0x83, 0xB8, 0x10, 0x01, 0, 0, 0, 0x0F, 0x95, 0xC1, 0x85, 0xC9, 0x75 }, 0x50, 7 },
		// Summons, edx
		{ 0x0098A0E5, { 0x83, 0xBA, 0x10, 0x01, 0, 0, 0, 0x0F, 0x84, 0x73, 0x02, 0, 0 }, 0x52, 7 },
		// Mystic Door, ecx
		{ 0x00988DC2, { 0x39, 0xB9, 0x10, 0x01, 0, 0, 0x0F, 0x84, 0x8E, 0, 0, 0, 0x39 }, 0x51, 6 },
		// Combat Step, ecx
		{ 0x0098D125, { 0x39, 0x99, 0x10, 0x01, 0, 0, 0x0F, 0x84, 0x5D, 0x01, 0, 0, 0x8B }, 0x51, 6 },
		// Wings, esi
		{ 0x00975D5F, { 0x39, 0x9E, 0x10, 0x01, 0, 0, 0x75, 0x18, 0xFF, 0xB6, 0x2C, 0x01, 0 }, 0x56, 6 },
	};
	const DWORD kTeleportCheck = 0x00975E9D;

	bool CheckClient() {
		const BYTE swimming[] = { 0x55, 0x8B, 0xEC, 0x51, 0x51 };
		const BYTE climbing[] = { 0x56, 0x57, 0xFF, 0xB1, 0x2C };
		const BYTE teleport[] = { 0x39, 0xB8, 0x10, 0x01, 0, 0, 0x0F, 0x84, 0x12, 0x05, 0, 0 };
		const BYTE mesoExplosion[] = {
			0x8B, 0x81, 0x10, 0x01, 0x00, 0x00, // mov eax, [ecx + 0x110]
			0x89, 0x85, 0xCC, 0xF2, 0xFF, 0xFF, // mov [ebp - 0xD34], eax
			0x83, 0xBD, 0xCC, 0xF2, 0xFF, 0xFF, 0x00, 0x75, 0x2C, // cmp, jne
		};
		for (DWORD dwCall : kSwimmingChecks) {
			if (*(const BYTE*)dwCall != 0xE8 || dwCall + 5 + *(const DWORD*)(dwCall + 1) != kIsSwimming) {
				return false;
			}
		}
		for (const auto& check : kGroundChecks) {
			if (memcmp((const void*)check.dwAddress, check.original, sizeof(check.original)) != 0) {
				return false;
			}
		}
		return memcmp((const void*)kIsSwimming, swimming, sizeof(swimming)) == 0 &&
			memcmp((const void*)kIsOnRope, climbing, sizeof(climbing)) == 0 &&
			memcmp((const void*)kIsOnLadder, climbing, sizeof(climbing)) == 0 &&
			memcmp((const void*)kTeleportCheck, teleport, sizeof(teleport)) == 0 &&
			memcmp((const void*)kMesoExplosionCheck, mesoExplosion, sizeof(mesoExplosion)) == 0;
	}

	// Each replacement has one call. Keep the original conditional branch after it
	bool WriteCall(DWORD dwAddress, BYTE* code, size_t size, size_t callOffset, void* pHook) {
		const DWORD displacement = (DWORD)pHook - (dwAddress + callOffset + 5);
		memcpy(code + callOffset + 1, &displacement, sizeof(displacement));
		DWORD dwProtect;
		if (!VirtualProtect((void*)dwAddress, size, PAGE_EXECUTE_READWRITE, &dwProtect)) {
			return false;
		}
		memcpy((void*)dwAddress, code, size);
		VirtualProtect((void*)dwAddress, size, dwProtect, &dwProtect);
		FlushInstructionCache(GetCurrentProcess(), (void*)dwAddress, size);
		return true;
	}
}

namespace JumpAttack {
	bool Hook() {
		if (!CheckClient()) {
			DEBUG(L"Unable to match the airborne attack checks of the client");
			return false;
		}
		for (DWORD dwCall : kSwimmingChecks) {
			BYTE call[] = { 0xE8, 0, 0, 0, 0 };
			if (!WriteCall(dwCall, call, sizeof(call), 0, SwimmingOrJumping)) {
				return false;
			}
		}
		for (const auto& check : kGroundChecks) {
			BYTE call[] = { check.pushVecCtrl, 0xE8, 0, 0, 0, 0, 0x90 };
			if (!WriteCall(check.dwAddress, call, check.size, 1, CompareGround)) {
				return false;
			}
		}
		BYTE teleport[] = { 0x50, 0xE8, 0, 0, 0, 0 };
		BYTE mesoExplosion[] = { 0xE8, 0, 0, 0, 0, 0x90 };
		bInstalled = WriteCall(kTeleportCheck, teleport, sizeof(teleport), 1, CompareTeleport) &&
			WriteCall(kMesoExplosionCheck, mesoExplosion, sizeof(mesoExplosion), 0, GroundedOrJumping);
		return bInstalled;
	}

	void Enable(bool bEnable) {
		bEnabled = bInstalled && bEnable;
	}
}
