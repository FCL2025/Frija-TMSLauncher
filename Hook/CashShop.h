#pragma once

namespace CashShop {
	// CS_ITEM_ROWS of the Frija-v113 server: the modified items that don't fit into CS_OPEN, sent right before it.
	// One int with the number of rows in the packets before this one, a short with the number of rows, then the rows
	const WORD kOpcode = 0x7D04;
	const size_t kSize = sizeof(DWORD) + sizeof(WORD);
	void OnPacket(const BYTE* pData, size_t size);

	// Put every item on sale except the ones the server hides, and add the rows of CS_ITEM_ROWS
	bool HookSaleInfo(Rosemary& r);
}
