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

	std::vector<DWORD> LoadList(const char* group, const char* name) {
		const std::string key = std::string(kKey) + "\\" + group;
		DWORD dwSize = 0;
		if (RegGetValueA(HKEY_CURRENT_USER, key.c_str(), name, RRF_RT_REG_BINARY, nullptr, nullptr, &dwSize) != ERROR_SUCCESS) {
			return {};
		}
		std::vector<DWORD> values(dwSize / sizeof(DWORD));
		dwSize = (DWORD)(values.size() * sizeof(DWORD));
		if (values.empty() || RegGetValueA(HKEY_CURRENT_USER, key.c_str(), name, RRF_RT_REG_BINARY, nullptr, values.data(), &dwSize) != ERROR_SUCCESS) {
			return {};
		}
		return values;
	}

	bool SaveList(const char* group, const char* name, const std::vector<DWORD>& values) {
		const std::string key = std::string(kKey) + "\\" + group;
		return RegSetKeyValueA(HKEY_CURRENT_USER, key.c_str(), name, REG_BINARY, values.data(), (DWORD)(values.size() * sizeof(DWORD))) == ERROR_SUCCESS;
	}
}
