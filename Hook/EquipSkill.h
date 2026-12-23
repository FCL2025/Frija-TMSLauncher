#pragma once

// Skills that the worn equipment gives appear in the skill window for every job, TMS113 only
namespace EquipSkill {
	// EQUIP_SKILLS of the Frija-v113 server: the number of skills as a WORD and the id of each
	const WORD kOpcode = 0x7D05;
	const size_t kSize = sizeof(WORD);
	void OnPacket(const BYTE* pData, size_t size);
	bool Hook();
}
