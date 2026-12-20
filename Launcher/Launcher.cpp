#include "Injector.h"
#include "LargeAddress.h"
#include "Updater.h"
#include <shlwapi.h>
#pragma comment(lib, "Shlwapi.lib")

// The Debug build (F5 in Visual Studio) starts the client in GAME_DIR with the Hook.dll that was just built.
// The Release build runs from the client directory
#ifdef _DEBUG
#define IS_DEV true
#else
#define IS_DEV false
#endif
#define GAME_DIR L"F:\\v113"
#define GAME_NAME L"MapleStory.exe"
#define DLL_NAME L"Hook.dll"

bool PathExists(const std::wstring& path) {
	return PathFileExists(path.c_str()) == TRUE;
}

std::wstring GetExecutablePath() {
	WCHAR path[MAX_PATH];
	GetModuleFileNameW(NULL, path, MAX_PATH);
	return std::wstring(path);
}

std::wstring GetExecutableDir() {
	std::wstring executablePath = GetExecutablePath();
	size_t pos = executablePath.find_last_of(L"\\/");
	return (std::wstring::npos == pos) ? L"" : executablePath.substr(0, pos);
}

int main() {
	std::wstring exeDir;
	std::wstring wDllPath;
	std::wstring wTargetPath;
	exeDir = GetExecutableDir();
	wDllPath = exeDir + L"\\" + DLL_NAME;
#if IS_DEV
	wTargetPath = std::wstring(GAME_DIR) + L"\\" + GAME_NAME;
	if (!PathExists(wTargetPath)) {
		std::wstring msg = L"Can't find " + wTargetPath + L"\nCheck GAME_DIR in Launcher.cpp";
		MessageBox(NULL, msg.c_str(), L"Launcher", MB_OK | MB_ICONERROR);
		return 1;
	}
#else
	wTargetPath = exeDir + L"\\" + GAME_NAME;
	if (!PathExists(wTargetPath)) {
		MessageBox(NULL, L"Please run in MapleStory directory", L"Launcher", MB_OK | MB_ICONINFORMATION);
		return 1;
	}
	Updater::CleanUp(exeDir);
#endif
	if (!PathExists(wDllPath)) {
		std::wstring msg = L"Can't find file " + std::wstring(DLL_NAME);
		MessageBox(NULL, msg.c_str(), L"Launcher", MB_OK | MB_ICONERROR);
		return 1;
	}
#if !IS_DEV
	if (Updater::Run(exeDir)) {
		return 0;
	}
#endif
	// The client also runs with 2GB, so a failure doesn't stop the start
	LargeAddress::Enable(wTargetPath);
	Injector injector(wTargetPath, wDllPath);
	if (!injector.Run()) {
		// 2: file not found, 5: access denied, 225: blocked by the antivirus
		std::wstring msg = L"Unable to inject dll into target\nWindows error code: " + std::to_wstring(GetLastError());
		MessageBox(NULL, msg.c_str(), L"Launcher", MB_OK | MB_ICONERROR);
		return 1;
	}
	return 0;
}