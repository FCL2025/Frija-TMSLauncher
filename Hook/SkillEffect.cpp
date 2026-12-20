#include "pch.h"
#include "Gr2D.h"
#include "SkillEffect.h"

#include <unordered_map>

namespace {
	// Saved next to the other options of the client
	const char* const kRegistryNames[SkillEffect::kOwnerCount] = { "soSkillEffect", "soOtherSkillEffect" };
	const size_t kConfigKeyOffset = 0x114; // TMS113 CConfig

	// TMS113 singletons
	void*& gGr2D = *reinterpret_cast<void**>(0x00BF66FC);
	void*& gConfig = *reinterpret_cast<void**>(0x00BF16EC);
	void*& gUserLocal = *reinterpret_cast<void**>(0x00BF16E8);

	const size_t kCharacterIdOffset = 0xF04; // CUser
	const size_t kAreaOwnerOffset = 0x8; // AFFECTEDAREA
	const size_t kAreaLayersOffset = 0x3C;
	const size_t kBulletEffectOffset = 0x20; // Bullet of the animation displayer, its layer is loaded from this path

	static int nOpacity[SkillEffect::kOwnerCount] = { 100, 100 };
	static bool bLoaded = false;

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
		for (int i = 0; hKey != nullptr && i < SkillEffect::kOwnerCount; i++) {
			DWORD dwValue = 0;
			DWORD dwType = 0;
			DWORD dwSize = sizeof(dwValue);
			if (RegQueryValueExA(hKey, kRegistryNames[i], nullptr, &dwType, (BYTE*)&dwValue, &dwSize) == ERROR_SUCCESS &&
				dwType == REG_DWORD && dwValue <= 100) {
				nOpacity[i] = dwValue;
			}
		}
	}

	// Every layer loaded inside a scope belongs to its owner. The destructor also runs when the client throws
	struct State {
		bool bOthers;
		bool bSkill; // Only these layers are changed
	};
	static State state = {};

	class Scope {
	public:
		Scope(bool bOthers, bool bSkill) : old(state) {
			state.bOthers = bOthers;
			state.bSkill = bSkill;
		}
		~Scope() {
			state = old;
		}
		Scope(const Scope&) = delete;
		Scope& operator=(const Scope&) = delete;
	private:
		const State old;
	};

	// An animation that loads its layers later, in its own update. The list nodes of the client are
	// reused, so a new animation always replaces the state of the old one.
	// Never freed, because the client may still use the hooks while this dll is unloaded
	static std::unordered_map<void*, State>& states = *new std::unordered_map<void*, State>();

	void Remember(void* pInfo) {
		if (state.bOthers || state.bSkill) {
			states[pInfo] = state;
		}
		else {
			states.erase(pInfo);
		}
	}

	State Recall(void* pInfo) {
		const auto it = states.find(pInfo);
		return it == states.end() ? State{} : it->second;
	}

	// Monster skills are in Skill/MobSkill.img, and a summon is a creature and not an effect
	bool IsSkillPath(const wchar_t* path) {
		return path != nullptr && _wcsnicmp(path, L"Skill/", 6) == 0 && _wcsnicmp(path + 6, L"MobSkill", 8) != 0 &&
			wcsstr(path, L"/summon/") == nullptr;
	}

	// The client passes Ztl_bstr_t as a pointer to its data, which starts with the string
	bool IsSkillPath(const wchar_t* const* ppData) {
		return ppData != nullptr && IsSkillPath(*ppData);
	}

	bool IsOtherCharacter(DWORD dwCharacterId) {
		return dwCharacterId != 0 && gUserLocal != nullptr && Field<DWORD>(gUserLocal, kCharacterIdOffset) != dwCharacterId;
	}

#pragma region Layer
	// TMS113 IWzGr2DLayerPtr* __cdecl CAnimationDisplayer::LoadLayer(IWzGr2DLayerPtr *result, IWzProperty *pProp, int bFlip,
	//	IWzVector2D *pOrigin, int rx, int ry, IWzGr2DLayer *pOverlay, int z, int alpha, int nMag)
	static void** (__cdecl* _LoadLayer)(void** result, void* pProp, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD) = nullptr;
	void** __cdecl LoadLayer_Hook(void** result, void* pProp, DWORD a3, DWORD a4, DWORD a5, DWORD a6, DWORD a7, DWORD a8, DWORD a9, DWORD a10) {
		void** ret = _LoadLayer(result, pProp, a3, a4, a5, a6, a7, a8, a9, a10);
		if (state.bSkill && ret != nullptr && *ret != nullptr && gGr2D != nullptr && Gr2D::HookLayer(gGr2D)) {
			Load();
			Gr2D::SetLayerOpacity(*ret, &nOpacity[state.bOthers ? SkillEffect::kOthers : SkillEffect::kSelf]);
		}
		return ret;
	}

	// The same with a path, it calls the one above
	static void** (__cdecl* _LoadLayerPath)(void** result, const wchar_t* path, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD) = nullptr;
	void** __cdecl LoadLayerPath_Hook(void** result, const wchar_t* path, DWORD a3, DWORD a4, DWORD a5, DWORD a6, DWORD a7, DWORD a8, DWORD a9, DWORD a10) {
		Scope scope(state.bOthers, IsSkillPath(path));
		return _LoadLayerPath(result, path, a3, a4, a5, a6, a7, a8, a9, a10);
	}

	// TMS113 int __thiscall CUser::LoadLayer(CUser *this, Ztl_bstr_t sUOL, int bFlip, USERLAYER *pLayer, int *pDelay)
	static DWORD(__thiscall* _CUser__LoadLayer)(void* ecx, const wchar_t** path, DWORD, DWORD, DWORD) = nullptr;
	DWORD __fastcall CUser__LoadLayer_Hook(void* ecx, void* edx, const wchar_t** path, DWORD a2, DWORD a3, DWORD a4) {
		Scope scope(state.bOthers, IsSkillPath(path));
		return _CUser__LoadLayer(ecx, path, a2, a3, a4);
	}
#pragma endregion

#pragma region Animation
	// TMS113 void __thiscall CAnimationDisplayer::RegisterFallingAnimation(void *this, const wchar_t *sUOL, ...)
	static void(__thiscall* _RegisterFalling)(void* ecx, const wchar_t* path, DWORD, DWORD, DWORD) = nullptr;
	void __fastcall RegisterFalling_Hook(void* ecx, void* edx, const wchar_t* path, DWORD a2, DWORD a3, DWORD a4) {
		Scope scope(state.bOthers, IsSkillPath(path));
		_RegisterFalling(ecx, path, a2, a3, a4);
	}

	// TMS113 void __thiscall CAnimationDisplayer::RegisterExplosionAnimation(void *this, const wchar_t *sUOL, RECT *pRect)
	static void(__thiscall* _RegisterExplosion)(void* ecx, const wchar_t* path, DWORD) = nullptr;
	void __fastcall RegisterExplosion_Hook(void* ecx, void* edx, const wchar_t* path, DWORD a2) {
		Scope scope(state.bOthers, IsSkillPath(path));
		_RegisterExplosion(ecx, path, a2);
	}

	// TMS113 void __thiscall CAnimationDisplayer::RegisterFootHoldAnimation(void *this, const wchar_t *sUOL, ...)
	static void(__thiscall* _RegisterFootHold)(void* ecx, const wchar_t* path, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD) = nullptr;
	void __fastcall RegisterFootHold_Hook(void* ecx, void* edx, const wchar_t* path, DWORD a2, DWORD a3, DWORD a4, DWORD a5, DWORD a6, DWORD a7) {
		Scope scope(state.bOthers, IsSkillPath(path));
		_RegisterFootHold(ecx, path, a2, a3, a4, a5, a6, a7);
	}

	enum Animation {
		kBullet,
		kMagicBullet,
		kFalling,
		kExplosion,
		kChainLightning,
		kAnimationCount
	};

	struct AnimationAddress {
		DWORD dwAddTail; // INFO* __thiscall ZList<INFO>::AddTail(void *this)
		DWORD dwUpdate; // int __thiscall INFO::Update(INFO *this, int tCurTime), not 0 when it is finished
	};
	const AnimationAddress kAnimations[kAnimationCount] = {
		{ 0x0044780D, 0x0043FB9E },
		{ 0x00447CAB, 0x00440C22 },
		{ 0x00447FBF, 0x004416C1 },
		{ 0x00448149, 0x00441AD6 },
		{ 0x004482D3, 0x0044401E },
	};
	typedef void* (__thiscall* AddTail_t)(void* ecx);
	typedef int(__thiscall* Update_t)(void* ecx, int tCurTime);
	static AddTail_t _AddTail[kAnimationCount] = {};
	static Update_t _Update[kAnimationCount] = {};

	template <int N>
	void* __fastcall AddTail_Hook(void* ecx, void* edx) {
		void* pInfo = _AddTail[N](ecx);
		Remember(pInfo);
		return pInfo;
	}

	template <int N>
	int __fastcall Update_Hook(void* ecx, void* edx, int tCurTime) {
		const State info = Recall(ecx);
		Scope scope(info.bOthers, N == kBullet ? IsSkillPath(Field<const wchar_t**>(ecx, kBulletEffectOffset)) : info.bSkill);
		const int nResult = _Update[N](ecx, tCurTime);
		if (nResult != 0) {
			states.erase(ecx);
		}
		return nResult;
	}

	template <int N>
	bool HookAnimation() {
		SADDR(&_AddTail[N], kAnimations[N].dwAddTail);
		SADDR(&_Update[N], kAnimations[N].dwUpdate);
		return SHOOK(true, &_AddTail[N], AddTail_Hook<N>) && SHOOK(true, &_Update[N], Update_Hook<N>);
	}
#pragma endregion

#pragma region Mob
	// TMS113 void __thiscall CMob::AddDamageInfo(CMob *this, unsigned int dwCharacterId, ...), 17 values. Adds the hit effect
	static void(__thiscall* _CMob__AddDamageInfo)(void* ecx, DWORD dwCharacterId,
		DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD,
		DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD) = nullptr;
	void __fastcall CMob__AddDamageInfo_Hook(void* ecx, void* edx, DWORD dwCharacterId,
		DWORD a2, DWORD a3, DWORD a4, DWORD a5, DWORD a6, DWORD a7, DWORD a8, DWORD a9,
		DWORD a10, DWORD a11, DWORD a12, DWORD a13, DWORD a14, DWORD a15, DWORD a16, DWORD a17) {
		Scope scope(IsOtherCharacter(dwCharacterId), false);
		_CMob__AddDamageInfo(ecx, dwCharacterId, a2, a3, a4, a5, a6, a7, a8, a9, a10, a11, a12, a13, a14, a15, a16, a17);
	}

	// TMS113 HITEFFECT* __thiscall ZList<CMob::HITEFFECT>::AddTail(void *this)
	static void* (__thiscall* _HitEffect__AddTail)(void* ecx) = nullptr;
	void* __fastcall HitEffect__AddTail_Hook(void* ecx, void* edx) {
		void* pHitEffect = _HitEffect__AddTail(ecx);
		Remember(pHitEffect);
		return pHitEffect;
	}

	// TMS113 IWzGr2DLayerPtr* __thiscall CMob::LoadLayer(CMob *this, IWzGr2DLayerPtr *result, Ztl_bstr_t sUOL, ...)
	const DWORD kMobLoadLayer = 0x0069BE03;
	static void* pCurHitEffect = nullptr;
	static DWORD(__thiscall* _CMob__LoadLayer)(void* ecx, DWORD, const wchar_t** path, DWORD, DWORD, DWORD, DWORD) = nullptr;
	DWORD __fastcall CMob__LoadLayer_Hook(void* ecx, void* edx, DWORD a1, const wchar_t** path, DWORD a3, DWORD a4, DWORD a5, DWORD a6) {
		const bool bOthers = pCurHitEffect != nullptr ? Recall(pCurHitEffect).bOthers : state.bOthers;
		pCurHitEffect = nullptr;
		Scope scope(bOthers, IsSkillPath(path));
		return _CMob__LoadLayer(ecx, a1, path, a3, a4, a5, a6);
	}

	// CMob::Update shows the hit effects in these two calls, the HITEFFECT is in esi
	const DWORD kHitEffectCalls[] = { 0x0069AE71, 0x0069AF07 };
	__declspec(naked) void LoadHitEffect() {
		__asm {
			mov pCurHitEffect, esi
			jmp CMob__LoadLayer_Hook
		}
	}
#pragma endregion

#pragma region User
	// TMS113 void __thiscall CUserPool::OnUserRemotePacket(CUserPool *this, int nType, CInPacket *iPacket)
	static void(__thiscall* _CUserPool__OnUserRemotePacket)(void* ecx, int nType, void* iPacket) = nullptr;
	void __fastcall CUserPool__OnUserRemotePacket_Hook(void* ecx, void* edx, int nType, void* iPacket) {
		Scope scope(true, false);
		_CUserPool__OnUserRemotePacket(ecx, nType, iPacket);
	}

	// TMS113 void __thiscall CUserPool::OnUserEnterField(CUserPool *this, CInPacket *iPacket)
	static void(__thiscall* _CUserPool__OnUserEnterField)(void* ecx, void* iPacket) = nullptr;
	void __fastcall CUserPool__OnUserEnterField_Hook(void* ecx, void* edx, void* iPacket) {
		Scope scope(true, false);
		_CUserPool__OnUserEnterField(ecx, iPacket);
	}

	// TMS113 void __thiscall CUserRemote::Update(CUserRemote *this)
	static void(__thiscall* _CUserRemote__Update)(void* ecx) = nullptr;
	void __fastcall CUserRemote__Update_Hook(void* ecx, void* edx) {
		Scope scope(true, false);
		_CUserRemote__Update(ecx);
	}

	// TMS113 void __thiscall CUser::OnSummonedPacket(CUser *this, int nType, CInPacket *iPacket)
	static void(__thiscall* _CUser__OnSummonedPacket)(void* ecx, int nType, void* iPacket) = nullptr;
	void __fastcall CUser__OnSummonedPacket_Hook(void* ecx, void* edx, int nType, void* iPacket) {
		Scope scope(IsOtherCharacter(Field<DWORD>(ecx, kCharacterIdOffset)), false);
		_CUser__OnSummonedPacket(ecx, nType, iPacket);
	}
#pragma endregion

#pragma region AffectedArea
	// Mist and smoke of a player skill. The calls for monster skills and items aren't changed.
	// TMS113 void __thiscall CAffectedAreaPool::MakeLayer(void *this, ZArray<IWzGr2DLayerPtr> *apLayer, ...)
	typedef void(__thiscall* MakeLayer_t)(void* ecx, void* apLayer, DWORD, DWORD);
	const DWORD kMakeFogCall = 0x004327D7;
	const DWORD kMakeFog = 0x00432F52;
	const DWORD kMakeSmokeCall = 0x00432678;
	const DWORD kMakeSmoke = 0x004331FA;

	template <DWORD dwMakeLayer>
	void __fastcall MakeLayer_Hook(void* ecx, void* edx, void* apLayer, DWORD a2, DWORD a3) {
		void* pArea = (BYTE*)apLayer - kAreaLayersOffset;
		Scope scope(IsOtherCharacter(Field<DWORD>(pArea, kAreaOwnerOffset)), true);
		reinterpret_cast<MakeLayer_t>(dwMakeLayer)(ecx, apLayer, a2, a3);
	}
#pragma endregion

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
			{ 0x0043EF1E, { 0xB8, 0xDF, 0x43, 0xAA, 0x00 } },
			{ 0x0043ED4F, { 0xB8, 0x2B, 0x43, 0xAA, 0x00 } },
			{ 0x0095B493, { 0xB8, 0xAF, 0x25, 0xB0, 0x00 } },
			{ kMobLoadLayer, { 0xB8, 0x86, 0xC1, 0xAC, 0x00 } },
			{ 0x00436993, { 0xB8, 0xD0, 0x31, 0xAA, 0x00 } },
			{ 0x00436E3F, { 0xB8, 0x5C, 0x32, 0xAA, 0x00 } },
			{ 0x004371B4, { 0xB8, 0xA0, 0x32, 0xAA, 0x00 } },
			{ kAnimations[kBullet].dwAddTail, { 0x56, 0x8B, 0xF1, 0x6A, 0x00 } },
			{ kAnimations[kBullet].dwUpdate, { 0xB8, 0x54, 0x46, 0xAA, 0x00 } },
			{ kAnimations[kMagicBullet].dwAddTail, { 0x56, 0x8B, 0xF1, 0x6A, 0x00 } },
			{ kAnimations[kMagicBullet].dwUpdate, { 0xB8, 0x68, 0x47, 0xAA, 0x00 } },
			{ kAnimations[kFalling].dwAddTail, { 0x56, 0x8B, 0xF1, 0x6A, 0x00 } },
			{ kAnimations[kFalling].dwUpdate, { 0xB8, 0x13, 0x48, 0xAA, 0x00 } },
			{ kAnimations[kExplosion].dwAddTail, { 0x56, 0x8B, 0xF1, 0x6A, 0x00 } },
			{ kAnimations[kExplosion].dwUpdate, { 0xB8, 0x50, 0x48, 0xAA, 0x00 } },
			{ kAnimations[kChainLightning].dwAddTail, { 0x56, 0x8B, 0xF1, 0x6A, 0x00 } },
			{ kAnimations[kChainLightning].dwUpdate, { 0xB8, 0x20, 0x4C, 0xAA, 0x00 } },
			{ 0x0069D9CA, { 0xB8, 0x94, 0xC2, 0xAC, 0x00 } },
			{ 0x006A4ED7, { 0x56, 0x8B, 0xF1, 0x6A, 0x00 } },
			{ 0x00991CD9, { 0x56, 0x57, 0x8B, 0x7C, 0x24 } },
			{ 0x00991913, { 0xB8, 0xA0, 0x4C, 0xB0, 0x00 } },
			{ 0x009A06A8, { 0xB8, 0x40, 0x59, 0xB0, 0x00 } },
			{ 0x00952D6C, { 0xB8, 0x70, 0x16, 0xB0, 0x00 } },
		};
		for (const auto& function : functions) {
			if (memcmp((const void*)function.dwAddress, function.code, sizeof(function.code)) != 0) {
				return false;
			}
		}
		for (DWORD dwCall : kHitEffectCalls) {
			if (!IsCallTo(dwCall, kMobLoadLayer)) {
				return false;
			}
		}
		return IsCallTo(kMakeFogCall, kMakeFog) && IsCallTo(kMakeSmokeCall, kMakeSmoke);
	}
}

namespace SkillEffect {
	bool Hook() {
		if (!CheckClient()) {
			DEBUG(L"Unable to match the skill effect functions of the client");
			return false;
		}
		SADDR(&_LoadLayer, 0x0043EF1E);
		SADDR(&_LoadLayerPath, 0x0043ED4F);
		SADDR(&_CUser__LoadLayer, 0x0095B493);
		SADDR(&_CMob__LoadLayer, kMobLoadLayer);
		SADDR(&_RegisterFalling, 0x00436993);
		SADDR(&_RegisterExplosion, 0x00436E3F);
		SADDR(&_RegisterFootHold, 0x004371B4);
		SADDR(&_CMob__AddDamageInfo, 0x0069D9CA);
		SADDR(&_HitEffect__AddTail, 0x006A4ED7);
		SADDR(&_CUserPool__OnUserRemotePacket, 0x00991CD9);
		SADDR(&_CUserPool__OnUserEnterField, 0x00991913);
		SADDR(&_CUserRemote__Update, 0x009A06A8);
		SADDR(&_CUser__OnSummonedPacket, 0x00952D6C);
		return SHOOK(true, &_LoadLayer, LoadLayer_Hook) &&
			SHOOK(true, &_LoadLayerPath, LoadLayerPath_Hook) &&
			SHOOK(true, &_CUser__LoadLayer, CUser__LoadLayer_Hook) &&
			SHOOK(true, &_CMob__LoadLayer, CMob__LoadLayer_Hook) &&
			SHOOK(true, &_RegisterFalling, RegisterFalling_Hook) &&
			SHOOK(true, &_RegisterExplosion, RegisterExplosion_Hook) &&
			SHOOK(true, &_RegisterFootHold, RegisterFootHold_Hook) &&
			HookAnimation<kBullet>() &&
			HookAnimation<kMagicBullet>() &&
			HookAnimation<kFalling>() &&
			HookAnimation<kExplosion>() &&
			HookAnimation<kChainLightning>() &&
			SHOOK(true, &_CMob__AddDamageInfo, CMob__AddDamageInfo_Hook) &&
			SHOOK(true, &_HitEffect__AddTail, HitEffect__AddTail_Hook) &&
			SHOOK(true, &_CUserPool__OnUserRemotePacket, CUserPool__OnUserRemotePacket_Hook) &&
			SHOOK(true, &_CUserPool__OnUserEnterField, CUserPool__OnUserEnterField_Hook) &&
			SHOOK(true, &_CUserRemote__Update, CUserRemote__Update_Hook) &&
			SHOOK(true, &_CUser__OnSummonedPacket, CUser__OnSummonedPacket_Hook) &&
			WriteCall(kHitEffectCalls[0], LoadHitEffect) &&
			WriteCall(kHitEffectCalls[1], LoadHitEffect) &&
			WriteCall(kMakeFogCall, MakeLayer_Hook<kMakeFog>) &&
			WriteCall(kMakeSmokeCall, MakeLayer_Hook<kMakeSmoke>);
	}

	int GetOpacity(Owner owner) {
		Load();
		return nOpacity[owner];
	}

	void SetOpacity(Owner owner, int percent) {
		Load();
		nOpacity[owner] = percent < 0 ? 0 : percent > 100 ? 100 : percent;
	}

	void Save() {
		HKEY hKey = gConfig == nullptr ? nullptr : Field<HKEY>(gConfig, kConfigKeyOffset);
		for (int i = 0; i < kOwnerCount; i++) {
			const DWORD dwValue = nOpacity[i];
			if (hKey == nullptr || RegSetValueExA(hKey, kRegistryNames[i], 0, REG_DWORD, (const BYTE*)&dwValue, sizeof(dwValue)) != ERROR_SUCCESS) {
				DEBUG(L"Unable to save the skill effect opacity");
			}
		}
	}
}
