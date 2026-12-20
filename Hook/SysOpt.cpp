#include "pch.h"
#include "DamageNumber.h"
#include "Resolution.h"
#include "ResMan.h"
#include "SkillEffect.h"
#include "SysOpt.h"

namespace {
	// UI2.wz, the original one is UI/UIWindow.img/SysOpt/backgrnd
	const wchar_t* const kBackgroundPath = L"UI/UIWindowNew.img/SysOpt/backgrnd";
	// The new background has 4 more rows of 30 pixels
	const DWORD kButtonY = 0x136;
	const DWORD kNewButtonY = kButtonY + 120 + 1; // One pixel lower than in the original window

	// Same column and size as the other two combo boxes, 30 pixels below monster info
	const int kComboX = 0x43;
	const int kComboY = 0x116 + 30;
	const int kComboWidth = 0xAF;
	const int kComboHeight = 0x12;
	const DWORD kComboID = 0x3F3; // The client uses 0x3E8 - 0x3F2
	const DWORD kComboChanged = 0x258;

	// Opacity of skill effects, below the combo box. Same column and length as the HP warning
	const int kSliderX = 0x63;
	const int kSliderLength = 0x93;
	const DWORD kSliderMoved = 0x2BC;
	const int kSliderStep = 5; // Percent
	const int kSliderRange = 100 / kSliderStep + 1;
	struct SliderRow {
		DWORD nID;
		int y;
	};
	const SliderRow kSliders[SkillEffect::kOwnerCount] = { { 0x3F4, 0x154 }, { 0x3F5, 0x172 } };

	// Check boxes for damage numbers, in the last row. The field is 28 pixels high and starts at kDamageFieldY,
	// the box and the text are both 12, so 8 pixels are left above and below them.
	// 24 pixels are between the two options, and their middle is the middle of a slider above at 50%
	const int kDamageFieldY = 0x188;
	const int kDamageFieldHeight = 28;
	const int kCheckBoxSize = 12;
	const int kCheckBoxLeft = 2; // Inside of the control
	const int kCheckBoxTop = 1;
	const int kDamageBoxY = kDamageFieldY + (kDamageFieldHeight - kCheckBoxSize) / 2;
	const int kLabelLeft = 20; // From the box
	const int kLabelLength = 4;
	const int kLabelSize = 12;
	const int kDamageGap = 24;
	const int kDamageWidth = kLabelLeft + kLabelLength * kLabelSize;
	const int kDamageInkWidth = kDamageWidth * 2 + kDamageGap - 1; // The last column of the text is empty
	const int kDamageX = kSliderX + kSliderLength / 2 - kDamageInkWidth / 2;
	const DWORD kCheckChanged = 0xC8;
	struct CheckRow {
		DWORD nID;
		int x; // Of the box
		BYTE label[kLabelLength]; // Index in kLabelGlyphs
	};
	const CheckRow kChecks[DamageNumber::kOwnerCount] = {
		{ 0x3F6, kDamageX, { 0, 2, 3, 4 } },
		{ 0x3F7, kDamageX + kDamageWidth + kDamageGap, { 1, 2, 3, 4 } },
	};
	// The pixels of U+500B, U+4ED6, U+4EBA, U+50B7 and U+5BB3, in the same font as the digits below
	const WORD kLabelGlyphs[][kLabelSize] = {
		{ 0x100, 0x1FE, 0x292, 0x292, 0x6BA, 0xA92, 0x2BA, 0x2AA, 0x2BA, 0x282, 0x2FE, 0x282 },
		{ 0x110, 0x110, 0x256, 0x25A, 0x672, 0xAD2, 0x252, 0x256, 0x250, 0x242, 0x242, 0x23E },
		{ 0x040, 0x040, 0x040, 0x040, 0x040, 0x0A0, 0x0A0, 0x110, 0x110, 0x208, 0x404, 0x802 },
		{ 0x140, 0x17E, 0x280, 0x27C, 0x644, 0xA7C, 0x244, 0x2FE, 0x240, 0x27E, 0x2AA, 0x256 },
		{ 0x040, 0xFFE, 0x842, 0x7FC, 0x040, 0x7FC, 0x040, 0xFFE, 0x040, 0x7FC, 0x404, 0x7FC },
	};

	// The text is SimSun, 12 pixels high and not smoothed. These are the pixels of its glyphs without the
	// 2 empty rows above and below, so nothing is loaded and the result doesn't depend on Windows
	const int kGlyphWidth = 6;
	const int kGlyphHeight = 8;
	const int kGlyphPercent = 10;
	const BYTE kGlyphs[][kGlyphHeight] = {
		{ 0x1C, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x1C },
		{ 0x08, 0x18, 0x08, 0x08, 0x08, 0x08, 0x08, 0x1C },
		{ 0x1C, 0x22, 0x22, 0x04, 0x08, 0x10, 0x20, 0x3E },
		{ 0x1C, 0x22, 0x02, 0x0C, 0x02, 0x02, 0x22, 0x1C },
		{ 0x04, 0x0C, 0x0C, 0x14, 0x24, 0x3E, 0x04, 0x0E },
		{ 0x3E, 0x20, 0x20, 0x3C, 0x22, 0x02, 0x22, 0x1C },
		{ 0x0C, 0x12, 0x20, 0x2C, 0x32, 0x22, 0x22, 0x1C },
		{ 0x1E, 0x02, 0x04, 0x04, 0x08, 0x08, 0x08, 0x08 },
		{ 0x1C, 0x22, 0x22, 0x1C, 0x22, 0x22, 0x22, 0x1C },
		{ 0x1C, 0x22, 0x22, 0x26, 0x1A, 0x02, 0x24, 0x18 },
		{ 0x12, 0x2A, 0x2C, 0x2A, 0x1D, 0x0D, 0x15, 0x12 },
	};
	const DWORD kTextColor = 0xFF224466;
	// "0%" and "100%" line up with the text of the HP warning in the background
	const int kMinTextX = 71;
	const int kMaxTextRight = 277;
	const int kTextY = 2; // From the top of the slider

	// TMS113 CCtrlSlider
	const size_t kSliderObjectSize = 0x64;
	const size_t kDrawRectangleIndex = 35; // IWzCanvas
	const ULONG_PTR kDrawSlot = 0x00B1F620; // CWnd::Draw in the vtable of CUISysOpt
	const ULONG_PTR kDraw = 0x009FC421;

	// TMS113 CCtrlCheckBox
	const size_t kCheckObjectSize = 0x6C;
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
	struct CtrlRef {
		void* pUnused;
		void* pCtrl;
	};

	struct SliderParam {
		DWORD nType;
		DWORD dwColor;
	};

	struct ComboParam {
		DWORD data[0x13]; // The last member is a string
	};

	struct CheckParam {
		int bAcceptFocus;
		DWORD dwBackColor;
		DWORD data[5];
		int nWidth;
		int nHeight;
		DWORD data2[2];
	};

	static auto ZAllocEx__Alloc = reinterpret_cast<void*(__thiscall*)(void* ecx, size_t size)>(0x00402D35);
	static auto ZRef__Assign = reinterpret_cast<void*(__thiscall*)(void* ecx, void* pCombo)>(0x00474A9F);
	static auto ZRef__Release = reinterpret_cast<void(__thiscall*)(void* ecx)>(0x00474C92);
	static auto ComboParam__ctor = reinterpret_cast<void*(__thiscall*)(void* ecx)>(0x004715C1);
	static auto ComboParam__dtorFont = reinterpret_cast<void(__thiscall*)(void* ecx)>(0x004030AF);
	static auto CCtrlComboBox__ctor = reinterpret_cast<void*(__thiscall*)(void* ecx)>(0x004D14D0);
	static auto CCtrlComboBox__AddItem = reinterpret_cast<void(__thiscall*)(void* ecx, const char* text, DWORD data)>(0x004D4091);
	static auto CCtrlComboBox__SetSelect = reinterpret_cast<void(__thiscall*)(void* ecx, int index)>(0x004D4640);
	static auto SliderRef__Assign = reinterpret_cast<void*(__thiscall*)(void* ecx, void* pSlider)>(0x009BA41B);
	static auto SliderRef__Release = reinterpret_cast<void(__thiscall*)(void* ecx)>(0x008020D9);
	static auto CCtrlSlider__ctor = reinterpret_cast<void*(__thiscall*)(void* ecx)>(0x004E8BFD);
	static auto CCtrlSlider__SetRange = reinterpret_cast<void(__thiscall*)(void* ecx, int range)>(0x004E9C3D);
	static auto CCtrlSlider__SetPos = reinterpret_cast<void(__thiscall*)(void* ecx, int pos)>(0x004E9C07);
	static auto CheckRef__Assign = reinterpret_cast<void*(__thiscall*)(void* ecx, void* pCheck)>(0x00474AED);
	static auto CheckRef__Release = reinterpret_cast<void(__thiscall*)(void* ecx)>(0x00474CA8);
	static auto CheckParam__ctor = reinterpret_cast<void*(__thiscall*)(void* ecx)>(0x0046BAA3);
	static auto CheckParam__dtor = reinterpret_cast<void(__thiscall*)(void* ecx)>(0x0046CFE9);
	static auto CCtrlCheckBox__ctor = reinterpret_cast<void*(__thiscall*)(void* ecx)>(0x0046BB3B);
	static auto CCtrlCheckBox__SetChecked = reinterpret_cast<void(__thiscall*)(void* ecx, int bChecked)>(0x004CE6E5);
	static auto CWnd__GetCanvas = reinterpret_cast<IUnknown**(__thiscall*)(void* ecx, IUnknown** result)>(0x00427A28);
	static auto CWnd__InvalidateRect = reinterpret_cast<void(__thiscall*)(void* ecx, const RECT* pRect)>(0x009FC3E8);
	static auto CWnd__CreateWnd = reinterpret_cast<void(__thiscall*)(void* ecx, int x, int y, int w, int h, int z, int bScreenCoord, void* pData, int bSetFocus)>(0x009FA403);
	static auto IWzCanvas__get_width = reinterpret_cast<int(__thiscall*)(void* ecx)>(0x0040A090);
	static auto IWzCanvas__get_height = reinterpret_cast<int(__thiscall*)(void* ecx)>(0x0040A0B7);
	static auto IWzCanvasPtr__Assign = reinterpret_cast<HRESULT(__thiscall*)(void* ecx, IUnknown** ppUnknown)>(0x0041F4E4);

	// Loaded on first use and kept for the whole session, so opening the window again never reads the
	// wz files. Never released, because the client's COM DLLs are unloaded before this one at exit
	static IUnknown* pBackground = nullptr;
	static bool bBackgroundLoaded = false;

	// Only one system option window can be open, it is modal
	static CtrlRef combo = {};
	static int nOldIndex = 0;
	static CtrlRef sliders[SkillEffect::kOwnerCount] = {};
	static int nOldOpacity[SkillEffect::kOwnerCount] = {};
	static bool bSkillEffect = false;
	static CtrlRef checks[DamageNumber::kOwnerCount] = {};
	static bool bOldVisible[DamageNumber::kOwnerCount] = {};
	static bool bDamageNumber = false;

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

	bool HasNewRows(void* pSysOpt) {
		return pBackground != nullptr && Field<IUnknown*>(pSysOpt, kBackgroundOffset) == pBackground;
	}

	void CreateSliders(void* pSysOpt) {
		for (int i = 0; i < SkillEffect::kOwnerCount; i++) {
			const int nOpacity = SkillEffect::GetOpacity((SkillEffect::Owner)i);
			nOldOpacity[i] = nOpacity;
			void* pSlider = ZAllocEx__Alloc((void*)kAllocator, kSliderObjectSize);
			if (pSlider == nullptr) {
				continue;
			}
			SliderRef__Assign(&sliders[i], CCtrlSlider__ctor(pSlider));
			SliderParam param = { 1, 0x00FFFFFF }; // Same as the other sliders
			typedef void(__thiscall* CreateCtrl_t)(void* ecx, void* pParent, DWORD nID, int x, int y, int length, void* pParam);
			(*(CreateCtrl_t**)pSlider)[kCreateCtrlIndex](pSlider, pSysOpt, kSliders[i].nID, kSliderX, kSliders[i].y, kSliderLength, &param);
			CCtrlSlider__SetRange(pSlider, kSliderRange);
			CCtrlSlider__SetPos(pSlider, nOpacity / kSliderStep);
		}
	}

	void CreateCheckBoxes(void* pSysOpt) {
		for (int i = 0; i < DamageNumber::kOwnerCount; i++) {
			const bool bVisible = DamageNumber::IsVisible((DamageNumber::Owner)i);
			bOldVisible[i] = bVisible;
			void* pCheck = ZAllocEx__Alloc((void*)kAllocator, kCheckObjectSize);
			if (pCheck == nullptr) {
				continue;
			}
			CheckRef__Assign(&checks[i], CCtrlCheckBox__ctor(pCheck));

			CheckParam param;
			CheckParam__ctor(&param);
			param.dwBackColor = 0; // The text is in the parent window, below the control
			param.nWidth = kCheckBoxLeft + kDamageWidth; // A click on the text counts too
			param.nHeight = kCheckBoxTop + kCheckBoxSize + kCheckBoxTop;
			typedef void(__thiscall* CreateCtrl_t)(void* ecx, void* pParent, DWORD nID, int x, int y, void* pParam);
			(*(CreateCtrl_t**)pCheck)[kCreateCtrlIndex](pCheck, pSysOpt, kChecks[i].nID, kChecks[i].x - kCheckBoxLeft, kDamageBoxY - kCheckBoxTop, &param);
			CheckParam__dtor(&param);
			CCtrlCheckBox__SetChecked(pCheck, bVisible);
		}
	}

	// The highest of the width bits is the left pixel
	void DrawGlyphRow(IUnknown* pCanvas, int x, int y, DWORD bits, int width) {
		typedef HRESULT(__stdcall* DrawRectangle_t)(IUnknown* pThis, int x, int y, int w, int h, DWORD color);
		DrawRectangle_t DrawRectangle = (*(DrawRectangle_t**)pCanvas)[kDrawRectangleIndex];
		for (int left = 0; left < width; left++) {
			int right = left;
			while (right < width && (bits & (1 << (width - 1 - right)))) {
				right++;
			}
			if (right > left) {
				DrawRectangle(pCanvas, x + left, y, right - left, 1, kTextColor);
				left = right;
			}
		}
	}

	void DrawLabel(IUnknown* pCanvas, const CheckRow& check) {
		for (int i = 0; i < kLabelLength; i++) {
			for (int row = 0; row < kLabelSize; row++) {
				DrawGlyphRow(pCanvas, check.x + kLabelLeft + i * kLabelSize, kDamageBoxY + row, kLabelGlyphs[check.label[i]][row], kLabelSize);
			}
		}
	}

	int GetPercentWidth(int percent) {
		return kGlyphWidth * (percent >= 100 ? 4 : percent >= 10 ? 3 : 2);
	}

	void DrawPercent(IUnknown* pCanvas, int x, int y, int percent) {
		int glyphs[4];
		int count = 0;
		if (percent >= 100) {
			glyphs[count++] = percent / 100;
		}
		if (percent >= 10) {
			glyphs[count++] = percent / 10 % 10;
		}
		glyphs[count++] = percent % 10;
		glyphs[count++] = kGlyphPercent;

		for (int i = 0; i < count; i++, x += kGlyphWidth) {
			for (int row = 0; row < kGlyphHeight; row++) {
				DrawGlyphRow(pCanvas, x, y + row, kGlyphs[glyphs[i]][row], kGlyphWidth);
			}
		}
	}

	// TMS113 void __thiscall CWnd::Draw(void *this, const RECT *pRect), the controls are drawn after it
	void(__thiscall* _CWnd__Draw)(void* ecx, const RECT* pRect) = nullptr;
	void __fastcall CUISysOpt__Draw_Hook(void* ecx, void* edx, const RECT* pRect) {
		_CWnd__Draw(ecx, pRect);
		if (!HasNewRows(ecx)) {
			return;
		}
		IUnknown* pCanvas = nullptr;
		CWnd__GetCanvas(ecx, &pCanvas);
		if (pCanvas == nullptr) {
			return;
		}
		for (int i = 0; bSkillEffect && i < SkillEffect::kOwnerCount; i++) {
			const int nOpacity = SkillEffect::GetOpacity((SkillEffect::Owner)i);
			const int y = kSliders[i].y + kTextY;
			DrawPercent(pCanvas, kMinTextX, y, 0);
			DrawPercent(pCanvas, kMaxTextRight - GetPercentWidth(nOpacity), y, nOpacity);
		}
		for (int i = 0; bDamageNumber && i < DamageNumber::kOwnerCount; i++) {
			DrawLabel(pCanvas, kChecks[i]);
		}
		pCanvas->Release();
	}

	// TMS113 void __thiscall CUISysOpt::OnCreate(void *this, void *pData)
	void(__thiscall* _CUISysOpt__OnCreate)(void* ecx, void* pData) = nullptr;
	void __fastcall CUISysOpt__OnCreate_Hook(void* ecx, void* edx, void* pData) {
		_CUISysOpt__OnCreate(ecx, pData);
		// The original background doesn't have the new rows
		if (!HasNewRows(ecx)) {
			return;
		}
		if (bSkillEffect) {
			CreateSliders(ecx);
		}
		if (bDamageNumber) {
			CreateCheckBoxes(ecx);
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
			if (param1 == kComboChanged && combo.pCtrl != nullptr) {
				Resolution::Select(Field<int>(combo.pCtrl, kComboSelectOffset));
			}
			return;
		}
		for (int i = 0; i < SkillEffect::kOwnerCount; i++) {
			if (nID != kSliders[i].nID) {
				continue;
			}
			if (param1 == kSliderMoved) {
				SkillEffect::SetOpacity((SkillEffect::Owner)i, (int)param2 * kSliderStep);
				// The slider only draws its own rectangle again
				const int y = kSliders[i].y + kTextY;
				const RECT rect = { kMaxTextRight - GetPercentWidth(100), y, kMaxTextRight, y + kGlyphHeight };
				CWnd__InvalidateRect(ecx, &rect);
			}
			return;
		}
		for (int i = 0; i < DamageNumber::kOwnerCount; i++) {
			if (nID != kChecks[i].nID) {
				continue;
			}
			if (param1 == kCheckChanged) {
				DamageNumber::SetVisible((DamageNumber::Owner)i, param2 != 0);
			}
			return;
		}
		_CUISysOpt__OnChildNotify(ecx, nID, param1, param2);
	}

	// TMS113 void __thiscall CUISysOpt::SetRet(void *this, int nRet)
	void(__thiscall* _CUISysOpt__SetRet)(void* ecx, int nRet) = nullptr;
	void __fastcall CUISysOpt__SetRet_Hook(void* ecx, void* edx, int nRet) {
		if (combo.pCtrl != nullptr) {
			if (nRet == 1) {
				Resolution::Save();
			}
			else {
				Resolution::Select(nOldIndex); // Cancel restores every option
			}
		}
		for (int i = 0; i < SkillEffect::kOwnerCount; i++) {
			if (nRet != 1 && sliders[i].pCtrl != nullptr) {
				SkillEffect::SetOpacity((SkillEffect::Owner)i, nOldOpacity[i]);
			}
		}
		if (nRet == 1 && bSkillEffect) {
			SkillEffect::Save();
		}
		for (int i = 0; i < DamageNumber::kOwnerCount; i++) {
			if (nRet != 1 && checks[i].pCtrl != nullptr) {
				DamageNumber::SetVisible((DamageNumber::Owner)i, bOldVisible[i]);
			}
		}
		if (nRet == 1 && bDamageNumber) {
			DamageNumber::Save();
		}
		_CUISysOpt__SetRet(ecx, nRet);
	}

	// TMS113 void __thiscall CUISysOpt::~CUISysOpt(void *this)
	void(__thiscall* _CUISysOpt__dtor)(void* ecx) = nullptr;
	void __fastcall CUISysOpt__dtor_Hook(void* ecx, void* edx) {
		ZRef__Release(&combo);
		for (CtrlRef& slider : sliders) {
			SliderRef__Release(&slider);
		}
		for (CtrlRef& check : checks) {
			CheckRef__Release(&check);
		}
		_CUISysOpt__dtor(ecx);
	}

	// The texts of both features are drawn by the same hook
	bool HookDraw() {
		if (*(const DWORD*)kDrawSlot == (DWORD)CUISysOpt__Draw_Hook) {
			return true;
		}
		if (*(const DWORD*)kDrawSlot != kDraw) {
			return false;
		}
		SADDR(&_CWnd__Draw, kDraw);
		return WriteCodeInt(kDrawSlot, (DWORD)CUISysOpt__Draw_Hook);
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

	bool HookSkillEffect() {
		bSkillEffect = HookDraw() && SkillEffect::Hook();
		return bSkillEffect;
	}

	bool HookDamageNumber() {
		bDamageNumber = HookDraw() && DamageNumber::AddOptions();
		return bDamageNumber;
	}
}
