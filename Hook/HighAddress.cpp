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
}

namespace HighAddress {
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
