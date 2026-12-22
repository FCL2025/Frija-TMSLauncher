#pragma once

// Equipment, channel, cash shop and the like can be used right after an attack or a hit, TMS113 only
namespace ActionLock {
	// Only checks the client, nothing is changed until Enable. The server decides
	bool Hook();
	bool Enable(bool bEnable);
}
