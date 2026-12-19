#include "pch.h"
#include "Logo.h"

#include "Resources/AOBList.h"

namespace {
	// CLogo::Update+0x2E: call CLogo::LogoEnd
	const ULONG_PTR kLogoEndCallOffset = 0x2E;
}

namespace Logo {
	bool Skip(Rosemary& r) {
		ULONG_PTR uUpdate = r.Scan(AOB_Scan_CLogo__Update);
		if (uUpdate == 0) {
			DEBUG(L"Unable find CLogo::Update");
			return false;
		}
		ULONG_PTR uLogoEnd = GetFuncAddress(uUpdate + kLogoEndCallOffset);
		if (uLogoEnd == 0) {
			DEBUG(L"Unable find CLogo::LogoEnd");
			return false;
		}
		// CLogo::LogoEnd creates the login stage. Both functions are __thiscall without arguments,
		// so the first update can jump to it and the client ends the logo by itself
		return r.JMP(uUpdate, uLogoEnd);
	}
}
