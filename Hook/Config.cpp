#include "pch.h"

#include "Resources/Config.h"

namespace {
	const wchar_t* kIniName = L"Hook.ini";
	const DWORD kMaxIniSize = 64 * 1024;

	std::wstring GetIniPath(HMODULE hModule) {
		wchar_t path[MAX_PATH];
		DWORD length = GetModuleFileNameW(hModule, path, MAX_PATH);
		if (length == 0 || length == MAX_PATH) {
			return L"";
		}
		std::wstring wsPath(path, length);
		return wsPath.substr(0, wsPath.find_last_of(L"\\/") + 1) + kIniName;
	}

	bool ReadIni(const std::wstring& path, std::string& content) {
		HANDLE hFile = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (hFile == INVALID_HANDLE_VALUE) {
			return false;
		}
		bool ok = false;
		DWORD size = GetFileSize(hFile, nullptr);
		if (size != INVALID_FILE_SIZE && size > 0 && size <= kMaxIniSize) {
			content.resize(size);
			DWORD read = 0;
			ok = ReadFile(hFile, &content[0], size, &read, nullptr) && read == size;
		}
		CloseHandle(hFile);
		return ok;
	}

	std::string Trim(const std::string& str) {
		const char* blank = " \t\r\n";
		size_t begin = str.find_first_not_of(blank);
		if (begin == std::string::npos) {
			return "";
		}
		return str.substr(begin, str.find_last_not_of(blank) - begin + 1);
	}

	// The client uses the ANSI window API, but the ini file is usually saved as UTF-8
	std::string Utf8ToAnsi(const std::string& str) {
		int wideLength = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, str.c_str(), -1, nullptr, 0);
		if (wideLength <= 0) {
			return str; // Not UTF-8, the file was saved as ANSI
		}
		std::vector<wchar_t> wide(wideLength);
		MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, str.c_str(), -1, wide.data(), wideLength);
		int ansiLength = WideCharToMultiByte(CP_ACP, 0, wide.data(), -1, nullptr, 0, nullptr, nullptr);
		if (ansiLength <= 0) {
			return str;
		}
		std::vector<char> ansi(ansiLength);
		WideCharToMultiByte(CP_ACP, 0, wide.data(), -1, ansi.data(), ansiLength, nullptr, nullptr);
		return std::string(ansi.data());
	}

	bool ParsePort(const std::string& str, unsigned short& port) {
		if (str.empty() || str.length() > 5 || str.find_first_not_of("0123456789") != std::string::npos) {
			return false;
		}
		unsigned long value = strtoul(str.c_str(), nullptr, 10);
		if (value == 0 || value > 65535) {
			return false;
		}
		port = static_cast<unsigned short>(value);
		return true;
	}

	bool ParseBool(const std::string& str, bool& value) {
		const bool isTrue = _stricmp(str.c_str(), "true") == 0;
		if (!isTrue && _stricmp(str.c_str(), "false") != 0) {
			return false;
		}
		value = isTrue;
		return true;
	}
}

namespace Config {
	// Default values, used when Hook.ini or the key is missing
	std::string ServerAddr = "127.0.0.1";
	unsigned short LoginServerPort = 8484;
	std::string WindowTitle = "Frija-v113";
	bool IsDoubleJump = true;
	bool IsNoMeleeSwing = false;
	bool IsNoActionLock = false;
	bool IsPrimaryStatOnly = false;

	bool Load(HMODULE hModule) {
		// The client directory first: the Debug build loads Hook.dll from another one, with its own copy of the file
		std::string content;
		std::wstring path = GetIniPath(nullptr);
		if (!ReadIni(path, content)) {
			path = GetIniPath(hModule);
			if (!ReadIni(path, content)) {
				DEBUG(L"Unable to read Hook.ini, use default config");
				return false;
			}
		}
		DEBUG(L"Use " + path);
		if (content.compare(0, 3, "\xEF\xBB\xBF") == 0) {
			content.erase(0, 3); // UTF-8 BOM
		}
		size_t pos = 0;
		while (pos < content.length()) {
			size_t end = content.find('\n', pos);
			if (end == std::string::npos) {
				end = content.length();
			}
			std::string line = Trim(content.substr(pos, end - pos));
			pos = end + 1;

			size_t equal = line.find('=');
			if (line.empty() || line[0] == ';' || line[0] == '#' || line[0] == '[' || equal == std::string::npos) {
				continue;
			}
			std::string key = Trim(line.substr(0, equal));
			std::string value = Trim(line.substr(equal + 1));
			if (value.empty()) {
				continue;
			}
			if (_stricmp(key.c_str(), "ServerAddr") == 0) {
				ServerAddr = value;
			}
			else if (_stricmp(key.c_str(), "LoginServerPort") == 0) {
				if (!ParsePort(value, LoginServerPort)) {
					DEBUG(L"Invalid LoginServerPort in Hook.ini");
				}
			}
			else if (_stricmp(key.c_str(), "WindowTitle") == 0) {
				WindowTitle = Utf8ToAnsi(value);
			}
			else if (_stricmp(key.c_str(), "DoubleJump") == 0) {
				if (!ParseBool(value, IsDoubleJump)) {
					DEBUG(L"Invalid DoubleJump in Hook.ini");
				}
			}
			else if (_stricmp(key.c_str(), "NoMeleeSwing") == 0) {
				if (!ParseBool(value, IsNoMeleeSwing)) {
					DEBUG(L"Invalid NoMeleeSwing in Hook.ini");
				}
			}
			else if (_stricmp(key.c_str(), "NoActionLock") == 0) {
				if (!ParseBool(value, IsNoActionLock)) {
					DEBUG(L"Invalid NoActionLock in Hook.ini");
				}
			}
			else if (_stricmp(key.c_str(), "PrimaryStatOnly") == 0) {
				if (!ParseBool(value, IsPrimaryStatOnly)) {
					DEBUG(L"Invalid PrimaryStatOnly in Hook.ini");
				}
			}
		}
		return true;
	}
}
