#pragma once
#include <windows.h>
#include <string>

namespace LargeAddress {
	// Let the client use 4GB of memory instead of 2GB. Must be called before the client is started.
	// Returns true if the flag is set when it returns
	bool Enable(const std::wstring& wTargetPath);
}
