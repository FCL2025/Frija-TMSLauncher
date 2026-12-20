#include "IniFile.h"
#include <windows.h>
#include <vector>

namespace {
	const char* kBom = "\xEF\xBB\xBF";

	std::string Trim(const std::string& str) {
		const char* blank = " \t\r\n";
		size_t begin = str.find_first_not_of(blank);
		if (begin == std::string::npos) {
			return "";
		}
		return str.substr(begin, str.find_last_not_of(blank) - begin + 1);
	}

	// Trimmed lines without the BOM
	std::vector<std::string> GetLines(const std::string& ini) {
		std::vector<std::string> lines;
		size_t pos = ini.compare(0, 3, kBom) == 0 ? 3 : 0;
		while (pos < ini.length()) {
			size_t end = ini.find('\n', pos);
			if (end == std::string::npos) {
				end = ini.length();
			}
			lines.push_back(Trim(ini.substr(pos, end - pos)));
			pos = end + 1;
		}
		return lines;
	}

	// The key of a line, or an empty string for a comment or a section
	std::string GetKey(const std::string& line) {
		size_t equal = line.find('=');
		if (equal == std::string::npos || line[0] == ';' || line[0] == '#' || line[0] == '[') {
			return "";
		}
		return Trim(line.substr(0, equal));
	}

	bool HasKey(const std::vector<std::string>& lines, const std::string& key) {
		for (const std::string& line : lines) {
			if (_stricmp(GetKey(line).c_str(), key.c_str()) == 0) {
				return true;
			}
		}
		return false;
	}

	// Returns an empty string if str is not in the code page "from"
	std::string Convert(const std::string& str, UINT from, UINT to) {
		int wideLength = MultiByteToWideChar(from, MB_ERR_INVALID_CHARS, str.c_str(), -1, nullptr, 0);
		if (wideLength <= 0) {
			return "";
		}
		std::vector<wchar_t> wide(wideLength);
		MultiByteToWideChar(from, MB_ERR_INVALID_CHARS, str.c_str(), -1, wide.data(), wideLength);
		int length = WideCharToMultiByte(to, 0, wide.data(), -1, nullptr, 0, nullptr, nullptr);
		if (length <= 0) {
			return "";
		}
		std::vector<char> result(length);
		WideCharToMultiByte(to, 0, wide.data(), -1, result.data(), length, nullptr, nullptr);
		return result.data();
	}
}

std::string IniFile::GetValue(const std::string& ini, const std::string& key) {
	std::string value;
	for (const std::string& line : GetLines(ini)) {
		if (_stricmp(GetKey(line).c_str(), key.c_str()) == 0) {
			std::string found = Trim(line.substr(line.find('=') + 1));
			if (!found.empty()) {
				value = found;
			}
		}
	}
	return value;
}

std::string IniFile::AddMissing(const std::string& ini, const std::string& iniTemplate) {
	const std::vector<std::string> lines = GetLines(ini);
	std::string lastSection;
	for (const std::string& line : lines) {
		if (!line.empty() && line[0] == '[') {
			lastSection = line;
		}
	}

	std::string added;
	std::string section;
	std::string comment;
	for (const std::string& line : GetLines(iniTemplate)) {
		const std::string key = GetKey(line);
		if (!line.empty() && line[0] == '[') {
			section = line;
			comment.clear();
		}
		else if (line.empty()) {
			comment.clear();
		}
		else if (key.empty()) {
			comment += line + "\r\n";
		}
		else {
			if (!HasKey(lines, key)) {
				if (_stricmp(section.c_str(), lastSection.c_str()) != 0) {
					added += "\r\n" + section + "\r\n";
					lastSection = section;
				}
				added += comment + line + "\r\n";
			}
			comment.clear();
		}
	}
	if (added.empty()) {
		return ini;
	}
	// The file was saved with the system code page
	if (!ini.empty() && Convert(ini, CP_UTF8, CP_UTF8).empty()) {
		added = Convert(added, CP_UTF8, CP_ACP);
	}
	const bool isLineOpen = !ini.empty() && ini.back() != '\n';
	return ini + (isLineOpen ? "\r\n" : "") + added;
}
