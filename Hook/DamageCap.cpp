#include "pch.h"
#include "CashShop.h"
#include "DamageCap.h"
#include "DamageSkin.h"
#include "EquipSkill.h"
#include "ErrorLog.h"
#include "ItemMaker.h"
#include "ServerOptions.h"

namespace {
	// The client keeps the damage of a hit in a signed 32-bit value everywhere: in the attack, in every packet and on the
	// screen. To go beyond it, the value becomes a code once the server has announced a cap. A code is always positive and
	// a higher damage has a higher code, so every comparison of the client is still right, and so is the top bit, which
	// marks a critical hit in packets. DamageCode.java of Frija-v113 must use the same format:
	// - Less than 2^30: the damage itself
	// - 2^30 and more: 5 bits exponent and 25 bits mantissa, rounded down
	// - 0x7FFFFFFF: exactly the cap
	const DWORD kCodeFlag = 0x40000000;
	const DWORD kCodeCap = 0x7FFFFFFF;
	const int kMantissaBits = 25;
	const int kExponentShift = 5;
	const __int64 kMaxCap = 999999999999999;

	// DAMAGE_CAP in send.ini of Frija-v113: the cap as a 64-bit value. The client ignores unknown packets.
	// This hook also receives DAMAGE_SKIN, CLIENT_OPTIONS and CS_ITEM_ROWS, so those depend on it as well
	const WORD kCapOpcode = 0x7D01;
	const size_t kPacketBufferOffset = 0x8; // CInPacket
	const size_t kPacketLengthOffset = 0xC;
	const size_t kPacketReadOffset = 0x14;

	const double kOriginalCap = 199999.0;
	const DWORD kOriginalCapAddress = 0x00B1CE28;
	// The operands that read the cap for an attack of the player. The others are for damage the player takes, and for snipe,
	// whose damage is the original cap minus a random number
	const DWORD kCapOperands[] = {
		0x007934EA, 0x007934F7, // CalcDamage::PDamage
		0x00793788, 0x00793795, // Its part for skills
		0x00794195, 0x007941A2, // CalcDamage::MDamage
	};

	// TMS113 __int64 _ftol(double)
	const DWORD kFtol = 0x00A8BB34;
	// The calls that turn the final damage into an integer
	const DWORD kFtolCalls[] = {
		0x007934FD, // CalcDamage::PDamage
		0x007914FD, // Snipe
		0x007941A8, // CalcDamage::MDamage
		0x00794754, // Summon, physical
		0x00794A2D, // Summon, magic
		0x0096C8D4, // Aran, weaker with every monster
	};

	// Shadow partner repeats a part of the damage of the first half of the hits
	const DWORD kShadowDamage[] = { 0x007931C9, 0x00793202 };
	const BYTE kShadowCode[] = {
		0x8B, 0x04, 0x01, // mov eax, [ecx + eax]
		0x0F, 0xAF, 0xC2, // imul eax, edx
		0x6A, 0x64, 0x99, 0x5F, 0xF7, 0xFF, // push 64h, cdq, pop edi, idiv edi
		0x89, 0x45, 0xF8, 0xDB, 0x45, 0xF8, // mov [ebp - 8], eax, fild [ebp - 8]
	};

	// In CUserLocal::TryDoingMeleeAttack
	const DWORD kAranDamage = 0x0096C895;
	const BYTE kAranCode[] = {
		0xDB, 0x44, 0x81, 0x18, // fild [ecx + eax * 4 + 18h]
		0x8B, 0x85, 0xE8, 0xF5, 0xFF, 0xFF, // mov eax, [ebp - 0A18h]
	};

	// Some skills hit every monster with another percentage of the calculated damage: 3101005, 3201005, 3221001, 2221006 and
	// 5121002. The factor is on the FPU stack and stays there for all 15 hits
	const DWORD kScaleDamage = 0x00766523;
	const DWORD kScaleCall = 0x00766527;
	const BYTE kScaleCode[] = {
		0xDB, 0x06, // fild [esi]
		0xD8, 0xC9, // fmul st(1)
	};

	// The highest attack in the stat window and its detail window
	const DWORD kRangeLimits[] = { 0x0071F13F, 0x008D30AE };
	const BYTE kRangeOpcodes[] = { 0xB9, 0xB8 }; // mov ecx, mov eax

	// TMS113 ZXString<char> *__cdecl ZXString<char>::Format(ZXString<char> *this, const char *sFormat, ...)
	const DWORD kFormat = 0x004469F4;
	const DWORD kFormatCall = 0x004382DC; // CAnimationDisplayer::Effect_HP
	static auto ZXString__Format = reinterpret_cast<void*(__cdecl*)(void* pString, const char* sFormat, ...)>(kFormat);

	const DWORD kProcessPacket = 0x0049D4C5;

	static double dCap = kOriginalCap; // Read by the code of the client
	static __int64 nServerCap = 0; // 0 until the server announces it. Codes are only used after that

	__int64 DecodeDamage(DWORD dwCode) {
		if (nServerCap == 0 || (int)dwCode < (int)kCodeFlag) {
			return (int)dwCode;
		}
		if (dwCode == kCodeCap) {
			return nServerCap;
		}
		const DWORD dwMantissa = dwCode & ((1 << kMantissaBits) - 1);
		const int nExponent = (dwCode & ~kCodeFlag) >> kMantissaBits;
		return (__int64)(dwMantissa | (1 << kMantissaBits)) << (nExponent + kExponentShift);
	}

	int __stdcall EncodeDamage(double dDamage) {
		if (nServerCap == 0) {
			return (int)(__int64)dDamage;
		}
		// Summons, snipe and the Aran calculation don't compare with the cap themselves
		const __int64 nDamage = dDamage >= (double)nServerCap ? nServerCap : (__int64)dDamage;
		if (nDamage < kCodeFlag) {
			return (int)nDamage;
		}
		if (nDamage == nServerCap) {
			return kCodeCap;
		}
		int nExponent = 0;
		while ((nDamage >> (nExponent + kExponentShift + kMantissaBits)) > 1) {
			nExponent++;
		}
		const DWORD dwMantissa = (DWORD)(nDamage >> (nExponent + kExponentShift)) & ((1 << kMantissaBits) - 1);
		return kCodeFlag | (nExponent << kMantissaBits) | dwMantissa;
	}

	double __stdcall DecodeToDouble(DWORD dwCode) {
		return (double)DecodeDamage(dwCode);
	}

	double __stdcall DecodePercent(DWORD dwCode, int nPercent) {
		return (double)(DecodeDamage(dwCode) * nPercent / 100);
	}

	int __stdcall ScaleDamage(double dFactor, DWORD dwCode) {
		return EncodeDamage((double)DecodeDamage(dwCode) * dFactor);
	}

	// Takes the damage from the FPU stack, the same as _ftol
	__declspec(naked) void Ftol_Hook() {
		__asm {
			push ecx
			sub esp, 8
			fstp qword ptr [esp]
			call EncodeDamage
			pop ecx
			cdq
			ret
		}
	}

	// The damage of the first hit is on the stack and the percentage in edx
	__declspec(naked) void ShadowDamage_Hook() {
		__asm {
			push ecx
			push edx
			push dword ptr [esp + 0xC]
			call DecodePercent
			pop ecx
			ret 4
		}
	}

	__declspec(naked) void AranDamage_Hook() {
		__asm {
			push dword ptr [ecx + eax * 4 + 0x18]
			call DecodeToDouble
			mov eax, dword ptr [ebp - 0xA18] // Number of monsters, replaced by the call
			ret
		}
	}

	// The damage is on the stack. The factor must stay in st(0), the client uses it again for the next hit
	__declspec(naked) void ScaleDamage_Hook() {
		__asm {
			push dword ptr [esp + 4]
			sub esp, 8
			fst qword ptr [esp]
			call ScaleDamage
			ret 4
		}
	}

	void* __cdecl Format_Hook(void* pString, const char* sFormat, int nDamage) {
		if (nServerCap == 0 || nDamage < (int)kCodeFlag) {
			return ZXString__Format(pString, sFormat, nDamage);
		}
		char sDamage[24];
		sprintf_s(sDamage, "%lld", DecodeDamage(nDamage));
		return ZXString__Format(pString, "%s", sDamage);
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

	bool WriteCall(DWORD dwAddress, void* pTarget) {
		BYTE code[5] = { 0xE8 };
		*(DWORD*)(code + 1) = (DWORD)pTarget - (dwAddress + sizeof(code));
		return WriteMemory(dwAddress, code, sizeof(code));
	}

	bool IsCallTo(DWORD dwCall, DWORD dwTarget) {
		return *(const BYTE*)dwCall == 0xE8 && dwCall + 5 + *(const DWORD*)(dwCall + 1) == dwTarget;
	}

	bool SetCap(__int64 nCap) {
		dCap = (double)nCap;
		const int nLimit = nCap > INT_MAX ? INT_MAX : (int)nCap;
		bool bWritten = true;
		for (DWORD dwAddress : kRangeLimits) {
			bWritten &= WriteMemory(dwAddress + 1, &nLimit, sizeof(nLimit));
		}
		return bWritten;
	}

	// TMS113 void __thiscall CClientSocket::ProcessPacket(CClientSocket *this, CInPacket *iPacket)
	static void(__thiscall* _CClientSocket__ProcessPacket)(void* ecx, void* iPacket) = nullptr;
	void __fastcall CClientSocket__ProcessPacket_Hook(void* ecx, void* edx, void* iPacket) {
		const BYTE* pPacket = (const BYTE*)iPacket;
		const DWORD dwLength = *(const WORD*)(pPacket + kPacketLengthOffset);
		const DWORD dwRead = *(const DWORD*)(pPacket + kPacketReadOffset);
		int nOpcode = -1;
		if (dwRead <= dwLength && dwLength - dwRead >= sizeof(WORD)) {
			const BYTE* pData = *(const BYTE* const*)(pPacket + kPacketBufferOffset) + dwRead;
			const DWORD dwSize = dwLength - dwRead - sizeof(WORD); // After the opcode
			nOpcode = *(const WORD*)pData;
			pData += sizeof(WORD);
			ErrorLog::OnReceive(nOpcode, dwSize);
			// The packets of Frija-v113 that the client doesn't know. One that is too short goes to the client, which ignores it
			if (nOpcode == kCapOpcode && dwSize >= sizeof(__int64)) {
				const __int64 nCap = *(const __int64*)pData;
				if (nCap > 0 && nCap <= kMaxCap) {
					nServerCap = nCap;
					if (!SetCap(nCap)) {
						DEBUG(L"Unable to change the limit of the attack range");
					}
				}
				return;
			}
			if (nOpcode == DamageSkin::kOpcode && dwSize >= DamageSkin::kSize) {
				DamageSkin::OnPacket(pData);
				return;
			}
			if (nOpcode == ServerOptions::kOpcode && dwSize >= ServerOptions::kSize) {
				ServerOptions::OnPacket(pData);
				return;
			}
			if (nOpcode == CashShop::kOpcode && dwSize >= CashShop::kSize) {
				CashShop::OnPacket(pData, dwSize);
				return;
			}
			if (nOpcode == EquipSkill::kOpcode && dwSize >= EquipSkill::kSize) {
				EquipSkill::OnPacket(pData, dwSize);
				return;
			}
			if (nOpcode == ItemMaker::kOpcode && dwSize >= ItemMaker::kSize) {
				ItemMaker::OnPacket(pData, dwSize);
				return;
			}
		}
		ErrorLog::PacketScope scope(nOpcode);
		_CClientSocket__ProcessPacket(ecx, iPacket);
	}

	// Nothing is changed unless all code is where it should be
	bool CheckClient() {
		const BYTE processPacket[] = { 0xB8, 0xC8, 0xAD, 0xAA, 0x00, 0xE8, 0x4D, 0xD3, 0x5E, 0x00 };
		if (memcmp((const void*)kProcessPacket, processPacket, sizeof(processPacket)) != 0 || !IsCallTo(kFormatCall, kFormat)) {
			return false;
		}
		for (DWORD dwAddress : kCapOperands) {
			// fcom or fld
			const BYTE opcode = *(const BYTE*)dwAddress;
			const BYTE mode = *(const BYTE*)(dwAddress + 1);
			if (!(opcode == 0xDC && mode == 0x15 || opcode == 0xDD && mode == 0x05) || *(const DWORD*)(dwAddress + 2) != kOriginalCapAddress) {
				return false;
			}
		}
		for (DWORD dwCall : kFtolCalls) {
			if (!IsCallTo(dwCall, kFtol)) {
				return false;
			}
		}
		for (DWORD dwAddress : kShadowDamage) {
			if (memcmp((const void*)dwAddress, kShadowCode, sizeof(kShadowCode)) != 0) {
				return false;
			}
		}
		if (memcmp((const void*)kScaleDamage, kScaleCode, sizeof(kScaleCode)) != 0 || !IsCallTo(kScaleCall, kFtol)) {
			return false;
		}
		for (size_t i = 0; i < _countof(kRangeLimits); i++) {
			if (*(const BYTE*)kRangeLimits[i] != kRangeOpcodes[i] || *(const int*)(kRangeLimits[i] + 1) != (int)kOriginalCap) {
				return false;
			}
		}
		return memcmp((const void*)kAranDamage, kAranCode, sizeof(kAranCode)) == 0 && *(const double*)kOriginalCapAddress == kOriginalCap;
	}
}

namespace DamageCap {
	bool Hook(const double cap) {
		if (!CheckClient()) {
			DEBUG(L"Unable to match the damage functions of the client");
			return false;
		}
		// The code that reads the damage comes first, so that a failure never leaves a code that nobody understands
		SADDR(&_CClientSocket__ProcessPacket, kProcessPacket);
		bool bWritten = WriteCall(kFormatCall, Format_Hook);
		for (DWORD dwAddress : kShadowDamage) {
			BYTE code[sizeof(kShadowCode)] = {
				0xFF, 0x34, 0x01, // push [ecx + eax]
				0xE8, 0, 0, 0, 0, // call ShadowDamage_Hook
				0x6A, 0x64, 0x5F, // push 64h, pop edi
				0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90,
			};
			*(DWORD*)(code + 4) = (DWORD)ShadowDamage_Hook - (dwAddress + 8);
			bWritten &= WriteMemory(dwAddress, code, sizeof(code));
		}
		BYTE aran[sizeof(kAranCode)] = { 0xE8, 0, 0, 0, 0, 0x90, 0x90, 0x90, 0x90, 0x90 };
		*(DWORD*)(aran + 1) = (DWORD)AranDamage_Hook - (kAranDamage + 5);
		bWritten &= WriteMemory(kAranDamage, aran, sizeof(aran));
		BYTE scale[] = {
			0xFF, 0x36, // push [esi]
			0xE8, 0, 0, 0, 0, // call ScaleDamage_Hook
			0x90, 0x90,
		};
		*(DWORD*)(scale + 3) = (DWORD)ScaleDamage_Hook - (kScaleDamage + 7);
		bWritten &= WriteMemory(kScaleDamage, scale, sizeof(scale));
		for (DWORD dwCall : kFtolCalls) {
			bWritten &= WriteCall(dwCall, Ftol_Hook);
		}
		const DWORD dwCap = (DWORD)&dCap;
		for (DWORD dwAddress : kCapOperands) {
			bWritten &= WriteMemory(dwAddress + 2, &dwCap, sizeof(dwCap));
		}
		// Without an announcement damage is a plain number, so it can't be higher than the client can hold
		if (cap > 0) {
			bWritten &= SetCap(cap > INT_MAX ? INT_MAX : (__int64)cap);
		}
		return bWritten && SHOOK(true, &_CClientSocket__ProcessPacket, CClientSocket__ProcessPacket_Hook);
	}

	__int64 Decode(DWORD dwCode) {
		return DecodeDamage(dwCode);
	}
}
