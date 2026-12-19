#include "Injector.h"

// The loader below is x86 code, and the client is a 32-bit program
static_assert(sizeof(void*) == 4, "Launcher must be built as x86");

Injector::Injector(std::wstring wTargetPath, std::wstring wDllPath) {
	target_path = wTargetPath;
	dll_path = wDllPath;
	process_handle = NULL;
	main_thread_handle = NULL;
	is_successed = false;
}

Injector::~Injector() {
	if (main_thread_handle) {
		if (is_successed) {
			ResumeThread(main_thread_handle);
		}
		CloseHandle(main_thread_handle);
	}
	if (process_handle) {
		if (!is_successed) {
			TerminateProcess(process_handle, 0xDEAD);
		}
		CloseHandle(process_handle);
	}
}

bool Injector::Run(std::wstring wCmdLine) {
	STARTUPINFOW si;
	PROCESS_INFORMATION pi;

	memset(&si, 0, sizeof(si));
	memset(&pi, 0, sizeof(pi));
	si.cb = sizeof(si);

	// Run the target in its own directory
	std::wstring wDir;
	size_t pos_last_backslash = target_path.rfind(L'\\');
	if (pos_last_backslash != std::wstring::npos) {
		wDir = target_path.substr(0, pos_last_backslash + 1);
	}

	if (!CreateProcessW(target_path.c_str(), wCmdLine.empty() ? NULL : &wCmdLine[0], NULL, NULL, FALSE, CREATE_SUSPENDED, NULL, wDir.empty() ? NULL : wDir.c_str(), &si, &pi)) {
		return false;
	}

	// Both handles already have full access
	process_handle = pi.hProcess;
	main_thread_handle = pi.hThread;

	// EIP
	CONTEXT ct;
	memset(&ct, 0, sizeof(ct));
	ct.ContextFlags = CONTEXT_ALL;
	if (!GetThreadContext(main_thread_handle, &ct)) {
		return false;
	}

	void* vPath = VirtualAllocEx(process_handle, NULL, 0x1000, MEM_COMMIT, PAGE_READWRITE);
	if (!vPath) {
		return false;
	}

	SIZE_T bw;
	if (!WriteProcessMemory(process_handle, vPath, dll_path.c_str(), (dll_path.length() + 1) * sizeof(wchar_t), &bw)) {
		return false;
	}

	void* vCode = VirtualAllocEx(process_handle, NULL, 0x1000, MEM_COMMIT, PAGE_EXECUTE_READWRITE);
	if (!vCode) {
		return false;
	}

	// push eax; push ebx; push vPath; call LoadLibraryW; pop ebx; pop eax; jmp Eip
	BYTE bLoader[] = { 0x50, 0x53, 0x68, 0xAB, 0xAB, 0xAB, 0xAB, 0xE8, 0x35, 0x02, 0x7C, 0x20, 0x5B, 0x58, 0xE9, 0x2E, 0x02, 0x7C, 0x20 };
	*(DWORD*)&bLoader[0x02 + 0x01] = (DWORD)vPath;
	*(DWORD*)&bLoader[0x07 + 0x01] = (DWORD)LoadLibraryW - ((DWORD)vCode + 0x07) - 0x05;
	*(DWORD*)&bLoader[0x0E + 0x01] = (DWORD)ct.Eip - ((DWORD)vCode + 0x0E) - 0x05;
	if (!WriteProcessMemory(process_handle, vCode, bLoader, sizeof(bLoader), &bw)) {
		return false;
	}

	CONTEXT ctInject = ct;
	ctInject.Eip = (DWORD)vCode;
	if (!SetThreadContext(main_thread_handle, &ctInject)) {
		return false;
	}

	is_successed = true;
	return true;
}
