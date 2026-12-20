#pragma once
#include <string>

// Updates Launcher.exe, Hook.dll and Hook.ini to the latest release on GitHub
namespace Updater {
	// Repairs an interrupted update and deletes what the last one left behind. Must be called first
	void CleanUp(const std::wstring& dir);
	// Asks the player if there is a new version. Returns true if the new launcher was started,
	// this one has to end then. Every failure leads to a normal start with the old version
	bool Run(const std::wstring& dir);
}
