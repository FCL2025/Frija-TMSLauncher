#include "pch.h"
#include "HighAddress.h"

namespace {
	const ULONG_PTR kLowEnd = 0x80000000;
	const ULONG_PTR kGranularity = 0x10000; // VirtualAlloc only reserves from a multiple of 64KB

	// Reserved addresses need no memory. They are never released
	ULONG_PTR Reserve(ULONG_PTR start, ULONG_PTR end) {
		if (VirtualAlloc((void*)start, end - start, MEM_RESERVE, PAGE_NOACCESS)) {
			return end - start;
		}
		// Windows doesn't give out a part of it, or another thread was faster
		ULONG_PTR total = 0;
		for (ULONG_PTR address = start; address < end; address += kGranularity) {
			ULONG_PTR size = min(kGranularity, end - address);
			if (VirtualAlloc((void*)address, size, MEM_RESERVE, PAGE_NOACCESS)) {
				total += size;
			}
		}
		return total;
	}

	// The client and its DLLs don't know the size of the buffer and pass 0x3FFFFFFF. Windows refuses the conversion if
	// the end of such a buffer is above 4GB. The client doesn't check that: the buffer keeps its old text, cut to the
	// new length, and a wrong or missing resource is read
	int LimitSize(const void* pBuffer, int nSize, size_t uCharSize) {
		const ULONG_PTR uMax = (MAXDWORD - (ULONG_PTR)pBuffer) / uCharSize;
		return nSize > 0 && (ULONG_PTR)nSize > uMax ? (int)uMax : nSize;
	}

	static auto _MultiByteToWideChar = decltype(&MultiByteToWideChar)(GetProcAddress(GetModuleHandleW(L"KERNEL32"), "MultiByteToWideChar"));
	int WINAPI MultiByteToWideChar_Hook(UINT CodePage, DWORD dwFlags, LPCCH lpMultiByteStr, int cbMultiByte, LPWSTR lpWideCharStr, int cchWideChar) {
		return _MultiByteToWideChar(CodePage, dwFlags, lpMultiByteStr, cbMultiByte, lpWideCharStr, LimitSize(lpWideCharStr, cchWideChar, sizeof(WCHAR)));
	}

	static auto _WideCharToMultiByte = decltype(&WideCharToMultiByte)(GetProcAddress(GetModuleHandleW(L"KERNEL32"), "WideCharToMultiByte"));
	int WINAPI WideCharToMultiByte_Hook(UINT CodePage, DWORD dwFlags, LPCWCH lpWideCharStr, int cchWideChar, LPSTR lpMultiByteStr, int cbMultiByte, LPCCH lpDefaultChar, LPBOOL lpUsedDefaultChar) {
		return _WideCharToMultiByte(CodePage, dwFlags, lpWideCharStr, cchWideChar, lpMultiByteStr, LimitSize(lpMultiByteStr, cbMultiByte, sizeof(CHAR)), lpDefaultChar, lpUsedDefaultChar);
	}
}

namespace HighAddress {
	bool FixConversions() {
		return SHOOK(true, &_MultiByteToWideChar, MultiByteToWideChar_Hook) &&
			SHOOK(true, &_WideCharToMultiByte, WideCharToMultiByte_Hook);
	}

	bool OccupyLow() {
		SYSTEM_INFO info;
		GetSystemInfo(&info);
		if ((ULONG_PTR)info.lpMaximumApplicationAddress < kLowEnd) {
			DEBUG(L"The client has only 2GB of addresses");
			return false;
		}

		ULONG_PTR total = 0;
		ULONG_PTR address = kGranularity;
		MEMORY_BASIC_INFORMATION mbi;
		while (address < kLowEnd && VirtualQuery((void*)address, &mbi, sizeof(mbi))) {
			ULONG_PTR end = min((ULONG_PTR)mbi.BaseAddress + mbi.RegionSize, kLowEnd);
			if (mbi.State == MEM_FREE) {
				ULONG_PTR start = (address + kGranularity - 1) & ~(kGranularity - 1);
				if (start < end) {
					total += Reserve(start, end);
				}
			}
			address = end;
		}

		void* pTest = VirtualAlloc(NULL, kGranularity, MEM_RESERVE, PAGE_NOACCESS);
		if (pTest) {
			VirtualFree(pTest, 0, MEM_RELEASE);
		}
		DEBUG(L"High address test: occupied MB below 2GB = " + std::to_wstring(total >> 20));
		DEBUG(L"High address test: next allocation = " + Int2String((ULONG_PTR)pTest));
		return (ULONG_PTR)pTest >= kLowEnd;
	}
}
