#include "pch.h"
#include "Preference.h"

namespace {
	// The launcher uses the same key
	const char* const kKey = "Software\\Frija-TMSLauncher";
	// Every MapleStory client on the computer uses this key and newer ones have a soSkillEffect too,
	// so nothing new may be saved here
	const char* const kClientKey = "SOFTWARE\\Wizet\\MapleStory";

	bool Read(HKEY hRoot, const char* key, const char* name, DWORD maxValue, DWORD& result) {
		DWORD dwValue = 0;
		DWORD dwSize = sizeof(dwValue);
		if (RegGetValueA(hRoot, key, name, RRF_RT_REG_DWORD, nullptr, &dwValue, &dwSize) != ERROR_SUCCESS || dwValue > maxValue) {
			return false;
		}
		result = dwValue;
		return true;
	}
}

namespace Preference {
	DWORD Load(const char* name, const char* oldName, DWORD defaultValue, DWORD maxValue) {
		DWORD dwValue = defaultValue;
		if (!Read(HKEY_CURRENT_USER, kKey, name, maxValue, dwValue)) {
			Read(HKEY_LOCAL_MACHINE, kClientKey, oldName, maxValue, dwValue);
		}
		return dwValue;
	}

	bool Save(const char* name, DWORD value) {
		return RegSetKeyValueA(HKEY_CURRENT_USER, kKey, name, REG_DWORD, &value, sizeof(value)) == ERROR_SUCCESS;
	}
}
