#pragma once

// Test for the 4GB flag that Launcher sets in the client. Only the Debug build uses it
namespace HighAddress {
	// Occupy all free addresses below 2GB, so that everything the client allocates from now on is above.
	// Changes nothing if the process has only 2GB
	bool OccupyLow();
}
