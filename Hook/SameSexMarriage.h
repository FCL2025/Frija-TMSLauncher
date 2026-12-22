#pragma once

// Characters of the same gender can get engaged, and so can a woman propose, TMS113 only
namespace SameSexMarriage {
	// Only checks the client, nothing is changed until Enable. The server decides
	bool Hook();
	bool Enable(bool bEnable);
}
