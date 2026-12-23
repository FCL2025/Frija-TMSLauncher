#pragma once

// The recipes of the Maker skill that the server changed, TMS113 only
namespace ItemMaker {
	// MAKER_RECIPES of the Frija-v113 server: only what differs from Etc/ItemMake.img.
	// Two ints with the number of rows in all packets and in the packets before this one, a short with the number of rows, then the rows
	const WORD kOpcode = 0x7D06;
	const size_t kSize = sizeof(DWORD) * 2 + sizeof(WORD);
	void OnPacket(const BYTE* pData, size_t size);
	bool Hook();
}
