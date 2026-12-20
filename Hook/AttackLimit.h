#pragma once

// The client never counts more than 1999 total attack and defense of the player and of monsters, weapon or magic,
// nor more than 999 accuracy and avoidability of the player, and a monster never hits for more than 199,999, TMS113 only.
// Without these limits, a magic attack could always be avoided. The chance is limited to 80%, thieves 95%, the same as for weapon attacks
namespace AttackLimit {
	bool Remove();
}
