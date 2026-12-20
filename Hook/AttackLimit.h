#pragma once

// The client never counts more than 1999 total attack and defense of the player and attack of monsters, weapon or magic,
// TMS113 only
namespace AttackLimit {
	bool Remove();
}
