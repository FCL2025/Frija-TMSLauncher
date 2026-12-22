#pragma once

// The client keeps the level of the player in 8 bits and has no experience for level 200, TMS113 only
namespace MaxLevel {
	bool FixExp(); // Level 200 needs experience like the levels above it, instead of a gauge that leaves the status bar
	bool Raise(); // Levels above 255, if the server sends them
}
