#pragma once

// Lets the client read the 64-bit numbers (LONG) in the WZ data of newer clients, TMS113 only
namespace LongValue {
	// Before the client opens its WZ files
	bool Hook();
}
