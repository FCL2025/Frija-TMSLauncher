#include "pch.h"
#include "Chair.h"
#include "ItemPath.h"
#include "ResMan.h"

#include <unordered_map>

namespace {
	// The mounts of riding chairs, 1983xxx and 1984xxx. TMS113 only knows mounts by id / 10000 being 190 or 193,
	// in 59 places, so the avatar rides a stand-in id of kind 193 instead: 1936000 + (id - 1983000).
	// No mount of TMS uses 1936xxx or 1937xxx
	const int kChairMountFirst = 1983000;
	const int kChairMountCount = 2000;
	const int kStandInFirst = 1936000;

	const int kSitAction = 39;

	const size_t kAvatarOffset = 0x88; // CUser, its CAvatar
	const size_t kDelayedLoadOffset = 0x390; // CUser, the character is still loading and the chair is set again later
	const size_t kRidingVehicleOffset = 0x2E4; // CAvatar
	const size_t kBodyOriginOffset = 0xE0C; // CAvatar, the IWzVector2D that the body and the layers without pos hang on
	const size_t kFlipLayerOffset = 0xE28; // CAvatar, the layer whose flip tells the direction

	// TMS113 void __thiscall CUser::SetActivePortableChair(CUser *this, long nItemID), for the player and the others
	static void(__thiscall* _CUser__SetActivePortableChair)(void* ecx, int nItemID) = nullptr;
	// TMS113 void __thiscall CAvatar::SetRidingVehicle(CAvatar *this, long nVehicleID)
	static void(__thiscall* _CAvatar__SetRidingVehicle)(void* ecx, int nVehicleID) = nullptr;
	// TMS113 void __thiscall CAvatar::Update(CAvatar *this), every frame
	static void(__thiscall* _CAvatar__Update)(void* ecx) = nullptr;
	// TMS113 void __thiscall CAvatar::~CAvatar(CAvatar *this)
	static void(__thiscall* _CAvatar__Destructor)(void* ecx) = nullptr;
	// TMS113 int __stdcall CActionMan::LoadTamingMobAction(long nVehicleID, long nAction, long *anEquips, ZArray<...> *aFrames, int bTired),
	// which turns every action of a kind 193 mount into one it has
	static int(__stdcall* _LoadTamingMobAction)(int nVehicleID, int nAction, int* anEquips, void* aFrames, int bTired) = nullptr;
	// TMS113 void __cdecl load_tamingmob_action(long nAction, long nVehicleID, long nPartID, ZArray<...> *aFrames)
	const DWORD kLoadTamingMobActionPart = 0x00414003;
	static auto load_tamingmob_action = reinterpret_cast<void(__cdecl*)(int nAction, int nVehicleID, int nPartID, void* aFrames)>(kLoadTamingMobActionPart);

	// In get_equip_data_path, the switch over the kinds above 180. eax is id / 10000, nItemID is at [ebp+0Ch]
	const DWORD kMountKind = 0x00604588;
	const DWORD kMountKindNext = 0x00604590; // je of the first case, after mov ecx, eax; sub ecx, 0B4h
	const DWORD kTamingMobPath = 0x006045EA; // "TamingMob/", used for 191 and 193

	struct ChairData {
		int nX = 0; // info/bodyRelMove, for the character facing left
		int nY = 0;
		int nMount = 0; // Stand-in id of info/tamingMob, 0 without a mount

		bool IsPlain() const {
			return nX == 0 && nY == 0 && nMount == 0;
		}
	};

	static std::unordered_map<int, ChairData> chairs; // Chair id -> its data, read once
	static std::unordered_map<void*, ChairData> seats; // CAvatar of a user on such a chair

	template <typename T>
	T& Field(void* pObject, size_t offset) {
		return *reinterpret_cast<T*>((BYTE*)pObject + offset);
	}

	bool IsStandIn(int nVehicleID) {
		return nVehicleID >= kStandInFirst && nVehicleID < kStandInFirst + kChairMountCount;
	}

	bool IsRiding(void* pAvatar) {
		const int nKind = Field<int>(pAvatar, kRidingVehicleOffset) / 10000;
		return nKind == 190 || nKind == 193;
	}

	int ToInt(_variant_t& value) {
		return value.vt != VT_EMPTY && SUCCEEDED(VariantChangeType(&value, &value, 0, VT_I4)) ? value.lVal : 0;
	}

	// A number, or a list for a random mount of which the first one is used: every client would choose another one
	int GetMount(IWzProperty* pInfo) {
		_variant_t value;
		if (FAILED(pInfo->get_item(_bstr_t(L"tamingMob"), &value))) {
			return 0;
		}
		if (value.vt == VT_UNKNOWN) {
			IWzPropertyPtr pList(value.punkVal);
			value.Clear();
			if (pList == nullptr || FAILED(pList->get_item(_bstr_t(L"0"), &value))) {
				return 0;
			}
		}
		const int nMount = ToInt(value);
		if (nMount < kChairMountFirst || nMount >= kChairMountFirst + kChairMountCount) {
			return 0;
		}
		// The client closes if the mount has no picture
		wchar_t sPath[64];
		swprintf_s(sPath, L"Character/TamingMob/%08d.img/sit", nMount);
		if (!ResMan::Exists(sPath)) {
			DEBUG(L"No mount " + std::to_wstring(nMount) + L" for a riding chair");
			return 0;
		}
		return kStandInFirst + nMount - kChairMountFirst;
	}

	ChairData LoadChair(int nItemID) {
		ChairData data;
		wchar_t sItem[32];
		swprintf_s(sItem, L"/%08d/info", nItemID);
		const std::wstring sPath = ItemPath::FindImage(L"Item/Install", nItemID) + sItem;
		if (!ResMan::Exists(sPath.c_str())) {
			return data;
		}
		try {
			IWzPropertyPtr pInfo = ResMan::GetWzImage(sPath);
			if (pInfo == nullptr) {
				return data;
			}
			_variant_t value;
			if (SUCCEEDED(pInfo->get_item(_bstr_t(L"bodyRelMove"), &value)) && value.vt == VT_UNKNOWN) {
				IWzVector2DPtr pVector(value.punkVal);
				if (pVector == nullptr || FAILED(pVector->get_x(&data.nX)) || FAILED(pVector->get_y(&data.nY))) {
					data.nX = data.nY = 0;
				}
			}
			data.nMount = GetMount(pInfo);
		}
		catch (...) {
			DEBUG(L"Unable to read the chair " + std::to_wstring(nItemID));
		}
		return data;
	}

	const ChairData& GetChair(int nItemID) {
		auto it = chairs.find(nItemID);
		if (it == chairs.end()) {
			it = chairs.emplace(nItemID, LoadChair(nItemID)).first;
		}
		return it->second;
	}

	_variant_t Missing() {
		return _variant_t((long)DISP_E_PARAMNOTFOUND, VT_ERROR);
	}

	// The offset is relative to where the client keeps the body when not riding, which is (0, 0)
	void MoveBody(void* pAvatar, int nX, int nY) {
		IWzVector2D* pOrigin = Field<IWzVector2D*>(pAvatar, kBodyOriginOffset);
		IWzGr2DLayer* pLayer = Field<IWzGr2DLayer*>(pAvatar, kFlipLayerOffset);
		int nFlip = 0;
		if (pOrigin == nullptr || pLayer == nullptr || FAILED(pLayer->get_flip(&nFlip))) {
			return;
		}
		pOrigin->raw_RelMove(nFlip ? -nX : nX, nY, Missing(), Missing());
	}

	void __fastcall CUser__SetActivePortableChair_Hook(void* ecx, void* edx, int nItemID) {
		_CUser__SetActivePortableChair(ecx, nItemID);
		// The client does nothing then either, and sets the chair again when the character is loaded
		if (Field<int>(ecx, kDelayedLoadOffset) != 0) {
			return;
		}
		void* pAvatar = (BYTE*)ecx + kAvatarOffset;
		const ChairData chair = nItemID == 0 ? ChairData() : GetChair(nItemID);
		ChairData previous;
		auto it = seats.find(pAvatar);
		if (it != seats.end()) {
			previous = it->second;
			seats.erase(it);
		}
		if (!chair.IsPlain()) {
			seats[pAvatar] = chair;
		}
		const int nRiding = Field<int>(pAvatar, kRidingVehicleOffset);
		if (chair.nMount != 0) {
			if (nRiding != chair.nMount) {
				_CAvatar__SetRidingVehicle(pAvatar, chair.nMount);
			}
		}
		else if (previous.nMount != 0 && nRiding == previous.nMount) {
			_CAvatar__SetRidingVehicle(pAvatar, 0);
		}
		// Update moves the body back by itself only when the frame changes
		const bool bMoved = previous.nX != 0 || previous.nY != 0 || chair.nX != 0 || chair.nY != 0;
		if (bMoved && !IsRiding(pAvatar)) {
			MoveBody(pAvatar, chair.nX, chair.nY);
		}
	}

	// The client sets the mount of the equipment again, for example after loading the character or when a buff ends.
	// Without a mount the avatar stays on the chair, as in newer clients (CAvatar::SetRidingChair)
	void __fastcall CAvatar__SetRidingVehicle_Hook(void* ecx, void* edx, int nVehicleID) {
		if (nVehicleID == 0 && !seats.empty()) {
			auto it = seats.find(ecx);
			if (it != seats.end()) {
				nVehicleID = it->second.nMount;
			}
		}
		_CAvatar__SetRidingVehicle(ecx, nVehicleID);
	}

	// The newer client puts the body there in CAvatar::Update, where TMS113 puts it at (0, 0)
	void __fastcall CAvatar__Update_Hook(void* ecx, void* edx) {
		_CAvatar__Update(ecx);
		if (seats.empty()) {
			return;
		}
		auto it = seats.find(ecx);
		// On a mount the body follows map/navel of the mount instead, as in KMST
		if (it != seats.end() && (it->second.nX != 0 || it->second.nY != 0) && !IsRiding(ecx)) {
			MoveBody(ecx, it->second.nX, it->second.nY);
		}
	}

	// A user that leaves while sitting never gets up
	void __fastcall CAvatar__Destructor_Hook(void* ecx, void* edx) {
		seats.erase(ecx);
		_CAvatar__Destructor(ecx);
	}

	// A riding chair only has the action sit. Kind 193 would ask for stand1 instead
	int __stdcall LoadTamingMobAction_Hook(int nVehicleID, int nAction, int* anEquips, void* aFrames, int bTired) {
		if (IsStandIn(nVehicleID)) {
			load_tamingmob_action(kSitAction, nVehicleID, nVehicleID, aFrames);
			return 1;
		}
		return _LoadTamingMobAction(nVehicleID, nAction, anEquips, aFrames, bTired);
	}

	// The picture of a stand-in is the one of the real mount, Character/TamingMob/0198xxxx.img
	__declspec(naked) void MountKind_Hook() {
		__asm {
			cmp eax, 193
			jne original
			mov ecx, [ebp + 0x0C]
			sub ecx, kStandInFirst
			cmp ecx, kChairMountCount
			jae original
			add ecx, kChairMountFirst
			mov [ebp + 0x0C], ecx
			jmp kTamingMobPath
		original:
			mov ecx, eax
			sub ecx, 0xB4
			jmp kMountKindNext
		}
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
			BYTE code[26];
		} codes[] = {
			{ 0x009567FC, 5, { 0xB8, 0x84, 0x1D, 0xB0, 0x00 } },
			// cmp dword ptr [edi+390h], 0 in it
			{ 0x0095680E, 7, { 0x83, 0xBF, 0x90, 0x03, 0x00, 0x00, 0x00 } },
			// The CUser wrapper: add ecx, 88h; call CAvatar::SetRidingVehicle
			{ 0x009983FC, 15, { 0xFF, 0x74, 0x24, 0x04, 0x81, 0xC1, 0x88, 0x00, 0x00, 0x00, 0xE8, 0x4A, 0xFD, 0xAB, 0xFF } },
			// CAvatar::SetRidingVehicle, up to mov [esi+2E4h], eax
			{ 0x00458155, 24, { 0x56, 0x8B, 0xF1, 0x83, 0xBE, 0x94, 0x02, 0x00, 0x00, 0x00, 0x75, 0x1E, 0x8B, 0x44, 0x24, 0x08, 0x6A, 0x00,
				0x89, 0x86, 0xE4, 0x02, 0x00, 0x00 } },
			{ 0x004535BF, 5, { 0xB8, 0x0E, 0x5D, 0xAA, 0x00 } },
			// In CAvatar::Update: cmp dword ptr [ebx+0E0Ch], 0; lea esi, [ebx+0E0Ch], and cmp dword ptr [ebx+0E28h], 0
			{ 0x0045398D, 13, { 0x83, 0xBB, 0x0C, 0x0E, 0x00, 0x00, 0x00, 0x8D, 0xB3, 0x0C, 0x0E, 0x00, 0x00 } },
			{ 0x00453BA5, 7, { 0x83, 0xBB, 0x28, 0x0E, 0x00, 0x00, 0x00 } },
			{ 0x00451492, 5, { 0xB8, 0xC2, 0x59, 0xAA, 0x00 } },
			{ 0x00413EC9, 9, { 0x55, 0x8B, 0xEC, 0x53, 0x56, 0x57, 0x8B, 0x7D, 0x0C } },
			{ kLoadTamingMobActionPart, 5, { 0xB8, 0x4A, 0x12, 0xAA, 0x00 } },
			{ kMountKind, 26, { 0x8B, 0xC8, 0x81, 0xE9, 0xB4, 0x00, 0x00, 0x00, 0x0F, 0x84, 0xA8, 0x00, 0x00, 0x00, 0x83, 0xE9, 0x0A, 0x74, 0x79,
				0x49, 0x74, 0x4C, 0x49, 0x49, 0x74, 0x48 } },
			{ kTamingMobPath, 8, { 0x8D, 0x45, 0xB4, 0x68, 0x4F, 0x0D, 0x00, 0x00 } },
		};
		for (const auto& code : codes) {
			if (memcmp((const void*)code.dwAddress, code.code, code.nSize) != 0) {
				return false;
			}
		}
		return true;
	}
}

namespace Chair {
	bool Hook() {
		if (!CheckClient()) {
			DEBUG(L"Unable to match the chair functions of the client");
			return false;
		}
		SADDR(&_CUser__SetActivePortableChair, 0x009567FC);
		SADDR(&_CAvatar__SetRidingVehicle, 0x00458155);
		SADDR(&_CAvatar__Update, 0x004535BF);
		SADDR(&_CAvatar__Destructor, 0x00451492);
		SADDR(&_LoadTamingMobAction, 0x00413EC9);

		// jmp MountKind_Hook, then 3 nop
		BYTE jump[8] = { 0xE9, 0, 0, 0, 0, 0x90, 0x90, 0x90 };
		*(DWORD*)(jump + 1) = (DWORD)MountKind_Hook - (kMountKind + 5);

		// The path first: without it a stand-in would have no picture
		return Write(kMountKind, jump, sizeof(jump)) &&
			SHOOK(true, &_LoadTamingMobAction, LoadTamingMobAction_Hook) &&
			SHOOK(true, &_CAvatar__Destructor, CAvatar__Destructor_Hook) &&
			SHOOK(true, &_CAvatar__Update, CAvatar__Update_Hook) &&
			SHOOK(true, &_CAvatar__SetRidingVehicle, CAvatar__SetRidingVehicle_Hook) &&
			SHOOK(true, &_CUser__SetActivePortableChair, CUser__SetActivePortableChair_Hook);
	}
}
