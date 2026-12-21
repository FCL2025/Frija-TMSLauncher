#pragma once

// Keeps the client from running out of addresses, TMS113 only
namespace MemorySaver {
	// Read Character2.wz and the following ones from the disk instead of mapping the whole files into memory.
	// Before the client opens its WZ files
	bool HookFiles();
	// Release resources that weren't used for a while, also without changing the map. After HookEx::Mount
	bool HookRelease();
}
