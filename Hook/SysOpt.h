#pragma once

// The new rows of the system option window, TMS113 only
namespace SysOpt {
	// The window and the resolution row
	bool Hook();
	// The two skill effect rows, the window must be hooked
	bool HookSkillEffect();
	// The damage number row, the window must be hooked
	bool HookDamageNumber();
}
