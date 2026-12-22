#include "pch.h"
#include "MeleeSwing.h"

namespace {
	// A shot is first tried as a swing: TryDoingMeleeAttack returns 0 if no monster is in reach, and then the client shoots.
	// pnShootRange0 is only given for a shot. It receives the distance where the shot starts, which is the reach of the swing

	// TMS113 int __thiscall CUserLocal::TryDoingMeleeAttack(CUserLocal *this, SKILLENTRY *pSkill, int nSLV, int *pnShootRange0, int, int, int, int)
	const DWORD kTryDoingMeleeAttack = 0x00969EE5;
	static auto CUserLocal__TryDoingMeleeAttack = reinterpret_cast<int(__thiscall*)(void* ecx, void* pSkill, int nSLV, int* pnShootRange0, int a4, int a5, int a6, int a7)>(kTryDoingMeleeAttack);
	// The calls for a skill. The one for the attack key stays as it is
	const DWORD kSkillCalls[] = {
		0x0096581A, // Repeated while the key is held, such as hurricane
		0x0097A735, // Piercing arrow, when the key is released
		0x00988A4B, // DoActiveSkill_ShootAttack
	};

	// TMS113 int __cdecl get_mortal_blow_prob(CharacterData *pCharacter, SKILLENTRY **ppSkill, int *pnSLV)
	const DWORD kGetMortalBlow = 0x0076F29F;
	const DWORD kGetMortalBlowCall = 0x0096B94D;
	static auto GetMortalBlow = reinterpret_cast<int(__cdecl*)(void* pCharacter, void** ppSkill, int* pnSLV)>(kGetMortalBlow);

	// TMS113 CMob *__thiscall CMobPool::FindHitMobInTrapezoid(CMobPool *this, int x0, int x1, int x2, int y, int r, int bGuidedMob, int nSkillID)
	const DWORD kFindHitMob = 0x006AA010;
	const DWORD kFindHitMobCall = 0x0096FCDE;
	static auto CMobPool__FindHitMobInTrapezoid = reinterpret_cast<void*(__thiscall*)(void* ecx, int x0, int x1, int x2, int y, int r, int bGuidedMob, int nSkillID)>(kFindHitMob);

	// TMS113 void __thiscall COutPacket::Encode1(COutPacket *this, unsigned char n)
	const DWORD kEncode1 = 0x0040661F;
	const DWORD kEncodeRangeCall = 0x00971DCD;
	static auto COutPacket__Encode1 = reinterpret_cast<void(__thiscall*)(void* ecx, int n)>(kEncode1);

	// In TryDoingMeleeAttack
	const DWORD kSwing = 0x0096BA1D; // Monsters are in reach and mortal blow didn't shoot
	const DWORD kSwingNext = 0x0096BA24;
	const DWORD kNoMonster = 0x0096B8EC; // Cleans up and returns 0

	// Switched by the server, see ServerOptions
	static bool bEnabled = false;
	static bool bSkill = false;
	// The shot that replaces a swing. Only valid until TryDoingShootAttack returns
	static void* pCloseMob = nullptr;
	static int nCloseRange = 0;

	int __fastcall SkillMelee_Hook(void* ecx, void* edx, void* pSkill, int nSLV, int* pnShootRange0, int a4, int a5, int a6, int a7) {
		bSkill = true;
		const int nResult = CUserLocal__TryDoingMeleeAttack(ecx, pSkill, nSLV, pnShootRange0, a4, a5, a6, a7);
		bSkill = false;
		return nResult;
	}

	// Mortal blow shoots an arrow of its own, which would replace the skill
	int __cdecl GetMortalBlow_Hook(void* pCharacter, void** ppSkill, int* pnSLV) {
		return bSkill && bEnabled ? 0 : GetMortalBlow(pCharacter, ppSkill, pnSLV);
	}

	__declspec(naked) void Swing_Hook() {
		__asm {
			cmp byte ptr [bEnabled], 0
			je swing
			cmp dword ptr [ebp + 0x10], 0 // pnShootRange0
			je swing
			cmp dword ptr [ebp - 0xA18], 0 // Number of monsters in reach
			je swing
			mov eax, dword ptr [ebp - 0x968] // The first one
			mov pCloseMob, eax
			mov ecx, dword ptr [ebp + 0x10]
			mov eax, dword ptr [ecx]
			mov nCloseRange, eax
			mov dword ptr [ecx], 0 // Shoot from the player, otherwise the arrow starts behind the monster
			jmp kNoMonster
		swing:
			cmp dword ptr [ebp - 0xA18], 0
			jmp kSwingNext
		}
	}

	// The area of a shot has no height at the player and widens with the distance, so it can miss a small monster
	// or one on a slope that the swing would have hit
	void* __fastcall FindHitMob_Hook(void* ecx, void* edx, int x0, int x1, int x2, int y, int r, int bGuidedMob, int nSkillID) {
		void* pMob = CMobPool__FindHitMobInTrapezoid(ecx, x0, x1, x2, y, r, bGuidedMob, nSkillID);
		return pMob == nullptr ? pCloseMob : pMob;
	}

	// The server takes no arrow or star and ignores its attack if the distance is 0
	void __fastcall EncodeRange_Hook(void* ecx, void* edx, int nRange) {
		COutPacket__Encode1(ecx, pCloseMob == nullptr ? nRange : nCloseRange);
	}

	// TMS113 int __thiscall CUserLocal::TryDoingShootAttack(CUserLocal *this, SKILLENTRY *pSkill, int nSLV, int nShootRange0, int bMortalBlow, int tKeyDown, unsigned int nRand)
	static int(__thiscall* _CUserLocal__TryDoingShootAttack)(void* ecx, void* pSkill, int nSLV, int nShootRange0, int bMortalBlow, int tKeyDown, unsigned int nRand) = nullptr;
	int __fastcall CUserLocal__TryDoingShootAttack_Hook(void* ecx, void* edx, void* pSkill, int nSLV, int nShootRange0, int bMortalBlow, int tKeyDown, unsigned int nRand) {
		const int nResult = _CUserLocal__TryDoingShootAttack(ecx, pSkill, nSLV, nShootRange0, bMortalBlow, tKeyDown, nRand);
		pCloseMob = nullptr;
		return nResult;
	}

	bool IsCallTo(DWORD dwCall, DWORD dwTarget) {
		return *(const BYTE*)dwCall == 0xE8 && dwCall + 5 + *(const DWORD*)(dwCall + 1) == dwTarget;
	}

	// Also used for a jump
	bool WriteBranch(DWORD dwAddress, BYTE opcode, void* pTarget) {
		DWORD dwProtect;
		if (!VirtualProtect((void*)dwAddress, 5, PAGE_EXECUTE_READWRITE, &dwProtect)) {
			return false;
		}
		*(BYTE*)dwAddress = opcode;
		*(DWORD*)(dwAddress + 1) = (DWORD)pTarget - (dwAddress + 5);
		VirtualProtect((void*)dwAddress, 5, dwProtect, &dwProtect);
		FlushInstructionCache(GetCurrentProcess(), (void*)dwAddress, 5);
		return true;
	}

	// Nothing is changed unless every function is where it should be
	bool CheckClient() {
		const struct {
			DWORD dwAddress;
			BYTE code[7];
		} codes[] = {
			{ kTryDoingMeleeAttack, { 0xB8, 0x8D, 0x35, 0xB0, 0x00, 0xE8, 0x2D } },
			{ 0x0096EDF1, { 0xB8, 0x8D, 0x36, 0xB0, 0x00, 0xE8, 0x21 } },
			{ kSwing, { 0x83, 0xBD, 0xE8, 0xF5, 0xFF, 0xFF, 0x00 } },
			{ kNoMonster, { 0x83, 0xA5, 0xD0, 0xF2, 0xFF, 0xFF, 0x00 } },
			{ 0x0096B8BA, { 0x8D, 0x85, 0x98, 0xF6, 0xFF, 0xFF, 0x50 } }, // The monsters in reach
		};
		for (const auto& code : codes) {
			if (memcmp((const void*)code.dwAddress, code.code, sizeof(code.code)) != 0) {
				return false;
			}
		}
		for (DWORD dwCall : kSkillCalls) {
			if (!IsCallTo(dwCall, kTryDoingMeleeAttack)) {
				return false;
			}
		}
		return IsCallTo(kGetMortalBlowCall, kGetMortalBlow) && IsCallTo(kFindHitMobCall, kFindHitMob) && IsCallTo(kEncodeRangeCall, kEncode1);
	}
}

namespace MeleeSwing {
	bool Hook() {
		if (!CheckClient()) {
			DEBUG(L"Unable to match the attack functions of the client");
			return false;
		}
		SADDR(&_CUserLocal__TryDoingShootAttack, 0x0096EDF1);
		bool ok = SHOOK(true, &_CUserLocal__TryDoingShootAttack, CUserLocal__TryDoingShootAttack_Hook) &&
			WriteBranch(kGetMortalBlowCall, 0xE8, GetMortalBlow_Hook) &&
			WriteBranch(kFindHitMobCall, 0xE8, FindHitMob_Hook) &&
			WriteBranch(kEncodeRangeCall, 0xE8, EncodeRange_Hook);
		for (DWORD dwCall : kSkillCalls) {
			ok = ok && WriteBranch(dwCall, 0xE8, SkillMelee_Hook);
		}
		// Last, because it needs all the others
		return ok && WriteBranch(kSwing, 0xE9, Swing_Hook);
	}

	void Enable(bool bEnable) {
		bEnabled = bEnable;
	}
}
