#include "pch.h"
#include "DamageSkin.h"
#include "ResMan.h"

namespace {
	const wchar_t* const kDamageSkinOriPath[] = { L"NoRed0", L"NoRed1", L"NoCri0", L"NoCri1" };
}

namespace DamageSkin {

	bool ApplyLocally(const unsigned int id) {
		// The client can't handle an exception from here and would be terminated
		try {
			IWzPropertyPtr pBasicEffImg = ResMan::GetWzImage(L"Effect/BasicEff.img");
			if (pBasicEffImg == nullptr) {
				DEBUG(L"Failed to get BasicEff.img");
				return false;
			}
			IWzPropertyPtr pDamageSkinImg = ResMan::GetWzImage(L"Effect/DamageSkin.img");
			if (pDamageSkinImg == nullptr) {
				DEBUG(L"Failed to get DamageSkin.img");
				return false;
			}

			std::wstring newID = std::to_wstring(id);
			if (!ResMan::GetWzImageEnum(pDamageSkinImg).count(newID)) {
				DEBUG(L"Unknown damage skin id " + newID);
				return false;
			}

			for (const wchar_t* oriPath : kDamageSkinOriPath) {
				std::wstring wsNewPath = newID + L"/" + oriPath;
				_variant_t tagVar;
				CHECK_HRESULT(pDamageSkinImg->get_item(wsNewPath.c_str(), &tagVar));
				CHECK_HRESULT(pBasicEffImg->put_item(oriPath, tagVar));
			}

			// Keep both images referenced, or the client may drop the changed one from its cache.
			// Never released, because the client's COM DLLs are unloaded before this one at exit
			pBasicEffImg.Detach();
			pDamageSkinImg.Detach();
			return true;
		}
		catch (const _com_error&) {
			DEBUG(L"Failed to replace the damage skin images");
			return false;
		}
	}
}
