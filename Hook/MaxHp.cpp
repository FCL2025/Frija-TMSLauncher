#include "pch.h"
#include "MaxHp.h"
#include <intrin.h>

namespace {
	// For HP and MP. PlayerStats.MAX_HP and MAX_MP of Frija-v113 must be the same. More digits don't fit the status bar,
	// and from 7 million on the client's own multiplications with HP would overflow
	const int kLimit = 999999;
	const int kMinHp = 50; // The client never lowers the max HP and max MP below it
	const int kMinMp = 5;

	// HpTail.java of Frija-v113 writes the real values behind the last field of a packet, because the fields have 16 bits:
	// int HP, int max HP, int MP, int max MP, int mark. Both sides must keep the same format. Without it the fields are used
	const DWORD kTailMark = 0xC8504D50;
	struct Tail {
		int nHp;
		int nMaxHp;
		int nMp;
		int nMaxMp;
		DWORD dwMark;
	};
	const size_t kPacketBufferOffset = 0x8; // CInPacket
	const size_t kPacketLengthOffset = 0xC;
	const size_t kPacketReadOffset = 0x14;

	// GW_CharacterStat: 4 bytes of data and 4 bytes of checksum for each value
	const size_t kMaxHpOffset = 0x6B;
	const size_t kMaxMpOffset = 0x7B;

	const DWORD kReadShort = 0x004754BB; // short __cdecl (const void* pData, DWORD dwChecksum), throws if it doesn't match
	const DWORD kWriteShort = 0x004F59B2; // DWORD __fastcall (short nValue, void* pData), returns the checksum
	const DWORD kWriteInt = 0x00416EEA; // The same for an integer
	const DWORD kDecode2 = 0x004264C5; // short __thiscall CInPacket::Decode2()
	static auto ReadShort = reinterpret_cast<short(__cdecl*)(const void* pData, DWORD dwChecksum)>(kReadShort);
	static auto WriteInt = reinterpret_cast<DWORD(__fastcall*)(int nValue, void* pData)>(kWriteInt);
	static auto CInPacket__Decode2 = reinterpret_cast<short(__thiscall*)(void* ecx)>(kDecode2);

	// Every read of HP, MP and their maximum, and the instruction behind it that uses only 16 bits of the result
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
		// MP
		{ 0x004F0246 }, // Both encode it as a short
		{ 0x004F07B0 },
		{ 0x0076E118, 0x0076E11D, 3, { 0x0F, 0xBF, 0xC0 }, { 0x90, 0x90, 0x90 } },
		{ 0x0076E317 }, // MP that a skill costs
		{ 0x008D5A38, 0x008D5A5B, 4, { 0x0F, 0xBF, 0x4D, 0xDC }, { 0x8B, 0x4D, 0xDC, 0x90 } }, // Stat window
		{ 0x008E8F48, 0x008E8F70, 4, { 0x0F, 0xBF, 0x4D, 0xE0 }, { 0x8B, 0x4D, 0xE0, 0x90 } }, // Status bar
		{ 0x0096579A, 0x009657BF, 3, { 0x0F, 0xBF, 0xCE }, { 0x8B, 0xCE, 0x90 } }, // movsx ecx, si
		{ 0x0096810B, 0x00968110, 3, { 0x0F, 0xBF, 0xC0 }, { 0x90, 0x90, 0x90 } },
		{ 0x009777FF, 0x00977815, 3, { 0x0F, 0xBF, 0xC9 }, { 0x90, 0x90, 0x90 } }, // Magic guard. movsx ecx, cx
		{ 0x0097A30B, 0x0097A327, 4, { 0x0F, 0xBF, 0x45, 0xF0 }, { 0x8B, 0x45, 0xF0, 0x90 } }, // Automatic potion of the pet
		{ 0x00986C60, 0x00986C72, 3, { 0x0F, 0xBF, 0xC0 }, { 0x90, 0x90, 0x90 } },
		{ 0x00A1F578, 0x00A1F57D, 3, { 0x0F, 0xBF, 0xC0 }, { 0x90, 0x90, 0x90 } },
		// Max MP without equipment and buffs
		{ 0x004F025C }, // Both encode it as a short
		{ 0x004F07CC },
		{ 0x004F0B72, 0x004F0BF6, 4, { 0x0F, 0xBF, 0x4D, 0xDC }, { 0x8B, 0x4D, 0xDC, 0x90 } },
		{ 0x007844B0, 0x007844B7, 3, { 0x0F, 0xBF, 0xC8 }, { 0x8B, 0xC8, 0x90 } }, // Start of the total
		{ 0x007906D2 }, // Full MP after a level up
		{ 0x008DB5ED, 0x008DB609, 3, { 0x0F, 0xBF, 0xCB }, { 0x8B, 0xCB, 0x90 } }, // Stat window, until the end
		{ 0x008DB820, 0x008DB87C, 4, { 0x0F, 0xBF, 0x4D, 0xEC }, { 0x8B, 0x4D, 0xEC, 0x90 } },
		{ 0x008DC01A, 0x008DC037, 4, { 0x0F, 0xBF, 0x4D, 0x08 }, { 0x8B, 0x4D, 0x08, 0x90 } },
		{ 0x008DD006, 0x008DD05E, 4, { 0x0F, 0xBF, 0x4D, 0xDC }, { 0x8B, 0x4D, 0xDC, 0x90 } },
		{ 0x008DD55D, 0x008DD57A, 4, { 0x0F, 0xBF, 0x4D, 0xD0 }, { 0x8B, 0x4D, 0xD0, 0x90 } },
		{ 0x008DDCC1, 0x008DBB73, 3, { 0x0F, 0xBF, 0xC0 }, { 0x90, 0x90, 0x90 } },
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
		// MP, in the same order
		0x004F04F7,
		0x004F0A0C,
		0x0076E325,
		0x007906DE,
		0x0098707A,
		// Max MP
		0x004F050B,
		0x004F0A26,
	};

	// Total max HP and MP with equipment and buffs. The client limits them to 30000 after the percentage, so the limit
	// moves there
	const DWORD kTotalWrites[] = { 0x00784864, 0x0078488E };
	const DWORD kTotalLimit = 0x0078489F;
	const BYTE kTotalCode[] = {
		0xBB, 0x30, 0x75, 0x00, 0x00, // mov ebx, 30000
		0x3B, 0xC3, 0x59, 0x59, // cmp eax, ebx; pop ecx; pop ecx
		0x7E, 0x0D, // jle
	};
	const size_t kTotalJump = 9;
	const DWORD kTotalMpLimit = 0x007848C3;
	const size_t kTotalMpCode = 5; // The same code for MP, without the mov
	const BYTE kJmp = 0xEB;

	// More max HP or MP with a level or an ability point, calculated by the client itself
	const DWORD kAddHp = 0x00790C05;
	const DWORD kAddHpEnd = 0x00790C4C;
	const BYTE kAddHpCode[] = {
		0x8B, 0x45, 0x08, 0xFF, 0x70, 0x6F, // mov eax, [ebp + 8]; push [eax + 6Fh]
		0x8D, 0x78, 0x6B, 0x57, // lea edi, [eax + 6Bh]; push edi
		0xE8, 0xA7, 0x48, 0xCE, 0xFF, // call kReadShort
		0x66, 0x3B, 0xC6, 0x59, 0x59, 0x7D, 0x31, // cmp ax, si; pop ecx; pop ecx; jge kAddHpEnd
	};
	const DWORD kAddMp = 0x00790C52;
	const DWORD kAddMpEnd = 0x00790C99;
	const BYTE kAddMpCode[] = {
		0x8B, 0x45, 0x08, 0xFF, 0x70, 0x7F, // mov eax, [ebp + 8]; push [eax + 7Fh]
		0x8D, 0x78, 0x7B, 0x57, // lea edi, [eax + 7Bh]; push edi
		0xE8, 0x5A, 0x48, 0xCE, 0xFF, // call kReadShort
		0x66, 0x3B, 0xC6, 0x59, 0x59, 0x7D, 0x31, // cmp ax, si; pop ecx; pop ecx; jge kAddMpEnd
	};

	// The buttons for more max HP and MP in the stat window. cmp eax, 30000
	const DWORD kButtonLimits[] = { 0x008DCCA8, 0x008DCD3C };
	const BYTE kButtonCode[] = { 0x3D, 0x30, 0x75, 0x00, 0x00 };

	static const DWORD dwKey = (DWORD)__rdtsc();

	DWORD GetChecksum(DWORD dwData) {
		return _rotl(dwData * 0x9E3779B1, 13) ^ ~dwKey;
	}

	// The client copies data and checksum as they are, so a value can't depend on its address
	DWORD __fastcall WriteValue(int nValue, DWORD* pData) {
		*pData = (DWORD)nValue ^ dwKey;
		return GetChecksum(*pData);
	}

	int __cdecl ReadValue(const DWORD* pData, DWORD dwChecksum) {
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
		return nReal <= 0 ? nValue : min(nReal, kLimit);
	}

	template <int Tail::* pValue>
	int __fastcall DecodeValue(void* iPacket) {
		const int nValue = CInPacket__Decode2(iPacket);
		const Tail* pTail = GetTail(iPacket);
		return pTail == nullptr ? nValue : Select(nValue, pTail->*pValue);
	}

	const struct {
		DWORD dwCall;
		int(__fastcall* pDecode)(void* iPacket);
	} kDecodes[] = {
		// All stats of a character
		{ 0x004F04C5, DecodeValue<&Tail::nHp> },
		{ 0x004F04D9, DecodeValue<&Tail::nMaxHp> },
		{ 0x004F04ED, DecodeValue<&Tail::nMp> },
		{ 0x004F0501, DecodeValue<&Tail::nMaxMp> },
		// Changed stats
		{ 0x004F09CE, DecodeValue<&Tail::nHp> },
		{ 0x004F09E8, DecodeValue<&Tail::nMaxHp> },
		{ 0x004F0A02, DecodeValue<&Tail::nMp> },
		{ 0x004F0A1C, DecodeValue<&Tail::nMaxMp> },
		// Entering a map
		{ 0x0077BD8C, DecodeValue<&Tail::nHp> },
	};

	DWORD __fastcall WriteTotal(int nValue, void* pData) {
		return WriteInt(min(nValue, kLimit), pData);
	}

	template <size_t uOffset, int nMin>
	BOOL __stdcall AddMax(BYTE* pStat, int nDelta) {
		DWORD* pData = (DWORD*)(pStat + uOffset);
		const int nMax = ReadValue(pData, pData[1]);
		if (nMax >= kLimit) {
			return FALSE;
		}
		pData[1] = WriteValue(min(max(nMax + nDelta, nMin), kLimit), pData);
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
		for (const auto& decode : kDecodes) {
			if (!IsCall(decode.dwCall, kDecode2)) {
				return false;
			}
		}
		for (DWORD dwCall : kTotalWrites) {
			if (!IsCall(dwCall, kWriteInt)) {
				return false;
			}
		}
		for (DWORD dwAddress : kButtonLimits) {
			if (!IsCode(dwAddress, kButtonCode, sizeof(kButtonCode))) {
				return false;
			}
		}
		return IsCode(kTotalLimit, kTotalCode, sizeof(kTotalCode)) &&
			IsCode(kTotalMpLimit, kTotalCode + kTotalMpCode, sizeof(kTotalCode) - kTotalMpCode) &&
			IsCode(kAddHp, kAddHpCode, sizeof(kAddHpCode)) && IsCode(kAddMp, kAddMpCode, sizeof(kAddMpCode)) && FindPetUse() != 0;
	}

	bool WriteAdd(DWORD dwAdd, DWORD dwEnd, BYTE bDelta, const void* pAddMax) {
		BYTE code[sizeof(kAddHpCode)] = {
			0xFF, 0x75, bDelta, // push [ebp + bDelta], the difference
			0xFF, 0x75, 0x08, // push [ebp + 8]
			0xE8, 0, 0, 0, 0, // call pAddMax
			0x85, 0xC0, 0x74, 0x03, // test eax, eax; jz
			0x6A, 0x01, 0x5B, // push 1; pop ebx, the stats have changed
			0xEB, (BYTE)(dwEnd - (dwAdd + 20)), // jmp dwEnd
			0x90, 0x90,
		};
		*(DWORD*)(code + 7) = (DWORD)pAddMax - (dwAdd + 11);
		return WriteMemory(dwAdd, code, sizeof(code));
	}
}

namespace MaxHp {
	bool Raise() {
		if (!CheckClient()) {
			DEBUG(L"Unable to match the HP and MP of the client");
			return false;
		}
		// No player exists yet, so nothing is stored in the old format. Every place has to change, a part of them is useless
		bool bWritten = WriteMemory(FindPetUse(), kPetPatch, sizeof(kPetPatch));
		for (const auto& read : kReads) {
			bWritten &= WriteCall(read.dwCall, ReadValue);
			if (read.dwUse != 0) {
				bWritten &= WriteMemory(read.dwUse, read.patch, read.size);
			}
		}
		for (DWORD dwCall : kWrites) {
			bWritten &= WriteCall(dwCall, WriteValue);
		}
		for (const auto& decode : kDecodes) {
			bWritten &= WriteCall(decode.dwCall, decode.pDecode);
		}
		for (DWORD dwCall : kTotalWrites) {
			bWritten &= WriteCall(dwCall, WriteTotal);
		}
		bWritten &= WriteMemory(kTotalLimit + kTotalJump, &kJmp, sizeof(kJmp));
		bWritten &= WriteMemory(kTotalMpLimit + kTotalJump - kTotalMpCode, &kJmp, sizeof(kJmp));
		bWritten &= WriteAdd(kAddHp, kAddHpEnd, 0xF8, AddMax<kMaxHpOffset, kMinHp>);
		bWritten &= WriteAdd(kAddMp, kAddMpEnd, 0xF4, AddMax<kMaxMpOffset, kMinMp>);
		for (DWORD dwAddress : kButtonLimits) {
			bWritten &= WriteMemory(dwAddress + 1, &kLimit, sizeof(kLimit));
		}
		return bWritten;
	}
}
