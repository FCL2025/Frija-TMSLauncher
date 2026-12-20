#include "pch.h"
#include "DoubleJump.h"

namespace {
	// Hermit and night walker, the only flash jumps of this client
	const DWORD kFlashJumps[] = { 4111006, 14101004 };

	// TMS113 singletons
	void*& gUserLocal = *reinterpret_cast<void**>(0x00BF16E8);
	void*& gContext = *reinterpret_cast<void**>(0x00BED280);
	void*& gSkillInfo = *reinterpret_cast<void**>(0x00BED244);
	void*& gInputSystem = *reinterpret_cast<void**>(0x00BF1AAC);

	const size_t kMorphOffset = 0x350; // CUserLocal
	const size_t kRidingOffset = 0x36C;
	const size_t kVecCtrlOffset = 0xF00; // The IWzVector2D of it
	const size_t kFlashJumpedOffset = 0x2814; // Set by flash jump, cleared on a foothold, ladder or rope
	const size_t kVecCtrlInterfaceOffset = 0xC; // CVecCtrl
	const size_t kSpeedYOffset = 0x68; // Scrambled, with its checksum behind it
	const size_t kSpeedYChecksumOffset = 0x78;
	const size_t kFootholdOffset = 0x110;
	const size_t kCharacterDataOffset = 0x2084; // CWvsContext

	// CInputSystem, the last pressed key or button of DirectInput. It is negative until the client starts to repeat it,
	// and stays 0 while the keyboard is read from window messages
	const size_t kLastKeyOffset = 0x928;
	const size_t kLastButtonOffset = 0x9F0;

	// TMS113 void __thiscall CUserLocal::Jump(CUserLocal *this, int bEnforced)
	const DWORD kJump = 0x00965F0F;
	static auto CUserLocal__Jump = reinterpret_cast<void(__thiscall*)(void* ecx, int bEnforced)>(kJump);
	// The calls for the jump key and for the jump button of a joystick
	const DWORD kJumpKeyCall = 0x00968E62;
	const DWORD kJumpButtonCall = 0x0097FF97;

	// TMS113 int __thiscall CWndMan::TranslateMessage(CWndMan *this, unsigned int *msg, unsigned int *wParam, int *lParam, int *plResult)
	// Its start can't be checked, the resolution has hooked it already
	const DWORD kTranslateMessage = 0x00A0327E;
	const DWORD kTranslateMessageCall = 0x00A1ABA4;
	static auto CWndMan__TranslateMessage = reinterpret_cast<int(__thiscall*)(void* ecx, UINT* msg, WPARAM* wParam, LPARAM* lParam, LRESULT* plResult)>(kTranslateMessage);

	// TMS113 int __thiscall CUserLocal::DoActiveSkill(CUserLocal *this, int nSkillID, unsigned int nScanCode, int *pnConsumeCheck)
	const DWORD kDoActiveSkill = 0x009863AF;
	static auto CUserLocal__DoActiveSkill = reinterpret_cast<int(__thiscall*)(void* ecx, DWORD dwSkillId, DWORD dwScanCode, int* pnConsumeCheck)>(kDoActiveSkill);
	// TMS113 int __thiscall CSkillInfo::GetSkillLevel(CSkillInfo *this, CharacterData *pCharacter, int nSkillID, SKILLENTRY **ppSkill)
	const DWORD kGetSkillLevel = 0x0076B36D;
	static auto CSkillInfo__GetSkillLevel = reinterpret_cast<int(__thiscall*)(void* ecx, void* pCharacter, DWORD dwSkillId, void** ppSkill)>(kGetSkillLevel);
	// TMS113 int __thiscall CVecCtrl::IsSwimming(CVecCtrl *this), and the same for IsOnRope and IsOnLadder
	typedef int(__thiscall* CheckVecCtrl)(void* ecx);
	const DWORD kIsSwimming = 0x0070882C;
	const DWORD kIsOnRope = 0x00709476;
	const DWORD kIsOnLadder = 0x007094B0;
	static auto CVecCtrl__IsSwimming = reinterpret_cast<CheckVecCtrl>(kIsSwimming);
	static auto CVecCtrl__IsOnRope = reinterpret_cast<CheckVecCtrl>(kIsOnRope);
	static auto CVecCtrl__IsOnLadder = reinterpret_cast<CheckVecCtrl>(kIsOnLadder);
	const size_t kIsUserFlyingIndex = 2; // Virtual function
	// The same for IsFalling. Flash jump is the only caller
	const DWORD kIsFalling = 0x0098BC15;
	const DWORD kIsFallingCall = 0x0098B9FD;
	static auto CVecCtrl__IsFalling = reinterpret_cast<CheckVecCtrl>(kIsFalling);
	// TMS113 unsigned int __thiscall _ZtlSecureTear<double>(double *this, double value), returns the checksum
	const DWORD kWriteSpeed = 0x009D3734;
	static auto WriteSpeed = reinterpret_cast<DWORD(__thiscall*)(void* ecx, double value)>(kWriteSpeed);

	// The player is in the air because of a jump and hasn't used flash jump since
	static bool bJumped = false;
	// Flash jump is used by the jump key right now
	static bool bFlashJumping = false;
	// The window message that is handled right now repeats a held key
	static bool bMessageRepeated = false;

	template <typename T>
	T& Field(void* pObject, size_t offset) {
		return *reinterpret_cast<T*>((BYTE*)pObject + offset);
	}

	void* GetVecCtrl(void* pUser) {
		BYTE* pInterface = Field<BYTE*>(pUser, kVecCtrlOffset);
		return pInterface == nullptr ? nullptr : pInterface - kVecCtrlInterfaceOffset;
	}

	bool IsAttached(void* pVecCtrl) {
		return Field<void*>(pVecCtrl, kFootholdOffset) != nullptr || CVecCtrl__IsOnRope(pVecCtrl) || CVecCtrl__IsOnLadder(pVecCtrl);
	}

	// Jumping there is a stroke that can be repeated
	bool IsFloating(void* pVecCtrl) {
		return CVecCtrl__IsSwimming(pVecCtrl) || Field<CheckVecCtrl*>(pVecCtrl, 0)[kIsUserFlyingIndex](pVecCtrl);
	}

	DWORD GetFlashJump() {
		void* pCharacter = gContext == nullptr ? nullptr : Field<void*>(gContext, kCharacterDataOffset);
		if (pCharacter == nullptr || gSkillInfo == nullptr) {
			return 0;
		}
		for (DWORD dwSkillId : kFlashJumps) {
			if (CSkillInfo__GetSkillLevel(gSkillInfo, pCharacter, dwSkillId, nullptr) > 0) {
				return dwSkillId;
			}
		}
		return 0;
	}

	// Returns false if the key is an ordinary jump
	bool TryFlashJump(void* pUser) {
		void* pVecCtrl = GetVecCtrl(pUser);
		if (pVecCtrl == nullptr || IsAttached(pVecCtrl) || IsFloating(pVecCtrl)) {
			return false;
		}
		// The client refuses skills on a mount or while morphed with a message, which must not appear for a jump
		if (!bJumped || Field<int>(pUser, kRidingOffset) != 0 || Field<int>(pUser, kMorphOffset) != 0 || Field<int>(pUser, kFlashJumpedOffset) != 0) {
			DEBUG(L"Flash jump is not allowed now");
			SCANRES(bJumped);
			SCANRES(Field<int>(pUser, kRidingOffset));
			SCANRES(Field<int>(pUser, kMorphOffset));
			SCANRES(Field<int>(pUser, kFlashJumpedOffset));
			return false;
		}
		const DWORD dwSkillId = GetFlashJump();
		if (dwSkillId == 0) {
			DEBUG(L"The character has no flash jump");
			return false;
		}
		const bool bFalling = CVecCtrl__IsFalling(pVecCtrl) != 0;
		// The same as pressing the key of the skill, so the client checks MP and status by itself
		bFlashJumping = true;
		CUserLocal__DoActiveSkill(pUser, dwSkillId, 0, nullptr);
		bFlashJumping = false;
		if (Field<int>(pUser, kFlashJumpedOffset) == 0) {
			DEBUG(L"The client refused flash jump");
			return true;
		}
		bJumped = false;
		// The skill only adds its speed in the next update, which would hardly stop a fall
		if (bFalling) {
			Field<DWORD>(pVecCtrl, kSpeedYChecksumOffset) = WriteSpeed((BYTE*)pVecCtrl + kSpeedYOffset, 0);
		}
		return true;
	}

	// The client only allows flash jump while rising, which is less than 0.3 seconds: too short for pressing a key twice
	int __fastcall IsFalling_Hook(void* ecx, void* edx) {
		return bFlashJumping ? 0 : CVecCtrl__IsFalling(ecx);
	}

	// Says what the hook sees for every press, because most of the reasons to do nothing are ordinary jumps
	void TraceJumpKey(void* pUser, int nLastPressed, bool bRepeated) {
#if IS_DEBUG_MODE
		void* pVecCtrl = GetVecCtrl(pUser);
		std::wstring msg = L"Jump key: last=" + std::to_wstring(nLastPressed) + L" repeated=" + std::to_wstring(bRepeated) + L" jumped=" + std::to_wstring(bJumped);
		if (pVecCtrl == nullptr) {
			msg += L" no position";
		}
		else {
			msg += L" foothold=" + std::to_wstring(Field<void*>(pVecCtrl, kFootholdOffset) != nullptr) +
				L" rope=" + std::to_wstring(CVecCtrl__IsOnRope(pVecCtrl)) +
				L" ladder=" + std::to_wstring(CVecCtrl__IsOnLadder(pVecCtrl)) +
				L" swimming=" + std::to_wstring(CVecCtrl__IsSwimming(pVecCtrl)) +
				L" flying=" + std::to_wstring(Field<CheckVecCtrl*>(pVecCtrl, 0)[kIsUserFlyingIndex](pVecCtrl)) +
				L" falling=" + std::to_wstring(CVecCtrl__IsFalling(pVecCtrl));
		}
		msg += L" skill=" + std::to_wstring(GetFlashJump());
		DEBUG(msg);
#endif
	}

	// Without a DirectInput keyboard or while a text box has the focus, keys are window messages.
	// The client removes the flag of a repeated key before it passes them on
	int __fastcall TranslateMessage_Hook(void* ecx, void* edx, UINT* msg, WPARAM* wParam, LPARAM* lParam, LRESULT* plResult) {
		const bool bPrevious = bMessageRepeated;
		bMessageRepeated = (*msg == WM_KEYDOWN || *msg == WM_SYSKEYDOWN) && (*lParam & (KF_REPEAT << 16)) != 0;
		const int result = CWndMan__TranslateMessage(ecx, msg, wParam, lParam, plResult);
		bMessageRepeated = bPrevious;
		return result;
	}

	// Holding the key repeats it, which must not use the skill
	template <size_t nLastPressedOffset>
	void __fastcall JumpKey_Hook(void* ecx, void* edx, int bEnforced) {
		const int nLastPressed = gInputSystem == nullptr ? 0 : Field<int>(gInputSystem, nLastPressedOffset);
		const bool bRepeated = nLastPressed > 0 || bMessageRepeated;
		TraceJumpKey(ecx, nLastPressed, bRepeated);
		if (bRepeated || !TryFlashJump(ecx)) {
			CUserLocal__Jump(ecx, bEnforced);
		}
	}

	// TMS113 void __thiscall CVecCtrl::Jump(CVecCtrl *this), also used by monsters and summons
	static void(__thiscall* _CVecCtrl__Jump)(void* ecx) = nullptr;
	void __fastcall CVecCtrl__Jump_Hook(void* ecx, void* edx) {
		const bool bAttached = gUserLocal != nullptr && GetVecCtrl(gUserLocal) == ecx && IsAttached(ecx);
		_CVecCtrl__Jump(ecx);
		if (bAttached && !IsAttached(ecx)) {
			bJumped = true;
		}
	}

	// TMS113 int __thiscall CUserLocal::MoveAction(IVecCtrlOwner *this, int nInputX, int nInputY, int nMoveAction, CVecCtrl *pVecCtrl)
	// The client clears its own flash jump flag here too, in every update on a foothold, ladder or rope
	static int(__thiscall* _CUserLocal__MoveAction)(void* ecx, int nInputX, int nInputY, int nMoveAction, void* pVecCtrl) = nullptr;
	int __fastcall CUserLocal__MoveAction_Hook(void* ecx, void* edx, int nInputX, int nInputY, int nMoveAction, void* pVecCtrl) {
		if (bJumped && IsAttached(pVecCtrl)) {
			bJumped = false;
		}
		return _CUserLocal__MoveAction(ecx, nInputX, nInputY, nMoveAction, pVecCtrl);
	}

	// TMS113 void __thiscall CUserLocal::Init(CUserLocal *this)
	// Every map creates the player again. They may appear in the air, so a jump on the old map must not count
	static void(__thiscall* _CUserLocal__Init)(void* ecx) = nullptr;
	void __fastcall CUserLocal__Init_Hook(void* ecx, void* edx) {
		bJumped = false;
		_CUserLocal__Init(ecx);
	}

	const struct {
		DWORD dwCall;
		void(__fastcall* pHook)(void* ecx, void* edx, int bEnforced);
	} kJumpCalls[] = {
		{ kJumpKeyCall, JumpKey_Hook<kLastKeyOffset> },
		{ kJumpButtonCall, JumpKey_Hook<kLastButtonOffset> },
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
			{ 0x009D0F16, { 0x56, 0x8B, 0xF1, 0x83, 0xA6 } },
			{ 0x00969B19, { 0xB8, 0x80, 0x34, 0xB0, 0x00 } },
			{ 0x009638AB, { 0xB8, 0xF5, 0x2F, 0xB0, 0x00 } },
			{ kJump, { 0x55, 0x8B, 0xEC, 0x51, 0x83 } },
			{ kDoActiveSkill, { 0xB8, 0xC4, 0x47, 0xB0, 0x00 } },
			{ kGetSkillLevel, { 0x55, 0x8B, 0xEC, 0x51, 0x8B } },
			{ kIsSwimming, { 0x55, 0x8B, 0xEC, 0x51, 0x51 } },
			{ kIsOnRope, { 0x56, 0x57, 0xFF, 0xB1, 0x2C } },
			{ kIsOnLadder, { 0x56, 0x57, 0xFF, 0xB1, 0x2C } },
			{ kIsFalling, { 0x83, 0xB9, 0x10, 0x01, 0x00 } },
			{ kWriteSpeed, { 0x55, 0x8B, 0xEC, 0x83, 0xEC } },
		};
		for (const auto& function : functions) {
			if (memcmp((const void*)function.dwAddress, function.code, sizeof(function.code)) != 0) {
				return false;
			}
		}
		for (const auto& call : kJumpCalls) {
			if (!IsCallTo(call.dwCall, kJump)) {
				return false;
			}
		}
		return IsCallTo(kIsFallingCall, kIsFalling) && IsCallTo(kTranslateMessageCall, kTranslateMessage);
	}
}

namespace DoubleJump {
	bool Hook() {
		if (!CheckClient()) {
			DEBUG(L"Unable to match the jump functions of the client");
			return false;
		}
		SADDR(&_CVecCtrl__Jump, 0x009D0F16);
		SADDR(&_CUserLocal__MoveAction, 0x00969B19);
		SADDR(&_CUserLocal__Init, 0x009638AB);
		bool ok = SHOOK(true, &_CVecCtrl__Jump, CVecCtrl__Jump_Hook) &&
			SHOOK(true, &_CUserLocal__MoveAction, CUserLocal__MoveAction_Hook) &&
			SHOOK(true, &_CUserLocal__Init, CUserLocal__Init_Hook) &&
			WriteCall(kIsFallingCall, IsFalling_Hook) &&
			WriteCall(kTranslateMessageCall, TranslateMessage_Hook);
		for (const auto& call : kJumpCalls) {
			ok = ok && WriteCall(call.dwCall, call.pHook);
		}
		if (ok) {
			DEBUG(L"Double jump is on");
		}
		return ok;
	}
}
