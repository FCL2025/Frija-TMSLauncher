#pragma once

// A button in the skill window that keeps a buff or a summon active, TMS113 only
namespace AutoSkill {
	bool Hook();
	// Switched by the server, see ServerOptions
	void Enable(bool bEnable);
}
