#include "pch.h"
#include "CashGender.h"

#include <unordered_map>

namespace {
	const int kAnyGender = 2; // 0 is male, 1 is female

	// TMS113 long __cdecl get_gender_from_id(long nItemID), only reads the digits of the id: 0104 0 xxx is male, 0104 1 xxx is female
	const DWORD kGetGender = 0x0046180D;
	static auto get_gender_from_id = reinterpret_cast<int(__cdecl*)(int nItemID)>(kGetGender);
	// The two callers in the tooltips are left out, they still show the gender of the item
	const DWORD kGetGenderCalls[] = {
		0x0046139F, // is_correct_bodypart, putting on an equipment
		0x0046156B, // get_bodypart_from_item, double click on an equipment and trying it on in the cash shop
		0x004875CE, // CCashTradingRoomDlg::PutItem, the gender of the other character
		0x0050220A, // CItemInfo::IsAbleToEquip, whether a worn equipment counts
	};

	// TMS113 long __thiscall CCSWnd_List::GetCommodityGender(CCSWnd_List *this, ZRef<CS_COMMODITY> pComm), which releases pComm
	const DWORD kGetCommodityGender = 0x004C8203;
	static auto GetCommodityGender = reinterpret_cast<int(__thiscall*)(void* ecx, DWORD dwPadding, void* pCommodity)>(kGetCommodityGender);
	// The two callers in ChangePage are left out, they choose the gender icon of the item
	const DWORD kGetCommodityGenderCalls[] = {
		0x004C7456, // CCSWnd_List::SetPlateNo, disables the buttons
		0x004C80C6, // CCSWnd_List::WearCommodity, trying on a package
	};

	// TMS113 int __thiscall CItemInfo::IsCashItem(CItemInfo *this, long nItemID), reads info/cash
	const DWORD kIsCashItem = 0x0060FFFB;
	const BYTE kIsCashItemCode[] = { 0xB8, 0x50, 0x06, 0xAC, 0x00, 0xE8 };
	const DWORD kIsCashItemName = 0x00610027; // push 66Eh, "cash" in the string pool
	const BYTE kIsCashItemNameCode[] = { 0x68, 0x6E, 0x06, 0x00, 0x00 };
	static auto IsCashItem = reinterpret_cast<int(__thiscall*)(void* ecx, int nItemID)>(kIsCashItem);
	const DWORD kItemInfoInstance = 0x00BED240; // TSingleton<CItemInfo>::ms_pInstance

	const BYTE kCall = 0xE8;

	// Switched by the server, see ServerOptions
	static bool bAnyGender = false;
	static std::unordered_map<int, bool> cashItems; // Item id -> info/cash, read once

	bool IsCash(int nItemID) {
		auto it = cashItems.find(nItemID);
		if (it == cashItems.end()) {
			void* pItemInfo = *(void**)kItemInfoInstance;
			if (pItemInfo == nullptr) {
				return false;
			}
			it = cashItems.emplace(nItemID, IsCashItem(pItemInfo, nItemID) != 0).first;
		}
		return it->second;
	}

	int __cdecl get_gender_from_id_Hook(int nItemID) {
		const int nGender = get_gender_from_id(nItemID);
		return bAnyGender && nGender != kAnyGender && IsCash(nItemID) ? kAnyGender : nGender;
	}

	// Everything in the cash shop is a cash item. -1 is an item without a gender and stays
	int __fastcall GetCommodityGender_Hook(void* ecx, void* edx, DWORD dwPadding, void* pCommodity) {
		const int nGender = GetCommodityGender(ecx, dwPadding, pCommodity);
		return bAnyGender && nGender >= 0 ? kAnyGender : nGender;
	}

	template <size_t N>
	bool IsCallTo(const DWORD(&calls)[N], DWORD dwTarget) {
		for (const DWORD dwCall : calls) {
			if (*(const BYTE*)dwCall != kCall || dwCall + 5 + *(const DWORD*)(dwCall + 1) != dwTarget) {
				return false;
			}
		}
		return true;
	}

	template <size_t N>
	bool Redirect(const DWORD(&calls)[N], DWORD dwTarget) {
		for (const DWORD dwCall : calls) {
			DWORD* pOffset = (DWORD*)(dwCall + 1);
			DWORD dwProtect;
			if (!VirtualProtect(pOffset, sizeof(DWORD), PAGE_EXECUTE_READWRITE, &dwProtect)) {
				return false;
			}
			*pOffset = dwTarget - (dwCall + 5);
			VirtualProtect(pOffset, sizeof(DWORD), dwProtect, &dwProtect);
			FlushInstructionCache(GetCurrentProcess(), (void*)dwCall, 5);
		}
		return true;
	}
}

namespace CashGender {
	bool Hook() {
		// Nothing is changed unless every place is where it should be
		if (!IsCallTo(kGetGenderCalls, kGetGender) || !IsCallTo(kGetCommodityGenderCalls, kGetCommodityGender) ||
			memcmp((const void*)kIsCashItem, kIsCashItemCode, sizeof(kIsCashItemCode)) != 0 ||
			memcmp((const void*)kIsCashItemName, kIsCashItemNameCode, sizeof(kIsCashItemNameCode)) != 0) {
			DEBUG(L"Unable to match the gender checks of the equipment");
			return false;
		}
		return Redirect(kGetGenderCalls, (DWORD)get_gender_from_id_Hook) &&
			Redirect(kGetCommodityGenderCalls, (DWORD)GetCommodityGender_Hook);
	}

	void Enable(bool bEnable) {
		bAnyGender = bEnable;
	}
}
