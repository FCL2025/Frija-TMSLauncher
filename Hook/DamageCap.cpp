#include "pch.h"
#include "DamageCap.h"

#include <cmath>

namespace {
	// TMS113 only, the max damage is stored as a double
	const ULONG_PTR kDamageCapAddress = 0x00B1CE28;

	bool IsReadable(ULONG_PTR uAddress, size_t size) {
		MEMORY_BASIC_INFORMATION mbi{};
		if (VirtualQuery((void*)uAddress, &mbi, sizeof(mbi)) == 0) {
			return false;
		}
		return mbi.State == MEM_COMMIT && !(mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) &&
			uAddress + size <= (ULONG_PTR)mbi.BaseAddress + mbi.RegionSize;
	}
}

namespace DamageCap {
	bool Set(const double cap) {
		if (!IsReadable(kDamageCapAddress, sizeof(double))) {
			DEBUG(L"Damage cap address is not readable");
			return false;
		}
		// The address is fixed, so make sure it really looks like a damage cap before writing
		double* pCap = (double*)kDamageCapAddress;
		double origin = *pCap;
		if (!(origin >= 1000.0 && origin <= 2147483647.0) || origin != std::floor(origin)) {
			DEBUG(L"Unexpected damage cap value, maybe the client is not TMS113");
			return false;
		}
		DWORD oldProtect = 0;
		if (!VirtualProtect(pCap, sizeof(double), PAGE_EXECUTE_READWRITE, &oldProtect)) {
			DEBUG(L"Unable to unprotect damage cap");
			return false;
		}
		*pCap = cap;
		VirtualProtect(pCap, sizeof(double), oldProtect, &oldProtect);
		return true;
	}
}
