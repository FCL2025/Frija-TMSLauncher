#include "pch.h"
#include "MaxHp.h"
#include <intrin.h>

namespace {
	// PlayerStats.MAX_HP of Frija-v113 must be the same. More digits don't fit the status bar, and from 7 million on
	// the client's own multiplications with HP would overflow
	const int kMaxHp = 999999;
	const int kMinHp = 50; // The client never lowers the max HP below it

	// HpTail.java of Frija-v113 writes the real values behind the last field of a packet, because the fields have 16 bits:
	// int HP, int max HP, int mark. Both sides must keep the same format. Without it the fields are used
	const DWORD kTailMark = 0xC8504D48;
	struct Tail {
		int nHp;
		int nMaxHp;
		DWORD dwMark;
	};
	const size_t kPacketBufferOffset = 0x8; // CInPacket
	const size_t kPacketLengthOffset = 0xC;
	const size_t kPacketReadOffset = 0x14;

	// GW_CharacterStat: 4 bytes of data and 4 bytes of checksum for each value
	const size_t kMaxHpOffset = 0x6B;

	const DWORD kReadShort = 0x004754BB; // short __cdecl (const void* pData, DWORD dwChecksum), throws if it doesn't match
	const DWORD kWriteShort = 0x004F59B2; // DWORD __fastcall (short nValue, void* pData), returns the checksum
	const DWORD kWriteInt = 0x00416EEA; // The same for an integer
	const DWORD kDecode2 = 0x004264C5; // short __thiscall CInPacket::Decode2()
	static auto ReadShort = reinterpret_cast<short(__cdecl*)(const void* pData, DWORD dwChecksum)>(kReadShort);
	static auto WriteInt = reinterpret_cast<DWORD(__fastcall*)(int nValue, void* pData)>(kWriteInt);
	static auto CInPacket__Decode2 = reinterpret_cast<short(__thiscall*)(void* ecx)>(kDecode2);

	// Every read of HP and max HP, and the instruction behind it that uses only 16 bits of the result
	const struct {
		DWORD dwCall;
		DWORD dwUse; // 0 if all 32 bits are used, or 16 are enough
		size_t size;
		BYTE original[4];
		BYTE patch[4];
	} kReads[] = {
		// HP
		{ 0x00487727, 0x0048772C, 3, { 0x66, 0x85, 0xC0 }, { 0x85, 0xC0, 0x90 } }, // test ax, ax
		{ 0x004F021A }, // Both encode it as a short
		{ 0x004F0778 },
		{ 0x0056FD13, 0x0056FD18, 3, { 0x0F, 0xBF, 0xC0 }, { 0x90, 0x90, 0x90 } }, // movsx eax, ax
		{ 0x0056FD48, 0x0056FD4D, 3, { 0x0F, 0xBF, 0xC0 }, { 0x90, 0x90, 0x90 } },
		{ 0x0076E012, 0x0076E017, 3, { 0x0F, 0xBF, 0xC8 }, { 0x8B, 0xC8, 0x90 } }, // movsx ecx, ax
		{ 0x0076E0F5, 0x0076E0FA, 3, { 0x0F, 0xBF, 0xC0 }, { 0x90, 0x90, 0x90 } },
		{ 0x0076E2FA }, // HP that a skill costs
		{ 0x007906A4, 0x007906AC, 3, { 0x66, 0x85, 0xC0 }, { 0x85, 0xC0, 0x90 } },
		{ 0x007A91AF, 0x007A91B4, 3, { 0x0F, 0xBF, 0xC0 }, { 0x90, 0x90, 0x90 } },
		{ 0x007A91FE, 0x007A9251, 3, { 0x0F, 0xBF, 0xCF }, { 0x8B, 0xCF, 0x90 } }, // movsx ecx, di
		{ 0x008D593D, 0x008D5960, 4, { 0x0F, 0xBF, 0x4D, 0xDC }, { 0x8B, 0x4D, 0xDC, 0x90 } }, // Stat window. movsx ecx, [ebp - 24h]
		{ 0x008E8F6B, 0x008E8F7D, 3, { 0x0F, 0xBF, 0xC0 }, { 0x90, 0x90, 0x90 } }, // Status bar
		{ 0x00936BC6, 0x00936BE2, 4, { 0x0F, 0xBF, 0x45, 0xE0 }, { 0x8B, 0x45, 0xE0, 0x90 } },
		{ 0x00964DF3, 0x00964DF8, 3, { 0x0F, 0xBF, 0xC0 }, { 0x90, 0x90, 0x90 } },
		{ 0x00969BBF, 0x00969BD4, 3, { 0x66, 0x3B, 0xF3 }, { 0x3B, 0xF3, 0x90 } }, // cmp si, bx
		{ 0x00969C64, 0x00969C69, 3, { 0x66, 0x3B, 0xC3 }, { 0x3B, 0xC3, 0x90 } }, // cmp ax, bx
		{ 0x0097670F, 0x00976716, 3, { 0x0F, 0xBF, 0xC0 }, { 0x90, 0x90, 0x90 } },
		{ 0x0097A0BF }, // Automatic potion of the pet, see kPetUses
		{ 0x00986C4E, 0x00986C56, 3, { 0x0F, 0xBF, 0xC0 }, { 0x90, 0x90, 0x90 } },
		{ 0x00989E72, 0x00989E8F, 3, { 0x0F, 0xBF, 0xC7 }, { 0x8B, 0xC7, 0x90 } }, // movsx eax, di
		{ 0x00A1F352, 0x00A1F357, 3, { 0x66, 0x85, 0xC0 }, { 0x85, 0xC0, 0x90 } },
		{ 0x00A1F37B, 0x00A1F380, 3, { 0x0F, 0xBF, 0xC0 }, { 0x90, 0x90, 0x90 } },
		{ 0x00A1F54D, 0x00A1F552, 3, { 0x66, 0x85, 0xC0 }, { 0x85, 0xC0, 0x90 } },
		{ 0x00A45D8B, 0x00A45DD1, 4, { 0x0F, 0xBF, 0x4D, 0xEC }, { 0x8B, 0x4D, 0xEC, 0x90 } },
		{ 0x00A45E11, 0x00A45E56, 3, { 0x0F, 0xBF, 0xCF }, { 0x8B, 0xCF, 0x90 } },
		// Max HP without equipment and buffs
		{ 0x004F0230 }, // Both encode it as a short
		{ 0x004F0794 },
		{ 0x004F0B81, 0x004F0BFB, 4, { 0x0F, 0xBF, 0x4D, 0xD8 }, { 0x8B, 0x4D, 0xD8, 0x90 } },
		{ 0x00784494, 0x0078449B, 3, { 0x0F, 0xBF, 0xC8 }, { 0x8B, 0xC8, 0x90 } }, // Start of the total
		{ 0x007906B8 }, // Full HP after a level up
		{ 0x008DB56E, 0x008DB5C8, 3, { 0x0F, 0xBF, 0xCB }, { 0x8B, 0xCB, 0x90 } }, // Stat window, until the end
		{ 0x008DB79F, 0x008DB7FA, 4, { 0x0F, 0xBF, 0x4D, 0xEC }, { 0x8B, 0x4D, 0xEC, 0x90 } },
		{ 0x008DC0C5, 0x008DC125, 4, { 0x0F, 0xBF, 0x4D, 0xE0 }, { 0x8B, 0x4D, 0xE0, 0x90 } },
		{ 0x008DD11D, 0x008DD175, 4, { 0x0F, 0xBF, 0x4D, 0xE0 }, { 0x8B, 0x4D, 0xE0, 0x90 } },
		{ 0x008DD5F8, 0x008DD653, 4, { 0x0F, 0xBF, 0x4D, 0xD4 }, { 0x8B, 0x4D, 0xD4, 0x90 } },
		{ 0x008DDCB2, 0x008DBAC9, 3, { 0x0F, 0xBF, 0xC0 }, { 0x90, 0x90, 0x90 } },
	};

	// movsx eax, word ptr [ebp - 10h]. AttackLimit rewrites the code around it and moves it by one byte
	const DWORD kPetUses[] = { 0x0097A0DB, 0x0097A0DA };
	const BYTE kPetOriginal[] = { 0x0F, 0xBF, 0x45, 0xF0 };
	const BYTE kPetPatch[] = { 0x8B, 0x45, 0xF0, 0x90 };

	const DWORD kWrites[] = {
		// HP
		0x004F04CF, // All stats of a character
		0x004F09D8, // Changed stats
		0x0076E308, // HP that a skill costs
		0x0077BD96, // Entering a map
		0x007906C3, // Full HP after a level up
		0x0098706C, // Back to the old HP if a skill isn't used after all
		// Max HP
		0x004F04E3,
		0x004F09F2,
	};
	const DWORD kHpDecodes[] = { 0x004F04C5, 0x004F09CE, 0x0077BD8C };
	const DWORD kMaxHpDecodes[] = { 0x004F04D9, 0x004F09E8 };

	// Total max HP with equipment and buffs. The client limits it to 30000 after the percentage, so the limit moves there
	const DWORD kTotalWrite = 0x00784864;
	const DWORD kTotalLimit = 0x0078489F;
	const BYTE kTotalCode[] = {
		0xBB, 0x30, 0x75, 0x00, 0x00, // mov ebx, 30000, also used for MP below
		0x3B, 0xC3, 0x59, 0x59, // cmp eax, ebx; pop ecx; pop ecx
		0x7E, 0x0D, // jle
	};
	const size_t kTotalJump = 9;
	const BYTE kJmp = 0xEB;

	// More max HP with a level or an ability point, calculated by the client itself
	const DWORD kAdd = 0x00790C05;
	const DWORD kAddEnd = 0x00790C4C; // The same for MP
	const BYTE kAddCode[] = {
		0x8B, 0x45, 0x08, 0xFF, 0x70, 0x6F, // mov eax, [ebp + 8]; push [eax + 6Fh]
		0x8D, 0x78, 0x6B, 0x57, // lea edi, [eax + 6Bh]; push edi
		0xE8, 0xA7, 0x48, 0xCE, 0xFF, // call kReadShort
		0x66, 0x3B, 0xC6, 0x59, 0x59, 0x7D, 0x31, // cmp ax, si; pop ecx; pop ecx; jge kAddEnd
	};

	// The button for more max HP in the stat window. cmp eax, 30000
	const DWORD kButtonLimit = 0x008DCCA8;
	const BYTE kButtonCode[] = { 0x3D, 0x30, 0x75, 0x00, 0x00 };

	static const DWORD dwKey = (DWORD)__rdtsc();

	DWORD GetChecksum(DWORD dwData) {
		return _rotl(dwData * 0x9E3779B1, 13) ^ ~dwKey;
	}

	// The client copies data and checksum as they are, so a value can't depend on its address
	DWORD __fastcall WriteHp(int nValue, DWORD* pData) {
		*pData = (DWORD)nValue ^ dwKey;
		return GetChecksum(*pData);
	}

	int __cdecl ReadHp(const DWORD* pData, DWORD dwChecksum) {
		const DWORD dwData = *pData;
		if (GetChecksum(dwData) != dwChecksum) {
			return ReadShort(pData, dwChecksum); // Throws, the same as for every other changed value
		}
		return (int)(dwData ^ dwKey);
	}

	const Tail* GetTail(void* iPacket) {
		const BYTE* pPacket = (const BYTE*)iPacket;
		const BYTE* pBuffer = *(const BYTE* const*)(pPacket + kPacketBufferOffset);
		const DWORD dwLength = *(const WORD*)(pPacket + kPacketLengthOffset);
		const DWORD dwRead = *(const DWORD*)(pPacket + kPacketReadOffset);
		if (pBuffer == nullptr || dwRead > dwLength || dwLength - dwRead < sizeof(Tail)) {
			return nullptr;
		}
		const Tail* pTail = (const Tail*)(pBuffer + dwLength - sizeof(Tail));
		return pTail->dwMark == kTailMark ? pTail : nullptr;
	}

	int Select(int nValue, int nReal) {
		return nReal <= 0 ? nValue : min(nReal, kMaxHp);
	}

	int __fastcall DecodeHp(void* iPacket) {
		const int nValue = CInPacket__Decode2(iPacket);
		const Tail* pTail = GetTail(iPacket);
		return pTail == nullptr ? nValue : Select(nValue, pTail->nHp);
	}

	int __fastcall DecodeMaxHp(void* iPacket) {
		const int nValue = CInPacket__Decode2(iPacket);
		const Tail* pTail = GetTail(iPacket);
		return pTail == nullptr ? nValue : Select(nValue, pTail->nMaxHp);
	}

	DWORD __fastcall WriteTotal(int nValue, void* pData) {
		return WriteInt(min(nValue, kMaxHp), pData);
	}

	BOOL __stdcall AddMaxHp(BYTE* pStat, int nDelta) {
		DWORD* pData = (DWORD*)(pStat + kMaxHpOffset);
		const int nMaxHp = ReadHp(pData, pData[1]);
		if (nMaxHp >= kMaxHp) {
			return FALSE;
		}
		pData[1] = WriteHp(min(max(nMaxHp + nDelta, kMinHp), kMaxHp), pData);
		return TRUE;
	}

	bool WriteMemory(DWORD dwAddress, const void* pData, size_t size) {
		DWORD dwProtect;
		if (!VirtualProtect((void*)dwAddress, size, PAGE_EXECUTE_READWRITE, &dwProtect)) {
			return false;
		}
		memcpy((void*)dwAddress, pData, size);
		VirtualProtect((void*)dwAddress, size, dwProtect, &dwProtect);
		FlushInstructionCache(GetCurrentProcess(), (void*)dwAddress, size);
		return true;
	}

	bool WriteCall(DWORD dwCall, const void* pTarget) {
		const DWORD dwOffset = (DWORD)pTarget - (dwCall + 5);
		return WriteMemory(dwCall + 1, &dwOffset, sizeof(dwOffset));
	}

	bool IsCall(DWORD dwCall, DWORD dwTarget) {
		return *(const BYTE*)dwCall == 0xE8 && dwCall + 5 + *(const DWORD*)(dwCall + 1) == dwTarget;
	}

	bool IsCode(DWORD dwAddress, const void* pCode, size_t size) {
		return memcmp((const void*)dwAddress, pCode, size) == 0;
	}

	DWORD FindPetUse() {
		for (DWORD dwAddress : kPetUses) {
			if (IsCode(dwAddress, kPetOriginal, sizeof(kPetOriginal))) {
				return dwAddress;
			}
		}
		return 0;
	}

	// Nothing is changed unless every place is where it should be
	bool CheckClient() {
		for (const auto& read : kReads) {
			if (!IsCall(read.dwCall, kReadShort) || (read.dwUse != 0 && !IsCode(read.dwUse, read.original, read.size))) {
				return false;
			}
		}
		for (DWORD dwCall : kWrites) {
			if (!IsCall(dwCall, kWriteShort)) {
				return false;
			}
		}
		for (DWORD dwCall : kHpDecodes) {
			if (!IsCall(dwCall, kDecode2)) {
				return false;
			}
		}
		for (DWORD dwCall : kMaxHpDecodes) {
			if (!IsCall(dwCall, kDecode2)) {
				return false;
			}
		}
		return IsCall(kTotalWrite, kWriteInt) && IsCode(kTotalLimit, kTotalCode, sizeof(kTotalCode)) &&
			IsCode(kAdd, kAddCode, sizeof(kAddCode)) && IsCode(kButtonLimit, kButtonCode, sizeof(kButtonCode)) && FindPetUse() != 0;
	}

	bool WriteAdd() {
		BYTE code[sizeof(kAddCode)] = {
			0xFF, 0x75, 0xF8, // push [ebp - 8], the difference
			0xFF, 0x75, 0x08, // push [ebp + 8]
			0xE8, 0, 0, 0, 0, // call AddMaxHp
			0x85, 0xC0, 0x74, 0x03, // test eax, eax; jz
			0x6A, 0x01, 0x5B, // push 1; pop ebx, the stats have changed
			0xEB, (BYTE)(kAddEnd - (kAdd + 20)), // jmp kAddEnd
			0x90, 0x90,
		};
		*(DWORD*)(code + 7) = (DWORD)&AddMaxHp - (kAdd + 11);
		return WriteMemory(kAdd, code, sizeof(code));
	}
}

namespace MaxHp {
	bool Raise() {
		if (!CheckClient()) {
			DEBUG(L"Unable to match the HP of the client");
			return false;
		}
		// No player exists yet, so nothing is stored in the old format. Every place has to change, a part of them is useless
		bool bWritten = WriteMemory(FindPetUse(), kPetPatch, sizeof(kPetPatch));
		for (const auto& read : kReads) {
			bWritten &= WriteCall(read.dwCall, ReadHp);
			if (read.dwUse != 0) {
				bWritten &= WriteMemory(read.dwUse, read.patch, read.size);
			}
		}
		for (DWORD dwCall : kWrites) {
			bWritten &= WriteCall(dwCall, WriteHp);
		}
		for (DWORD dwCall : kHpDecodes) {
			bWritten &= WriteCall(dwCall, DecodeHp);
		}
		for (DWORD dwCall : kMaxHpDecodes) {
			bWritten &= WriteCall(dwCall, DecodeMaxHp);
		}
		bWritten &= WriteCall(kTotalWrite, WriteTotal);
		bWritten &= WriteMemory(kTotalLimit + kTotalJump, &kJmp, sizeof(kJmp));
		bWritten &= WriteAdd();
		bWritten &= WriteMemory(kButtonLimit + 1, &kMaxHp, sizeof(kMaxHp));
		return bWritten;
	}
}
