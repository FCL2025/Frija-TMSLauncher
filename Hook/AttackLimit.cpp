#include "pch.h"
#include "AttackLimit.h"

namespace {
	// The places that limit attack and defense of the player and of monsters, and accuracy and avoidability of the player
	const struct {
		DWORD dwAddress;
		size_t size;
		BYTE original[12];
		size_t jump; // Offset of the conditional jump
		BYTE patch[2];
	} kLimits[] = {
		// SecondaryStat: total attack, for damage and the detail window. mov eax, 1999; cmp edi, eax; jge; mov eax, edi
		{ 0x007839C6, 11, { 0xB8, 0xCF, 0x07, 0x00, 0x00, 0x3B, 0xF8, 0x7D, 0x02, 0x8B, 0xC7 }, 7, { 0x90, 0x90 } },
		// SecondaryStat: attack of the equipment. mov edi, 1999; cmp ecx, edi; jl; mov ecx, edi. The code below needs edi
		{ 0x00785C05, 11, { 0xBF, 0xCF, 0x07, 0x00, 0x00, 0x3B, 0xCF, 0x7C, 0x02, 0x8B, 0xCF }, 7, { 0xEB, 0x02 } },
		// The same for weapon defense, magic attack and magic defense, where edi is still 1999. cmp eax, edi; mov ecx, eax; jl; mov ecx, edi
		{ 0x00785C2E, 8, { 0x3B, 0xC7, 0x8B, 0xC8, 0x7C, 0x02, 0x8B, 0xCF }, 4, { 0xEB, 0x02 } },
		{ 0x00785C55, 8, { 0x3B, 0xC7, 0x8B, 0xC8, 0x7C, 0x02, 0x8B, 0xCF }, 4, { 0xEB, 0x02 } },
		{ 0x00785C82, 8, { 0x3B, 0xC7, 0x8B, 0xC8, 0x7C, 0x02, 0x8B, 0xCF }, 4, { 0xEB, 0x02 } },
		// SecondaryStat: total weapon defense and magic defense. mov eax, 1999; cmp ebx, eax; jge; mov eax, ebx
		{ 0x00783AA0, 11, { 0xB8, 0xCF, 0x07, 0x00, 0x00, 0x3B, 0xD8, 0x7D, 0x02, 0x8B, 0xC3 }, 7, { 0x90, 0x90 } },
		{ 0x00783B86, 11, { 0xB8, 0xCF, 0x07, 0x00, 0x00, 0x3B, 0xD8, 0x7D, 0x02, 0x8B, 0xC3 }, 7, { 0x90, 0x90 } },
		// Loading a monster: weapon attack, weapon defense and magic attack. cmp eax, esi; mov ecx, eax; jl; mov ecx, esi
		{ 0x006AF374, 8, { 0x3B, 0xC6, 0x8B, 0xC8, 0x7C, 0x02, 0x8B, 0xCE }, 4, { 0xEB, 0x02 } },
		{ 0x006AF3EE, 8, { 0x3B, 0xC6, 0x8B, 0xC8, 0x7C, 0x02, 0x8B, 0xCE }, 4, { 0xEB, 0x02 } },
		{ 0x006AF468, 8, { 0x3B, 0xC6, 0x8B, 0xC8, 0x7C, 0x02, 0x8B, 0xCE }, 4, { 0xEB, 0x02 } },
		// Magic defense. cmp eax, esi; jge; mov esi, eax
		{ 0x006AF4E2, 6, { 0x3B, 0xC6, 0x7D, 0x02, 0x8B, 0xF0 }, 2, { 0x90, 0x90 } },
		// CalcDamage: weapon attack and magic attack of a monster that hits the player. mov ecx, 1999; cmp eax, ecx; mov [ebp+x], eax; jl
		{ 0x007952D2, 12, { 0xB9, 0xCF, 0x07, 0x00, 0x00, 0x3B, 0xC1, 0x89, 0x45, 0x1C, 0x7C, 0x03 }, 10, { 0xEB, 0x03 } },
		{ 0x0079587E, 12, { 0xB9, 0xCF, 0x07, 0x00, 0x00, 0x3B, 0xC1, 0x89, 0x45, 0x18, 0x7C, 0x03 }, 10, { 0xEB, 0x03 } },
		// The same for weapon defense and magic defense of a monster that the player hits
		{ 0x00792EF0, 12, { 0xB9, 0xCF, 0x07, 0x00, 0x00, 0x3B, 0xC1, 0x89, 0x45, 0xD8, 0x7C, 0x03 }, 10, { 0xEB, 0x03 } },
		{ 0x00793F3D, 12, { 0xB9, 0xCF, 0x07, 0x00, 0x00, 0x3B, 0xC1, 0x89, 0x45, 0x1C, 0x7C, 0x03 }, 10, { 0xEB, 0x03 } },
		// CalcDamage::MDamage: total magic attack. mov esi, 1999; cmp eax, esi; mov [ebp + 10h], eax; jl
		{ 0x00793963, 12, { 0xBE, 0xCF, 0x07, 0x00, 0x00, 0x3B, 0xC6, 0x89, 0x45, 0x10, 0x7C, 0x03 }, 10, { 0xEB, 0x03 } },
		// The same after the percentage. cmp eax, esi; mov [ebp + 10h], eax; jl; mov [ebp + 10h], esi
		{ 0x00793997, 10, { 0x3B, 0xC6, 0x89, 0x45, 0x10, 0x7C, 0x03, 0x89, 0x75, 0x10 }, 5, { 0xEB, 0x03 } },
		// Magic damage of a summon. mov ecx, 1999; cmp eax, ecx; mov [ebp + 14h], eax; jl
		{ 0x007948A8, 12, { 0xB9, 0xCF, 0x07, 0x00, 0x00, 0x3B, 0xC1, 0x89, 0x45, 0x14, 0x7C, 0x03 }, 10, { 0xEB, 0x03 } },
		// Window that compares two players. mov ecx, 1999; cmp eax, ecx; mov [ebp - 18h], eax; jl
		{ 0x0071EB6F, 12, { 0xB9, 0xCF, 0x07, 0x00, 0x00, 0x3B, 0xC1, 0x89, 0x45, 0xE8, 0x7C, 0x03 }, 10, { 0xEB, 0x03 } },
		// SecondaryStat: accuracy and avoidability from stats, equipment and skills. mov ecx, 999; cmp eax, ecx; jge; mov ecx, eax
		{ 0x00785CB5, 11, { 0xB9, 0xE7, 0x03, 0x00, 0x00, 0x3B, 0xC1, 0x7D, 0x02, 0x8B, 0xC8 }, 7, { 0x90, 0x90 } },
		{ 0x00785CE7, 11, { 0xB9, 0xE7, 0x03, 0x00, 0x00, 0x3B, 0xC1, 0x7D, 0x02, 0x8B, 0xC8 }, 7, { 0x90, 0x90 } },
		// CalcDamage: total accuracy for a hit of the player and of a summon. mov ecx, 999; cmp eax, ecx; mov [ebp - x], eax; jl
		{ 0x00791022, 12, { 0xB9, 0xE7, 0x03, 0x00, 0x00, 0x3B, 0xC1, 0x89, 0x45, 0xB8, 0x7C, 0x03 }, 10, { 0xEB, 0x03 } },
		// The same with edi, which must stay 999 for the avoidability of the monster below
		{ 0x007943BA, 12, { 0xBF, 0xE7, 0x03, 0x00, 0x00, 0x3B, 0xC7, 0x89, 0x45, 0xFC, 0x7C, 0x03 }, 10, { 0xEB, 0x03 } },
		// Total avoidability against a weapon and a magic attack of a monster. mov ecx, 999; cmp eax, ecx; mov esi, eax; jl
		{ 0x00794A6C, 11, { 0xB9, 0xE7, 0x03, 0x00, 0x00, 0x3B, 0xC1, 0x8B, 0xF0, 0x7C, 0x02 }, 9, { 0xEB, 0x02 } },
		{ 0x00794BC9, 11, { 0xB9, 0xE7, 0x03, 0x00, 0x00, 0x3B, 0xC1, 0x8B, 0xF0, 0x7C, 0x02 }, 9, { 0xEB, 0x02 } },
		// Total accuracy when reflected damage hits the monster. mov ecx, 999; cmp eax, ecx; mov [ebp - 44h], eax; jl
		{ 0x00976B4E, 12, { 0xB9, 0xE7, 0x03, 0x00, 0x00, 0x3B, 0xC1, 0x89, 0x45, 0xBC, 0x7C, 0x03 }, 10, { 0xEB, 0x03 } },
	};

	// TMS113 __int64 _ftol(double)
	const DWORD kFtol = 0x00A8BB34;
	// The attack range for every kind of weapon. The client uses only the low 32 bits of the result
	const DWORD kRangeCalls[] = {
		// Window that compares two players
		0x0071EC50, 0x0071ECD1, 0x0071ED52, 0x0071EDD3, 0x0071EE54, 0x0071EED5,
		0x0071EFA0, 0x0071F02D, 0x0071F070, 0x0071F0D0, 0x0071F127,
		// Detail window
		0x008D28A5, 0x008D2985, 0x008D2A12, 0x008D2A9F, 0x008D2B2C, 0x008D2BB9, 0x008D2C9B,
		0x008D2D42, 0x008D2DED, 0x008D2EBB, 0x008D2F3B, 0x008D2FC8, 0x008D3055, 0x008D309E,
	};

	// CalcDamage::PDamage keeps the damage before the skill as an integer, only to multiply it for a critical hit.
	// It becomes a float, which has the same size
	const DWORD kCriticalCall = 0x00792F86;
	const DWORD kCriticalMultiply = 0x00793140;
	const BYTE kMultiplyInt[] = { 0xDA, 0x4D, 0xF8 }; // fimul dword ptr [ebp - 8]
	const BYTE kMultiplyFloat[] = { 0xD8, 0x4D, 0xF8 }; // fmul dword ptr [ebp - 8]

	// The highest damage of a monster. Chakra multiplies it by up to 300%, which is still below 2^30, where the codes of
	// DamageCap start
	static const double dMonsterCap = 357913941.0; // Read by the code of the client
	const DWORD kOriginalCapAddress = 0x00B1CE28;
	// The operands that read the original cap for a hit of a monster
	const DWORD kMonsterCapOperands[] = {
		0x007951AF, 0x007951BC, // The part that meso guard absorbs
		0x00795613, 0x00795620, // Weapon
		0x00795A4D, 0x00795A5A, // Magic
	};

	// The client multiplies the damage of a monster with a percentage in 32 bits. The same with a product of 64 bits: imul
	// with one operand writes edx and eax, so the cdq isn't needed
	const struct {
		DWORD dwAddress;
		size_t size;
		BYTE original[17];
		BYTE patch[17];
	} kMultiplications[] = {
		// Meso guard: mesos for the absorbed damage
		{ 0x00795221, 13, { 0x0F, 0xAF, 0x45, 0x08, 0x83, 0xC4, 0x10, 0x6A, 0x64, 0x99, 0x5B, 0xF7, 0xFB },
			{ 0x83, 0xC4, 0x10, 0xF7, 0x6D, 0x08, 0x6A, 0x64, 0x5B, 0xF7, 0xFB, 0x90, 0x90 } },
		// Meso guard: absorbed damage if there aren't enough mesos
		{ 0x00795250, 13, { 0x8B, 0xC8, 0x8B, 0xC7, 0x6B, 0xC0, 0x64, 0x99, 0x83, 0xC4, 0x10, 0xF7, 0xF9 },
			{ 0x8B, 0xC8, 0x6A, 0x64, 0x58, 0xF7, 0xEF, 0x83, 0xC4, 0x10, 0xF7, 0xF9, 0x90 } },
		// Elemental resistance
		{ 0x00976664, 10, { 0x0F, 0xAF, 0x45, 0x08, 0x6A, 0x64, 0x99, 0x59, 0xF7, 0xF9 },
			{ 0xF7, 0x6D, 0x08, 0x6A, 0x64, 0x59, 0xF7, 0xF9, 0x90, 0x90 } },
		// Power guard
		{ 0x00976A57, 7, { 0x0F, 0xAF, 0x45, 0x24, 0x99, 0xF7, 0xFE }, { 0xF7, 0x6D, 0x24, 0xF7, 0xFE, 0x90, 0x90 } },
		// Chakra
		{ 0x00976F79, 12, { 0x0F, 0xAF, 0x45, 0x08, 0x59, 0x59, 0x6A, 0x64, 0x59, 0x99, 0xF7, 0xF9 },
			{ 0xF7, 0x6D, 0x08, 0x59, 0x59, 0x6A, 0x64, 0x59, 0xF7, 0xF9, 0x90, 0x90 } },
		// Mana reflection
		{ 0x00977096, 7, { 0x0F, 0xAF, 0x45, 0x08, 0x99, 0xF7, 0xFF }, { 0xF7, 0x6D, 0x08, 0xF7, 0xFF, 0x90, 0x90 } },
		// Combo barrier
		{ 0x00977597, 6, { 0x0F, 0xAF, 0xC6, 0x99, 0xF7, 0xF9 }, { 0xF7, 0xEE, 0xF7, 0xF9, 0x90, 0x90 } },
		// Achilles
		{ 0x0097B4DD, 7, { 0x0F, 0xAF, 0x45, 0x08, 0x99, 0xF7, 0xF9 }, { 0xF7, 0x6D, 0x08, 0xF7, 0xF9, 0x90, 0x90 } },
		// A reduction that depends on the kind of attack
		{ 0x0097E864, 13, { 0x0F, 0xAF, 0x44, 0x24, 0x14, 0x59, 0x59, 0x6A, 0x9C, 0x99, 0x59, 0xF7, 0xF9 },
			{ 0xF7, 0x6C, 0x24, 0x14, 0x59, 0x59, 0x6A, 0x9C, 0x59, 0xF7, 0xF9, 0x90, 0x90 } },
		// Magic guard with infinity and without it
		{ 0x009777E0, 12, { 0x0F, 0xAF, 0x45, 0x08, 0x59, 0x59, 0x6A, 0x64, 0x99, 0x59, 0xF7, 0xF9 },
			{ 0xF7, 0x6D, 0x08, 0x59, 0x59, 0x6A, 0x64, 0x59, 0xF7, 0xF9, 0x90, 0x90 } },
		{ 0x0097780D, 8, { 0x0F, 0xAF, 0x45, 0x08, 0x99, 0x5F, 0xF7, 0xFF }, { 0xF7, 0x6D, 0x08, 0x5F, 0xF7, 0xFF, 0x90, 0x90 } },
		// Remaining HP for the automatic potion of the pet. xchg instead of mov makes room for one more byte
		{ 0x0097A0D9, 17, { 0x8B, 0xC8, 0x0F, 0xBF, 0x45, 0xF0, 0x2B, 0x45, 0x08, 0x33, 0xFF, 0x6B, 0xC0, 0x64, 0x99, 0xF7, 0xF9 },
			{ 0x91, 0x0F, 0xBF, 0x45, 0xF0, 0x2B, 0x45, 0x08, 0x33, 0xFF, 0x6A, 0x64, 0x5A, 0xF7, 0xEA, 0xF7, 0xF9 } },
	};

	// The client limits the chance to avoid a weapon attack of a monster to 80%, thieves 95%, but not the one for a magic
	// attack. High avoidability would avoid all of them
	const DWORD kMagicAvoidCall = 0x00795862;
	const DWORD kMagicAvoid = 0x00794B95;
	const DWORD kRandomRange = 10000000; // The client uses the random number modulo this
	const DWORD kMinRandom = kRandomRange / 100 * 20;
	const DWORD kMinRandomThief = kRandomRange / 100 * 5;

	// TMS113 int __cdecl SecureRead(const void *pValue, DWORD dwChecksum)
	auto SecureRead = (int(__cdecl*)(const void*, DWORD))0x00416E9C;

	// TMS113 int __thiscall CalcDamage::IsMagicAvoided(void *this, void *pMobStat, void *pCharacter, void *pBasicStat, void *pSecondaryStat, DWORD dwRandom)
	auto CalcDamage__IsMagicAvoided = (int(__thiscall*)(void*, void*, void*, BYTE*, void*, DWORD))kMagicAvoid;
	int __fastcall CalcDamage__IsMagicAvoided_Hook(void* pThis, void* edx, void* pMobStat, void* pCharacter, BYTE* pBasicStat, void* pSecondaryStat, DWORD dwRandom) {
		if (!CalcDamage__IsMagicAvoided(pThis, pMobStat, pCharacter, pBasicStat, pSecondaryStat, dwRandom)) {
			return 0;
		}
		// The attack is avoided from a certain random number on, so a lowest one limits the chance and changes nothing below the limit
		const int nJob = SecureRead(pBasicStat + 0x18, *(const DWORD*)(pBasicStat + 0x20));
		const bool bThief = nJob % 1000 / 100 == 4; // The same check as for weapon attacks
		return dwRandom % kRandomRange >= (bThief ? kMinRandomThief : kMinRandom);
	}

	int __stdcall ToLimitedInt(double dValue) {
		return dValue >= INT_MAX ? INT_MAX : (int)dValue;
	}

	DWORD __stdcall ToFloatBits(double dValue) {
		const float fValue = (float)(__int64)dValue;
		return *(const DWORD*)&fValue;
	}

	// Both take the value from the FPU stack and keep ecx, the same as _ftol
	__declspec(naked) void RangeFtol_Hook() {
		__asm {
			push ecx
			sub esp, 8
			fstp qword ptr [esp]
			call ToLimitedInt
			pop ecx
			cdq
			ret
		}
	}

	__declspec(naked) void CriticalFtol_Hook() {
		__asm {
			push ecx
			sub esp, 8
			fstp qword ptr [esp]
			call ToFloatBits
			pop ecx
			ret
		}
	}

	bool WriteMemory(DWORD dwAddress, const void* pData, size_t size) {
		DWORD dwProtect;
		if (!VirtualProtect((void*)dwAddress, size, PAGE_EXECUTE_READWRITE, &dwProtect)) {
			return false;
		}
		memcpy((void*)dwAddress, pData, size);
		VirtualProtect((void*)dwAddress, size, dwProtect, &dwProtect);
		FlushInstructionCache(GetCurrentProcess(), (void*)dwAddress, size);
		return true;
	}

	bool WriteCall(DWORD dwCall, void* pTarget) {
		const DWORD dwOffset = (DWORD)pTarget - (dwCall + 5);
		return WriteMemory(dwCall + 1, &dwOffset, sizeof(dwOffset));
	}

	bool IsCall(DWORD dwCall, DWORD dwTarget) {
		return *(const BYTE*)dwCall == 0xE8 && dwCall + 5 + *(const DWORD*)(dwCall + 1) == dwTarget;
	}

	// Nothing is changed unless every place is where it should be
	bool CheckClient() {
		for (const auto& limit : kLimits) {
			if (memcmp((const void*)limit.dwAddress, limit.original, limit.size) != 0) {
				return false;
			}
		}
		for (const auto& multiplication : kMultiplications) {
			if (memcmp((const void*)multiplication.dwAddress, multiplication.original, multiplication.size) != 0) {
				return false;
			}
		}
		for (DWORD dwAddress : kMonsterCapOperands) {
			if (*(const DWORD*)(dwAddress + 2) != kOriginalCapAddress) {
				return false;
			}
		}
		for (DWORD dwCall : kRangeCalls) {
			if (!IsCall(dwCall, kFtol)) {
				return false;
			}
		}
		return IsCall(kMagicAvoidCall, kMagicAvoid) && IsCall(kCriticalCall, kFtol) && memcmp((const void*)kCriticalMultiply, kMultiplyInt, sizeof(kMultiplyInt)) == 0;
	}
}

namespace AttackLimit {
	bool Remove() {
		if (!CheckClient()) {
			DEBUG(L"Unable to match the attack limit of the client");
			return false;
		}
		// The limit comes last, so that a failure never leaves an attack that the calculation can't hold
		for (DWORD dwCall : kRangeCalls) {
			if (!WriteCall(dwCall, RangeFtol_Hook)) {
				return false;
			}
		}
		if (!WriteMemory(kCriticalMultiply, kMultiplyFloat, sizeof(kMultiplyFloat))) {
			return false;
		}
		if (!WriteCall(kCriticalCall, CriticalFtol_Hook)) {
			WriteMemory(kCriticalMultiply, kMultiplyInt, sizeof(kMultiplyInt));
			return false;
		}
		for (const auto& multiplication : kMultiplications) {
			if (!WriteMemory(multiplication.dwAddress, multiplication.patch, multiplication.size)) {
				return false;
			}
		}
		if (!WriteCall(kMagicAvoidCall, CalcDamage__IsMagicAvoided_Hook)) {
			return false;
		}
		bool bWritten = true;
		const DWORD dwMonsterCap = (DWORD)&dMonsterCap;
		for (DWORD dwAddress : kMonsterCapOperands) {
			bWritten &= WriteMemory(dwAddress + 2, &dwMonsterCap, sizeof(dwMonsterCap));
		}
		for (const auto& limit : kLimits) {
			bWritten &= WriteMemory(limit.dwAddress + limit.jump, limit.patch, sizeof(limit.patch));
		}
		return bWritten;
	}
}
