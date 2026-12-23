#pragma once
#include <set> 
#include "com/com.h"

namespace ResMan {
	bool Extend(Rosemary& r);
	_variant_t GetObjectA(std::wstring wsPath);
	// Forget resources that weren't used for this time in milliseconds. What is still in use stays in memory. TMS113 only
	void FlushCache(DWORD dwAge);
	IUnknown* GetUnknown(_variant_t* tagVar);
	IWzPropertyPtr GetWzImage(std::wstring wsPath);
	// nullptr if it is missing or no property
	IWzPropertyPtr GetProperty(IWzProperty* pParent, const wchar_t* sName);
	// False if it is missing, without the exception that the client throws. True if it can't be asked. TMS113 only
	bool Exists(const wchar_t* sPath);
	// nullptr if it is missing, for example without UI2.wz
	IWzCanvasPtr GetCanvas(std::wstring wsPath);
	std::set<std::wstring> GetWzImageEnum(IWzPropertyPtr pProperty);
}