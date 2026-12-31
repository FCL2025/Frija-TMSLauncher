#include "pch.h"
#include "EquipSkill.h"
#include "NewSkill.h"
#include <algorithm>
#include <vector>

namespace {
	void*& gSkillInfo = *reinterpret_cast<void**>(0x00BED244);

	const size_t kTabRootsOffset = 0x3E0; // CUISkill: ZArray<long>, the skill root of every tab
	const size_t kTabOffset = 0x3E8; // The CCtrlTab
	const size_t kVisibleOffset = 0x41C; // The SKILLROOT with the skills of the open tab
	const size_t kCurrentTabOffset = 0x3C; // CCtrlTab
	const size_t kSkillsOffset = 0x8; // SKILLROOT: ZArray<ZRef<SKILLENTRY>>

	struct SKILLREF {
		DWORD dwUnused;
		DWORD* pEntry; // SKILLENTRY, starts with the id of the skill
	};

	// TMS113 SKILLENTRY *__thiscall CSkillInfo::GetSkill(CSkillInfo *this, int nSkillID)
	const DWORD kGetSkill = 0x00766C34;
	static auto CSkillInfo__GetSkill = reinterpret_cast<DWORD*(__thiscall*)(void* ecx, DWORD dwSkillId)>(kGetSkill);
	// TMS113 ZRef<SKILLENTRY> *__thiscall ZArray<ZRef<SKILLENTRY>>::InsertBefore(ZArray<ZRef<SKILLENTRY>> *this, int nIndex), -1 is the end
	const DWORD kInsertSkill = 0x00770B0F;
	static auto InsertSkill = reinterpret_cast<SKILLREF*(__thiscall*)(void* ecx, int nIndex)>(kInsertSkill);
	// TMS113 ZRef<SKILLENTRY> *__thiscall ZRef<SKILLENTRY>::operator=(ZRef<SKILLENTRY> *this, const ZRef<SKILLENTRY> *r), adds a reference
	const DWORD kAssignSkill = 0x00770619;
	static auto AssignSkill = reinterpret_cast<SKILLREF*(__thiscall*)(void* ecx, const SKILLREF* r)>(kAssignSkill);

	const DWORD kGetSkillRootVisible = 0x008C4CD5;
	const DWORD kGetSkillLevelUpState = 0x00A25127;

	static std::vector<DWORD> skills;

	template <typename T>
	T& Field(void* pObject, size_t offset) {
		return *reinterpret_cast<T*>((BYTE*)pObject + offset);
	}

	// The number of elements is in front of the first one
	DWORD GetCount(const void* pArray) {
		return pArray == nullptr ? 0 : ((const DWORD*)pArray)[-1];
	}

	bool IsListed(const SKILLREF* pSkills, const DWORD* pEntry) {
		const SKILLREF* pEnd = pSkills + GetCount(pSkills);
		return std::any_of(pSkills, pEnd, [pEntry](const SKILLREF& skill) { return skill.pEntry == pEntry; });
	}

	bool IsBeginner(DWORD dwRoot) {
		return dwRoot % 1000 < 10; // Evan and newer jobs have one of their own, such as 2001
	}

	// TMS113 SKILLROOT *__thiscall CUISkill::GetSkillRootVisible(CUISkill *this, int bReload)
	// Only the skill window uses it. The windows of the SP reset scrolls have their own and must not offer these skills
	static void*(__thiscall* _CUISkill__GetSkillRootVisible)(void* ecx, int bReload) = nullptr;
	void* __fastcall CUISkill__GetSkillRootVisible_Hook(void* ecx, void* edx, int bReload) {
		void* pVisible = _CUISkill__GetSkillRootVisible(ecx, bReload);
		if (!bReload || skills.empty() || gSkillInfo == nullptr) {
			return pVisible;
		}
		const DWORD* pRoots = Field<const DWORD*>(ecx, kTabRootsOffset);
		const DWORD dwRoots = GetCount(pRoots);
		const DWORD dwTab = Field<DWORD>(Field<void*>(ecx, kTabOffset), kCurrentTabOffset);
		if (dwTab >= dwRoots || !IsBeginner(pRoots[dwTab])) {
			return pVisible;
		}
		for (DWORD dwSkillId : skills) {
			if (NewSkill::IsAranTutorialSkill(dwSkillId)) {
				continue;
			}
			// Also a skill of the own job, which has a place in another tab: the player looks for all of them here.
			// Only the skills of the beginner itself are already in the list
			const SKILLREF skill = { 0, CSkillInfo__GetSkill(gSkillInfo, dwSkillId) };
			if (skill.pEntry != nullptr && !IsListed(Field<const SKILLREF*>(pVisible, kSkillsOffset), skill.pEntry)) {
				AssignSkill(InsertSkill((BYTE*)pVisible + kSkillsOffset, -1), &skill);
			}
		}
		return pVisible;
	}

	// TMS113 int __thiscall CWvsContext::GetSkillLevelUpState(CWvsContext *this, const SKILLENTRY *pSkill)
	// 1 enables the button for a skill point, -1 is the highest level. The points would go into a level that isn't shown
	static int(__thiscall* _CWvsContext__GetSkillLevelUpState)(void* ecx, const DWORD* pSkill) = nullptr;
	int __fastcall CWvsContext__GetSkillLevelUpState_Hook(void* ecx, void* edx, const DWORD* pSkill) {
		if (std::find(skills.begin(), skills.end(), *pSkill) != skills.end()) {
			return -1;
		}
		return _CWvsContext__GetSkillLevelUpState(ecx, pSkill);
	}

	// Nothing is changed unless every function is where it should be
	bool CheckClient() {
		const struct {
			DWORD dwAddress;
			BYTE code[8];
		} functions[] = {
			{ kGetSkill, { 0xB8, 0x54, 0xA9, 0xAD, 0x00, 0xE8, 0xDE, 0x3B } },
			{ kInsertSkill, { 0x55, 0x8B, 0xEC, 0x51, 0x51, 0x53, 0x56, 0x57 } },
			{ kAssignSkill, { 0x56, 0x57, 0x8B, 0x7C, 0x24, 0x0C, 0x8B, 0xF1 } },
			{ kGetSkillRootVisible, { 0x55, 0x8B, 0xEC, 0x51, 0x51, 0x83, 0x7D, 0x08 } },
			{ kGetSkillLevelUpState, { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x0C, 0x53, 0x56 } },
		};
		for (const auto& function : functions) {
			if (memcmp((const void*)function.dwAddress, function.code, sizeof(function.code)) != 0) {
				return false;
			}
		}
		return true;
	}
}

namespace EquipSkill {
	// The levels follow in an ordinary packet, and the client builds the skill window again for it
	void OnPacket(const BYTE* pData, size_t size) {
		const size_t count = *(const WORD*)pData;
		if (size < kSize + count * sizeof(DWORD)) {
			return;
		}
		const DWORD* pSkills = (const DWORD*)(pData + kSize);
		skills.assign(pSkills, pSkills + count);
	}

	bool Hook() {
		if (!CheckClient()) {
			DEBUG(L"Unable to match the skill window of the client");
			return false;
		}
		SADDR(&_CUISkill__GetSkillRootVisible, kGetSkillRootVisible);
		SADDR(&_CWvsContext__GetSkillLevelUpState, kGetSkillLevelUpState);
		return SHOOK(true, &_CUISkill__GetSkillRootVisible, CUISkill__GetSkillRootVisible_Hook) &&
			SHOOK(true, &_CWvsContext__GetSkillLevelUpState, CWvsContext__GetSkillLevelUpState_Hook);
	}
}
