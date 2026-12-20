#include "pch.h"
#include "ResMan.h"
#include "StatWindow.h"

#include <algorithm>
#include <initializer_list>

namespace {
	// UI2.wz, the original one is UI/UIWindow.img/Stat/backgrnd2
	const wchar_t* const kBackgroundPath = L"UI/UIWindowNew.img/Stat/backgrnd2";
	// The original size of the detail window, and the left of the button that hides it
	const int kWidth = 0xB8;
	const int kHeight = 0xCB;
	const int kHideButtonLeft = 0xA2;
	// The text starts here, and the border is 3 pixels wide. Both are the same in the wide background
	const int kTextLeft = 0x4D;
	const int kBorderWidth = 3;
	const int kFontType = 0x19; // The other colors of the text have the same size
	const size_t kWndBackgroundOffset = 0x60;

	const int kWan = 10000;
	const int kYi = 100000000;
	const wchar_t* const kWanName = L"\x842C";
	const wchar_t* const kYiName = L"\x5104";

	// In CUIStatDetail::CUIStatDetail: push height, push width
	const DWORD kSizeCode = 0x008D4CC5;
	const BYTE kSize[] = { 0x68, kHeight, 0x00, 0x00, 0x00, 0x68, kWidth, 0x00, 0x00, 0x00 };
	const DWORD kCreateWndCall = 0x008D4CEF;
	// In CUIStatDetail::OnCreate
	const DWORD kSetBackgroundCall = 0x008D2406;
	const DWORD kHideButtonCode = 0x008D24CF; // push left, push id
	const BYTE kHideButton[] = { 0x68, kHideButtonLeft, 0x00, 0x00, 0x00, 0x68, 0xE8, 0x03, 0x00, 0x00 };

	// In CUIStatDetail::Draw, the attack: push ebx (max), push [ebp - 34h] (min), mov byte ptr [ebp - 4], 8, push eax, lea eax, [ebp - 14h], push eax
	const DWORD kRangeCode = 0x008D30FC;
	const BYTE kRange[] = { 0x53, 0xFF, 0x75, 0xCC, 0xC6, 0x45, 0xFC, 0x08, 0x50, 0x8D, 0x45, 0xEC, 0x50 };
	// The other rows write a number without a bonus in one place and with a bonus in another. Speed and jump are percentages
	const struct {
		DWORD dwNumberCall;
		DWORD dwBonusCall;
	} kRows[] = {
		{ 0x008D323C, 0x008D32C4 }, // Weapon defense
		{ 0x008D3460, 0x008D35EB }, // Magic attack
		{ 0x008D3596, 0x008D36A9 }, // Magic defense
		{ 0x008D3819, 0x008D388E }, // Accuracy
		{ 0x008D39CC, 0x008D3A41 }, // Avoidability
		{ 0x008D3B89, 0x008D3C17 }, // Craft
	};
	const BYTE kBeforeNumber[] = { 0x6A, 0xFF, 0x50, 0x8D, 0x4D, 0xEC }; // push -1, push eax (number), lea ecx, [ebp - 14h]
	const BYTE kAfterBonus[] = { 0x83, 0xC4, 0x14 }; // add esp, 14h: the string, the format, total, base and bonus

	// TMS113 void __thiscall CWnd::CreateWnd(void *this, int l, int t, int w, int h, int z, int bScreenCoord, void *pData, int bSetFocus)
	const DWORD kCreateWnd = 0x009FA403;
	static auto CWnd__CreateWnd = reinterpret_cast<void(__thiscall*)(void* ecx, int l, int t, int w, int h, int z, int bScreenCoord, void* pData, int bSetFocus)>(kCreateWnd);
	// TMS113 void __thiscall CWnd::SetBackgrnd(void *this, Ztl_bstr_t sPath, int l, int t), releases the path
	const DWORD kSetBackground = 0x009FC5C1;
	static auto CWnd__SetBackgrnd = reinterpret_cast<void(__thiscall*)(void* ecx, void* sPath, int l, int t)>(kSetBackground);
	// TMS113 ZXString<char> *__cdecl ZXString<char>::Format(ZXString<char> *this, const char *sFormat, ...)
	const DWORD kFormat = 0x004469F4;
	static auto ZXString__Format = reinterpret_cast<void*(__cdecl*)(void* pString, const char* sFormat, ...)>(kFormat);
	// TMS113 void __thiscall ZXString<char>::Assign(ZXString<char> *this, const char *s, int n)
	const DWORD kAssign = 0x00414E1B;
	static auto ZXString__Assign = reinterpret_cast<void(__thiscall*)(void* pString, const char* s, int n)>(kAssign);
	// TMS113 IWzFont **__cdecl get_basic_font(IWzFont **result, int nType), adds a reference. The client keeps the font
	static auto get_basic_font = reinterpret_cast<IWzFont**(__cdecl*)(IWzFont** ppFont, int nType)>(0x009AA919);

	// Loaded on first use and kept for the whole session, so opening the window again never reads the
	// wz files. Never released, because the client's COM DLLs are unloaded before this one at exit
	static IWzCanvas* pBackground = nullptr;
	static bool bBackgroundLoaded = false;
	static int nWidth = kWidth;
	static int nHeight = kHeight;

	bool WriteCodeInt(DWORD dwAddress, DWORD value) {
		DWORD dwProtect;
		if (!VirtualProtect((void*)dwAddress, sizeof(DWORD), PAGE_EXECUTE_READWRITE, &dwProtect)) {
			return false;
		}
		*(DWORD*)dwAddress = value;
		VirtualProtect((void*)dwAddress, sizeof(DWORD), dwProtect, &dwProtect);
		FlushInstructionCache(GetCurrentProcess(), (void*)dwAddress, sizeof(DWORD));
		return true;
	}

	bool IsCall(DWORD dwCall, DWORD dwTarget) {
		return *(const BYTE*)dwCall == 0xE8 && dwCall + 5 + *(const DWORD*)(dwCall + 1) == dwTarget;
	}

	bool WriteCall(DWORD dwCall, void* pHook) {
		return WriteCodeInt(dwCall + 1, (DWORD)pHook - (dwCall + 5));
	}

	template <size_t N>
	bool IsCode(DWORD dwAddress, const BYTE(&code)[N]) {
		return memcmp((const void*)dwAddress, code, N) == 0;
	}

#pragma region Background
	void LoadBackground() {
		if (bBackgroundLoaded) {
			return;
		}
		bBackgroundLoaded = true;
		IWzCanvasPtr pCanvas = ResMan::GetCanvas(kBackgroundPath);
		UINT width = 0;
		UINT height = 0;
		// The button stays at the same distance from the right edge
		if (pCanvas == nullptr || FAILED(pCanvas->get_width(&width)) || FAILED(pCanvas->get_height(&height)) ||
			!WriteCodeInt(kHideButtonCode + 1, kHideButtonLeft + width - kWidth)) {
			DEBUG(L"Unable to load UIWindowNew.img/Stat/backgrnd2, keep the original detail window");
			return;
		}
		nWidth = width;
		nHeight = height;
		pBackground = pCanvas.Detach();
	}

	void __fastcall CreateWnd_Hook(void* ecx, void* edx, int l, int t, int w, int h, int z, int bScreenCoord, void* pData, int bSetFocus) {
		LoadBackground();
		CWnd__CreateWnd(ecx, l, t, nWidth, nHeight, z, bScreenCoord, pData, bSetFocus);
	}

	void __fastcall SetBackgrnd_Hook(void* ecx, void* edx, void* sPath, int l, int t) {
		CWnd__SetBackgrnd(ecx, sPath, l, t);
		if (pBackground == nullptr) {
			return;
		}
		IUnknown*& pCanvas = *(IUnknown**)((BYTE*)ecx + kWndBackgroundOffset);
		pBackground->AddRef();
		if (pCanvas != nullptr) {
			pCanvas->Release();
		}
		pCanvas = pBackground;
	}
#pragma endregion

#pragma region Text
	// Every digit. A lower part keeps its zeros, because 4(wan)22 looks like the beginning of 4(wan)22xx
	std::wstring ToExact(int nValue) {
		if (nValue < kWan) {
			return std::to_wstring(nValue);
		}
		std::wstring s;
		for (int nUnit = nValue >= kYi ? kYi : kWan; nUnit > 0 && nValue > 0; nUnit /= kWan) {
			const std::wstring sPart = std::to_wstring(nValue / nUnit);
			if (!s.empty()) {
				s.append(4 - sPart.size(), L'0');
			}
			s += sPart;
			s += nUnit == kYi ? kYiName : nUnit == kWan ? kWanName : L"";
			nValue %= nUnit;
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

	// Measured by the client, because the width of a character depends on the fonts of the computer
	bool IsFitting(const std::wstring& s) {
		IWzFont* pFont = nullptr;
		get_basic_font(&pFont, kFontType);
		if (pFont == nullptr) {
			return false;
		}
		UINT width = 0;
		const HRESULT hr = pFont->raw_CalcTextWidth(_bstr_t(s.c_str()), _variant_t((long)DISP_E_PARAMNOTFOUND, VT_ERROR), &width);
		pFont->Release();
		return SUCCEEDED(hr) && (int)width <= nWidth - kBorderWidth - kTextLeft;
	}

	// The first one that fits, or the last one. The client draws text of the system code page
	bool ToText(std::initializer_list<std::wstring> candidates, char(&sText)[128]) {
		const std::wstring* pText = candidates.begin();
		while (pText != candidates.end() - 1 && !IsFitting(*pText)) {
			pText++;
		}
		BOOL bMissing = FALSE;
		return WideCharToMultiByte(CP_ACP, 0, pText->c_str(), -1, sText, sizeof(sText), nullptr, &bMissing) != 0 && !bMissing;
	}

	void* __cdecl FormatRange_Hook(void* pString, const char* sFormat, int nMin, int nMax) {
		char sText[128];
		if (nMax < kWan || !ToText({
				ToExact(nMin) + L" ~ " + ToExact(nMax),
				ToExact(nMin) + L"~" + ToExact(nMax),
				ToShort(nMin) + L" ~ " + ToShort(nMax),
				ToShort(nMin) + L"~" + ToShort(nMax),
			}, sText)) {
			return ZXString__Format(pString, sFormat, nMin, nMax);
		}
		return ZXString__Format(pString, "%s", sText);
	}

	// A number without a bonus
	void __fastcall AssignNumber_Hook(void* pString, void* edx, const char* sNumber, int nLength) {
		char sText[128];
		const int nValue = atoi(sNumber);
		if (nValue < kWan || !ToText({ ToExact(nValue) }, sText)) {
			ZXString__Assign(pString, sNumber, nLength);
			return;
		}
		ZXString__Assign(pString, sText, -1);
	}

	// A number with a bonus, the original format is "%d (%d%+d)"
	void* __cdecl FormatBonus_Hook(void* pString, const char* sFormat, int nTotal, int nBase, int nBonus) {
		char sText[128];
		const wchar_t* sSign = nBonus < 0 ? L"-" : L"+";
		if ((std::max)(nTotal, nBase) < kWan || !ToText({
				ToExact(nTotal) + L" (" + ToExact(nBase) + sSign + ToExact(abs(nBonus)) + L")",
				ToExact(nTotal) + L"(" + ToExact(nBase) + sSign + ToExact(abs(nBonus)) + L")",
				ToShort(nTotal) + L" (" + ToShort(nBase) + sSign + ToShort(abs(nBonus)) + L")",
				ToExact(nTotal),
			}, sText)) {
			return ZXString__Format(pString, sFormat, nTotal, nBase, nBonus);
		}
		return ZXString__Format(pString, "%s", sText);
	}
#pragma endregion
}

namespace StatWindow {
	bool WidenDetail() {
		if (!IsCode(kSizeCode, kSize) || !IsCall(kCreateWndCall, kCreateWnd) ||
			!IsCall(kSetBackgroundCall, kSetBackground) || !IsCode(kHideButtonCode, kHideButton)) {
			DEBUG(L"Unable to match the detail window of the client");
			return false;
		}
		return WriteCall(kSetBackgroundCall, SetBackgrnd_Hook) && WriteCall(kCreateWndCall, CreateWnd_Hook);
	}

	bool HookNumbers() {
		const DWORD dwRangeCall = kRangeCode + sizeof(kRange);
		bool bMatch = IsCode(kRangeCode, kRange) && IsCall(dwRangeCall, kFormat);
		for (const auto& row : kRows) {
			bMatch = bMatch && IsCode(row.dwNumberCall - sizeof(kBeforeNumber), kBeforeNumber) && IsCall(row.dwNumberCall, kAssign) &&
				IsCall(row.dwBonusCall, kFormat) && IsCode(row.dwBonusCall + 5, kAfterBonus);
		}
		if (!bMatch) {
			DEBUG(L"Unable to match the numbers in the detail window of the client");
			return false;
		}
		bool bWritten = WriteCall(dwRangeCall, FormatRange_Hook);
		for (const auto& row : kRows) {
			bWritten &= WriteCall(row.dwNumberCall, AssignNumber_Hook) && WriteCall(row.dwBonusCall, FormatBonus_Hook);
		}
		return bWritten;
	}
}
