#pragma once

// For the 4GB flag that Launcher sets in the client
namespace HighAddress {
	// Let the client convert texts above 2GB
	bool FixConversions();

	// Test, only in the Debug build.
	// Occupy all free addresses below 2GB, so that everything the client allocates from now on is above.
	// Changes nothing if the process has only 2GB
	bool OccupyLow();
}
