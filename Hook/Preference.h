#pragma once

// Personal choices of the system option window, kept in a registry key of our own
namespace Preference {
	// oldName is where the value was saved up to 1.0.5, it is read until the new one exists.
	// The result is defaultValue if nothing valid was saved
	DWORD Load(const char* name, const char* oldName, DWORD defaultValue, DWORD maxValue);
	bool Save(const char* name, DWORD value);
}
