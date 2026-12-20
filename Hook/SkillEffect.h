#pragma once

// Opacity of skill effects, separate for the player and for everyone else, TMS113 only
namespace SkillEffect {
	enum Owner {
		kSelf,
		kOthers,
		kOwnerCount
	};

	bool Hook();

	// 0 is invisible, 100 is the original look
	int GetOpacity(Owner owner);
	// Also changes the effects that are already on the screen
	void SetOpacity(Owner owner, int percent);
	// Keeps both values for the next start
	void Save();
}
