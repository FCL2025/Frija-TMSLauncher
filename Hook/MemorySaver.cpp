#include "pch.h"
#include "MemorySaver.h"
#include "ResMan.h"

namespace {
#pragma region Files
	// NameSpace.dll of TMS113, as offsets because it could be loaded at another address
	const DWORD kTimeStamp = 0x4BB30A26;
	const DWORD kMapCall = 0xE5EB; // Opens a WZ file and maps all of it. The other call computes a checksum and needs the mapping
	const DWORD kMapFile = 0xCFCB;
	const DWORD kReadSlot = 0x18948; // Virtual tables of an archive
	const DWORD kRead = 0xBD75;
	const DWORD kLengthSlot = 0x18A18;
	const DWORD kLength = 0xACEC;

	struct File { // ZFileStream
		DWORD unknown[4];
		HANDLE hFile;
	};
	struct Source { // What an archive reads from. Its parts share it
		DWORD unknown[2];
		DWORD dwFlags;
		DWORD unknown2;
		File* pFile; // The address of the data if the file is mapped
	};
	const DWORD kReadable = 0x20;
	const DWORD kMapped = 0x40;

	// A WZ file is read in tiny pieces of 1 to 4 bytes, and the client would call Windows twice for each of them
	const DWORD kBlockSize = 64 * 1024;
	const int kMaxBlocks = 16;
	const int kMaxFiles = 128;
	struct Block {
		HANDLE hFile;
		DWORD dwIndex;
		DWORD dwSize; // Smaller at the end of the file
		DWORD dwLastUse;
	};
	static Block blocks[kMaxBlocks] = {};
	static BYTE* pBlockData = nullptr;
	static DWORD dwUse = 0;
	static HANDLE files[kMaxFiles] = {};
	static int nFiles = 0;
	static SRWLOCK lock = SRWLOCK_INIT;

	bool IsUnmapped(HANDLE hFile) {
		for (int i = 0; i < nFiles; i++) {
			if (files[i] == hFile) {
				return true;
			}
		}
		return false;
	}

	void AddFile(HANDLE hFile) {
		AcquireSRWLockExclusive(&lock);
		for (Block& block : blocks) {
			if (block.hFile == hFile) {
				block = {}; // A closed file had the same handle
			}
		}
		if (!IsUnmapped(hFile) && nFiles < kMaxFiles) {
			files[nFiles++] = hFile;
		}
		ReleaseSRWLockExclusive(&lock);
	}

	// Doesn't depend on the position of the file, which all archives share. False only for an error
	bool ReadAt(HANDLE hFile, DWORD dwPosition, void* pBuffer, DWORD dwLength, DWORD& dwRead) {
		OVERLAPPED overlapped = {};
		overlapped.Offset = dwPosition;
		dwRead = 0;
		return ReadFile(hFile, pBuffer, dwLength, &dwRead, &overlapped) || GetLastError() == ERROR_HANDLE_EOF;
	}

	const BYTE* GetBlock(HANDLE hFile, DWORD dwIndex, DWORD& dwSize) {
		Block* pOldest = &blocks[0];
		for (Block& block : blocks) {
			if (block.hFile == hFile && block.dwIndex == dwIndex) {
				block.dwLastUse = ++dwUse;
				dwSize = block.dwSize;
				return pBlockData + (&block - blocks) * kBlockSize;
			}
			if (block.hFile == nullptr || pOldest->hFile != nullptr && dwUse - block.dwLastUse > dwUse - pOldest->dwLastUse) {
				pOldest = &block;
			}
		}
		BYTE* pData = pBlockData + (pOldest - blocks) * kBlockSize;
		*pOldest = {};
		if (!ReadAt(hFile, dwIndex * kBlockSize, pData, kBlockSize, dwSize)) {
			return nullptr;
		}
		*pOldest = { hFile, dwIndex, dwSize, ++dwUse };
		return pData;
	}

	bool ReadBlocks(HANDLE hFile, DWORD dwPosition, BYTE* pBuffer, DWORD dwLength, DWORD& dwRead) {
		dwRead = 0;
		while (dwRead < dwLength) {
			const DWORD dwOffset = (dwPosition + dwRead) % kBlockSize;
			DWORD dwSize;
			const BYTE* pData = GetBlock(hFile, (dwPosition + dwRead) / kBlockSize, dwSize);
			if (pData == nullptr) {
				return false;
			}
			if (dwOffset >= dwSize) {
				break; // End of the file
			}
			const DWORD dwCopy = min(dwLength - dwRead, dwSize - dwOffset);
			memcpy(pBuffer + dwRead, pData + dwOffset, dwCopy);
			dwRead += dwCopy;
		}
		return true;
	}

	// TMS113 void *__thiscall ZFileStream::Map(ZFileStream *this, SIZE_T uSize, const char *sName, int nMode, __int64 nOffset, __int64 nMaxSize)
	static void* (__thiscall* _MapFile)(File* pFile, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD) = nullptr;

	// Character2.wz to Character99.wz. A sound can't be read this way: the client would write each one to a temporary file first
	bool IsLargeFile(HANDLE hFile) {
		wchar_t sPath[MAX_PATH];
		const DWORD dwLength = GetFinalPathNameByHandleW(hFile, sPath, MAX_PATH, FILE_NAME_NORMALIZED);
		if (dwLength == 0 || dwLength >= MAX_PATH) {
			return false;
		}
		const wchar_t* pName = wcsrchr(sPath, L'\\');
		const wchar_t sPrefix[] = L"Character";
		const size_t uPrefix = _countof(sPrefix) - 1;
		return pName != nullptr && _wcsnicmp(pName + 1, sPrefix, uPrefix) == 0 && iswdigit(pName[1 + uPrefix]);
	}

	void* __fastcall MapFile_Hook(File* pFile, void* edx, DWORD a1, DWORD a2, DWORD a3, DWORD a4, DWORD a5, DWORD a6, DWORD a7) {
		// The client already reads a file from the disk if the address space has no room for it. nullptr is the result in that case
		void* pData = IsLargeFile(pFile->hFile) ? nullptr : _MapFile(pFile, a1, a2, a3, a4, a5, a6, a7);
		if (pData == nullptr) {
			AddFile(pFile->hFile);
			DEBUG(L"A WZ file is read from the disk");
		}
		return pData;
	}

	// TMS113 int __stdcall Read(Source *pSource, DWORD *pPosition, DWORD dwEnd, void *pBuffer, DWORD dwLength, DWORD *pRead)
	// for an archive that isn't mapped. The client ignores the end of a part
	static HRESULT(__stdcall* _Read)(Source* pSource, DWORD* pPosition, DWORD dwEnd, void* pBuffer, DWORD dwLength, DWORD* pRead) = nullptr;
	HRESULT __stdcall Read_Hook(Source* pSource, DWORD* pPosition, DWORD dwEnd, void* pBuffer, DWORD dwLength, DWORD* pRead) {
		const HANDLE hFile = pSource->pFile->hFile;
		AcquireSRWLockExclusive(&lock);
		if (!IsUnmapped(hFile)) {
			ReleaseSRWLockExclusive(&lock);
			return _Read(pSource, pPosition, dwEnd, pBuffer, dwLength, pRead);
		}
		const DWORD dwPosition = *pPosition;
		if (dwEnd != 0) { // 0 for the whole file
			dwLength = dwPosition < dwEnd ? min(dwLength, dwEnd - dwPosition) : 0;
		}
		DWORD dwRead;
		const bool ok = dwLength >= kBlockSize ? ReadAt(hFile, dwPosition, pBuffer, dwLength, dwRead) :
			ReadBlocks(hFile, dwPosition, (BYTE*)pBuffer, dwLength, dwRead);
		const HRESULT hr = ok ? S_OK : HRESULT_FROM_WIN32(GetLastError());
		ReleaseSRWLockExclusive(&lock);
		if (ok) {
			*pPosition += dwRead;
			if (pRead != nullptr) {
				*pRead = dwRead;
			}
		}
		return hr;
	}

	// TMS113 int __stdcall IWzSeekableArchive::get_length(void *this, DWORD *pLength)
	// For a part of a file that isn't mapped the client returns the length of the whole file
	static HRESULT(__stdcall* _get_length)(BYTE* pArchive, DWORD* pLength) = nullptr;
	HRESULT __stdcall get_length_Hook(BYTE* pArchive, DWORD* pLength) {
		const Source* pSource = *(const Source**)(pArchive + 0x1C);
		const DWORD dwBegin = *(const DWORD*)(pArchive + 0x44);
		const DWORD dwEnd = *(const DWORD*)(pArchive + 0x48);
		if (pLength != nullptr && dwEnd != 0 && (pSource->dwFlags & (kReadable | kMapped)) == kReadable) {
			*pLength = dwEnd - dwBegin;
			return S_OK;
		}
		return _get_length(pArchive, pLength);
	}

	bool WriteDword(BYTE* pAddress, DWORD dwValue) {
		DWORD dwProtect;
		if (!VirtualProtect(pAddress, sizeof(DWORD), PAGE_EXECUTE_READWRITE, &dwProtect)) {
			return false;
		}
		*(DWORD*)pAddress = dwValue;
		VirtualProtect(pAddress, sizeof(DWORD), dwProtect, &dwProtect);
		FlushInstructionCache(GetCurrentProcess(), pAddress, sizeof(DWORD));
		return true;
	}

	// The client loads it later. It stays loaded, so that is the same one.
	// It allocates memory with a function of the client while it is loaded, so the client must be initialized
	BYTE* LoadNameSpace() {
		wchar_t sPath[MAX_PATH];
		const DWORD dwLength = GetModuleFileNameW(nullptr, sPath, MAX_PATH);
		wchar_t* pName = dwLength != 0 && dwLength < MAX_PATH ? wcsrchr(sPath, L'\\') : nullptr;
		if (pName == nullptr) {
			return nullptr;
		}
		pName[1] = 0;
		return wcscat_s(sPath, L"NameSpace.dll") == 0 ? (BYTE*)LoadLibraryW(sPath) : nullptr;
	}

	bool CheckNameSpace(BYTE* pBase) {
		const IMAGE_NT_HEADERS* pHeaders = (const IMAGE_NT_HEADERS*)(pBase + ((const IMAGE_DOS_HEADER*)pBase)->e_lfanew);
		return pHeaders->FileHeader.TimeDateStamp == kTimeStamp &&
			pBase[kMapCall] == 0xE8 && *(const DWORD*)(pBase + kMapCall + 1) == kMapFile - (kMapCall + 5) &&
			*(const DWORD*)(pBase + kReadSlot) == (DWORD)(pBase + kRead) &&
			*(const DWORD*)(pBase + kLengthSlot) == (DWORD)(pBase + kLength);
	}
#pragma endregion

#pragma region Release
	const DWORD kCheckInterval = 10 * 1000;
	const DWORD kReleaseInterval = 60 * 1000;
	const DWORD kKeepTime = 3 * 60 * 1000; // The client uses the same time when the map changes
	const DWORD kLowKeepTime = 30 * 1000;
	const DWORD kReleaseAllInterval = 5 * 60 * 1000;
	const ULONGLONG kLowMemory = 400ull << 20;

	// CField::Init releases resources that weren't used for 3 minutes. The client has turned off the automatic release
	const DWORD kFieldInitFlush = 0x0053856B;
	const BYTE kFlushCode[] = { 0x68, 0x20, 0xBF, 0x02, 0x00, 0x53, 0xFF, 0x50, 0x24 };
	const DWORD kSweepCache = 0x0041234F;
	const BYTE kSweepCacheCode[] = { 0xB8, 0x3C, 0x0E, 0xAA, 0x00, 0xE8 };

	void ReleaseUnused() {
		static DWORD dwLastCheck = GetTickCount();
		static DWORD dwLastRelease = dwLastCheck;
		static DWORD dwLastReleaseAll = dwLastCheck - kReleaseAllInterval;
		const DWORD dwTick = GetTickCount();
		if (dwTick - dwLastCheck < kCheckInterval) {
			return;
		}
		dwLastCheck = dwTick;
		MEMORYSTATUSEX status = { sizeof(status) };
		const bool bLow = GlobalMemoryStatusEx(&status) && status.ullAvailVirtual < kLowMemory;
		DWORD dwKeepTime = kKeepTime;
		if (bLow && dwTick - dwLastReleaseAll >= kReleaseAllInterval) {
			dwKeepTime = 0; // Not each time: if it doesn't help, everything would be loaded again and again
			dwLastReleaseAll = dwTick;
		}
		else if (dwTick - dwLastRelease < kReleaseInterval) {
			return;
		}
		else if (bLow) {
			dwKeepTime = kLowKeepTime;
		}
		dwLastRelease = dwTick;
		ResMan::FlushCache(dwKeepTime);
		if (bLow) {
			DEBUG(L"Low memory, free MB = " + std::to_wstring(status.ullAvailVirtual >> 20));
		}
	}

	// TMS113 void __thiscall CActionMan::SweepCache(CActionMan *this)
	// Called at the end of every CWvsApp::CallUpdate. Releases the images of characters and monsters itself
	static void(__thiscall* _CActionMan__SweepCache)(void* ecx) = nullptr;
	void __fastcall CActionMan__SweepCache_Hook(void* ecx, void* edx) {
		_CActionMan__SweepCache(ecx);
		ReleaseUnused();
	}
#pragma endregion
}

namespace MemorySaver {
	bool HookFiles() {
		BYTE* pBase = LoadNameSpace();
		if (pBase == nullptr || !CheckNameSpace(pBase)) {
			DEBUG(L"Unable to match NameSpace.dll");
			return false;
		}
		pBlockData = (BYTE*)VirtualAlloc(nullptr, kMaxBlocks * kBlockSize, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
		if (pBlockData == nullptr) {
			return false;
		}
		SADDR(&_MapFile, (ULONG_PTR)(pBase + kMapFile));
		SADDR(&_Read, (ULONG_PTR)(pBase + kRead));
		SADDR(&_get_length, (ULONG_PTR)(pBase + kLength));
		// The files last, so that none is left unmapped without the other two
		return WriteDword(pBase + kReadSlot, (DWORD)Read_Hook) &&
			WriteDword(pBase + kLengthSlot, (DWORD)get_length_Hook) &&
			WriteDword(pBase + kMapCall + 1, (DWORD)MapFile_Hook - (DWORD)(pBase + kMapCall + 5));
	}

	bool HookRelease() {
		if (memcmp((const void*)kFieldInitFlush, kFlushCode, sizeof(kFlushCode)) != 0 ||
			memcmp((const void*)kSweepCache, kSweepCacheCode, sizeof(kSweepCacheCode)) != 0) {
			DEBUG(L"Unable to match the cache of the client");
			return false;
		}
		SADDR(&_CActionMan__SweepCache, kSweepCache);
		return SHOOK(true, &_CActionMan__SweepCache, CActionMan__SweepCache_Hook);
	}
}
