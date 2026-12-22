#pragma once

// Damage skins of Effect/DamageSkin.img, TMS113 only. Every character can have another one
namespace DamageSkin {
	// defaultID is the skin of the player for servers that don't send one, 0 is the look of the client
	bool Hook(const int defaultID);

	// DAMAGE_SKIN of the Frija-v113 server: character id and skin id
	const WORD kOpcode = 0x7D02;
	const size_t kSize = sizeof(DWORD) * 2;
	void OnPacket(const BYTE* pData);

	// Both return false if the client has to draw it: no skin, or one that can't be used.
	// x and y are the arguments of CAnimationDisplayer::Effect_HP and Effect_Miss
	bool ShowNumber(void* pDisplayer, DWORD dwCharacterId, bool bPlayer, int x, int y, __int64 nDamage, bool bCritical);
	bool ShowMiss(void* pDisplayer, DWORD dwCharacterId, bool bPlayer, int x, int y);
}
