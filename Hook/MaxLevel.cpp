#include "pch.h"
#include "MaxLevel.h"

namespace {
	const int kLimit = 999; // server.MaxLevel.MAX of Frija-v113 must be the same. The status bar has space for three digits
	const int kMaxByte = 255;

	// LevelTail.java of Frija-v113 writes the real level behind the last field of a packet, because the field has 8 bits:
	// int level, int mark. In changed stats the tail of MaxHp can follow it. Both sides must keep the same format
	const DWORD kTailMark = 0xC84C564C;
	const DWORD kHpTailMark = 0xC8504D50; // MaxHp
	const size_t kHpTailSize = 20;
	struct Tail {
		int nLevel;
		DWORD dwMark;
	};
	// All stats of a character come several times in one packet, so they can't have a tail. There the level is a short in the
	// last 2 bytes of the name, which has 15 bytes and ends before them. The level field is 34 bytes behind the name
	const size_t kNameLevelDistance = 36;
	const size_t kPacketBufferOffset = 0x8; // CInPacket
	const size_t kPacketLengthOffset = 0xC;
	const size_t kPacketReadOffset = 0x14;

	const DWORD kReadByte = 0x004F5939; // BYTE __cdecl (const void* pData, DWORD dwChecksum), throws if it doesn't match
	const DWORD kWriteByte = 0x004F597F; // DWORD __fastcall (BYTE nValue, void* pData), returns the checksum
	const DWORD kDecode1 = 0x004066C9; // BYTE __thiscall CInPacket::Decode1()
	const DWORD kGetLevel = 0x008E8FDE; // BYTE __thiscall GW_CharacterStat::GetLevel()
	static auto WriteByte = reinterpret_cast<DWORD(__fastcall*)(BYTE nValue, void* pData)>(kWriteByte);
	static auto CInPacket__Decode1 = reinterpret_cast<BYTE(__thiscall*)(void* ecx)>(kDecode1);

	const size_t kLevelOffset = 0x35; // GW_CharacterStat: 2 bytes of data and 4 bytes of checksum
	const size_t kLevelChecksumOffset = 0x37;

	// A level above 255 is stored as its low byte in the format of the client, with this added to the checksum for every 256.
	// The client's own function would end the game because of the checksum, so it is hooked
	const DWORD kHighStep = 0x010001F3;

	DWORD GetChecksum(const BYTE* pData) {
		return _rotr(pData[0] ^ 0xBAADF00D, 5) + pData[1];
	}

	static BYTE(__cdecl* _ReadByte)(const BYTE* pData, DWORD dwChecksum) = reinterpret_cast<BYTE(__cdecl*)(const BYTE*, DWORD)>(kReadByte);

	int __cdecl ReadLevel(const BYTE* pData, DWORD dwChecksum) {
		const int nLow = pData[0] ^ pData[1];
		const DWORD dwExtra = dwChecksum - GetChecksum(pData);
		if (dwExtra == 0) {
			return nLow;
		}
		if (dwExtra % kHighStep == 0 && dwExtra / kHighStep <= (kLimit >> 8)) {
			return (int)(dwExtra / kHighStep) << 8 | nLow;
		}
		return _ReadByte(pData, dwChecksum); // Throws, the same as for every other changed value
	}

	// The client uses only 8 bits of the result. Everything that isn't in kPatches only compares the level with a requirement,
	// so 255 is right for every higher level. The other values in this format are never above 255
	int __cdecl ReadByte_Hook(const BYTE* pData, DWORD dwChecksum) {
		return min(ReadLevel(pData, dwChecksum), kMaxByte);
	}

	DWORD __fastcall WriteLevel(int nLevel, BYTE* pData) {
		return WriteByte((BYTE)nLevel, pData) + (DWORD)(nLevel >> 8) * kHighStep;
	}

	int __fastcall GetLevel(const BYTE* pStat) {
		return ReadLevel(pStat + kLevelOffset, *(const DWORD*)(pStat + kLevelChecksumOffset));
	}

	bool IsHigh(int nLevel) {
		return nLevel > kMaxByte && nLevel <= kLimit;
	}

	int __fastcall DecodeStatLevel(void* iPacket) {
		const BYTE* pBuffer = *(const BYTE* const*)((const BYTE*)iPacket + kPacketBufferOffset);
		const DWORD dwRead = *(const DWORD*)((const BYTE*)iPacket + kPacketReadOffset);
		const int nLevel = CInPacket__Decode1(iPacket);
		if (nLevel != kMaxByte || dwRead < kNameLevelDistance) {
			return nLevel;
		}
		const int nReal = *(const WORD*)(pBuffer + dwRead - kNameLevelDistance);
		return IsHigh(nReal) ? nReal : nLevel;
	}

	int __fastcall DecodeTailLevel(void* iPacket) {
		const int nLevel = CInPacket__Decode1(iPacket);
		const BYTE* pBuffer = *(const BYTE* const*)((const BYTE*)iPacket + kPacketBufferOffset);
		const DWORD dwLength = *(const WORD*)((const BYTE*)iPacket + kPacketLengthOffset);
		const DWORD dwRead = *(const DWORD*)((const BYTE*)iPacket + kPacketReadOffset);
		if (nLevel != kMaxByte || dwRead > dwLength) {
			return nLevel;
		}
		size_t uLeft = dwLength - dwRead;
		const BYTE* pEnd = pBuffer + dwLength;
		if (uLeft >= kHpTailSize && *(const DWORD*)(pEnd - sizeof(DWORD)) == kHpTailMark) {
			uLeft -= kHpTailSize;
			pEnd -= kHpTailSize;
		}
		if (uLeft < sizeof(Tail)) {
			return nLevel;
		}
		const Tail* pTail = (const Tail*)(pEnd - sizeof(Tail));
		return pTail->dwMark == kTailMark && IsHigh(pTail->nLevel) ? pTail->nLevel : nLevel;
	}

	const struct {
		DWORD dwCall;
		DWORD dwOriginal;
		const void* pTarget;
	} kCalls[] = {
		// All stats of a character
		{ 0x004F044D, kDecode1, DecodeStatLevel },
		{ 0x004F0457, kWriteByte, WriteLevel },
		// Changed stats
		{ 0x004F0932, kDecode1, DecodeTailLevel },
		{ 0x004F093C, kWriteByte, WriteLevel },
		// Character window
		{ 0x00A3FD24, kDecode1, DecodeTailLevel },
		// A text with the level
		{ 0x0063C118, kReadByte, ReadLevel },
		// Start of the stats with equipment and buffs
		{ 0x007843C6, kReadByte, ReadLevel },
		// Stat window
		{ 0x008D5777, kReadByte, ReadLevel },
		// Status bar
		{ 0x008E8EB4, kGetLevel, GetLevel },
		// Character selection
		{ 0x009CB942, kReadByte, ReadLevel },
		{ 0x009C0503, kGetLevel, GetLevel },
		// Changed stats: before and after, to notice a level up, and the quests that start with the level
		{ 0x00A3C296, kReadByte, ReadLevel },
		{ 0x00A3C2F2, kReadByte, ReadLevel },
		{ 0x00A3C47A, kReadByte, ReadLevel },
		{ 0x00A3C603, kReadByte, ReadLevel },
		{ 0x00A3C63B, kGetLevel, GetLevel },
	};

	// The instructions behind these calls that use only 8 bits
	const struct {
		DWORD dwAddress;
		size_t size;
		BYTE original[9];
		BYTE patch[9];
	} kPatches[] = {
		{ 0x004F0455, 2, { 0x8A, 0xC8 }, { 0x8B, 0xC8 } }, // mov cl, al
		{ 0x004F093A, 2, { 0x8A, 0xC8 }, { 0x8B, 0xC8 } },
		{ 0x0063C11F, 3, { 0x0F, 0xB6, 0xC0 }, { 0x0F, 0xB7, 0xC0 } }, // movzx eax, al
		{ 0x007843CD, 4, { 0x33, 0xC9, 0x8A, 0xC8 }, { 0x0F, 0xB7, 0xC8, 0x90 } }, // xor ecx, ecx; mov cl, al
		{ 0x008D577E, 3, { 0x88, 0x45, 0x0B }, { 0x89, 0x45, 0x08 } }, // mov [ebp + 0Bh], al, nothing else uses [ebp + 8] here
		{ 0x008D5796, 4, { 0x0F, 0xB6, 0x4D, 0x0B }, { 0x8B, 0x4D, 0x08, 0x90 } }, // movzx ecx, byte ptr [ebp + 0Bh]
		{ 0x008E8EB9, 3, { 0x0F, 0xB6, 0xC0 }, { 0x0F, 0xB7, 0xC0 } },
		{ 0x009CB94C, 3, { 0x0F, 0xB6, 0xC0 }, { 0x0F, 0xB7, 0xC0 } },
		{ 0x009C0508, 3, { 0x0F, 0xB6, 0xC0 }, { 0x0F, 0xB7, 0xC0 } },
		{ 0x00A3C29E, 3, { 0x0F, 0xB6, 0xF8 }, { 0x0F, 0xB7, 0xF8 } }, // movzx edi, al
		{ 0x00A3C2F7, 3, { 0x0F, 0xB6, 0xC0 }, { 0x0F, 0xB7, 0xC0 } },
		{ 0x00A3C47F, 3, { 0x0F, 0xB6, 0xC0 }, { 0x0F, 0xB7, 0xC0 } },
		{ 0x00A3C609, 3, { 0x0F, 0xB6, 0xC0 }, { 0x0F, 0xB7, 0xC0 } },
		{ 0x00A3C640, 3, { 0x0F, 0xB6, 0xC0 }, { 0x0F, 0xB7, 0xC0 } },
		// Character window: +4C8h is a byte with an unused byte behind it, and the job at +4CAh is written afterwards
		{ 0x00A3FD2B, 3, { 0x88, 0x45, 0xC4 }, { 0x89, 0x45, 0xC4 } }, // mov [ebp - 3Ch], al
		{ 0x00919590, 9, { 0x8A, 0x45, 0x10, 0x88, 0x86, 0xC8, 0x04, 0x00, 0x00 }, // mov al, [ebp + 10h]; mov [esi + 4C8h], al
			{ 0x8B, 0x45, 0x10, 0x89, 0x86, 0xC8, 0x04, 0x00, 0x00 } },
		{ 0x00916868, 7, { 0x0F, 0xB6, 0x8E, 0xC8, 0x04, 0x00, 0x00 }, { 0x0F, 0xB7, 0x8E, 0xC8, 0x04, 0x00, 0x00 } }, // movzx ecx
	};

	// cmp eax, 200 before the experience of a level is read from the table, in its function and where the compiler inlined it.
	// Above it the client uses 2147483647, but the entry of level 200 itself is 0
	const DWORD kExpLimits[] = { 0x007904AA, 0x00790577, 0x007905B7, 0x00790641, 0x00790CEF };
	const BYTE kExpCode[] = { 0x3D, 0xC8, 0x00, 0x00, 0x00 };
	const BYTE kLastExpLevel = 199;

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

	// Nothing is changed unless every place is where it should be
	bool CheckClient() {
		// The start of both functions, up to the constant that GetChecksum uses
		const BYTE readCode[] = { 0x55, 0x8B, 0xEC, 0x8B, 0x4D, 0x08, 0x0F, 0xB6, 0x01, 0x0F, 0xB6, 0x49, 0x01, 0x53, 0x8A, 0xD8,
			0x35, 0x0D, 0xF0, 0xAD, 0xBA, 0x6A, 0x05 };
		const BYTE writeCode[] = { 0x53, 0x8A, 0xD9, 0x56, 0xB9 };
		if (memcmp((const void*)kReadByte, readCode, sizeof(readCode)) != 0 ||
			memcmp((const void*)kWriteByte, writeCode, sizeof(writeCode)) != 0) {
			return false;
		}
		for (const auto& call : kCalls) {
			if (!IsCall(call.dwCall, call.dwOriginal)) {
				return false;
			}
		}
		for (const auto& patch : kPatches) {
			if (memcmp((const void*)patch.dwAddress, patch.original, patch.size) != 0) {
				return false;
			}
		}
		return true;
	}
}

namespace MaxLevel {
	bool FixExp() {
		for (DWORD dwAddress : kExpLimits) {
			if (memcmp((const void*)dwAddress, kExpCode, sizeof(kExpCode)) != 0) {
				DEBUG(L"Unable to match the experience table of the client");
				return false;
			}
		}
		bool bWritten = true;
		for (DWORD dwAddress : kExpLimits) {
			bWritten &= WriteMemory(dwAddress + 1, &kLastExpLevel, sizeof(kLastExpLevel));
		}
		return bWritten;
	}

	bool Raise() {
		if (!CheckClient()) {
			DEBUG(L"Unable to match the level of the client");
			return false;
		}
		// The hook comes first: without it a level above 255 must never be stored
		if (!SHOOK(true, &_ReadByte, ReadByte_Hook)) {
			return false;
		}
		bool bWritten = true;
		for (const auto& patch : kPatches) {
			bWritten &= WriteMemory(patch.dwAddress, patch.patch, patch.size);
		}
		for (const auto& call : kCalls) {
			bWritten &= WriteCall(call.dwCall, call.pTarget);
		}
		return bWritten;
	}
}
