#include "pch.h"
#include "BuffTime.h"
#include "com/com.h"

#include <map>

namespace {
	const int kMaxSeconds = 60;

	// CTemporaryStatView::TEMPORARY_STAT, one icon
	const size_t kIdOffset = 0x20;
	const size_t kLayerOffset = 0x28;
	const size_t kNoShadowOffset = 0x34; // info/noShadow of an item, its icon doesn't show the time either
	const size_t kTimeLeftOffset = 0x38; // Milliseconds, 30 less at every update
	const DWORD kBattleship = 5221006; // Its icon counts the durability of the ship

	const int kIconSize = 32;
	const int kLayerZ = 0xC006156D; // The icon and the shadow on it are at 0xC006156C

	// Black pixels around every yellow one. The highest of the kDigitWidth bits is the left pixel
	const DWORD kDigitColor = 0xFFFFE632;
	const DWORD kOutlineColor = 0xFF000000;
	const int kDigitWidth = 7;
	const int kDigitHeight = 10;
	const int kDigitSpace = 2; // The outlines of two digits touch each other
	const int kOneWidth = 4; // At the right end of its bits
	const BYTE kDigits[10][kDigitHeight] = {
		{ 0x3E, 0x7F, 0x63, 0x63, 0x63, 0x63, 0x63, 0x63, 0x7F, 0x3E },
		{ 0x03, 0x07, 0x0F, 0x0F, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03 },
		{ 0x3E, 0x7F, 0x63, 0x03, 0x07, 0x0E, 0x1C, 0x38, 0x7F, 0x7F },
		{ 0x3E, 0x7F, 0x63, 0x03, 0x1E, 0x1E, 0x03, 0x63, 0x7F, 0x3E },
		{ 0x06, 0x0E, 0x1E, 0x36, 0x66, 0x66, 0x7F, 0x7F, 0x06, 0x06 },
		{ 0x7F, 0x7F, 0x60, 0x7E, 0x7F, 0x03, 0x03, 0x63, 0x7F, 0x3E },
		{ 0x3E, 0x7F, 0x60, 0x60, 0x7E, 0x7F, 0x63, 0x63, 0x7F, 0x3E },
		{ 0x7F, 0x7F, 0x03, 0x07, 0x06, 0x0E, 0x0C, 0x1C, 0x18, 0x18 },
		{ 0x3E, 0x7F, 0x63, 0x63, 0x3E, 0x3E, 0x63, 0x63, 0x7F, 0x3E },
		{ 0x3E, 0x7F, 0x63, 0x63, 0x7F, 0x3F, 0x03, 0x03, 0x7F, 0x3E },
	};

	// TMS113 HRESULT (__cdecl *)(const wchar_t *sName, const IID *, void **ppObject, IUnknown *pOuter), PcCreateObject of PCOM.dll
	typedef HRESULT(__cdecl* CreateObject_t)(const wchar_t* sName, const IID* iid, void** ppObject, IUnknown* pOuter);
	CreateObject_t& gCreateObject = *reinterpret_cast<CreateObject_t*>(0x00BF5ED0);

	// The methods of the client's IWzGr2D have other positions than in com/gr2d.h, the ones of the layer are the same
	void*& gGr2D = *reinterpret_cast<void**>(0x00BF66FC);
	const size_t kCreateLayerIndex = 0x60 / sizeof(void*);
	typedef HRESULT(__stdcall* CreateLayer_t)(void* pThis, int x, int y, UINT width, UINT height, int z, VARIANT vCanvas, VARIANT vFilter, IWzGr2DLayer** ppLayer);

	// Every number is drawn once and kept for the whole session, 4 KB each.
	// Never released, because the client's COM DLLs are unloaded before this one at exit
	static IWzCanvas* numbers[kMaxSeconds + 1] = {};

	struct Timer {
		IWzGr2DLayer* pLayer;
		int nSeconds;
	};
	// By icon. Never freed, because the client may still remove icons while this dll is unloaded
	static std::map<void*, Timer>& timers = *new std::map<void*, Timer>();
	static bool bHidden = false; // In the cash shop and the auction

	template <typename T>
	T& Field(void* pObject, size_t offset) {
		return *reinterpret_cast<T*>((BYTE*)pObject + offset);
	}

	_variant_t Missing() {
		return _variant_t((long)DISP_E_PARAMNOTFOUND, VT_ERROR);
	}

#pragma region Number
	int GetDigitWidth(int nDigit) {
		return nDigit == 1 ? kOneWidth : kDigitWidth;
	}

	// A new canvas still has the old content of its memory, and DrawRectangle can't make a pixel transparent
	bool Clear(IWzCanvas* pCanvas) {
		IWzRawCanvasPtr pRaw;
		int nPitch = 0;
		VARIANT address;
		VariantInit(&address);
		if (FAILED(pCanvas->get_rawCanvas(0, 0, &pRaw)) || pRaw == nullptr || FAILED(pRaw->raw__LockAddress(&nPitch, &address))) {
			return false;
		}
		const bool bLocked = (address.vt & VT_BYREF) != 0 && address.byref != nullptr;
		for (int y = 0; bLocked && y < kIconSize; y++) {
			memset((BYTE*)address.byref + y * nPitch, 0, kIconSize * sizeof(DWORD));
		}
		return SUCCEEDED(pRaw->raw__UnlockAddress(nullptr)) && bLocked;
	}

	bool DrawDigit(IWzCanvas* pCanvas, int nDigit, int x, int y, DWORD dwColor) {
		const int nWidth = GetDigitWidth(nDigit);
		for (int row = 0; row < kDigitHeight; row++) {
			for (int left = 0; left < nWidth; left++) {
				int right = left;
				while (right < nWidth && (kDigits[nDigit][row] & (1 << (nWidth - 1 - right)))) {
					right++;
				}
				if (right > left) {
					if (FAILED(pCanvas->raw_DrawRectangle(x + left, y + row, right - left, 1, dwColor))) {
						return false;
					}
					left = right;
				}
			}
		}
		return true;
	}

	bool DrawNumber(IWzCanvas* pCanvas, int nNumber) {
		const int digits[] = { nNumber / 10, nNumber % 10 };
		const int nFirst = nNumber >= 10 ? 0 : 1;
		const int nWidth = GetDigitWidth(digits[1]) + (nFirst == 0 ? GetDigitWidth(digits[0]) + kDigitSpace : 0);
		const int y = (kIconSize - kDigitHeight) / 2;
		// All outlines first, so that none of them covers the digit next to it
		for (bool bOutline : { true, false }) {
			int x = (kIconSize - nWidth) / 2;
			for (int i = nFirst; i < 2; i++) {
				const int nBorder = bOutline ? 1 : 0;
				for (int dy = -nBorder; dy <= nBorder; dy++) {
					for (int dx = -nBorder; dx <= nBorder; dx++) {
						if (!DrawDigit(pCanvas, digits[i], x + dx, y + dy, bOutline ? kOutlineColor : kDigitColor)) {
							return false;
						}
					}
				}
				x += GetDigitWidth(digits[i]) + kDigitSpace;
			}
		}
		return true;
	}

	IWzCanvas* GetNumber(int nNumber) {
		IWzCanvas*& pNumber = numbers[nNumber];
		if (pNumber == nullptr && gCreateObject != nullptr) {
			IWzCanvasPtr pCanvas;
			if (SUCCEEDED(gCreateObject(L"Canvas", &__uuidof(IWzCanvas), (void**)&pCanvas, nullptr)) && pCanvas != nullptr &&
				SUCCEEDED(pCanvas->raw_Create(kIconSize, kIconSize, Missing(), _variant_t((long)CP_A8R8G8B8))) &&
				Clear(pCanvas) && DrawNumber(pCanvas, nNumber)) {
				pNumber = pCanvas.Detach();
			}
		}
		return pNumber;
	}
#pragma endregion

#pragma region Layer
	// It hangs on the icon, so it moves with it and is enlarged with it at 2K and 4K
	IWzGr2DLayer* CreateLayer(IWzGr2DLayer* pIconLayer) {
		if (gGr2D == nullptr) {
			return nullptr;
		}
		const CreateLayer_t create = (*reinterpret_cast<CreateLayer_t**>(gGr2D))[kCreateLayerIndex];
		IWzGr2DLayerPtr pLayer;
		if (FAILED(create(gGr2D, 0, 0, 0, 0, 0, _variant_t(0L), Missing(), &pLayer)) || pLayer == nullptr ||
			FAILED(pLayer->put_z(kLayerZ)) || FAILED(pLayer->put_color(0xFFFFFFFF)) ||
			FAILED(pLayer->put_origin(_variant_t((IUnknown*)pIconLayer)))) {
			return nullptr;
		}
		return pLayer.Detach();
	}

	bool ShowNumber(IWzGr2DLayer* pLayer, IWzGr2DLayer* pIconLayer, int nNumber, bool bReplace) {
		IWzCanvas* pCanvas = GetNumber(nNumber);
		if (pCanvas == nullptr) {
			return false;
		}
		if (bReplace) {
			IWzCanvasPtr pOld;
			pLayer->raw_RemoveCanvas(_variant_t(-2L), &pOld); // All of them, the same as the client does for the shadow
		}
		// The client centers an icon of another size in its place
		int nWidth = kIconSize;
		int nHeight = kIconSize;
		pIconLayer->get_width(&nWidth);
		pIconLayer->get_height(&nHeight);
		_variant_t result;
		return SUCCEEDED(pLayer->raw_InsertCanvas(pCanvas, _variant_t(1000L), _variant_t(255L), _variant_t(255L), Missing(), Missing(), &result)) &&
			SUCCEEDED(pLayer->raw_RelMove(-(kIconSize - nWidth) / 2, -(kIconSize - nHeight) / 2, Missing(), Missing()));
	}

	void ReleaseLayer(Timer& timer) {
		if (timer.pLayer != nullptr) {
			timer.pLayer->Release();
			timer.pLayer = nullptr;
		}
	}

	void Remove(void* pIcon) {
		const auto it = timers.find(pIcon);
		if (it != timers.end()) {
			ReleaseLayer(it->second);
			timers.erase(it);
		}
	}

	// 0 if there is nothing to show
	int GetSeconds(void* pIcon) {
		const int tLeft = Field<int>(pIcon, kTimeLeftOffset);
		if (bHidden || tLeft <= 0 || tLeft > kMaxSeconds * 1000 || Field<int>(pIcon, kNoShadowOffset) != 0 ||
			Field<DWORD>(pIcon, kIdOffset) == kBattleship) {
			return 0;
		}
		return (tLeft + 999) / 1000;
	}

	void Update(void* pIcon) {
		const int nSeconds = GetSeconds(pIcon);
		IWzGr2DLayer* pIconLayer = Field<IWzGr2DLayer*>(pIcon, kLayerOffset);
		if (nSeconds == 0 || pIconLayer == nullptr) {
			Remove(pIcon);
			return;
		}
		const auto it = timers.find(pIcon);
		if (it != timers.end() && it->second.nSeconds == nSeconds) {
			return;
		}
		const bool bNew = it == timers.end();
		Timer& timer = bNew ? timers[pIcon] : it->second;
		if (bNew) {
			timer.pLayer = CreateLayer(pIconLayer);
		}
		// Also after a failure, so it isn't tried again before the next second
		timer.nSeconds = nSeconds;
		if (timer.pLayer != nullptr && !ShowNumber(timer.pLayer, pIconLayer, nSeconds, !bNew)) {
			DEBUG(L"Unable to show the time of a buff");
			ReleaseLayer(timer);
		}
	}
#pragma endregion

	// TMS113 void __thiscall CTemporaryStatView::TEMPORARY_STAT::SetLeft(TEMPORARY_STAT *this, int tNewLeft)
	// Called at the end of the constructor and at every update
	const DWORD kSetLeft = 0x007B832B;
	static void(__thiscall* _SetLeft)(void* ecx, int tNewLeft) = nullptr;
	void __fastcall SetLeft_Hook(void* ecx, void* edx, int tNewLeft) {
		_SetLeft(ecx, tNewLeft);
		Update(ecx);
	}

	// TMS113 void __thiscall CTemporaryStatView::TEMPORARY_STAT::~TEMPORARY_STAT(TEMPORARY_STAT *this)
	const DWORD kDestructor = 0x007B7FB1;
	static void(__thiscall* _Destructor)(void* ecx) = nullptr;
	void __fastcall Destructor_Hook(void* ecx, void* edx) {
		Remove(ecx); // First, it holds a reference to the layer of the icon
		_Destructor(ecx);
	}

	// TMS113 void __thiscall CTemporaryStatView::Hide(CTemporaryStatView *this). It only makes the icons transparent
	const DWORD kHide = 0x007B6546;
	static void(__thiscall* _Hide)(void* ecx) = nullptr;
	void __fastcall Hide_Hook(void* ecx, void* edx) {
		bHidden = true;
		for (auto& timer : timers) {
			ReleaseLayer(timer.second);
		}
		timers.clear();
		_Hide(ecx);
	}

	// TMS113 void __thiscall CTemporaryStatView::Show(CTemporaryStatView *this), on entering a map. The next update adds the numbers
	const DWORD kShow = 0x007B63C5;
	static void(__thiscall* _Show)(void* ecx) = nullptr;
	void __fastcall Show_Hook(void* ecx, void* edx) {
		bHidden = false;
		_Show(ecx);
	}

	// Nothing is changed unless every function is where it should be
	bool CheckClient() {
		const struct {
			DWORD dwAddress;
			BYTE code[13];
		} functions[] = {
			{ kSetLeft, { 0xB8, 0x38, 0xEA, 0xAD, 0x00, 0xE8, 0xE7, 0x24, 0x2D, 0x00, 0x83, 0xEC, 0x40 } },
			{ kDestructor, { 0xB8, 0x9A, 0xE9, 0xAD, 0x00, 0xE8, 0x61, 0x28, 0x2D, 0x00, 0x51, 0x56, 0x8B } },
			{ kHide, { 0xB8, 0x24, 0xE6, 0xAD, 0x00, 0xE8, 0xCC, 0x42, 0x2D, 0x00, 0x83, 0xEC, 0x30 } },
			{ kShow, { 0xB8, 0xF8, 0xE5, 0xAD, 0x00, 0xE8, 0x4D, 0x44, 0x2D, 0x00, 0x83, 0xEC, 0x30 } },
		};
		for (const auto& function : functions) {
			if (memcmp((const void*)function.dwAddress, function.code, sizeof(function.code)) != 0) {
				return false;
			}
		}
		return true;
	}
}

namespace BuffTime {
	bool Hook() {
		if (!CheckClient()) {
			DEBUG(L"Unable to match the buff icons of the client");
			return false;
		}
		SADDR(&_SetLeft, kSetLeft);
		SADDR(&_Destructor, kDestructor);
		SADDR(&_Hide, kHide);
		SADDR(&_Show, kShow);
		// SetLeft last: without the others a layer would stay after its icon
		return SHOOK(true, &_Destructor, Destructor_Hook) &&
			SHOOK(true, &_Hide, Hide_Hook) &&
			SHOOK(true, &_Show, Show_Hook) &&
			SHOOK(true, &_SetLeft, SetLeft_Hook);
	}
}
