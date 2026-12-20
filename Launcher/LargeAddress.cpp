#include "LargeAddress.h"
#include <cstddef>

namespace {
	// Build time in the header of TMS113. The packer of other versions may refuse a changed file
	const DWORD kTimeDateStamp = 0x4BDA85E1;
	const wchar_t* const kBackupSuffix = L".2gb.bak";

	bool ReadAt(HANDLE hFile, LONG offset, void* pData, DWORD size) {
		DWORD done = 0;
		return SetFilePointer(hFile, offset, NULL, FILE_BEGIN) != INVALID_SET_FILE_POINTER
			&& ReadFile(hFile, pData, size, &done, NULL) && done == size;
	}

	bool WriteAt(HANDLE hFile, LONG offset, const void* pData, DWORD size) {
		DWORD done = 0;
		return SetFilePointer(hFile, offset, NULL, FILE_BEGIN) != INVALID_SET_FILE_POINTER
			&& WriteFile(hFile, pData, size, &done, NULL) && done == size;
	}

	// Find the header of a TMS113 client
	bool ReadHeader(HANDLE hFile, LONG& offset, IMAGE_NT_HEADERS32& nt) {
		IMAGE_DOS_HEADER dos;
		if (!ReadAt(hFile, 0, &dos, sizeof(dos)) || dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew <= 0) {
			return false;
		}
		offset = dos.e_lfanew;
		return ReadAt(hFile, offset, &nt, sizeof(nt))
			&& nt.Signature == IMAGE_NT_SIGNATURE
			&& nt.FileHeader.Machine == IMAGE_FILE_MACHINE_I386
			&& nt.FileHeader.TimeDateStamp == kTimeDateStamp;
	}

	bool HasFlag(const IMAGE_NT_HEADERS32& nt) {
		return (nt.FileHeader.Characteristics & IMAGE_FILE_LARGE_ADDRESS_AWARE) != 0;
	}
}

bool LargeAddress::Enable(const std::wstring& wTargetPath) {
	LONG offset = 0;
	IMAGE_NT_HEADERS32 nt;

	// Only read at first: a client that is already running can't be opened for writing
	HANDLE hFile = CreateFileW(wTargetPath.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	if (hFile == INVALID_HANDLE_VALUE) {
		return false;
	}
	bool isKnown = ReadHeader(hFile, offset, nt);
	CloseHandle(hFile);
	if (!isKnown) {
		return false;
	}
	if (HasFlag(nt)) {
		return true;
	}

	// No change without a backup
	if (!CopyFileW(wTargetPath.c_str(), (wTargetPath + kBackupSuffix).c_str(), FALSE)) {
		return false;
	}

	hFile = CreateFileW(wTargetPath.c_str(), GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	if (hFile == INVALID_HANDLE_VALUE) {
		return false;
	}
	bool isEnabled = false;
	if (ReadHeader(hFile, offset, nt)) {
		WORD characteristics = nt.FileHeader.Characteristics | IMAGE_FILE_LARGE_ADDRESS_AWARE;
		LONG position = offset + offsetof(IMAGE_NT_HEADERS32, FileHeader) + offsetof(IMAGE_FILE_HEADER, Characteristics);
		isEnabled = WriteAt(hFile, position, &characteristics, sizeof(characteristics));
	}
	// The client can't be started while the file is open for writing
	CloseHandle(hFile);
	return isEnabled;
}
