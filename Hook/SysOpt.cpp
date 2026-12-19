#include "pch.h"
#include "Resolution.h"
#include "ResMan.h"
#include "SysOpt.h"

namespace {
	// UI2.wz, the original one is UI/UIWindow.img/SysOpt/backgrnd
	const wchar_t* const kBackgroundPath = L"UI/UIWindowNew.img/SysOpt/backgrnd";
	// The new background has 4 more rows of 30 pixels
	const DWORD kButtonY = 0x136;
	const DWORD kNewButtonY = kButtonY + 120;

	// Same column and size as the other two combo boxes, 30 pixels below monster info
	const int kComboX = 0x43;
	const int kComboY = 0x116 + 30;
	const int kComboWidth = 0xAF;
	const int kComboHeight = 0x12;
	const DWORD kComboID = 0x3F3; // The client uses 0x3E8 - 0x3F2
	const DWORD kComboChanged = 0x258;

	// TMS113 CCtrlComboBox
	const size_t kComboObjectSize = 0x108;
	const size_t kComboSelectOffset = 0x68;
	const size_t kCreateCtrlIndex = 8;
	// TMS113 CWnd
	const size_t kBackgroundOffset = 0x60;
	const size_t kBackgroundOriginOffset = 0x38;

	const ULONG_PTR kCreateDlgCall = 0x00800221; // In CUISysOpt::CUISysOpt
	const ULONG_PTR kButtonYAddress = 0x009B4A50; // In CUISysOpt::OnCreate
	const ULONG_PTR kAllocator = 0x00BF5D00;

	template <typename T>
	T& Field(void* pObject, size_t offset) {
		return *reinterpret_cast<T*>((BYTE*)pObject + offset);
	}

	// The client's ZRef, the object is at the second pointer
	struct ComboRef {
		void* pUnused;
		void* pCombo;
	};

	struct ComboParam {
		DWORD data[0x13]; // The last member is a string
	};

	static auto ZAllocEx__Alloc = reinterpret_cast<void*(__thiscall*)(void* ecx, size_t size)>(0x00402D35);
	static auto ZRef__Assign = reinterpret_cast<void*(__thiscall*)(void* ecx, void* pCombo)>(0x00474A9F);
	static auto ZRef__Release = reinterpret_cast<void(__thiscall*)(void* ecx)>(0x00474C92);
	static auto ComboParam__ctor = reinterpret_cast<void*(__thiscall*)(void* ecx)>(0x004715C1);
	static auto ComboParam__dtorFont = reinterpret_cast<void(__thiscall*)(void* ecx)>(0x004030AF);
	static auto CCtrlComboBox__ctor = reinterpret_cast<void*(__thiscall*)(void* ecx)>(0x004D14D0);
	static auto CCtrlComboBox__AddItem = reinterpret_cast<void(__thiscall*)(void* ecx, const char* text, DWORD data)>(0x004D4091);
	static auto CCtrlComboBox__SetSelect = reinterpret_cast<void(__thiscall*)(void* ecx, int index)>(0x004D4640);
	static auto CWnd__CreateWnd = reinterpret_cast<void(__thiscall*)(void* ecx, int x, int y, int w, int h, int z, int bScreenCoord, void* pData, int bSetFocus)>(0x009FA403);
	static auto IWzCanvas__get_width = reinterpret_cast<int(__thiscall*)(void* ecx)>(0x0040A090);
	static auto IWzCanvas__get_height = reinterpret_cast<int(__thiscall*)(void* ecx)>(0x0040A0B7);
	static auto IWzCanvasPtr__Assign = reinterpret_cast<HRESULT(__thiscall*)(void* ecx, IUnknown** ppUnknown)>(0x0041F4E4);

	// Loaded on first use and kept for the whole session, so opening the window again never reads the
	// wz files. Never released, because the client's COM DLLs are unloaded before this one at exit
	static IUnknown* pBackground = nullptr;
	static bool bBackgroundLoaded = false;

	// Only one system option window can be open, it is modal
	static ComboRef combo = {};
	static int nOldIndex = 0;

	IUnknown* GetBackground() {
		if (bBackgroundLoaded) {
			return pBackground;
		}
		bBackgroundLoaded = true;
		// The client throws when the path is missing, for example without UI2.wz
		try {
			_variant_t tagVar = ResMan::GetObjectA(kBackgroundPath);
			IUnknown* pUnknown = ResMan::GetUnknown(&tagVar);
			if (pUnknown != nullptr) {
				IWzCanvasPtr__Assign(&pBackground, &pUnknown);
			}
		}
		catch (...) {
			pBackground = nullptr;
		}
		if (pBackground == nullptr) {
			DEBUG(L"Unable to load UIWindowNew.img/SysOpt/backgrnd, keep the original system option window");
		}
		return pBackground;
	}

	bool WriteCodeInt(ULONG_PTR uAddress, DWORD value) {
		DWORD dwProtect;
		if (!VirtualProtect((void*)uAddress, sizeof(DWORD), PAGE_EXECUTE_READWRITE, &dwProtect)) {
			return false;
		}
		*(DWORD*)uAddress = value;
		VirtualProtect((void*)uAddress, sizeof(DWORD), dwProtect, &dwProtect);
		FlushInstructionCache(GetCurrentProcess(), (void*)uAddress, sizeof(DWORD));
		return true;
	}

	// TMS113 void __thiscall CDialog::CreateDlg(void *this, const wchar_t *sBackground, int bScreenCoord, void *pData)
	void(__thiscall* _CDialog__CreateDlg)(void* ecx, const wchar_t* path, int bScreenCoord, void* pData) = nullptr;
	void __fastcall CUISysOpt__CreateDlg_Hook(void* ecx, void* edx, const wchar_t* path, int bScreenCoord, void* pData) {
		IUnknown* pCanvas = GetBackground();
		// CUISysOpt::OnCreate is called by CWnd::CreateWnd and places the buttons
		if (pCanvas == nullptr || !WriteCodeInt(kButtonYAddress, kNewButtonY)) {
			_CDialog__CreateDlg(ecx, path, bScreenCoord, pData);
			return;
		}
		IUnknown*& pOld = Field<IUnknown*>(ecx, kBackgroundOffset);
		pCanvas->AddRef();
		if (pOld != nullptr) {
			pOld->Release();
		}
		pOld = pCanvas;
		Field<int>(ecx, kBackgroundOriginOffset) = 0;
		Field<int>(ecx, kBackgroundOriginOffset + sizeof(int)) = 0;
		const int width = IWzCanvas__get_width(pCanvas);
		const int height = IWzCanvas__get_height(pCanvas);
		CWnd__CreateWnd(ecx, (Resolution::GetWidth() - width) / 2, (Resolution::GetHeight() - height) / 2,
			width, height, 10, bScreenCoord, pData, TRUE);
	}

	// TMS113 void __thiscall CUISysOpt::OnCreate(void *this, void *pData)
	void(__thiscall* _CUISysOpt__OnCreate)(void* ecx, void* pData) = nullptr;
	void __fastcall CUISysOpt__OnCreate_Hook(void* ecx, void* edx, void* pData) {
		_CUISysOpt__OnCreate(ecx, pData);
		// The original background has no resolution row
		if (pBackground == nullptr || Field<IUnknown*>(ecx, kBackgroundOffset) != pBackground) {
			return;
		}
		void* pCombo = ZAllocEx__Alloc((void*)kAllocator, kComboObjectSize);
		if (pCombo == nullptr) {
			return;
		}
		ZRef__Assign(&combo, CCtrlComboBox__ctor(pCombo));

		ComboParam param;
		ComboParam__ctor(&param); // The default colors are the ones of the other two combo boxes
		typedef void(__thiscall* CreateCtrl_t)(void* ecx, void* pParent, DWORD nID, int nType, int x, int y, int w, int h, void* pParam);
		(*(CreateCtrl_t**)pCombo)[kCreateCtrlIndex](pCombo, ecx, kComboID, 0, kComboX, kComboY, kComboWidth, kComboHeight, &param);
		void* pFont = (void*)param.data[0x12];
		if (pFont != nullptr) {
			ComboParam__dtorFont(pFont);
		}

		for (int i = 0; i < Resolution::GetCount(); i++) {
			CCtrlComboBox__AddItem(pCombo, Resolution::GetName(i), i);
		}
		nOldIndex = Resolution::GetIndex();
		CCtrlComboBox__SetSelect(pCombo, nOldIndex);
	}

	// TMS113 void __thiscall CUISysOpt::OnChildNotify(void *this, unsigned int nId, unsigned int param1, unsigned int param2)
	void(__thiscall* _CUISysOpt__OnChildNotify)(void* ecx, DWORD nID, DWORD param1, DWORD param2) = nullptr;
	void __fastcall CUISysOpt__OnChildNotify_Hook(void* ecx, void* edx, DWORD nID, DWORD param1, DWORD param2) {
		if (nID == kComboID) {
			if (param1 == kComboChanged && combo.pCombo != nullptr) {
				Resolution::Select(Field<int>(combo.pCombo, kComboSelectOffset));
			}
			return;
		}
		_CUISysOpt__OnChildNotify(ecx, nID, param1, param2);
	}

	// TMS113 void __thiscall CUISysOpt::SetRet(void *this, int nRet)
	void(__thiscall* _CUISysOpt__SetRet)(void* ecx, int nRet) = nullptr;
	void __fastcall CUISysOpt__SetRet_Hook(void* ecx, void* edx, int nRet) {
		if (combo.pCombo != nullptr) {
			if (nRet == 1) {
				Resolution::Save();
			}
			else {
				Resolution::Select(nOldIndex); // Cancel restores every option
			}
		}
		_CUISysOpt__SetRet(ecx, nRet);
	}

	// TMS113 void __thiscall CUISysOpt::~CUISysOpt(void *this)
	void(__thiscall* _CUISysOpt__dtor)(void* ecx) = nullptr;
	void __fastcall CUISysOpt__dtor_Hook(void* ecx, void* edx) {
		ZRef__Release(&combo);
		_CUISysOpt__dtor(ecx);
	}
}

namespace SysOpt {
	bool Hook() {
		// Resolution::Hook has already checked the client version
		const BYTE* pCall = (const BYTE*)kCreateDlgCall;
		if (pCall[0] != 0xE8 || *(const DWORD*)kButtonYAddress != kButtonY) {
			DEBUG(L"Unable to find CUISysOpt");
			return false;
		}
		SADDR(&_CDialog__CreateDlg, kCreateDlgCall + 5 + *(const DWORD*)(pCall + 1)); // TMS113(004FB515)
		SADDR(&_CUISysOpt__OnCreate, 0x009B45FC);
		SADDR(&_CUISysOpt__OnChildNotify, 0x009B4CDE);
		SADDR(&_CUISysOpt__SetRet, 0x009B4D90);
		SADDR(&_CUISysOpt__dtor, 0x00800266);
		return SHOOK(true, &_CUISysOpt__OnCreate, CUISysOpt__OnCreate_Hook) &&
			SHOOK(true, &_CUISysOpt__OnChildNotify, CUISysOpt__OnChildNotify_Hook) &&
			SHOOK(true, &_CUISysOpt__SetRet, CUISysOpt__SetRet_Hook) &&
			SHOOK(true, &_CUISysOpt__dtor, CUISysOpt__dtor_Hook) &&
			WriteCodeInt(kCreateDlgCall + 1, (DWORD)CUISysOpt__CreateDlg_Hook - (kCreateDlgCall + 5));
	}
}
