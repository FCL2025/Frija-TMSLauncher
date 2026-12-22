#pragma once

// Characters can wear the cash equipment of the other gender, TMS113 only
namespace CashGender {
	// The calls are redirected at startup and give the original answers until Enable. The server decides
	bool Hook();
	void Enable(bool bEnable);
}
