#pragma once

// Skill images of newer clients can be read, such as those of Dual Blade, TMS113 only
namespace NewSkill {
	// The five temporary combo steps used in Aran's introduction have no skill descriptions.
	inline bool IsAranTutorialSkill(unsigned int id) {
		return id >= 20000014 && id <= 20000018;
	}

	bool Hook();
}
