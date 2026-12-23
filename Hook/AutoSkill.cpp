#include "pch.h"
#include "AutoSkill.h"
#include "Preference.h"
#include "ResMan.h"

#include <algorithm>
#include <map>
#include <set>

#include "Resources/Config.h"

namespace {
	// The skills that last for a while and are used on the player or the party: buffs, weapon boosters, transformations and
	// summons. Without the ones that restrict the player (dark sight, energy charge), that are for attacking (homing beacon)
	// or that ride something. Sorted
	const DWORD kSkills[] = {
		1001, 1002, 1005,
		1001003,
		1101004, 1101005, 1101006, 1101007,
		1111002,
		1121000, 1121002, 1121010,
		1201004, 1201005, 1201007,
		1211003, 1211004, 1211005, 1211006, 1211007, 1211008,
		1221000, 1221002, 1221003, 1221004,
		1301004, 1301005, 1301006, 1301007,
		1311008,
		1321000, 1321002, 1321007,
		2001002, 2001003,
		2101001,
		2111005,
		2121000, 2121002, 2121004, 2121005,
		2201001,
		2211005,
		2221000, 2221002, 2221004, 2221005,
		2301003, 2301004,
		2311003, 2311006,
		2321000, 2321002, 2321003, 2321004, 2321005,
		3001003,
		3101002, 3101004,
		3111002, 3111005,
		3121000, 3121002, 3121006, 3121007, 3121008,
		3201002, 3201004,
		3211002, 3211005,
		3221000, 3221002, 3221005, 3221006,
		4101003, 4101004,
		4111001, 4111002,
		4121000, 4121006,
		4201002, 4201003,
		4211003, 4211005,
		4221000,
		5101006,
		5111005,
		5121000, 5121003, 5121009,
		5201003,
		5211001, 5211002,
		5220002, 5221000,
		9001001, 9001002, 9001003, 9001008,
		10001001, 10001002, 10001005,
		11001001, 11001004,
		11101001, 11101002, 11101003,
		11111001, 11111007,
		12001001, 12001002, 12001004,
		12101000, 12101004, 12101005,
		12111004,
		13001002, 13001004,
		13101001, 13101002, 13101003,
		13111004, 13111005,
		14001005,
		14101002, 14101003,
		14111000,
		15001004,
		15101002, 15101006,
		15111002, 15111005, 15111006,
		20001001, 20001002, 20001005,
		21001003,
		21100005, 21101003,
		21111001, 21111005,
		21120007, 21121000, 21121003,
	};

	// UI2.wz. The place is the one of UI/UIWindow.img/Skill/recommend/0 in a row, plus the difference of the two origins,
	// so the button doesn't cover the thumb of a recommended skill
	const wchar_t* const kButtonPath = L"UI/UIWindowNew.img/Skill/BtAuto/";
	const int kButtonX = 65;
	const int kButtonY = 116; // In the first row
	const int kButtonWidth = 49;
	const int kButtonHeight = 18;
	const int kRowHeight = 40;
	const int kRowCount = 4;

	const DWORD kCheckInterval = 200; // Milliseconds
	const DWORD kCastInterval = 1000;
	const DWORD kEnterDelay = 2000; // After entering a map
	const DWORD kPauseLength = 1000; // Without an update, the player wasn't in a map
	const int kEarly = 3000; // The icon of the client starts to blink here
	// Between two tries of a skill that the client or the server refuses, for example with the wrong weapon
	const DWORD kRetryDelays[] = { 2000, 2000, 5000, 15000, 30000 };

	// TMS113 singletons
	void*& gUserLocal = *reinterpret_cast<void**>(0x00BF16E8);
	void*& gContext = *reinterpret_cast<void**>(0x00BED280);
	void*& gSkillInfo = *reinterpret_cast<void**>(0x00BED244);
	void*& gSkillWindow = *reinterpret_cast<void**>(0x00BF6288);
	void*& gMacro = *reinterpret_cast<void**>(0x00BF1934);
	void*& gFuncKey = *reinterpret_cast<void**>(0x00BF1938);
	void*& gModalDialog = *reinterpret_cast<void**>(0x00BED278);

	const size_t kMacroRunningOffset = 0xC;
	const size_t kFuncKeyBusyOffset = 0x3C;
	const size_t kTownOffset = 0x14C; // CField, info/town of the map

	// CUserLocal
	const size_t kAvatarOffset = 0x88;
	const size_t kMorphOffset = 0x350;
	const size_t kRidingOffset = 0x36C;
	const size_t kCharacterIdOffset = 0xF04;
	const size_t kPreparedSkillOffset = 0x27A4; // A skill whose key is held

	// CWvsContext
	const size_t kCharacterDataOffset = 0x2084;
	const size_t kBasicStatOffset = 0x2088;
	const size_t kSecondaryStatOffset = 0x2100;
	const size_t kIconsOffset = 0x2D74; // CTemporaryStatView
	const size_t kCooldownsOffset = 0x3464; // ZMap<long, unsigned short, long>
	const int kExclRequestInterval = 300; // The client asks for the same before it sends a buff

	// CTemporaryStatView: ZList<ZRef<TEMPORARY_STAT>>. A position is the value of a node, the links are in front of it
	const size_t kIconHeadOffset = 0x10;
	const size_t kIconValueOffset = 0x4;
	const size_t kNodeSize = 0x10;
	const size_t kNodeNextOffset = 0x4;
	// TEMPORARY_STAT
	const size_t kIconFlagsOffset = 0xC;
	const size_t kIconTypeOffset = 0x1C;
	const size_t kIconIdOffset = 0x20;
	const size_t kIconTimeOffset = 0x38;
	const int kSkillIcon = 2;

	// SKILLLEVELDATA, scrambled with its checksum behind it
	const size_t kCooltimeOffset = 0x1BC;
	const size_t kCooltimeChecksumOffset = 0x1C4;

	// CUISkill
	const size_t kMessageHandlerOffset = 0x4; // IUIMsgHandler, `this` of the mouse functions
	const size_t kScrollBarOffset = 0x3F0;
	const size_t kSkillsOffset = 0x41C + 0x8; // The skills of the open tab
	const size_t kScrollPositionOffset = 0x38; // CCtrlScrollBar

	struct SKILLREF {
		DWORD dwUnused;
		DWORD* pEntry; // SKILLENTRY, starts with the id of the skill
	};

	// TMS113 int __thiscall CUserLocal::DoActiveSkill(CUserLocal *this, int nSkillID, unsigned int nScanCode, int *pnConsumeCheck)
	const DWORD kDoActiveSkill = 0x009863AF;
	static auto CUserLocal__DoActiveSkill = reinterpret_cast<int(__thiscall*)(void* ecx, DWORD dwSkillId, DWORD dwScanCode, int* pnConsumeCheck)>(kDoActiveSkill);
	// TMS113 int __thiscall CUserLocal::IsImmovable(CUserLocal *this): dead, sitting, stunned or knocked back
	const DWORD kIsImmovable = 0x0097E661;
	// TMS113 int __thiscall CUserLocal::IsFlying(CUserLocal *this). Any other skill ends the flight
	const DWORD kIsFlying = 0x0097E64D;
	// Conditions of the player, each one is a stat of the client
	const DWORD kIsHidden = 0x004FE6BE; // Dark sight, which ends with the next skill
	const DWORD kIsWindWalk = 0x004FE6DD;
	const DWORD kIsSealed = 0x00965A09;
	const DWORD kIsAttracted = 0x00965A28;
	typedef int(__thiscall* CheckUser)(void* ecx);
	const DWORD kUserChecks[] = { kIsImmovable, kIsFlying, kIsHidden, kIsWindWalk, kIsSealed, kIsAttracted };
	// TMS113 int __thiscall CAvatar::GetOneTimeAction(CAvatar *this), -1 without an attack or another action
	const DWORD kGetOneTimeAction = 0x00452E67;
	static auto CAvatar__GetOneTimeAction = reinterpret_cast<int(__thiscall*)(void* ecx)>(kGetOneTimeAction);
	// TMS113 CField *__cdecl get_field(), nullptr in the cash shop and at the login
	const DWORD kGetField = 0x00437EED;
	static auto get_field = reinterpret_cast<void*(__cdecl*)()>(kGetField);
	// TMS113 int __thiscall CWvsContext::CanSendExclRequest(CWvsContext *this, int tInterval, int bIgnoreDead)
	const DWORD kCanSendExclRequest = 0x00487707;
	static auto CWvsContext__CanSendExclRequest = reinterpret_cast<int(__thiscall*)(void* ecx, int tInterval, int bIgnoreDead)>(kCanSendExclRequest);
	// TMS113 int __thiscall CSkillInfo::GetSkillLevel(CSkillInfo *this, CharacterData *pCharacter, int nSkillID, SKILLENTRY **ppSkill)
	const DWORD kGetSkillLevel = 0x0076B36D;
	static auto CSkillInfo__GetSkillLevel = reinterpret_cast<int(__thiscall*)(void* ecx, void* pCharacter, DWORD dwSkillId, void** ppSkill)>(kGetSkillLevel);
	// TMS113 int __thiscall CSkillInfo::CheckConsumeForActiveSkill(CSkillInfo *this, CharacterData *, BasicStat *, SecondaryStat *, int nSkillID)
	// 1 if there is enough HP, MP, mesos and items
	const DWORD kCheckConsume = 0x0076DE6C;
	static auto CSkillInfo__CheckConsume = reinterpret_cast<int(__thiscall*)(void* ecx, void* pCharacter, void* pBasicStat, void* pSecondaryStat, DWORD dwSkillId)>(kCheckConsume);
	// TMS113 SKILLLEVELDATA *__thiscall SKILLENTRY::GetLevelData(SKILLENTRY *this, int nSLV)
	const DWORD kGetLevelData = 0x0076AB9A;
	static auto SKILLENTRY__GetLevelData = reinterpret_cast<void*(__thiscall*)(void* ecx, int nLevel)>(kGetLevelData);
	// TMS113 int __cdecl _ZtlSecureFuse<long>(const void *at, unsigned int uCS)
	const DWORD kSecureRead = 0x00416E9C;
	static auto SecureRead = reinterpret_cast<int(__cdecl*)(const void* at, DWORD dwChecksum)>(kSecureRead);
	// TMS113 int __thiscall ZMap<long, unsigned short, long>::GetAt(ZMap *this, const int *key, unsigned short *value)
	const DWORD kGetCooldown = 0x004F5EDE;
	static auto GetCooldown = reinterpret_cast<int(__thiscall*)(void* ecx, const DWORD* pSkillId, void* pValue)>(kGetCooldown);

	// TMS113 IWzCanvas **__thiscall CWnd::GetCanvas(CWnd *this, IWzCanvas **result), adds a reference
	const DWORD kGetCanvas = 0x00427A28;
	static auto CWnd__GetCanvas = reinterpret_cast<IWzCanvas**(__thiscall*)(void* ecx, IWzCanvas** result)>(kGetCanvas);
	const DWORD kInvalidateRect = 0x009FC3E8;
	static auto CWnd__InvalidateRect = reinterpret_cast<void(__thiscall*)(void* ecx, const RECT* pRect)>(kInvalidateRect);
	// TMS113 void __cdecl play_ui_sound(const wchar_t *sName), of Sound/UI.img
	const DWORD kPlaySound = 0x009A9775;
	static auto play_ui_sound = reinterpret_cast<void(__cdecl*)(const wchar_t* sName)>(kPlaySound);

	const DWORD kChatLog = 0x00493429;

	// The places in the vtables of CUISkill and CUserLocal, with the functions that belong there
	const DWORD kDrawSlot = 0x00B2178C;
	const DWORD kMouseButtonSlot = 0x00B2171C;
	const DWORD kMouseMoveSlot = 0x00B21720;
	const DWORD kMouseEnterSlot = 0x00B21728;
	const DWORD kUpdateSlot = 0x00B22778;
	const DWORD kDraw = 0x008C36E7;
	const DWORD kMouseButton = 0x008C2DC8;
	const DWORD kMouseMove = 0x008C2D29;
	const DWORD kMouseEnter = 0x0094517D;
	const DWORD kUpdate = 0x00964562;

	struct Icon {
		int nType;
		DWORD dwId;
		DWORD flags[4];
		int tLeft;
	};

	struct SkillState {
		DWORD flags[4]; // The stats of its icon, all 0 until it was seen once
		size_t nFails;
		DWORD tNext;
		bool bWaiting; // For tNext
	};

	enum ButtonImage {
		kNormal, // The skill is used automatically
		kDisabled, // It isn't. The button can still be clicked
		kPressed,
		kMouseOver,
		kDisabledMouseOver, // Optional
		kImageCount,
	};
	const wchar_t* const kImageNames[kImageCount] = { L"normal/0", L"disabled/0", L"pressed/0", L"mouseOver/0", L"disabledMouseOver/0" };

	// Switched by the server, see ServerOptions
	static bool bEnabled = false;
	// Loaded on first use and kept for the whole session, so opening the window again never reads the wz files.
	// Never released, because the client's COM DLLs are unloaded before this one at exit
	static IWzCanvas* images[kImageCount] = {};
	static bool bImagesLoaded = false;

	// The skills that the character chose, also the ones it can't use at the moment
	static std::set<DWORD> chosen;
	static DWORD dwChosenOwner = 0;
	static std::map<DWORD, SkillState> states;
	static std::vector<Icon> icons;

	static DWORD dwDue = 0;
	static DWORD tLastUpdate = 0;
	static DWORD tNextCheck = 0;
	static DWORD tNextCast = 0;
	// The client calls a skill right now that the player didn't ask for
	static bool bCasting = false;

	// The skills whose button is below the cursor and was pressed
	static DWORD dwHovered = 0;
	static DWORD dwPressed = 0;

	template <typename T>
	T& Field(void* pObject, size_t offset) {
		return *reinterpret_cast<T*>((BYTE*)pObject + offset);
	}

	bool IsReached(DWORD tNow, DWORD tTime) {
		return (int)(tNow - tTime) >= 0;
	}

	bool IsSuitable(DWORD dwSkillId) {
		return std::binary_search(std::begin(kSkills), std::end(kSkills), dwSkillId);
	}

	int GetLevel(DWORD dwSkillId, void** ppEntry) {
		void* pCharacter = gContext == nullptr ? nullptr : Field<void*>(gContext, kCharacterDataOffset);
		return pCharacter == nullptr || gSkillInfo == nullptr ? 0 : CSkillInfo__GetSkillLevel(gSkillInfo, pCharacter, dwSkillId, ppEntry);
	}

#pragma region Choice
	// Two servers can have a character with the same id
	std::string GetChoiceName() {
		return Config::ServerAddr + ":" + std::to_string(dwChosenOwner);
	}

	void LoadChoice() {
		const DWORD dwCharacterId = gUserLocal == nullptr ? 0 : Field<DWORD>(gUserLocal, kCharacterIdOffset);
		if (dwCharacterId == 0 || dwCharacterId == dwChosenOwner) {
			return;
		}
		dwChosenOwner = dwCharacterId;
		dwDue = 0;
		states.clear();
		chosen.clear();
		for (DWORD dwSkillId : Preference::LoadList("AutoSkill", GetChoiceName().c_str())) {
			if (IsSuitable(dwSkillId)) {
				chosen.insert(dwSkillId);
			}
		}
	}

	void Toggle(DWORD dwSkillId) {
		if (chosen.erase(dwSkillId) == 0) {
			chosen.insert(dwSkillId);
		}
		states.erase(dwSkillId); // Try at once again
		dwDue = 0;
		if (!Preference::SaveList("AutoSkill", GetChoiceName().c_str(), std::vector<DWORD>(chosen.begin(), chosen.end()))) {
			DEBUG(L"Unable to save the automatic skills");
		}
	}
#pragma endregion

#pragma region Cast
	void ReadIcons() {
		icons.clear();
		BYTE* pPosition = Field<BYTE*>(gContext, kIconsOffset + kIconHeadOffset);
		while (pPosition != nullptr) {
			void* pIcon = Field<void*>(pPosition, kIconValueOffset);
			if (pIcon != nullptr) {
				Icon icon = { Field<int>(pIcon, kIconTypeOffset), Field<DWORD>(pIcon, kIconIdOffset), {}, Field<int>(pIcon, kIconTimeOffset) };
				memcpy(icon.flags, (BYTE*)pIcon + kIconFlagsOffset, sizeof(icon.flags));
				icons.push_back(icon);
			}
			BYTE* pNext = Field<BYTE*>(pPosition - kNodeSize, kNodeNextOffset);
			pPosition = pNext == nullptr ? nullptr : pNext + kNodeSize;
		}
	}

	// Another skill or an item has replaced it. Using it again would replace the other one, and two players
	// who both do that would never stop
	bool IsReplaced(const SkillState& state) {
		DWORD missing[4];
		memcpy(missing, state.flags, sizeof(missing));
		for (const Icon& icon : icons) {
			for (int i = 0; i < 4; i++) {
				missing[i] &= ~icon.flags[i];
			}
		}
		const DWORD dwFlags = state.flags[0] | state.flags[1] | state.flags[2] | state.flags[3];
		return dwFlags != 0 && (missing[0] | missing[1] | missing[2] | missing[3]) == 0;
	}

	bool HasCooltime(void* pEntry, int nLevel) {
		void* pData = SKILLENTRY__GetLevelData(pEntry, nLevel);
		return pData != nullptr && SecureRead((BYTE*)pData + kCooltimeOffset, Field<DWORD>(pData, kCooltimeChecksumOffset)) > 0;
	}

	bool IsDue(DWORD dwSkillId, DWORD tNow) {
		void* pEntry = nullptr;
		const int nLevel = GetLevel(dwSkillId, &pEntry);
		if (nLevel <= 0 || pEntry == nullptr) {
			return false;
		}
		SkillState& state = states[dwSkillId];
		const auto icon = std::find_if(icons.begin(), icons.end(), [dwSkillId](const Icon& icon) {
			return icon.nType == kSkillIcon && icon.dwId == dwSkillId;
		});
		if (icon != icons.end()) {
			for (int i = 0; i < 4; i++) {
				state.flags[i] |= icon->flags[i];
			}
			// A skill with a cooldown would only be refused, so it waits until the icon is gone
			if (icon->tLeft > kEarly || HasCooltime(pEntry, nLevel)) {
				state.nFails = 0;
				state.bWaiting = false;
				return false;
			}
		}
		else if (IsReplaced(state)) {
			state.nFails = 0;
			state.bWaiting = false;
			return false;
		}
		if (state.bWaiting && !IsReached(tNow, state.tNext)) {
			return false;
		}
		return !GetCooldown((BYTE*)gContext + kCooldownsOffset, &dwSkillId, nullptr) &&
			CSkillInfo__CheckConsume(gSkillInfo, Field<void*>(gContext, kCharacterDataOffset), (BYTE*)gContext + kBasicStatOffset,
				(BYTE*)gContext + kSecondaryStatOffset, dwSkillId) == 1;
	}

	DWORD FindDue(DWORD tNow) {
		ReadIcons();
		for (DWORD dwSkillId : chosen) {
			if (IsDue(dwSkillId, tNow)) {
				return dwSkillId;
			}
		}
		return 0;
	}

	bool IsInTown() {
		void* pField = get_field();
		return pField == nullptr || Field<int>(pField, kTownOffset) != 0;
	}

	// Everything that a key would be refused for, and what a skill would end
	bool IsFree(void* pUser) {
		if (Field<int>(pUser, kMorphOffset) != 0 || Field<int>(pUser, kRidingOffset) != 0 ||
			Field<int>(pUser, kPreparedSkillOffset) != 0 || gModalDialog != nullptr ||
			(gMacro != nullptr && Field<int>(gMacro, kMacroRunningOffset) != 0) ||
			(gFuncKey != nullptr && Field<int>(gFuncKey, kFuncKeyBusyOffset) != 0)) {
			return false;
		}
		for (DWORD dwCheck : kUserChecks) {
			if (reinterpret_cast<CheckUser>(dwCheck)(pUser)) {
				return false;
			}
		}
		return CAvatar__GetOneTimeAction((BYTE*)pUser + kAvatarOffset) < 0 && CWvsContext__CanSendExclRequest(gContext, kExclRequestInterval, 0);
	}

	void Cast(void* pUser, DWORD dwSkillId, DWORD tNow) {
		struct Scope {
			Scope() { bCasting = true; }
			~Scope() { bCasting = false; }
		};
		SkillState& state = states[dwSkillId];
		state.tNext = tNow + kRetryDelays[(std::min)(state.nFails, _countof(kRetryDelays) - 1)];
		state.nFails++; // Until its icon appears
		state.bWaiting = true;
		tNextCast = tNow + kCastInterval;
		Scope scope;
		// The same as pressing the key of the skill, so every other check stays the client's
		CUserLocal__DoActiveSkill(pUser, dwSkillId, 0, nullptr);
	}

	void LoadImages();

	void Update(void* pUser) {
		const DWORD tNow = GetTickCount();
		if (tNow - tLastUpdate > kPauseLength) {
			tNextCast = tNow + kEnterDelay;
			tNextCheck = tNow;
			dwDue = 0;
		}
		tLastUpdate = tNow;
		if (!bEnabled || gContext == nullptr || gSkillInfo == nullptr || pUser != gUserLocal) {
			return;
		}
		LoadChoice();
		if (chosen.empty() || !IsReached(tNow, tNextCast)) {
			return;
		}
		if (IsReached(tNow, tNextCheck)) {
			tNextCheck = tNow + kCheckInterval;
			LoadImages();
			// Without the images there is no button that could stop it
			dwDue = images[kNormal] == nullptr || IsInTown() ? 0 : FindDue(tNow);
		}
		// Asked in every update: between two attacks with a held key there is only one
		if (dwDue != 0 && IsFree(pUser)) {
			const DWORD dwSkillId = dwDue;
			dwDue = 0;
			Cast(pUser, dwSkillId, tNow);
		}
	}

	// TMS113 void __thiscall CUserLocal::Update(CUserLocal *this). It handles the keys at its start and the actions later,
	// so a skill comes before the next attack of a held key
	static auto CUserLocal__Update = reinterpret_cast<void(__thiscall*)(void* ecx)>(kUpdate);
	void __fastcall CUserLocal__Update_Hook(void* ecx, void* edx) {
		Update(ecx);
		CUserLocal__Update(ecx);
	}

	// TMS113 void __cdecl CHATLOG_ADD(const ZXString<char> *sText, int nType). The player didn't press anything, so the reason
	// why a skill can't be used would only fill the chat
	static void(__cdecl* _CHATLOG_ADD)(const void* sText, int nType) = nullptr;
	void __cdecl CHATLOG_ADD_Hook(const void* sText, int nType) {
		if (!bCasting) {
			_CHATLOG_ADD(sText, nType);
		}
	}
#pragma endregion

#pragma region Button
	void LoadImages() {
		if (bImagesLoaded) {
			return;
		}
		bImagesLoaded = true;
		for (int i = 0; i < kImageCount; i++) {
			images[i] = ResMan::GetCanvas(std::wstring(kButtonPath) + kImageNames[i]).Detach();
		}
		if (images[kNormal] == nullptr || images[kDisabled] == nullptr) {
			DEBUG(L"Unable to load UIWindowNew.img/Skill/BtAuto, no automatic skills");
			images[kNormal] = nullptr;
			return;
		}
		if (images[kMouseOver] == nullptr) {
			images[kMouseOver] = images[kNormal];
		}
		if (images[kPressed] == nullptr) {
			images[kPressed] = images[kNormal];
		}
		if (images[kDisabledMouseOver] == nullptr) {
			images[kDisabledMouseOver] = images[kMouseOver];
		}
	}

	bool HasButtons() {
		if (!bEnabled) {
			return false;
		}
		LoadImages();
		if (images[kNormal] == nullptr) {
			return false;
		}
		LoadChoice();
		return dwChosenOwner != 0;
	}

	// The skill of a visible row, or 0 if it has no button
	DWORD GetSkillOfRow(void* pWindow, int nRow) {
		void* pScrollBar = Field<void*>(pWindow, kScrollBarOffset);
		const SKILLREF* pSkills = Field<const SKILLREF*>(pWindow, kSkillsOffset);
		if (pScrollBar == nullptr || pSkills == nullptr) {
			return 0;
		}
		// The number of elements is in front of the first one
		const DWORD dwIndex = Field<DWORD>(pScrollBar, kScrollPositionOffset) + nRow;
		if (dwIndex >= ((const DWORD*)pSkills)[-1] || pSkills[dwIndex].pEntry == nullptr) {
			return 0;
		}
		const DWORD dwSkillId = *pSkills[dwIndex].pEntry;
		return IsSuitable(dwSkillId) && GetLevel(dwSkillId, nullptr) > 0 ? dwSkillId : 0;
	}

	DWORD GetSkillAt(void* pWindow, int x, int y) {
		if (x < kButtonX || x >= kButtonX + kButtonWidth || y < kButtonY || (y - kButtonY) % kRowHeight >= kButtonHeight) {
			return 0;
		}
		const int nRow = (y - kButtonY) / kRowHeight;
		return nRow < kRowCount && HasButtons() ? GetSkillOfRow(pWindow, nRow) : 0;
	}

	void SetMouse(void* pWindow, DWORD dwNewHovered, DWORD dwNewPressed) {
		if (dwHovered == dwNewHovered && dwPressed == dwNewPressed) {
			return;
		}
		dwHovered = dwNewHovered;
		dwPressed = dwNewPressed;
		CWnd__InvalidateRect(pWindow, nullptr);
	}

	IWzCanvas* GetImage(DWORD dwSkillId) {
		const bool bOn = chosen.count(dwSkillId) != 0;
		if (dwSkillId == dwHovered) {
			return images[dwSkillId == dwPressed ? kPressed : bOn ? kMouseOver : kDisabledMouseOver];
		}
		return images[bOn ? kNormal : kDisabled];
	}

	// TMS113 void __thiscall CUISkill::Draw(CUISkill *this, const RECT *pRect)
	static auto CUISkill__Draw = reinterpret_cast<void(__thiscall*)(void* ecx, const RECT* pRect)>(kDraw);
	void __fastcall CUISkill__Draw_Hook(void* ecx, void* edx, const RECT* pRect) {
		CUISkill__Draw(ecx, pRect);
		if (!HasButtons()) {
			return;
		}
		IWzCanvas* pCanvas = nullptr;
		CWnd__GetCanvas(ecx, &pCanvas);
		if (pCanvas == nullptr) {
			return;
		}
		for (int i = 0; i < kRowCount; i++) {
			const DWORD dwSkillId = GetSkillOfRow(ecx, i);
			if (dwSkillId != 0) {
				pCanvas->raw_Copy(kButtonX, kButtonY + i * kRowHeight, GetImage(dwSkillId), _variant_t(255L));
			}
		}
		pCanvas->Release();
	}

	// TMS113 int __thiscall CUISkill::OnMouseMove(IUIMsgHandler *this, int rx, int ry)
	static auto CUISkill__OnMouseMove = reinterpret_cast<int(__thiscall*)(void* ecx, int rx, int ry)>(kMouseMove);
	int __fastcall CUISkill__OnMouseMove_Hook(void* ecx, void* edx, int rx, int ry) {
		void* pWindow = (BYTE*)ecx - kMessageHandlerOffset;
		const DWORD dwSkillId = GetSkillAt(pWindow, rx, ry);
		SetMouse(pWindow, dwSkillId, dwPressed);
		// The description of the skill would cover the button, so the client is told that the cursor is outside of the rows
		return dwSkillId != 0 ? CUISkill__OnMouseMove(ecx, -1, -1) : CUISkill__OnMouseMove(ecx, rx, ry);
	}

	// TMS113 int __thiscall CUISkill::OnMouseButton(IUIMsgHandler *this, unsigned int msg, unsigned int wParam, int rx, int ry)
	static auto CUISkill__OnMouseButton = reinterpret_cast<int(__thiscall*)(void* ecx, UINT msg, WPARAM wParam, int rx, int ry)>(kMouseButton);
	int __fastcall CUISkill__OnMouseButton_Hook(void* ecx, void* edx, UINT msg, WPARAM wParam, int rx, int ry) {
		void* pWindow = (BYTE*)ecx - kMessageHandlerOffset;
		const DWORD dwSkillId = GetSkillAt(pWindow, rx, ry);
		// The second click of two fast ones is a double click, which would use the skill
		if (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONDBLCLK) {
			SetMouse(pWindow, dwSkillId, dwSkillId);
			if (dwSkillId != 0) {
				return 1;
			}
		}
		else if (msg == WM_LBUTTONUP && dwPressed != 0) {
			if (dwPressed == dwSkillId) {
				Toggle(dwSkillId);
				play_ui_sound(L"BtMouseClick");
			}
			SetMouse(pWindow, dwSkillId, 0);
			return 1;
		}
		return CUISkill__OnMouseButton(ecx, msg, wParam, rx, ry);
	}

	// TMS113 void __thiscall CUIWnd::OnMouseEnter(IUIMsgHandler *this, int bEnter)
	static auto CUIWnd__OnMouseEnter = reinterpret_cast<void(__thiscall*)(void* ecx, int bEnter)>(kMouseEnter);
	void __fastcall CUISkill__OnMouseEnter_Hook(void* ecx, void* edx, int bEnter) {
		CUIWnd__OnMouseEnter(ecx, bEnter);
		if (!bEnter) {
			SetMouse((BYTE*)ecx - kMessageHandlerOffset, 0, 0);
		}
	}
#pragma endregion

	const struct {
		DWORD dwSlot;
		DWORD dwFunction;
		void* pHook;
	} kSlots[] = {
		{ kDrawSlot, kDraw, CUISkill__Draw_Hook },
		{ kMouseButtonSlot, kMouseButton, CUISkill__OnMouseButton_Hook },
		{ kMouseMoveSlot, kMouseMove, CUISkill__OnMouseMove_Hook },
		{ kMouseEnterSlot, kMouseEnter, CUISkill__OnMouseEnter_Hook },
		{ kUpdateSlot, kUpdate, CUserLocal__Update_Hook },
	};

	bool WriteSlot(DWORD dwSlot, void* pFunction) {
		DWORD dwProtect;
		if (!VirtualProtect((void*)dwSlot, sizeof(DWORD), PAGE_READWRITE, &dwProtect)) {
			return false;
		}
		*(DWORD*)dwSlot = (DWORD)pFunction;
		VirtualProtect((void*)dwSlot, sizeof(DWORD), dwProtect, &dwProtect);
		return true;
	}

	// Nothing is changed unless every function is where it should be
	bool CheckClient() {
		const struct {
			DWORD dwAddress;
			BYTE code[8];
		} functions[] = {
			{ kDoActiveSkill, { 0xB8, 0xC4, 0x47, 0xB0, 0x00, 0xE8, 0x63, 0x44 } },
			{ kIsImmovable, { 0x56, 0x8B, 0xF1, 0x8B, 0x86, 0xA4, 0x27, 0x00 } },
			{ kIsFlying, { 0xA1, 0x80, 0xD2, 0xBE, 0x00, 0x8B, 0x88, 0xA4 } },
			{ kIsHidden, { 0x8B, 0x01, 0xFF, 0x50, 0x08, 0xFF, 0xB0, 0xDC } },
			{ kIsWindWalk, { 0x8B, 0x01, 0xFF, 0x50, 0x08, 0xFF, 0xB0, 0xFC } },
			{ kIsSealed, { 0x8B, 0x01, 0xFF, 0x50, 0x08, 0xFF, 0xB0, 0x2C } },
			{ kIsAttracted, { 0x8B, 0x01, 0xFF, 0x50, 0x08, 0xFF, 0xB0, 0x38 } },
			{ kGetOneTimeAction, { 0x56, 0x8B, 0xF1, 0xE8, 0x68, 0x01, 0x00, 0x00 } },
			{ kGetField, { 0x56, 0x8B, 0x35, 0xEC, 0x34, 0xBF, 0x00, 0x85 } },
			{ kCanSendExclRequest, { 0x56, 0x8B, 0xF1, 0x83, 0xBE, 0x78, 0x20, 0x00 } },
			{ kGetSkillLevel, { 0x55, 0x8B, 0xEC, 0x51, 0x8B, 0x55, 0x0C, 0xB8 } },
			{ kCheckConsume, { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x24, 0x53, 0x8B } },
			{ kGetLevelData, { 0xB8, 0xE4, 0xB1, 0xAD, 0x00, 0xE8, 0x78, 0xFC } },
			{ kSecureRead, { 0x55, 0x8B, 0xEC, 0x8B, 0x45, 0x08, 0x53, 0x8B } },
			{ kGetCooldown, { 0x56, 0x8B, 0xF1, 0x83, 0x7E, 0x04, 0x00, 0x57 } },
			{ kGetCanvas, { 0xB8, 0xA3, 0x24, 0xAA, 0x00, 0xE8, 0xEA, 0x2D } },
			{ kInvalidateRect, { 0x33, 0xC0, 0x39, 0x44, 0x24, 0x04, 0x56, 0x8B } },
			{ kPlaySound, { 0xB8, 0xBC, 0x5F, 0xB0, 0x00, 0xE8, 0x9D, 0x10 } },
			{ kChatLog, { 0xB8, 0xE0, 0xA7, 0xAA, 0x00, 0xE8, 0xE9, 0x73 } },
		};
		for (const auto& function : functions) {
			if (memcmp((const void*)function.dwAddress, function.code, sizeof(function.code)) != 0) {
				return false;
			}
		}
		for (const auto& slot : kSlots) {
			if (*(const DWORD*)slot.dwSlot != slot.dwFunction) {
				return false;
			}
		}
		return true;
	}
}

namespace AutoSkill {
	bool Hook() {
		if (!CheckClient()) {
			DEBUG(L"Unable to match the skill window and the player of the client");
			return false;
		}
		SADDR(&_CHATLOG_ADD, kChatLog);
		bool ok = SHOOK(true, &_CHATLOG_ADD, CHATLOG_ADD_Hook);
		for (const auto& slot : kSlots) {
			ok = ok && WriteSlot(slot.dwSlot, slot.pHook);
		}
		return ok;
	}

	void Enable(bool bEnable) {
		if (bEnabled == bEnable) {
			return;
		}
		bEnabled = bEnable;
		dwDue = 0;
		dwHovered = 0;
		dwPressed = 0;
		if (gSkillWindow != nullptr) {
			CWnd__InvalidateRect(gSkillWindow, nullptr);
		}
	}
}
