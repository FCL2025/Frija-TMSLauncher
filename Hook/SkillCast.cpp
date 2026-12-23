#include "pch.h"
#include "SkillCast.h"
#include "ResMan.h"

#include <unordered_map>

namespace {
	// CUserLocal::DoActiveSkill decides by the id of the skill what it does, and does nothing for an unknown one.
	// These are the places in it where the known skills go
	const DWORD kMeleeAttack = 0x00988388;
	const DWORD kShootAttack = 0x009883E0;
	const DWORD kMagicAttack = 0x0098802C;
	const DWORD kBuff = 0x009883B6;
	const DWORD kPartyBuff = 0x009883CA;
	const DWORD kDebuff = 0x00987E6A;
	const DWORD kSummon = 0x00987EAC;

	// The result of a known skill: cmp dword ptr [ebp+8], 0; jne kUsed. Then follows the end for a skill that wasn't used
	const DWORD kResult = 0x00987059;
	const BYTE kResultCode[] = { 0x83, 0x7D, 0x08, 0x00, 0x0F, 0x85, 0xC3, 0x13, 0x00, 0x00 };
	const DWORD kUsed = 0x00988426;
	// The end: mov esi, [ebp-1Ch]; mov ecx, [ebp-3Ch]. An unknown skill jumps here
	const DWORD kNotUsed = 0x00987063;
	const BYTE kNotUsedCode[] = { 0x8B, 0x75, 0xE4, 0x8B, 0x4D, 0xC4 };
	const DWORD kNotUsedNext = 0x00987069;

	// These jump to the end because a known skill can't be used now, so they must not look like an unknown one
	const struct {
		DWORD dwAddress;
		size_t nOpcode;
		BYTE opcode[2];
	} kFailedJumps[] = {
		{ 0x00987A4E, 2, { 0x0F, 0x84 } },
		{ 0x00987F75, 2, { 0x0F, 0x8F } },
		{ 0x0098829D, 2, { 0x0F, 0x8F } },
		{ 0x00988319, 1, { 0xE9 } },
	};

	// info/type of the newer clients. The names come from what the client does with the skills that both have
	enum SkillType {
		kTypeAreaAttack = 1,
		kTypeAttack = 2,
		kTypeBuff = 10,
		kTypeBuffWithCondition = 11,
		kTypeHide = 14,
		kTypeAura = 16,
		kTypeDebuff = 32,
		kTypeSummon = 33,
		kTypeCancelBuff = 34,
	};

	enum class Kind {
		Attack,
		MagicAttack,
		Buff,
		PartyBuff,
		Debuff,
		Summon,
	};

	static std::unordered_map<int, Kind> skills;

	// The property can have it as a number or as text
	int GetInt(IWzProperty* pParent, const wchar_t* sName) {
		_variant_t value;
		if (FAILED(pParent->get_item(_bstr_t(sName), &value)) || value.vt == VT_EMPTY || value.vt == VT_UNKNOWN || value.vt == VT_DISPATCH ||
			FAILED(VariantChangeType(&value, &value, 0, VT_I4))) {
			return 0;
		}
		return value.lVal;
	}

	bool IsRangedWeapon(int nWeaponType) {
		return nWeaponType == 45 || nWeaponType == 46 || nWeaponType == 47 || nWeaponType == 49; // Bow, crossbow, claw and gun
	}

	// 0 for a skill that can't be used, such as a passive one
	DWORD __cdecl FindTarget(int nSkillID, int nWeaponType) {
		const auto it = skills.find(nSkillID);
		if (it == skills.end()) {
			return 0;
		}
		switch (it->second) {
		case Kind::Attack:
			return IsRangedWeapon(nWeaponType) ? kShootAttack : kMeleeAttack;
		case Kind::MagicAttack:
			return kMagicAttack;
		case Kind::Buff:
			return kBuff;
		case Kind::PartyBuff:
			return kPartyBuff;
		case Kind::Debuff:
			return kDebuff;
		case Kind::Summon:
			return kSummon;
		}
		return 0;
	}

	__declspec(naked) void NotUsed() {
		__asm {
			mov esi, [ebp - 0x1C]
			mov ecx, [ebp - 0x3C]
			jmp kNotUsedNext
		}
	}

	__declspec(naked) void Result_Hook() {
		__asm {
			cmp dword ptr [ebp + 8], 0
			je notUsed
			jmp kUsed
		notUsed:
			jmp NotUsed
		}
	}

	// esi is the id of the skill, ebx the CUserLocal and [ebp-18h] the type of the weapon
	__declspec(naked) void Unknown_Hook() {
		__asm {
			push dword ptr [ebp - 0x18]
			push esi
			call FindTarget
			add esp, 8
			test eax, eax
			je notUsed
			jmp eax
		notUsed:
			jmp NotUsed
		}
	}

	bool Write(DWORD dwAddress, const void* pCode, size_t nSize) {
		DWORD dwProtect;
		if (!VirtualProtect((void*)dwAddress, nSize, PAGE_EXECUTE_READWRITE, &dwProtect)) {
			return false;
		}
		memcpy((void*)dwAddress, pCode, nSize);
		VirtualProtect((void*)dwAddress, nSize, dwProtect, &dwProtect);
		FlushInstructionCache(GetCurrentProcess(), (void*)dwAddress, nSize);
		return true;
	}

	bool WriteJump(DWORD dwAddress, void* pTarget, size_t nSize) {
		std::vector<BYTE> code(nSize, 0x90);
		code[0] = 0xE9;
		*reinterpret_cast<DWORD*>(&code[1]) = (DWORD)pTarget - (dwAddress + 5);
		return Write(dwAddress, code.data(), code.size());
	}

	// Nothing is changed unless everything is where it should be
	bool CheckClient() {
		const struct {
			DWORD dwAddress;
			BYTE code[6];
		} targets[] = {
			{ kMeleeAttack, { 0xFF, 0x75, 0xEC, 0x8B, 0xCB, 0xFF } }, // push [ebp-14h]; mov ecx, ebx; push [ebp-10h]
			{ kShootAttack, { 0xFF, 0x75, 0xEC, 0x8B, 0xCB, 0xFF } },
			{ kMagicAttack, { 0xFF, 0x75, 0xEC, 0x8B, 0xCB, 0xFF } },
			{ kSummon, { 0xFF, 0x75, 0xEC, 0x8B, 0xCB, 0xFF } },
			{ kBuff, { 0xFF, 0x75, 0xE8, 0x8B, 0x4D, 0xF0 } }, // push [ebp-18h]; mov ecx, [ebp-10h]
			{ kPartyBuff, { 0xFF, 0x75, 0xE8, 0x8B, 0x4D, 0xF0 } },
			{ kDebuff, { 0x6A, 0x04, 0xE9, 0xD8, 0xF1, 0xFF } }, // push 4
		};
		for (const auto& target : targets) {
			if (memcmp((const void*)target.dwAddress, target.code, sizeof(target.code)) != 0) {
				return false;
			}
		}
		for (const auto& jump : kFailedJumps) {
			const DWORD dwOffset = jump.dwAddress + jump.nOpcode;
			if (memcmp((const void*)jump.dwAddress, jump.opcode, jump.nOpcode) != 0 || *(const DWORD*)dwOffset != kNotUsed - (dwOffset + 4)) {
				return false;
			}
		}
		return memcmp((const void*)kResult, kResultCode, sizeof(kResultCode)) == 0 &&
			memcmp((const void*)kNotUsed, kNotUsedCode, sizeof(kNotUsedCode)) == 0;
	}
}

namespace SkillCast {
	bool Hook() {
		if (!CheckClient()) {
			DEBUG(L"Unable to match the use of skills");
			return false;
		}
		// The unknown skills last: the others must not go there by then
		bool ok = WriteJump(kResult, Result_Hook, sizeof(kResultCode));
		for (const auto& jump : kFailedJumps) {
			const DWORD dwOffset = jump.dwAddress + jump.nOpcode;
			const DWORD dwDistance = (DWORD)NotUsed - (dwOffset + 4);
			ok = ok && Write(dwOffset, &dwDistance, sizeof(dwDistance));
		}
		return ok && WriteJump(kNotUsed, Unknown_Hook, sizeof(kNotUsedCode));
	}

	void Add(int nSkillID, IWzProperty* pSkill) {
		const IWzPropertyPtr pInfo = ResMan::GetProperty(pSkill, L"info");
		if (pInfo == nullptr) {
			return;
		}
		// A few passive skills have the type of a buff
		if (GetInt(pSkill, L"psd") != 0 && ResMan::GetProperty(pSkill, L"action") == nullptr) {
			return;
		}
		switch (GetInt(pInfo, L"type")) {
		case kTypeAreaAttack:
		case kTypeAttack:
			skills[nSkillID] = GetInt(pInfo, L"magicDamage") != 0 ? Kind::MagicAttack : Kind::Attack;
			break;
		case kTypeBuff:
		case kTypeBuffWithCondition:
		case kTypeHide:
		case kTypeAura:
			skills[nSkillID] = GetInt(pInfo, L"massSpell") != 0 ? Kind::PartyBuff : Kind::Buff;
			break;
		case kTypeDebuff:
		case kTypeCancelBuff:
			skills[nSkillID] = Kind::Debuff;
			break;
		case kTypeSummon:
			skills[nSkillID] = Kind::Summon;
			break;
		}
	}
}
