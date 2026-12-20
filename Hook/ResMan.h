#pragma once
#include <set> 
#include "com/com.h"

namespace ResMan {
	bool Extend(Rosemary& r);
	_variant_t GetObjectA(std::wstring wsPath);
	IUnknown* GetUnknown(_variant_t* tagVar);
	IWzPropertyPtr GetWzImage(std::wstring wsPath);
	// False if it is missing, without the exception that the client throws. True if it can't be asked. TMS113 only
	bool Exists(const wchar_t* sPath);
	// nullptr if it is missing, for example without UI2.wz
	IWzCanvasPtr GetCanvas(std::wstring wsPath);
	std::set<std::wstring> GetWzImageEnum(IWzPropertyPtr pProperty);
}