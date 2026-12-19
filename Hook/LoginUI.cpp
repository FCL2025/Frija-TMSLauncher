#include "pch.h"
#include "LoginUI.h"

#include "Resources/AOBList.h"

namespace {
	const ULONG_PTR kCallSize = 3; // call dword ptr [eax+20]
}

namespace LoginUI {
	bool RemoveButtons(Rosemary& r) {
		bool ok = true;
		for (const std::wstring& wAOB : AOB_Scan_CUITitle__OnCreate_Buttons) {
			ULONG_PTR uAddress = r.Scan(wAOB);
			if (uAddress == 0) {
				DEBUG(L"Unable find login button " + wAOB);
				ok = false;
				continue;
			}
			// Only CCtrlButton::CreateCtrl is skipped, so the button is never added to the window.
			// The object itself must still exist, because CUITitle keeps and releases it
			ULONG_PTR uCall = uAddress + AOBScan(wAOB).size() - kCallSize;
			ok = r.WriteCode(uCall, AOB_Code_Pop_CreateCtrl_Args) && ok;
		}
		return ok;
	}
}
