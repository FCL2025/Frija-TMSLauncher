#pragma once
#include "com/com.h"

// Skills of newer clients can be used, by the kind that their data gives. TMS113 only
namespace SkillCast {
	bool Hook();
	// Called for every skill that is loaded
	void Add(int nSkillID, IWzProperty* pSkill);
}
