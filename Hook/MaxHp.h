#pragma once

// The client keeps the HP and max HP of the player in 16 bits and never counts more than 30000. With this they go up to
// 999,999, if the server sends them, TMS113 only
namespace MaxHp {
	bool Raise();
}
