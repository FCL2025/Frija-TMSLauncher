#include "pch.h"
#include "NewAction.h"
#include "ResMan.h"

#include <algorithm>
#include <set>
#include <unordered_map>

namespace {
	// The data of a Ztl_bstr_t
	struct BstrData {
		const wchar_t* sWide;
		const char* sNarrow;
		LONG nRefCount;
	};

	// The client has a fixed table of them, the index is the code of the action
	struct ACTIONDATA {
		BstrData* pName;
		BOOL bZigZag;
		BOOL bPieced; // Made of frames of other actions
		int nTotalDelay;
		int nEventDelay;
		void* aPiece;
	};
	static_assert(sizeof(ACTIONDATA) == 0x18, "The client multiplies the code by it");

	const DWORD kTable = 0x00BF1EC0;
	const int kOldCount = 149;
	// The key of a loaded action is the item id and the code in one DWORD. Item ids need 21 bits
	const BYTE kKeyShift = 11;
	const int kMaxCount = 1 << kKeyShift;
	const int kDefaultDelay = 150;

	// CAvatar::ACTIONINFO, there are two in every CAvatar. The frames of every action are in two arrays with fixed sizes
	const size_t kInfoOffset = 0x318;
	const size_t kInfoSize = 0x574;

	// The attack range of an action for an afterimage. The numbers are encrypted, with a checksum
	const size_t kRangeSize = 0x30;
	const size_t kAfterimageRangesOffset = 0x10;

	// The names that the body of TMS113 has although the client doesn't know them. No skill of TMS113 uses them
	const wchar_t* const kUnusedNames[] = { L"magic4", L"dash", L"doubleAttack", L"tripleAttack", L"poleArmPush", L"poleArmToss", L"poleArmFinish",
		L"poleArmSmash", L"phantom", L"whirlwind", L"icestorm" };

	// TMS113 int __thiscall CSkillInfo::LoadSkill(CSkillInfo *this), reads all of Skill.wz at startup
	const DWORD kLoadSkills = 0x0076B9F1;
	static int(__thiscall* _CSkillInfo__LoadSkills)(void* ecx) = nullptr;
	// TMS113 void __thiscall CActionMan::Init(CActionMan *this)
	const DWORD kInit = 0x00406C5B;
	static void(__thiscall* _CActionMan__Init)(void* ecx) = nullptr;
	// TMS113 void __thiscall CAvatar::ClearCharacterActionLayer(CAvatar *this, int nInfo)
	const DWORD kClearActionLayer = 0x00454CF5;
	static void(__thiscall* _CAvatar__ClearActionLayer)(BYTE* ecx, int nInfo) = nullptr;
	// TMS113 void __thiscall CAvatar::ACTIONINFO::~ACTIONINFO(CAvatar::ACTIONINFO *this)
	const DWORD kDestructInfo = 0x00451409;
	static void(__thiscall* _ACTIONINFO__Destructor)(BYTE* ecx) = nullptr;
	// TMS113 MELEEATTACKAFTERIMAGE *__thiscall CActionMan::GetMeleeAttackAfterImage(CActionMan *this, Ztl_bstr_t sName)
	const DWORD kGetAfterimage = 0x0040AE40;
	static BYTE*(__thiscall* _CActionMan__GetAfterimage)(void* ecx, BstrData* sName) = nullptr;

	// TMS113 Ztl_bstr_t::Ztl_bstr_t(const wchar_t *)
	const DWORD kConstructBstr = 0x00403382;
	static auto ConstructBstr = reinterpret_cast<BstrData**(__thiscall*)(BstrData** ecx, const wchar_t* sText)>(kConstructBstr);
	// TMS113 the encrypted rectangle: write and read
	const DWORD kWriteRange = 0x0040B561;
	static auto WriteRange = reinterpret_cast<void(__cdecl*)(BYTE* pRange, int nLeft, int nTop, int nRight, int nBottom)>(kWriteRange);
	const DWORD kReadRange = 0x00414A94;
	static auto ReadRange = reinterpret_cast<RECT*(__cdecl*)(RECT* pResult, const BYTE* pRange)>(kReadRange);

	// Where the address of the table, plus an offset, is written in the code
	const DWORD kTableReferences[] = {
		0x00406DB3, 0x00406DBA, 0x00407121, 0x004119CD, 0x00412A87, 0x00412FF2, 0x00453B5B, 0x0045582A, 0x004B3FFE, 0x004B4020, 0x004B403A,
		0x006720A8, 0x0096BB46, 0x0097019A, 0x00972D5A, 0x0097571A, 0x0098943F, 0x0098A8C6, 0x0098CCA6, 0x009988A9, 0x00998A58,
		0x009A10C3, 0x009A16BB,
	};
	// Where the number of actions, multiplied by a size, is written in the code
	const struct {
		DWORD dwAddress;
		DWORD dwOld;
		DWORD dwSize;
	} kCounts[] = {
		{ 0x00407542, kOldCount, 1 }, // CActionMan::Init
		{ 0x00453610, kOldCount, 1 }, // CAvatar::Update
		{ 0x00454DF9, kOldCount, 1 }, // CAvatar::PrepareActionLayer
		{ 0x0040AEA3, kOldCount, 1 }, // The arrays of an afterimage
		{ 0x0040AEC7, kOldCount * 0x10, kRangeSize }, // The client only clears a third of the ranges
		{ 0x0040B469, kOldCount * kRangeSize, kRangeSize },
	};
	const DWORD kKeyShiftAddress = 0x00411935;

	// Both take the address of the two arrays of an action
	const DWORD kPrepareSlots = 0x00455831;
	const BYTE kPrepareSlotsCode[] = { 0x8D, 0x4C, 0x83, 0x10, 0x8D, 0x84, 0x83, 0x64, 0x02, 0x00, 0x00 };
	const DWORD kUpdateSlots = 0x00453AB5;
	const BYTE kUpdateSlotsCode[] = { 0x8D, 0x44, 0xBE, 0x10, 0x89, 0x45, 0xDC, 0x8D, 0x84, 0xBE, 0x64, 0x02, 0x00, 0x00 };

	static ACTIONDATA* pTable = nullptr; // Ours, only if there are new actions
	static int nCount = kOldCount;

	typedef std::vector<BYTE*> Blocks;
	// The frames of the new actions. Every block looks like an ACTIONINFO and holds the next 149 actions, so that the
	// functions of the client can work with it. Not destroyed, because the client may still use it at the end
	static auto& infoBlocks = *new std::unordered_map<BYTE*, Blocks>;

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

	// The slot of the action is at the same offset from the result as the slot of action 0 is from an ACTIONINFO
	BYTE* __cdecl FindSlots(BYTE* pInfo, int nAction) {
		if (nAction >= kOldCount) {
			Blocks& blocks = infoBlocks[pInfo];
			const size_t nBlock = nAction / kOldCount - 1;
			if (blocks.size() <= nBlock) {
				blocks.resize(nBlock + 1);
			}
			if (blocks[nBlock] == nullptr) {
				blocks[nBlock] = new BYTE[kInfoSize](); // All arrays are empty
			}
			pInfo = blocks[nBlock];
			nAction %= kOldCount;
		}
		return pInfo + nAction * sizeof(void*);
	}

	// ebx is the ACTIONINFO and eax the action. The two addresses go to ecx and eax
	__declspec(naked) void PrepareSlots_Hook() {
		__asm {
			push edx
			push eax
			push ebx
			call FindSlots
			add esp, 8
			pop edx
			lea ecx, [eax + 0x10]
			add eax, 0x264
			ret
		}
	}

	// esi is the ACTIONINFO and edi the action. The two addresses go to [ebp-24h] and eax. The next jump needs the flags
	__declspec(naked) void UpdateSlots_Hook() {
		__asm {
			pushfd
			push ecx
			push edx
			push edi
			push esi
			call FindSlots
			add esp, 8
			pop edx
			pop ecx
			add eax, 0x10
			mov [ebp - 0x24], eax
			add eax, 0x254
			popfd
			ret
		}
	}

	void __fastcall CAvatar__ClearActionLayer_Hook(BYTE* ecx, void* edx, int nInfo) {
		_CAvatar__ClearActionLayer(ecx, nInfo);
		const auto it = infoBlocks.find(ecx + kInfoOffset + nInfo * kInfoSize);
		if (it == infoBlocks.end()) {
			return;
		}
		for (BYTE* pBlock : it->second) {
			if (pBlock != nullptr) {
				_CAvatar__ClearActionLayer(pBlock - kInfoOffset, 0); // It only uses the ACTIONINFO
			}
		}
	}

	void __fastcall ACTIONINFO__Destructor_Hook(BYTE* ecx, void* edx) {
		const auto it = infoBlocks.find(ecx);
		if (it != infoBlocks.end()) {
			const Blocks blocks = std::move(it->second);
			infoBlocks.erase(it);
			for (BYTE* pBlock : blocks) {
				if (pBlock != nullptr) {
					_ACTIONINFO__Destructor(pBlock);
					delete[] pBlock;
				}
			}
		}
		_ACTIONINFO__Destructor(ecx);
	}

	bool IsEmptyRange(const BYTE* pRange) {
		return std::all_of(pRange, pRange + kRangeSize, [](BYTE value) { return value == 0; });
	}

	// An afterimage has no range for an action that it doesn't know, and reading it would end the client.
	// Such an action gets the range of the action that it is made of, or else all ranges of the weapon together
	BYTE* __fastcall CActionMan__GetAfterimage_Hook(void* ecx, void* edx, BstrData* sName) {
		BYTE* pResult = _CActionMan__GetAfterimage(ecx, sName);
		if (pResult == nullptr || pTable == nullptr) {
			return pResult;
		}
		BYTE* pRanges = *reinterpret_cast<BYTE**>(pResult + kAfterimageRangesOffset);
		const auto read = [pRanges](int nAction, RECT& rc) {
			const BYTE* pRange = pRanges + nAction * kRangeSize;
			return !IsEmptyRange(pRange) && !IsRectEmpty(ReadRange(&rc, pRange));
		};
		RECT rcAll = {};
		bool bAll = false;
		for (int nAction = kOldCount; nAction < nCount; nAction++) {
			BYTE* pRange = pRanges + nAction * kRangeSize;
			if (!IsEmptyRange(pRange)) {
				continue;
			}
			RECT rc = {};
			bool bFound = false;
			const int* pPieces = static_cast<const int*>(pTable[nAction].aPiece);
			if (pTable[nAction].bPieced && pPieces != nullptr) {
				for (int i = 0; i < pPieces[-1] && !bFound; i++) { // The number of elements is in front of the first one
					const int nPiece = pPieces[i * 8]; // 0x20 bytes each, the code comes first
					bFound = nPiece >= 0 && nPiece < kOldCount && read(nPiece, rc);
				}
			}
			if (!bFound) {
				if (!bAll) {
					bAll = true;
					for (int i = 0; i < kOldCount; i++) {
						RECT rcOne;
						if (read(i, rcOne)) {
							UnionRect(&rcAll, &rcAll, &rcOne);
						}
					}
				}
				rc = rcAll;
			}
			WriteRange(pRange, rc.left, rc.top, rc.right, rc.bottom);
		}
		return pResult;
	}

	bool GetInt(IWzProperty* pParent, const wchar_t* sName, int& nValue) {
		_variant_t value;
		if (FAILED(pParent->get_item(_bstr_t(sName), &value)) || value.vt == VT_EMPTY || value.vt == VT_UNKNOWN || value.vt == VT_DISPATCH ||
			FAILED(VariantChangeType(&value, &value, 0, VT_I4))) {
			return false;
		}
		nValue = value.lVal;
		return true;
	}

	bool GetText(IWzProperty* pParent, const wchar_t* sName, std::wstring& sValue) {
		_variant_t value;
		if (FAILED(pParent->get_item(_bstr_t(sName), &value)) || value.vt != VT_BSTR || value.bstrVal == nullptr) {
			return false;
		}
		sValue = value.bstrVal;
		return true;
	}

	bool HasFrame(IWzProperty* pBody, const std::wstring& sAction, int nFrame) {
		const IWzPropertyPtr pAction = ResMan::GetProperty(pBody, sAction.c_str());
		_variant_t value;
		return pAction != nullptr && SUCCEEDED(pAction->get_item(_bstr_t(std::to_wstring(nFrame).c_str()), &value)) &&
			(value.vt == VT_UNKNOWN || value.vt == VT_DISPATCH);
	}

	unsigned int GetChildCount(IWzProperty* pProperty) {
		unsigned int nChildren = 0;
		return SUCCEEDED(pProperty->get_count(&nChildren)) ? nChildren : 0;
	}

	// The client would end if a piece is missing
	bool IsComplete(IWzProperty* pBody, IWzProperty* pAction, const std::set<std::wstring>& realActions) {
		const unsigned int nPieces = GetChildCount(pAction);
		for (unsigned int i = 0; i < nPieces; i++) {
			const IWzPropertyPtr pPiece = ResMan::GetProperty(pAction, std::to_wstring(i).c_str());
			std::wstring sAction;
			int nFrame = 0;
			if (pPiece == nullptr || !GetText(pPiece, L"action", sAction) || !GetInt(pPiece, L"frame", nFrame) ||
				realActions.count(sAction) == 0 || !HasFrame(pBody, sAction, nFrame)) {
				return false;
			}
		}
		return nPieces > 0;
	}

	struct BodyAction {
		std::wstring sName;
		bool bPieced;
	};

	// Sorted, so that every client with the same files uses the same codes. The code is sent to the others.
	// The actions with own frames come first: the client needs their frames when it reads those that are made of them
	std::vector<BodyAction> FindActions() {
		const IWzPropertyPtr pBody = ResMan::GetWzImage(L"Character/00002000.img");
		if (pBody == nullptr) {
			return {};
		}
		const ACTIONDATA* pOldTable = reinterpret_cast<const ACTIONDATA*>(kTable);
		std::set<std::wstring> known = { L"info" };
		std::set<std::wstring> realActions;
		for (int i = 0; i < kOldCount; i++) {
			if (pOldTable[i].pName == nullptr || pOldTable[i].pName->sWide == nullptr) {
				return {};
			}
			known.insert(pOldTable[i].pName->sWide);
			if (!pOldTable[i].bPieced) {
				realActions.insert(pOldTable[i].pName->sWide);
			}
		}

		std::vector<BodyAction> found;
		for (const std::wstring& sName : ResMan::GetWzImageEnum(pBody)) {
			const IWzPropertyPtr pAction = known.count(sName) == 0 ? ResMan::GetProperty(pBody, sName.c_str()) : nullptr;
			const IWzPropertyPtr pFirst = pAction != nullptr ? ResMan::GetProperty(pAction, L"0") : nullptr;
			if (pFirst == nullptr) {
				continue;
			}
			std::wstring sPiece;
			const bool bPieced = GetText(pFirst, L"action", sPiece);
			found.push_back({ sName, bPieced });
			if (!bPieced) {
				realActions.insert(sName);
			}
		}
		std::stable_partition(found.begin(), found.end(), [](const BodyAction& action) { return !action.bPieced; });

		std::vector<BodyAction> result;
		for (const BodyAction& action : found) {
			const IWzPropertyPtr pAction = ResMan::GetProperty(pBody, action.sName.c_str());
			bool bComplete = true;
			if (action.bPieced) {
				bComplete = IsComplete(pBody, pAction, realActions);
			}
			else {
				const unsigned int nFrames = GetChildCount(pAction);
				for (unsigned int i = 0; i < nFrames && bComplete; i++) {
					bComplete = HasFrame(pBody, action.sName, i);
				}
				if (!bComplete) {
					realActions.erase(action.sName);
				}
			}
			if (bComplete) {
				result.push_back(action);
			}
			else {
				DEBUG(L"The action " + action.sName + L" is incomplete");
			}
		}
		// The data of TMS113 itself doesn't need any of this
		const bool bAdded = std::any_of(result.begin(), result.end(), [](const BodyAction& action) {
			return std::none_of(std::begin(kUnusedNames), std::end(kUnusedNames), [&action](const wchar_t* sName) { return action.sName == sName; });
		});
		if (!bAdded) {
			result.clear();
		}
		return result;
	}

	bool Apply() {
		struct Change {
			DWORD dwAddress;
			std::vector<BYTE> code;
		};
		std::vector<Change> changes;
		const auto addValue = [&changes](DWORD dwAddress, DWORD dwValue) {
			const BYTE* pValue = reinterpret_cast<const BYTE*>(&dwValue);
			changes.push_back({ dwAddress, std::vector<BYTE>(pValue, pValue + sizeof(dwValue)) });
		};
		const auto addCall = [&changes](DWORD dwAddress, void* pFunction, size_t nSize) {
			std::vector<BYTE> code(nSize, 0x90);
			code[0] = 0xE8;
			*reinterpret_cast<DWORD*>(&code[1]) = (DWORD)pFunction - (dwAddress + 5);
			changes.push_back({ dwAddress, code });
		};
		for (DWORD dwAddress : kTableReferences) {
			const DWORD dwOffset = *(const DWORD*)dwAddress - kTable;
			// The end of the table is one of them
			addValue(dwAddress, (DWORD)pTable + (dwOffset == kOldCount * sizeof(ACTIONDATA) ? nCount * sizeof(ACTIONDATA) : dwOffset));
		}
		for (const auto& count : kCounts) {
			addValue(count.dwAddress, nCount * count.dwSize);
		}
		changes.push_back({ kKeyShiftAddress, { kKeyShift } });
		addCall(kPrepareSlots, PrepareSlots_Hook, sizeof(kPrepareSlotsCode));
		addCall(kUpdateSlots, UpdateSlots_Hook, sizeof(kUpdateSlotsCode));

		for (size_t i = 0; i < changes.size(); i++) {
			std::vector<BYTE>& code = changes[i].code;
			const BYTE* pOld = (const BYTE*)changes[i].dwAddress;
			const std::vector<BYTE> old(pOld, pOld + code.size());
			if (!Write(changes[i].dwAddress, code.data(), code.size())) {
				while (i-- > 0) {
					Write(changes[i].dwAddress, changes[i].code.data(), changes[i].code.size());
				}
				return false;
			}
			code = old; // To go back
		}
		return true;
	}

	// The skills look for the code of their actions, so the names have to be there before them
	void AddActions() {
		if (pTable != nullptr) {
			return;
		}
		const std::vector<BodyAction> actions = FindActions();
		if (actions.empty()) {
			return;
		}
		nCount = min(kMaxCount, kOldCount + (int)actions.size());
		pTable = new ACTIONDATA[nCount](); // The client uses it until the end
		memcpy(pTable, (const void*)kTable, kOldCount * sizeof(ACTIONDATA));
		for (int i = 0; i < kOldCount; i++) {
			InterlockedIncrement(&pTable[i].pName->nRefCount); // The client releases the names of the old table at the end
		}
		for (int i = kOldCount; i < nCount; i++) {
			const BodyAction& action = actions[i - kOldCount];
			ConstructBstr(&pTable[i].pName, action.sName.c_str());
			pTable[i].bPieced = action.bPieced;
		}
		if (!Apply()) {
			DEBUG(L"Unable to add the new actions");
			nCount = kOldCount;
			pTable = nullptr;
		}
	}

	int __fastcall CSkillInfo__LoadSkills_Hook(void* ecx, void* edx) {
		try {
			AddActions();
		}
		catch (...) {
			DEBUG(L"Unable to read the actions of the body");
		}
		return _CSkillInfo__LoadSkills(ecx);
	}

	void __fastcall CActionMan__Init_Hook(void* ecx, void* edx) {
		_CActionMan__Init(ecx);
		if (pTable == nullptr) {
			return;
		}
		for (int i = kOldCount; i < nCount; i++) {
			if (pTable[i].nTotalDelay <= 0) {
				pTable[i].nTotalDelay = kDefaultDelay; // The client divides by it
			}
		}
	}

	// Nothing is changed unless everything is where it should be
	bool CheckClient() {
		const struct {
			DWORD dwAddress;
			BYTE code[12];
		} functions[] = {
			{ kLoadSkills, { 0xB8, 0xA1, 0xB3, 0xAD, 0x00, 0xE8, 0x21, 0xEE, 0x31, 0x00, 0x81, 0xEC } },
			{ kInit, { 0xB8, 0xCF, 0xF1, 0xA9, 0x00, 0xE8, 0xB7, 0x3B, 0x68, 0x00, 0x81, 0xEC } },
			{ kClearActionLayer, { 0x55, 0x8B, 0xEC, 0x51, 0x8B, 0x45, 0x08, 0x69, 0xC0, 0x74, 0x05, 0x00 } },
			{ kDestructInfo, { 0xB8, 0xAF, 0x58, 0xAA, 0x00, 0xE8, 0x09, 0x94, 0x63, 0x00, 0x51, 0x56 } },
			{ kGetAfterimage, { 0xB8, 0x58, 0xFC, 0xA9, 0x00, 0xE8, 0xD2, 0xF9, 0x67, 0x00, 0x81, 0xEC } },
			{ kConstructBstr, { 0x56, 0xFF, 0x74, 0x24, 0x08, 0x8B, 0xF1, 0xE8, 0xF4, 0xF8, 0xFF, 0xFF } },
			{ kReadRange, { 0x56, 0x8B, 0x74, 0x24, 0x0C, 0x57, 0xFF, 0x76, 0x08, 0x56, 0xE8, 0xF9 } },
		};
		for (const auto& function : functions) {
			if (memcmp((const void*)function.dwAddress, function.code, sizeof(function.code)) != 0) {
				return false;
			}
		}
		for (DWORD dwAddress : kTableReferences) {
			const DWORD dwOffset = *(const DWORD*)dwAddress - kTable;
			if (dwOffset >= sizeof(ACTIONDATA) && dwOffset != kOldCount * sizeof(ACTIONDATA)) {
				return false;
			}
		}
		for (const auto& count : kCounts) {
			if (*(const DWORD*)count.dwAddress != count.dwOld) {
				return false;
			}
		}
		const BYTE shift[] = { 0xC1, 0xE0, 0x08 }; // shl eax, 8
		return memcmp((const void*)(kKeyShiftAddress - 2), shift, sizeof(shift)) == 0 &&
			memcmp((const void*)kPrepareSlots, kPrepareSlotsCode, sizeof(kPrepareSlotsCode)) == 0 &&
			memcmp((const void*)kUpdateSlots, kUpdateSlotsCode, sizeof(kUpdateSlotsCode)) == 0;
	}
}

namespace NewAction {
	bool Hook() {
		if (!CheckClient()) {
			DEBUG(L"Unable to match the actions of the client");
			return false;
		}
		SADDR(&_CSkillInfo__LoadSkills, kLoadSkills);
		SADDR(&_CActionMan__Init, kInit);
		SADDR(&_CAvatar__ClearActionLayer, kClearActionLayer);
		SADDR(&_ACTIONINFO__Destructor, kDestructInfo);
		SADDR(&_CActionMan__GetAfterimage, kGetAfterimage);
		// LoadSkills last: the actions are only added there, and the others have to work by then
		return SHOOK(true, &_CActionMan__Init, CActionMan__Init_Hook) &&
			SHOOK(true, &_CAvatar__ClearActionLayer, CAvatar__ClearActionLayer_Hook) &&
			SHOOK(true, &_ACTIONINFO__Destructor, ACTIONINFO__Destructor_Hook) &&
			SHOOK(true, &_CActionMan__GetAfterimage, CActionMan__GetAfterimage_Hook) &&
			SHOOK(true, &_CSkillInfo__LoadSkills, CSkillInfo__LoadSkills_Hook);
	}
}
