#pragma once
#include <string>

// Hook.ini as bytes. The rules for keys and comments are those of Config::Load in Hook
namespace IniFile {
	// The value of a key, or an empty string
	std::string GetValue(const std::string& ini, const std::string& key);
	// Returns ini with every key that only the template has, together with the comment above it.
	// What is already in ini stays as it is
	std::string AddMissing(const std::string& ini, const std::string& iniTemplate);
}
