#include "pch.h"
#include "AvatarPath.h"
#include "ResMan.h"

#include <unordered_map>

namespace {
	// The client tells the kind of an id by id / 10000 and knows only 2 as a face and 3 as a hair.
	// An id of another kind has no path, and a path without a picture closes the client

	// TMS113 ZXString<unsigned short> *__cdecl get_equip_data_path(ZXString<unsigned short> *result, int nItemID)
	const DWORD kKindSwitch = 0x006042E1; // eax is id / 10000 and at least 2, nItemID is at [ebp+0Ch]
	const DWORD kNextKind = 0x006042EB;
	const DWORD kFacePath = 0x0060434E;
	const DWORD kHairPath = 0x00604321;

	// In CUtilDlgEx::SetUtilDlgEx_AVATAR, the window of the stylists. eax is the first id of the list.
	// The result decides for the whole list
	const DWORD kStyleKind = 0x009CB822;
	const size_t kStyleKindSize = 28;
	enum StyleKind { kFaceStyle, kHairStyle, kSkinStyle };

	// In CItemInfo::GetItemInfo: cmp edi, 3. Up to this kind the data is in Character, above it in Item
	const DWORD kLastCharacterKind = 0x0060E964;

	const DWORD kGetObjectCall = 0x00404AC6; // In IWzResMan::GetObjectA, the method that ResMan::Exists calls

	const int kLastKind = 8;

	// Both are in every Character.wz
	const int kDefaultFace = 20000;
	const int kDefaultHair = 30000;

	static std::unordered_map<int, int> drawn; // id -> the id whose picture is used

	bool IsFace(int nKind) {
		return nKind == 2 || nKind == 5 || nKind == 8;
	}

	bool IsHair(int nKind) {
		return nKind == 3 || nKind == 4 || nKind == 6 || nKind == 7;
	}

	// The client also closes if a face has no default expression, which some converted files lack
	bool HasPicture(int nID, bool bFace) {
		wchar_t sPath[64];
		swprintf_s(sPath, L"Character/%s/%08d.img/default", bFace ? L"Face" : L"Hair", nID);
		return ResMan::Exists(sPath);
	}

	// The same style in its first color, otherwise the default one
	int FindPicture(int nID, bool bFace) {
		if (HasPicture(nID, bFace)) {
			return nID;
		}
		const int nFirstColor = bFace ? nID - nID / 100 % 10 * 100 : nID - nID % 10;
		const int nResult = HasPicture(nFirstColor, bFace) ? nFirstColor : bFace ? kDefaultFace : kDefaultHair;
		DEBUG(L"No picture for the hair or face " + std::to_wstring(nID) + L", drawing " + std::to_wstring(nResult));
		return nResult;
	}

	// The client builds the path from the id it finds here afterwards
	int __cdecl Resolve(int* pID) {
		const bool bFace = IsFace(*pID / 10000);
		auto it = drawn.find(*pID);
		if (it == drawn.end()) {
			it = drawn.emplace(*pID, FindPicture(*pID, bFace)).first;
		}
		*pID = it->second;
		return bFace;
	}

	__declspec(naked) void KindSwitch_Hook() {
		__asm {
			cmp eax, kLastKind
			ja other
			lea eax, [ebp + 0x0C]
			push eax
			call Resolve
			add esp, 4
			test eax, eax
			jz hair
			jmp kFacePath
		hair:
			jmp kHairPath
		other:
			jmp kNextKind
		}
	}

	int __cdecl GetStyleKind(int nID) {
		const int nKind = nID / 10000;
		return IsFace(nKind) ? kFaceStyle : IsHair(nKind) ? kHairStyle : kSkinStyle;
	}

	bool Write(DWORD dwAddress, const void* pCode, size_t nSize) {
		DWORD dwProtect;
		if (!VirtualProtect((void*)dwAddress, nSize, PAGE_EXECUTE_READWRITE, &dwProtect)) {
			return false;
		}
		memcpy((void*)dwAddress, pCode, nSize);
		VirtualProtect((void*)dwAddress, nSize, dwProtect, &dwProtect);
		FlushInstructionCache(GetCurrentProcess(), (void*)dwAddress, nSize);
		return true;
	}

	// Nothing is changed unless all of the code is where it should be
	bool CheckClient() {
		const struct {
			DWORD dwAddress;
			size_t nSize;
			BYTE code[kStyleKindSize];
		} codes[] = {
			{ 0x006042A2, 9, { 0x99, 0xB9, 0x10, 0x27, 0x00, 0x00, 0xF7, 0xF9, 0x6A } },
			{ kKindSwitch, 13, { 0x83, 0xF8, 0x02, 0x74, 0x68, 0x83, 0xF8, 0x03, 0x74, 0x36, 0x83, 0xF8, 0x64 } },
			{ kFacePath, 8, { 0x8D, 0x45, 0xE4, 0x68, 0x4F, 0x07, 0x00, 0x00 } },
			{ kHairPath, 8, { 0x8D, 0x45, 0xE8, 0x68, 0x50, 0x07, 0x00, 0x00 } },
			{ kStyleKind, kStyleKindSize, { 0x99, 0xB9, 0x10, 0x27, 0x00, 0x00, 0xF7, 0xF9, 0x83, 0xF8, 0x02, 0x75, 0x04, 0x33, 0xC0, 0xEB, 0x0B,
				0x33, 0xC9, 0x83, 0xF8, 0x03, 0x0F, 0x95, 0xC1, 0x41, 0x8B, 0xC1 } },
			{ kLastCharacterKind - 6, 13, { 0xF7, 0xFF, 0x8B, 0xF8, 0x83, 0xFF, 0x03, 0x0F, 0x8E, 0x8C, 0x07, 0x00, 0x00 } },
			{ kGetObjectCall, 3, { 0xFF, 0x51, 0x1C } },
		};
		for (const auto& code : codes) {
			if (memcmp((const void*)code.dwAddress, code.code, code.nSize) != 0) {
				return false;
			}
		}
		return true;
	}
}

namespace AvatarPath {
	bool Hook() {
		if (!CheckClient()) {
			DEBUG(L"Unable to match the code that finds hairs and faces");
			return false;
		}
		BYTE jump[5] = { 0xE9 };
		*(DWORD*)(jump + 1) = (DWORD)KindSwitch_Hook - (kKindSwitch + sizeof(jump));

		// push eax; call GetStyleKind; add esp, 4
		BYTE style[kStyleKindSize] = { 0x50, 0xE8, 0, 0, 0, 0, 0x83, 0xC4, 0x04 };
		*(DWORD*)(style + 2) = (DWORD)GetStyleKind - (kStyleKind + 6);
		memset(style + 9, 0x90, sizeof(style) - 9);

		const BYTE lastKind = kLastKind;
		// The path first: the others would lead to ids that the client still can't find
		return Write(kKindSwitch, jump, sizeof(jump)) && Write(kStyleKind, style, sizeof(style)) && Write(kLastCharacterKind, &lastKind, sizeof(lastKind));
	}
}
