#include "pch.h"
#include "DamageCap.h"
#include "DamageNumber.h"
#include "DamageSkin.h"

#include <map>

namespace {
	// Saved next to the other options of the client
	const char* const kRegistryNames[DamageNumber::kOwnerCount] = { "soDamageNumber", "soOtherDamageNumber" };
	const size_t kConfigKeyOffset = 0x114; // TMS113 CConfig

	// TMS113 singletons
	void*& gConfig = *reinterpret_cast<void**>(0x00BF16EC);
	void*& gUserLocal = *reinterpret_cast<void**>(0x00BF16E8);
	void*& gContext = *reinterpret_cast<void**>(0x00BED280);
	void*& gSkillInfo = *reinterpret_cast<void**>(0x00BED244);

	const size_t kCharacterIdOffset = 0xF04; // CUser
	const size_t kSummonOwnerOffset = 0xB0; // CSummoned, the CUser
	const size_t kCharacterDataOffset = 0x2084; // CWvsContext
	const int kMobColor = 0;
	const int kHealColor = 1; // 2 is damage of a character

	// The status of a monster has the value, the skill that caused it and the end time
	const size_t kPoisonOffset = 0x21C; // CMob
	const size_t kWebOffset = 0x280;
	const size_t kAmbushOffset = 0x2C0;
	const size_t kVenomOffset = 0x2D0;
	const DWORD kFlamethrower = 5211004; // The only skill of the burned status

	// The Frija-v113 server writes who caused the damage behind the last field of the packet, see DamageCasterTail.java:
	// pairs of skill and character id, their count and this mark. Other servers don't, and the client never reads it
	const DWORD kCasterMark = 0x54534143;
	const DWORD kMaxCasters = 64;
	struct Caster {
		DWORD dwSkillId; // 0 if the packet only has one damage
		DWORD dwCharacterId;
	};
	const size_t kPacketBufferOffset = 0x8; // CInPacket
	const size_t kPacketLengthOffset = 0xC;
	const size_t kPacketReadOffset = 0x14;

	static bool bVisible[DamageNumber::kOwnerCount] = { true, true };
	static bool bLoaded = false;
	static bool bOptions = false; // Without the check boxes nobody could show the numbers again

	template <typename T>
	T& Field(void* pObject, size_t offset) {
		return *reinterpret_cast<T*>((BYTE*)pObject + offset);
	}

	void Load() {
		if (bLoaded || gConfig == nullptr) {
			return;
		}
		bLoaded = true;
		HKEY hKey = Field<HKEY>(gConfig, kConfigKeyOffset);
		for (int i = 0; hKey != nullptr && i < DamageNumber::kOwnerCount; i++) {
			DWORD dwValue = 0;
			DWORD dwType = 0;
			DWORD dwSize = sizeof(dwValue);
			if (RegQueryValueExA(hKey, kRegistryNames[i], nullptr, &dwType, (BYTE*)&dwValue, &dwSize) == ERROR_SUCCESS &&
				dwType == REG_DWORD) {
				bVisible[i] = dwValue != 0;
			}
		}
	}

	// Every number shown inside a scope belongs to the character with this id, outside of them to the player.
	// The destructor also runs when the client throws
	const DWORD kPlayer = 0;
	const DWORD kUnknownCharacter = MAXDWORD; // Somebody else
	static DWORD dwOwner = kPlayer;

	class Scope {
	public:
		explicit Scope(DWORD dwCharacterId) : dwOld(dwOwner) {
			dwOwner = dwCharacterId;
		}
		~Scope() {
			dwOwner = dwOld;
		}
		Scope(const Scope&) = delete;
		Scope& operator=(const Scope&) = delete;
	private:
		const DWORD dwOld;
	};

	DWORD GetPlayerId() {
		return gUserLocal == nullptr ? kPlayer : Field<DWORD>(gUserLocal, kCharacterIdOffset);
	}

	bool IsOther() {
		return dwOwner != kPlayer && dwOwner != GetPlayerId();
	}

	bool IsHidden() {
		Load();
		return bOptions && !bVisible[IsOther() ? DamageNumber::kOthers : DamageNumber::kSelf];
	}

	// TMS113 int __thiscall CSkillInfo::GetSkillLevel(CSkillInfo *this, CharacterData *pCharacter, int nSkillID, SKILLENTRY **ppSkill)
	const DWORD kGetSkillLevel = 0x0076B36D;
	static auto CSkillInfo__GetSkillLevel = reinterpret_cast<int(__thiscall*)(void* ecx, void* pCharacter, DWORD dwSkillId, void** ppSkill)>(kGetSkillLevel);

	// Only a guess for servers that don't tell who caused a status: it can't be the player without that skill
	bool HasSkill(DWORD dwSkillId) {
		void* pCharacter = gContext == nullptr ? nullptr : Field<void*>(gContext, kCharacterDataOffset);
		return dwSkillId != 0 && pCharacter != nullptr && gSkillInfo != nullptr &&
			CSkillInfo__GetSkillLevel(gSkillInfo, pCharacter, dwSkillId, nullptr) > 0;
	}

	// Returns the number of casters, 0 without the mark
	DWORD GetCasters(void* iPacket, const Caster*& pCasters) {
		const BYTE* pBuffer = Field<const BYTE*>(iPacket, kPacketBufferOffset);
		const DWORD dwLength = Field<WORD>(iPacket, kPacketLengthOffset);
		const DWORD dwRead = Field<DWORD>(iPacket, kPacketReadOffset);
		const DWORD dwFooter = sizeof(DWORD) * 2;
		if (pBuffer == nullptr || dwRead > dwLength || dwLength - dwRead < dwFooter + sizeof(Caster)) {
			return 0;
		}
		const DWORD* pFooter = (const DWORD*)(pBuffer + dwLength - dwFooter);
		const DWORD dwCount = pFooter[0];
		if (pFooter[1] != kCasterMark || dwCount > kMaxCasters || dwCount * sizeof(Caster) > dwLength - dwRead - dwFooter) {
			return 0;
		}
		pCasters = (const Caster*)pFooter - dwCount;
		return dwCount;
	}

	// Who caused the status of a monster with a skill. Never freed, because the client may still use the hooks
	// while this dll is unloaded. The client reuses the memory of a monster, so a new one starts with ForgetCasters
	typedef std::pair<void*, DWORD> StatusKey;
	static std::map<StatusKey, DWORD>& casters = *new std::map<StatusKey, DWORD>();

	void RememberCasters(void* pMob, void* iPacket) {
		const Caster* pCasters = nullptr;
		const DWORD dwCount = GetCasters(iPacket, pCasters);
		for (DWORD i = 0; i < dwCount; i++) {
			casters[StatusKey(pMob, pCasters[i].dwSkillId)] = pCasters[i].dwCharacterId;
		}
	}

	void ForgetCasters(void* pMob) {
		casters.erase(casters.lower_bound(StatusKey(pMob, 0)), casters.upper_bound(StatusKey(pMob, MAXDWORD)));
	}

	DWORD GetStatusOwner(void* pMob, DWORD dwSkillId) {
		const auto it = casters.find(StatusKey(pMob, dwSkillId));
		return it != casters.end() ? it->second : HasSkill(dwSkillId) ? kPlayer : kUnknownCharacter;
	}

#pragma region Number
	// Only the damage of a monster has a skin: not what a character takes, and not the fields with their own rules.
	// The calls in CMob::ShowDamage
	const DWORD kMobNumberCall = 0x0069BCF8;
	const DWORD kMobMissCall = 0x0069BCDF;

	bool IsMobDamage(void* pReturnAddress, DWORD dwCall, int nColor) {
		return (DWORD)pReturnAddress == dwCall + 5 && nColor == kMobColor;
	}

	DWORD GetOwnerId() {
		return IsOther() ? dwOwner : GetPlayerId();
	}

	// TMS113 void __thiscall CAnimationDisplayer::Effect_HP(void *this, int x, int y, int nValue, int nColor, int bCritical)
	const DWORD kEffectHP = 0x004381F0;
	static void(__thiscall* _Effect_HP)(void* ecx, int x, int y, int nValue, int nColor, int bCritical) = nullptr;
	void __fastcall Effect_HP_Hook(void* ecx, void* edx, int x, int y, int nValue, int nColor, int bCritical) {
		if (nColor != kHealColor && IsHidden()) {
			return;
		}
		if (!IsMobDamage(_ReturnAddress(), kMobNumberCall, nColor) ||
			!DamageSkin::ShowNumber(ecx, GetOwnerId(), !IsOther(), x, y, DamageCap::Decode(nValue), bCritical != 0)) {
			_Effect_HP(ecx, x, y, nValue, nColor, bCritical);
		}
	}

	// TMS113 void __thiscall CAnimationDisplayer::Effect_Miss(void *this, int x, int y, int nColor)
	const DWORD kEffectMiss = 0x00438EC9;
	static void(__thiscall* _Effect_Miss)(void* ecx, int x, int y, int nColor) = nullptr;
	void __fastcall Effect_Miss_Hook(void* ecx, void* edx, int x, int y, int nColor) {
		if (IsHidden()) {
			return;
		}
		if (!IsMobDamage(_ReturnAddress(), kMobMissCall, nColor) || !DamageSkin::ShowMiss(ecx, GetOwnerId(), !IsOther(), x, y)) {
			_Effect_Miss(ecx, x, y, nColor);
		}
	}
#pragma endregion

#pragma region Mob
	// TMS113 void __thiscall CMob::OnHit(CMob *this, unsigned int dwCharacterId, ...), 13 values
	static void(__thiscall* _CMob__OnHit)(void* ecx, DWORD dwCharacterId, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD,
		DWORD, DWORD, DWORD, DWORD, DWORD, DWORD) = nullptr;
	void __fastcall CMob__OnHit_Hook(void* ecx, void* edx, DWORD dwCharacterId, DWORD a2, DWORD a3, DWORD a4, DWORD a5, DWORD a6, DWORD a7,
		DWORD a8, DWORD a9, DWORD a10, DWORD a11, DWORD a12, DWORD a13) {
		Scope scope(dwCharacterId);
		_CMob__OnHit(ecx, dwCharacterId, a2, a3, a4, a5, a6, a7, a8, a9, a10, a11, a12, a13);
	}

	// TMS113 void __thiscall CMob::ShowDamage(CMob *this, int nDamage, int nAttackIdx, int bCritical, int bHalfHeight)
	const DWORD kShowDamage = 0x0069BC68;
	static auto CMob__ShowDamage = reinterpret_cast<void(__thiscall*)(void* ecx, int, int, int, int)>(kShowDamage);

	// CMob::Update shows the damage of a status every second
	const DWORD kPoisonCall = 0x0069A2DD;
	const DWORD kVenomCall = 0x0069A32B;
	const DWORD kAmbushCall = 0x0069A379;
	const DWORD kBurnedCall = 0x0069A3ED;

	template <size_t nStatusOffset>
	void __fastcall ShowStatusDamage_Hook(void* ecx, void* edx, int nDamage, int nAttackIdx, int bCritical, int bHalfHeight) {
		Scope scope(GetStatusOwner(ecx, Field<DWORD>(ecx, nStatusOffset + sizeof(DWORD))));
		CMob__ShowDamage(ecx, nDamage, nAttackIdx, bCritical, bHalfHeight);
	}

	void __fastcall ShowBurnedDamage_Hook(void* ecx, void* edx, int nDamage, int nAttackIdx, int bCritical, int bHalfHeight) {
		Scope scope(GetStatusOwner(ecx, kFlamethrower));
		CMob__ShowDamage(ecx, nDamage, nAttackIdx, bCritical, bHalfHeight);
	}

	// TMS113 void __thiscall CMob::OnStatSet(CMob *this, CInPacket *iPacket)
	static void(__thiscall* _CMob__OnStatSet)(void* ecx, void* iPacket) = nullptr;
	void __fastcall CMob__OnStatSet_Hook(void* ecx, void* edx, void* iPacket) {
		RememberCasters(ecx, iPacket);
		_CMob__OnStatSet(ecx, iPacket);
	}

	// TMS113 void __thiscall CMob::SetTemporaryStat(CMob *this, CInPacket *iPacket, int nCalcDamageIndex), all of them when it appears
	static void(__thiscall* _CMob__SetTemporaryStat)(void* ecx, void* iPacket, int nCalcDamageIndex) = nullptr;
	void __fastcall CMob__SetTemporaryStat_Hook(void* ecx, void* edx, void* iPacket, int nCalcDamageIndex) {
		ForgetCasters(ecx);
		RememberCasters(ecx, iPacket);
		_CMob__SetTemporaryStat(ecx, iPacket, nCalcDamageIndex);
	}

	// TMS113 void __thiscall CMob::OnDamaged(CMob *this, CInPacket *iPacket)
	static DWORD dwPacketCaster = 0;
	static void(__thiscall* _CMob__OnDamaged)(void* ecx, void* iPacket) = nullptr;
	void __fastcall CMob__OnDamaged_Hook(void* ecx, void* edx, void* iPacket) {
		const Caster* pCasters = nullptr;
		dwPacketCaster = GetCasters(iPacket, pCasters) > 0 ? pCasters[0].dwCharacterId : 0;
		_CMob__OnDamaged(ecx, iPacket);
		dwPacketCaster = 0;
	}

	// CMob::OnDamaged and the packet for a monster hit by another one. Without a caster in the packet it is the damage of
	// somebody else, because the client shows the damage of the player by itself. The only exception is shadow web
	const DWORD kDamagedCall = 0x0069F60B;
	const DWORD kDamagedByMobCall = 0x006A3451;
	void __fastcall ShowPacketDamage_Hook(void* ecx, void* edx, int nDamage, int nAttackIdx, int bCritical, int bHalfHeight) {
		const DWORD dwCaster = dwPacketCaster;
		dwPacketCaster = 0;
		const bool bOwnWeb = Field<DWORD>(ecx, kWebOffset) != 0 && HasSkill(Field<DWORD>(ecx, kWebOffset + sizeof(DWORD)));
		Scope scope(dwCaster != 0 ? dwCaster : bOwnWeb ? kPlayer : kUnknownCharacter);
		CMob__ShowDamage(ecx, nDamage, nAttackIdx, bCritical, bHalfHeight);
	}
#pragma endregion

#pragma region User
	// TMS113 void __thiscall CUser::MakeIncDecHPEffect(CUser *this, int nDelta)
	static void(__thiscall* _CUser__MakeIncDecHPEffect)(void* ecx, int nDelta) = nullptr;
	void __fastcall CUser__MakeIncDecHPEffect_Hook(void* ecx, void* edx, int nDelta) {
		Scope scope(Field<DWORD>(ecx, kCharacterIdOffset));
		_CUser__MakeIncDecHPEffect(ecx, nDelta);
	}

	// TMS113 void __thiscall CUser::OnEffect(CUser *this, CInPacket *iPacket), one of the effects is a miss
	static void(__thiscall* _CUser__OnEffect)(void* ecx, void* iPacket) = nullptr;
	void __fastcall CUser__OnEffect_Hook(void* ecx, void* edx, void* iPacket) {
		Scope scope(Field<DWORD>(ecx, kCharacterIdOffset));
		_CUser__OnEffect(ecx, iPacket);
	}

	// TMS113 void __thiscall CSummoned::MakeIncDecHPEffect(CSummoned *this, int nDelta)
	static void(__thiscall* _CSummoned__MakeIncDecHPEffect)(void* ecx, int nDelta) = nullptr;
	void __fastcall CSummoned__MakeIncDecHPEffect_Hook(void* ecx, void* edx, int nDelta) {
		void* pOwner = Field<void*>(ecx, kSummonOwnerOffset);
		Scope scope(pOwner != nullptr ? Field<DWORD>(pOwner, kCharacterIdOffset) : kPlayer);
		_CSummoned__MakeIncDecHPEffect(ecx, nDelta);
	}
#pragma endregion

	const struct {
		DWORD dwCall;
		void(__fastcall* pHook)(void* ecx, void* edx, int, int, int, int);
	} kShowDamageCalls[] = {
		{ kPoisonCall, ShowStatusDamage_Hook<kPoisonOffset> },
		{ kVenomCall, ShowStatusDamage_Hook<kVenomOffset> },
		{ kAmbushCall, ShowStatusDamage_Hook<kAmbushOffset> },
		{ kBurnedCall, ShowBurnedDamage_Hook },
		{ kDamagedCall, ShowPacketDamage_Hook },
		{ kDamagedByMobCall, ShowPacketDamage_Hook },
	};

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

	// Nothing is changed unless every function is where it should be
	bool CheckClient() {
		const struct {
			DWORD dwAddress;
			BYTE code[5];
		} functions[] = {
			{ kEffectHP, { 0xB8, 0x6F, 0x35, 0xAA, 0x00 } },
			{ kEffectMiss, { 0xB8, 0x9C, 0x35, 0xAA, 0x00 } },
			{ 0x0069B616, { 0xB8, 0xEC, 0xBF, 0xAC, 0x00 } },
			{ 0x0069ED3C, { 0xB8, 0x34, 0xC3, 0xAC, 0x00 } },
			{ 0x006A2860, { 0x55, 0x8B, 0xEC, 0x83, 0xEC } },
			{ 0x0069F5E9, { 0x53, 0x56, 0x57, 0x8B, 0x7C } },
			{ 0x00948FDD, { 0x8B, 0x44, 0x24, 0x04, 0x85 } },
			{ 0x00951694, { 0xB8, 0x30, 0x16, 0xB0, 0x00 } },
			{ 0x007AA6D3, { 0x83, 0x7C, 0x24, 0x04, 0x00 } },
			{ kGetSkillLevel, { 0x55, 0x8B, 0xEC, 0x51, 0x8B } },
		};
		for (const auto& function : functions) {
			if (memcmp((const void*)function.dwAddress, function.code, sizeof(function.code)) != 0) {
				return false;
			}
		}
		for (const auto& call : kShowDamageCalls) {
			if (!IsCallTo(call.dwCall, kShowDamage)) {
				return false;
			}
		}
		return IsCallTo(kMobNumberCall, kEffectHP) && IsCallTo(kMobMissCall, kEffectMiss);
	}

	bool Install() {
		if (!CheckClient()) {
			DEBUG(L"Unable to match the damage number functions of the client");
			return false;
		}
		for (const auto& call : kShowDamageCalls) {
			if (!WriteCall(call.dwCall, call.pHook)) {
				return false;
			}
		}
		SADDR(&_Effect_HP, kEffectHP);
		SADDR(&_Effect_Miss, kEffectMiss);
		SADDR(&_CMob__OnHit, 0x0069B616);
		SADDR(&_CMob__OnStatSet, 0x0069ED3C);
		SADDR(&_CMob__SetTemporaryStat, 0x006A2860);
		SADDR(&_CMob__OnDamaged, 0x0069F5E9);
		SADDR(&_CUser__MakeIncDecHPEffect, 0x00948FDD);
		SADDR(&_CUser__OnEffect, 0x00951694);
		SADDR(&_CSummoned__MakeIncDecHPEffect, 0x007AA6D3);
		return SHOOK(true, &_Effect_HP, Effect_HP_Hook) &&
			SHOOK(true, &_Effect_Miss, Effect_Miss_Hook) &&
			SHOOK(true, &_CMob__OnHit, CMob__OnHit_Hook) &&
			SHOOK(true, &_CMob__OnStatSet, CMob__OnStatSet_Hook) &&
			SHOOK(true, &_CMob__SetTemporaryStat, CMob__SetTemporaryStat_Hook) &&
			SHOOK(true, &_CMob__OnDamaged, CMob__OnDamaged_Hook) &&
			SHOOK(true, &_CUser__MakeIncDecHPEffect, CUser__MakeIncDecHPEffect_Hook) &&
			SHOOK(true, &_CUser__OnEffect, CUser__OnEffect_Hook) &&
			SHOOK(true, &_CSummoned__MakeIncDecHPEffect, CSummoned__MakeIncDecHPEffect_Hook);
	}
}

namespace DamageNumber {
	bool Hook() {
		static const bool bHooked = Install();
		return bHooked;
	}

	bool AddOptions() {
		bOptions = Hook();
		return bOptions;
	}

	bool IsVisible(Owner owner) {
		Load();
		return bVisible[owner];
	}

	void SetVisible(Owner owner, bool bNew) {
		Load();
		bVisible[owner] = bNew;
	}

	void Save() {
		HKEY hKey = gConfig == nullptr ? nullptr : Field<HKEY>(gConfig, kConfigKeyOffset);
		for (int i = 0; i < kOwnerCount; i++) {
			const DWORD dwValue = bVisible[i];
			if (hKey == nullptr || RegSetValueExA(hKey, kRegistryNames[i], 0, REG_DWORD, (const BYTE*)&dwValue, sizeof(dwValue)) != ERROR_SUCCESS) {
				DEBUG(L"Unable to save the damage number options");
			}
		}
	}
}
