#include "pch.h"
#include "CashShop.h"

#include "Resources/AOBList.h"

#include <unordered_set>

namespace {
	// First entry of the server's hidden list, the same value as HIDDEN_MARK in
	// CashShopItemList.java of Frija-v113. Hidden serials have the top bit set
	const DWORD kHiddenFlag = 0x80000000;
	const DWORD kHiddenMark = kHiddenFlag | 1;

	// TMS113 CWvsContext
	const size_t kOriginalCommodityOffset = 0x342C; // ZArray<ZRef<CS_COMMODITY>>, read from Commodity.img
	// TMS113 CS_COMMODITY
	const size_t kSNOffset = 0x0C;
	const size_t kOnSaleOffset = 0x40;
	// TMS113 CInPacket
	const size_t kPacketBufferOffset = 0x08;
	const size_t kPacketLengthOffset = 0x0C;
	const size_t kPacketPositionOffset = 0x14;

	struct CommodityRef {
		void* pVTable;
		BYTE* pCommodity;
	};

	template <typename T>
	T& Field(void* pObject, size_t offset) {
		return *reinterpret_cast<T*>((BYTE*)pObject + offset);
	}

	// Read the hidden list without moving the packet position, because the client reads it again
	bool PeekHiddenList(void* pPacket, std::unordered_set<DWORD>& hidden) {
		const BYTE* pBuffer = Field<BYTE*>(pPacket, kPacketBufferOffset);
		const size_t length = Field<WORD>(pPacket, kPacketLengthOffset);
		const size_t position = Field<DWORD>(pPacket, kPacketPositionOffset);
		if (pBuffer == nullptr || position > length || length - position < sizeof(DWORD) * 2) {
			return false;
		}
		const DWORD* pList = reinterpret_cast<const DWORD*>(pBuffer + position);
		const DWORD count = pList[0];
		if (count == 0 || count > (length - position) / sizeof(DWORD) - 1 || pList[1] != kHiddenMark) {
			return false;
		}
		for (DWORD i = 1; i < count; i++) {
			hidden.insert(pList[1 + i] & ~kHiddenFlag);
		}
		return true;
	}

	// TMS113 void __thiscall CWvsContext::SetSaleInfo(void *this, CInPacket *iPacket)
	void(__thiscall* _CWvsContext__SetSaleInfo)(void* ecx, void* iPacket) = nullptr;
	void __fastcall CWvsContext__SetSaleInfo_Hook(void* ecx, void* edx, void* iPacket) {
		std::unordered_set<DWORD> hidden;
		// The client starts from its original list every time, then applies the rows of the packet
		CommodityRef* pList = Field<CommodityRef*>(ecx, kOriginalCommodityOffset);
		if (pList != nullptr && PeekHiddenList(iPacket, hidden)) {
			const DWORD count = reinterpret_cast<DWORD*>(pList)[-1];
			for (DWORD i = 0; i < count; i++) {
				BYTE* pCommodity = pList[i].pCommodity;
				if (pCommodity != nullptr) {
					Field<BOOL>(pCommodity, kOnSaleOffset) = hidden.count(Field<DWORD>(pCommodity, kSNOffset)) == 0;
				}
			}
		}
		_CWvsContext__SetSaleInfo(ecx, iPacket);
	}
}

namespace CashShop {
	bool HookSaleInfo(Rosemary& r) {
		// The pattern contains the offset of the original list, so it can't match another layout
		ULONG_PTR uSetSaleInfo = r.Scan(AOB_Scan_CWvsContext__SetSaleInfo);
		if (uSetSaleInfo == 0) {
			DEBUG(L"Unable find CWvsContext::SetSaleInfo");
			return false;
		}
		SADDR(&_CWvsContext__SetSaleInfo, uSetSaleInfo); // TMS113(00A4252F)
		return SHOOK(true, &_CWvsContext__SetSaleInfo, CWvsContext__SetSaleInfo_Hook);
	}
}
