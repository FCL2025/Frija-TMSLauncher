#pragma once

// The client never counts more than 1999 total attack and defense of the player and of monsters, weapon or magic,
// and a monster never hits for more than 199,999, TMS113 only
namespace AttackLimit {
	bool Remove();
}
