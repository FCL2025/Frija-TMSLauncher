#pragma once

namespace DamageCap {
	// Use the max damage that the server announces, which can be higher than a 32-bit value. TMS113 only
	// cap is for servers that don't announce it, 0 keeps the original value
	bool Hook(const double cap);
	// The damage behind a value of the client
	__int64 Decode(DWORD dwCode);
}
