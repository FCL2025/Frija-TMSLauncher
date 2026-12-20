#include "pch.h"
#include "StatWindow.h"

namespace {
	// TMS113 ZXString<char> *__cdecl ZXString<char>::Format(ZXString<char> *this, const char *sFormat, ...)
	const DWORD kFormat = 0x004469F4;
	static auto ZXString__Format = reinterpret_cast<void*(__cdecl*)(void* pString, const char* sFormat, ...)>(kFormat);

	// In CUIStatDetail::Draw: push ebx (max), push [ebp - 34h] (min), mov byte ptr [ebp - 4], 8, push eax, lea eax, [ebp - 14h], push eax
	const DWORD kRangeCode = 0x008D30FC;
	const BYTE kRange[] = { 0x53, 0xFF, 0x75, 0xCC, 0xC6, 0x45, 0xFC, 0x08, 0x50, 0x8D, 0x45, 0xEC, 0x50 };
	const DWORD kRangeFormatCall = kRangeCode + sizeof(kRange);

	const int kWan = 10000;
	const int kYi = 100000000;
	const wchar_t* const kWanName = L"\x842C";
	const wchar_t* const kYiName = L"\x5104";
	// The text starts at x 77 and the border at x 181. A digit is 6 pixels wide and a Chinese character 12
	const int kMaxColumns = 17;

	int CountColumns(const std::wstring& s) {
		int nColumns = 0;
		for (wchar_t c : s) {
			nColumns += c < 0x80 ? 1 : 2;
		}
		return nColumns;
	}

	// Every digit, without the parts that are 0
	std::wstring ToExact(int nValue) {
		std::wstring s;
		if (nValue >= kYi) {
			s += std::to_wstring(nValue / kYi) + kYiName;
			nValue %= kYi;
		}
		if (nValue >= kWan) {
			s += std::to_wstring(nValue / kWan) + kWanName;
			nValue %= kWan;
		}
		if (nValue > 0 || s.empty()) {
			s += std::to_wstring(nValue);
		}
		return s;
	}

	// The first 4 digits, rounded down
	std::wstring ToShort(int nValue) {
		if (nValue < kWan) {
			return std::to_wstring(nValue);
		}
		const bool bYi = nValue >= kYi;
		const int nUnit = bYi ? kYi : kWan;
		const std::wstring sWhole = std::to_wstring(nValue / nUnit);
		std::wstring s = sWhole;
		if (sWhole.size() < 4) {
			const std::wstring sRest = std::to_wstring(nUnit + nValue % nUnit).substr(1); // With leading zeros
			s += L"." + sRest.substr(0, 4 - sWhole.size());
		}
		return s + (bYi ? kYiName : kWanName);
	}

	std::wstring ToRange(int nMin, int nMax) {
		const std::wstring sMin = ToExact(nMin);
		const std::wstring sMax = ToExact(nMax);
		for (const wchar_t* sSeparator : { L" ~ ", L"~" }) {
			const std::wstring s = sMin + sSeparator + sMax;
			if (CountColumns(s) <= kMaxColumns) {
				return s;
			}
		}
		return ToShort(nMin) + L" ~ " + ToShort(nMax);
	}

	void* __cdecl Format_Hook(void* pString, const char* sFormat, int nMin, int nMax) {
		// The client draws text of the system code page
		char sRange[64];
		BOOL bMissing = FALSE;
		if (nMax < kWan || WideCharToMultiByte(CP_ACP, 0, ToRange(nMin, nMax).c_str(), -1, sRange, sizeof(sRange), nullptr, &bMissing) == 0 || bMissing) {
			return ZXString__Format(pString, sFormat, nMin, nMax);
		}
		return ZXString__Format(pString, "%s", sRange);
	}
}

namespace StatWindow {
	bool HookAttackRange() {
		BYTE* pCall = (BYTE*)kRangeFormatCall;
		DWORD* pOffset = (DWORD*)(kRangeFormatCall + 1);
		const DWORD dwNext = kRangeFormatCall + 5;
		if (memcmp((const void*)kRangeCode, kRange, sizeof(kRange)) != 0 || *pCall != 0xE8 || dwNext + *pOffset != kFormat) {
			DEBUG(L"Unable to match the attack range of the client");
			return false;
		}
		DWORD dwProtect;
		if (!VirtualProtect(pOffset, sizeof(DWORD), PAGE_EXECUTE_READWRITE, &dwProtect)) {
			return false;
		}
		*pOffset = (DWORD)Format_Hook - dwNext;
		VirtualProtect(pOffset, sizeof(DWORD), dwProtect, &dwProtect);
		FlushInstructionCache(GetCurrentProcess(), pCall, 5);
		return true;
	}
}
