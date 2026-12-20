#pragma once

// Damage numbers, separate for the player and for everyone else, TMS113 only
namespace DamageNumber {
	enum Owner {
		kSelf,
		kOthers,
		kOwnerCount
	};

	bool Hook();

	bool IsVisible(Owner owner);
	// Numbers that are already on the screen stay until they are gone
	void SetVisible(Owner owner, bool bVisible);
	// Keeps both values for the next start
	void Save();
}
