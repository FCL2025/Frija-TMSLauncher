#pragma once

// Bows, crossbows, claws and guns shoot at a monster next to the player instead of swinging, TMS113 only
namespace MeleeSwing {
	// Off until Enable, the server decides
	bool Hook();
	void Enable(bool bEnable);
}
