// dllmain.cpp : Defines the entry point for the DLL application.
#include "pch.h"
#include "Hook.h"

#include "Resources/Config.h"

BOOL APIENTRY DllMain(HMODULE hModule,
	DWORD  ul_reason_for_call,
	LPVOID lpReserved
) {
	switch (ul_reason_for_call) {
	case DLL_PROCESS_ATTACH:
		DisableThreadLibraryCalls(hModule);
		Config::Load(hModule); // Must be ready before any hook is called
		// Not in another thread: the client's main thread would continue without waiting for it,
		// and all patches are lost if GetStartupInfoA is called before it is hooked
		Hook::Install();
		break;
	case DLL_PROCESS_DETACH:
		if (lpReserved != nullptr) {
			break; // The process is exiting: Windows frees everything, and WSACleanup isn't safe in DllMain
		}
		Hook::Uninstall();
		break;
	}
	return TRUE;
}
