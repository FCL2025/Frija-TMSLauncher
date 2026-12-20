#include "Updater.h"
#include "IniFile.h"
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <winhttp.h>
#include <chrono>
#include <future>
#include <memory>
#include <thread>
#include <tuple>
#include <vector>
#pragma comment(lib, "Comctl32.lib")
#pragma comment(lib, "Shell32.lib")
#pragma comment(lib, "Advapi32.lib")
#pragma comment(lib, "Version.lib")
#pragma comment(lib, "Winhttp.lib")
// TaskDialogIndirect only exists in this version
#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='x86' publicKeyToken='6595b64144ccf1df' language='*'\"")

namespace {
	const wchar_t* kTitle = L"Frija-TMSLauncher";
	const std::wstring kReleases = L"https://github.com/FCL2025/Frija-TMSLauncher/releases/";
	const std::wstring kLauncher = L"Launcher.exe";
	const std::wstring kHook = L"Hook.dll";
	const std::wstring kIni = L"Hook.ini";
	const std::wstring kPackage = L"package.zip";
	const std::wstring kOld = L".old";
	const wchar_t* kRegistryKey = L"Software\\Frija-TMSLauncher";
	const wchar_t* kSkippedVersion = L"SkippedVersion";

	// The game must not wait longer than this for GitHub
	const std::chrono::seconds kCheckTimeout(3);
	const size_t kMaxPackageSize = 64 * 1024 * 1024;
	const DWORD kMaxIniSize = 64 * 1024;

	std::wstring GetUpdateDir(const std::wstring& dir) {
		return dir + L"\\LauncherUpdate";
	}

	bool Exists(const std::wstring& path) {
		return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
	}

	bool ReadAll(const std::wstring& path, std::string& content) {
		HANDLE hFile = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (hFile == INVALID_HANDLE_VALUE) {
			return false;
		}
		DWORD size = GetFileSize(hFile, nullptr);
		bool ok = size <= kMaxIniSize;
		if (ok) {
			content.resize(size);
			DWORD read = 0;
			ok = size == 0 || (ReadFile(hFile, &content[0], size, &read, nullptr) && read == size);
		}
		CloseHandle(hFile);
		return ok;
	}

	bool WriteAll(const std::wstring& path, const std::string& content) {
		HANDLE hFile = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (hFile == INVALID_HANDLE_VALUE) {
			return false;
		}
		DWORD size = static_cast<DWORD>(content.length());
		DWORD written = 0;
		bool ok = WriteFile(hFile, content.data(), size, &written, nullptr) && written == size;
		return CloseHandle(hFile) && ok;
	}

	// ---------------------------------------------------------------- Version

	struct Version {
		int major = 0;
		int minor = 0;
		int patch = 0;

		bool operator<(const Version& other) const {
			return std::tie(major, minor, patch) < std::tie(other.major, other.minor, other.patch);
		}
		std::wstring ToString() const {
			return L"v" + std::to_wstring(major) + L"." + std::to_wstring(minor) + L"." + std::to_wstring(patch);
		}
	};

	// Only a tag like v1.2.3
	bool ParseVersion(const std::wstring& tag, Version& version) {
		return swscanf_s(tag.c_str(), L"v%d.%d.%d", &version.major, &version.minor, &version.patch) == 3 && version.ToString() == tag;
	}

	// The version in the file properties, which comes from Version.rc
	bool GetFileVersion(const std::wstring& path, Version& version) {
		DWORD size = GetFileVersionInfoSizeW(path.c_str(), nullptr);
		std::vector<BYTE> data(size);
		VS_FIXEDFILEINFO* pInfo = nullptr;
		UINT length = 0;
		if (size == 0 || !GetFileVersionInfoW(path.c_str(), 0, size, data.data()) || !VerQueryValueW(data.data(), L"\\", reinterpret_cast<void**>(&pInfo), &length)) {
			return false;
		}
		version.major = HIWORD(pInfo->dwFileVersionMS);
		version.minor = LOWORD(pInfo->dwFileVersionMS);
		version.patch = HIWORD(pInfo->dwFileVersionLS);
		return true;
	}

	// ---------------------------------------------------------------- GitHub

	struct InternetCloser {
		void operator()(HINTERNET handle) const {
			WinHttpCloseHandle(handle);
		}
	};
	using Internet = std::unique_ptr<void, InternetCloser>;

	struct Response {
		DWORD status = 0;
		std::wstring location;
		std::string body;
	};

	// Without isDownload only the header is read, and a redirection is returned instead of followed
	bool Request(const std::wstring& url, bool isDownload, Response& response) {
		wchar_t host[256] = {};
		URL_COMPONENTS parts = { sizeof(parts) };
		parts.lpszHostName = host;
		parts.dwHostNameLength = _countof(host);
		parts.dwUrlPathLength = static_cast<DWORD>(-1);
		if (!WinHttpCrackUrl(url.c_str(), 0, 0, &parts)) {
			return false;
		}
		Internet session(WinHttpOpen(kTitle, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
		if (!session) {
			return false;
		}
		WinHttpSetTimeouts(session.get(), 10000, 10000, 15000, 15000);
		Internet connection(WinHttpConnect(session.get(), host, parts.nPort, 0));
		if (!connection) {
			return false;
		}
		const DWORD flags = parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0;
		Internet request(WinHttpOpenRequest(connection.get(), isDownload ? L"GET" : L"HEAD", parts.lpszUrlPath, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags));
		if (!request) {
			return false;
		}
		// The default policy follows a redirection, but never from https to http
		if (!isDownload) {
			DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
			WinHttpSetOption(request.get(), WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof(policy));
		}
		if (!WinHttpSendRequest(request.get(), WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) || !WinHttpReceiveResponse(request.get(), nullptr)) {
			return false;
		}
		DWORD size = sizeof(response.status);
		if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &response.status, &size, WINHTTP_NO_HEADER_INDEX)) {
			return false;
		}
		if (!isDownload) {
			wchar_t location[1024] = {};
			size = sizeof(location) - sizeof(wchar_t);
			if (WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX, location, &size, WINHTTP_NO_HEADER_INDEX)) {
				response.location = location;
			}
			return true;
		}
		std::vector<char> buffer(64 * 1024);
		DWORD read = 0;
		do {
			if (!WinHttpReadData(request.get(), buffer.data(), static_cast<DWORD>(buffer.size()), &read) || response.body.length() + read > kMaxPackageSize) {
				return false;
			}
			response.body.append(buffer.data(), read);
		} while (read > 0);
		// A connection that was cut off also ends without an error
		DWORD length = 0;
		size = sizeof(length);
		return !WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &length, &size, WINHTTP_NO_HEADER_INDEX)
			|| length == response.body.length();
	}

	// releases/latest leads to releases/tag/v1.2.3. Unlike the API of GitHub this has no limit per hour
	bool GetLatestVersion(Version& version) {
		Response response;
		if (!Request(kReleases + L"latest", false, response)) {
			return false;
		}
		const std::wstring tag = L"/releases/tag/";
		size_t pos = response.location.find(tag);
		return pos != std::wstring::npos && ParseVersion(response.location.substr(pos + tag.length()), version);
	}

	bool GetLatestVersionInTime(Version& version) {
		// The thread may still run when the launcher ends, so it must not use anything of this function
		auto promise = std::make_shared<std::promise<std::pair<bool, Version>>>();
		auto future = promise->get_future();
		std::thread([promise] {
			Version latest;
			bool ok = GetLatestVersion(latest);
			promise->set_value({ ok, latest });
		}).detach();
		if (future.wait_for(kCheckTimeout) != std::future_status::ready) {
			return false;
		}
		auto result = future.get();
		version = result.second;
		return result.first;
	}

	// ---------------------------------------------------------------- Question

	bool IsSkipped(const Version& version) {
		wchar_t skipped[64] = {};
		DWORD size = sizeof(skipped);
		return RegGetValueW(HKEY_CURRENT_USER, kRegistryKey, kSkippedVersion, RRF_RT_REG_SZ, nullptr, skipped, &size) == ERROR_SUCCESS && version.ToString() == skipped;
	}

	void Skip(const Version& version) {
		const std::wstring text = version.ToString();
		RegSetKeyValueW(HKEY_CURRENT_USER, kRegistryKey, kSkippedVersion, REG_SZ, text.c_str(), static_cast<DWORD>((text.length() + 1) * sizeof(wchar_t)));
	}

	HRESULT CALLBACK OnDialog(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam, LONG_PTR) {
		if (msg == TDN_HYPERLINK_CLICKED) {
			// Through the Explorer, otherwise the browser would run as administrator like the launcher
			ShellExecuteW(hWnd, L"open", L"explorer.exe", reinterpret_cast<LPCWSTR>(lParam), nullptr, SW_SHOWNORMAL);
		}
		return S_OK;
	}

	int ShowDialog(TASKDIALOGCONFIG& config, BOOL* pIsChecked) {
		config.cbSize = sizeof(config);
		config.hInstance = GetModuleHandleW(nullptr);
		config.dwFlags |= TDF_ENABLE_HYPERLINKS | TDF_ALLOW_DIALOG_CANCELLATION;
		config.pszWindowTitle = kTitle;
		config.pfCallback = OnDialog;
		int button = 0;
		return SUCCEEDED(TaskDialogIndirect(&config, &button, nullptr, pIsChecked)) ? button : 0;
	}

	bool AskForUpdate(const Version& current, const Version& latest) {
		const std::wstring instruction = L"有新版本 " + latest.ToString();
		const std::wstring content = L"目前的版本是 " + current.ToString() + L"。<a href=\"" + kReleases + L"tag/" + latest.ToString() + L"\">查看更新內容</a>\n\nHook.ini 的設定會保留。";
		const TASKDIALOG_BUTTON buttons[] = { { IDYES, L"更新並開始遊戲" }, { IDNO, L"這次先不更新" } };
		TASKDIALOGCONFIG config = {};
		config.dwFlags = TDF_USE_COMMAND_LINKS;
		config.pszMainIcon = TD_INFORMATION_ICON;
		config.pszMainInstruction = instruction.c_str();
		config.pszContent = content.c_str();
		config.cButtons = _countof(buttons);
		config.pButtons = buttons;
		config.nDefaultButton = IDYES;
		config.pszVerificationText = L"不要再提醒這個版本";
		BOOL isChecked = FALSE;
		if (ShowDialog(config, &isChecked) == IDYES) {
			return true;
		}
		if (isChecked) {
			Skip(latest);
		}
		return false;
	}

	void ShowFailure(const std::wstring& reason) {
		const std::wstring content = reason + L"\n\n這次會用目前的版本開始遊戲。也可以自己<a href=\"" + kReleases + L"latest\">下載新版</a>。";
		TASKDIALOGCONFIG config = {};
		config.pszMainIcon = TD_WARNING_ICON;
		config.pszMainInstruction = L"更新沒有完成";
		config.pszContent = content.c_str();
		config.dwCommonButtons = TDCBF_OK_BUTTON;
		ShowDialog(config, nullptr);
	}

	// ---------------------------------------------------------------- Installation

	void DeleteUpdateDir(const std::wstring& dir) {
		const std::wstring updateDir = GetUpdateDir(dir);
		for (const std::wstring& name : { kPackage, kLauncher, kHook, kIni }) {
			DeleteFileW((updateDir + L"\\" + name).c_str());
		}
		RemoveDirectoryW(updateDir.c_str());
	}

	// With the tar.exe of Windows 10 1803 and later, which can read zip files and checks them
	bool Extract(const std::wstring& updateDir) {
		wchar_t system[MAX_PATH];
		UINT length = GetSystemDirectoryW(system, MAX_PATH);
		if (length == 0 || length >= MAX_PATH) {
			return false;
		}
		const std::wstring tar = std::wstring(system) + L"\\tar.exe";
		std::wstring commandLine = L"tar.exe -xf " + kPackage + L" " + kLauncher + L" " + kHook + L" " + kIni;
		STARTUPINFOW si = { sizeof(si) };
		PROCESS_INFORMATION pi = {};
		if (!CreateProcessW(tar.c_str(), &commandLine[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, updateDir.c_str(), &si, &pi)) {
			return false;
		}
		DWORD exitCode = 1;
		if (WaitForSingleObject(pi.hProcess, 30000) == WAIT_OBJECT_0) {
			GetExitCodeProcess(pi.hProcess, &exitCode);
		}
		else {
			TerminateProcess(pi.hProcess, 1);
		}
		CloseHandle(pi.hThread);
		CloseHandle(pi.hProcess);
		return exitCode == 0;
	}

	// Windows can rename a file that is in use, by this launcher or by a running game, but not overwrite it
	bool Replace(const std::wstring& dir, const std::wstring& name) {
		const std::wstring path = dir + L"\\" + name;
		const std::wstring old = path + kOld;
		if (!MoveFileExW(path.c_str(), old.c_str(), MOVEFILE_REPLACE_EXISTING)) {
			return false;
		}
		if (!MoveFileExW((GetUpdateDir(dir) + L"\\" + name).c_str(), path.c_str(), 0)) {
			MoveFileExW(old.c_str(), path.c_str(), 0);
			return false;
		}
		return true;
	}

	void Restore(const std::wstring& dir, const std::wstring& name) {
		const std::wstring path = dir + L"\\" + name;
		MoveFileExW((path + kOld).c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
	}

	bool UpdateIni(const std::wstring& dir) {
		const std::wstring path = dir + L"\\" + kIni;
		const std::wstring newPath = GetUpdateDir(dir) + L"\\" + kIni;
		if (!Exists(path)) {
			return MoveFileExW(newPath.c_str(), path.c_str(), 0) != FALSE;
		}
		std::string ini;
		std::string iniTemplate;
		if (!ReadAll(path, ini) || !ReadAll(newPath, iniTemplate)) {
			return false;
		}
		const std::string merged = IniFile::AddMissing(ini, iniTemplate);
		return merged == ini || (WriteAll(newPath, merged) && MoveFileExW(newPath.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING));
	}

	// Returns the reason of a failure, or an empty string
	std::wstring Install(const std::wstring& dir, const Version& latest) {
		const std::wstring updateDir = GetUpdateDir(dir);
		const std::wstring tag = latest.ToString();
		Response response;
		if (!Request(kReleases + L"download/" + tag + L"/Frija-TMSLauncher-" + tag + L".zip", true, response) || response.status != 200) {
			return L"無法從 GitHub 下載新版。";
		}
		if ((!CreateDirectoryW(updateDir.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) || !WriteAll(updateDir + L"\\" + kPackage, response.body)) {
			return L"無法寫入客戶端資料夾。";
		}
		if (!Extract(updateDir)) {
			return L"無法解壓縮下載的檔案。自動更新需要 Windows 10 1803 以上。";
		}
		for (const std::wstring& name : { kLauncher, kHook }) {
			Version version;
			if (!GetFileVersion(updateDir + L"\\" + name, version) || version.ToString() != tag) {
				return L"下載的 " + name + L" 不是 " + tag + L"，或被防毒軟體隔離。";
			}
		}
		if (!UpdateIni(dir)) {
			return L"無法更新 Hook.ini。";
		}
		if (!Replace(dir, kHook)) {
			return L"無法更換 Hook.dll。請關閉所有遊戲視窗再試一次。";
		}
		if (!Replace(dir, kLauncher)) {
			Restore(dir, kHook);
			return L"無法更換 Launcher.exe。";
		}
		return L"";
	}

	bool Start(const std::wstring& dir) {
		const std::wstring path = dir + L"\\" + kLauncher;
		STARTUPINFOW si = { sizeof(si) };
		PROCESS_INFORMATION pi = {};
		if (!CreateProcessW(path.c_str(), nullptr, nullptr, nullptr, FALSE, 0, nullptr, dir.c_str(), &si, &pi)) {
			return false;
		}
		CloseHandle(pi.hThread);
		CloseHandle(pi.hProcess);
		return true;
	}
}

void Updater::CleanUp(const std::wstring& dir) {
	// The update was interrupted between the two steps of Replace
	if (!Exists(dir + L"\\" + kHook) && Exists(dir + L"\\" + kHook + kOld)) {
		Restore(dir, kHook);
	}
	DeleteFileW((dir + L"\\" + kHook + kOld).c_str());
	DeleteFileW((dir + L"\\" + kLauncher + kOld).c_str());
	if (Exists(GetUpdateDir(dir))) {
		DeleteUpdateDir(dir);
	}
}

bool Updater::Run(const std::wstring& dir) {
	std::string ini;
	if (ReadAll(dir + L"\\" + kIni, ini) && _stricmp(IniFile::GetValue(ini, "AutoUpdate").c_str(), "false") == 0) {
		return false;
	}
	// The older one counts, in case that only one of them was replaced
	Version current;
	Version hook;
	Version latest;
	if (!GetFileVersion(dir + L"\\" + kLauncher, current) || !GetFileVersion(dir + L"\\" + kHook, hook)) {
		return false;
	}
	if (hook < current) {
		current = hook;
	}
	if (!GetLatestVersionInTime(latest) || !(current < latest) || IsSkipped(latest) || !AskForUpdate(current, latest)) {
		return false;
	}
	std::wstring error = Install(dir, latest);
	DeleteUpdateDir(dir);
	if (error.empty() && !Start(dir)) {
		Restore(dir, kLauncher);
		Restore(dir, kHook);
		error = L"無法啟動新版的 Launcher.exe。";
	}
	if (!error.empty()) {
		ShowFailure(error);
		return false;
	}
	return true;
}
