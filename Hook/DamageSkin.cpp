#include "pch.h"
#include "DamageSkin.h"
#include "ResMan.h"

#include <algorithm>
#include <map>
#include <memory>

// Every character of a number is a layer of its own that uses the pictures of the skin directly. Drawing the number into
// one picture, the way the client does, takes 25 times as long for a skin with animated pictures
namespace {
	const wchar_t* const kImagePath = L"Effect/DamageSkin.img";

	// TMS113 HRESULT (__cdecl *)(const wchar_t *sName, const IID *, void **ppObject, IUnknown *pOuter), PcCreateObject of PCOM.dll
	typedef HRESULT(__cdecl* CreateObject_t)(const wchar_t* sName, const IID* iid, void** ppObject, IUnknown* pOuter);
	CreateObject_t& gCreateObject = *reinterpret_cast<CreateObject_t*>(0x00BF5ED0);

	// The methods of the client's IWzGr2D have other positions than in com/gr2d.h, the ones of the layer are the same
	void*& gGr2D = *reinterpret_cast<void**>(0x00BF66FC);
	const size_t kCreateLayerIndex = 0x60 / sizeof(void*);
	typedef HRESULT(__stdcall* CreateLayer_t)(void* pThis, int x, int y, UINT width, UINT height, int z, VARIANT vCanvas, VARIANT vFilter, IWzGr2DLayer** ppLayer);

	// TMS113 void __thiscall CAnimationDisplayer::RegisterOneTimeAnimation(void *this, IWzGr2DLayerPtr pLayer)
	// Removes the layer after its animation, and takes over the reference
	const DWORD kRegisterLayer = 0x004365D3;
	static auto RegisterLayer = reinterpret_cast<void(__thiscall*)(void* ecx, IWzGr2DLayer* pLayer)>(kRegisterLayer);

	// The same values as in CAnimationDisplayer::Effect_HP
	const int kLayerZ = 0xC00614A4;
	const int kShowTime = 400;
	const int kFadeTime = 600;
	const int kRise = 30;
	const int kBottom = 6; // Lower edge of the digits, relative to y
	const int kOddDigitOffset = 3;
	const int kOldEffectLeft = 30; // The critical picture of the old structure has no origin
	const int kOldEffectTop = 52;

	enum {
		kNormalRest,
		kNormalFirst,
		kCriticalRest,
		kCriticalFirst,
		kSetCount
	};
	const wchar_t* const kSetNames[kSetCount] = { L"NoRed0", L"NoRed1", L"NoCri0", L"NoCri1" };

	// Digits, followed by the names in NoCustom
	enum Symbol {
		kTen = 10,
		kHundred,
		kThousand,
		kWan, // 10^4
		kYi, // 10^8
		kZhao, // 10^12
		kSymbolCount
	};

	struct Glyph {
		// All of the same size and origin, otherwise the layer moves when the picture changes.
		// Never released, because the client's COM DLLs are unloaded before this one at exit
		std::vector<IWzCanvas*> frames;
		int nWidth = 0;
		int nHeight = 0;
		int nOriginX = 0;
		int nOriginY = 0;
		int nDelay = 0;
		bool bOrigin = false;
	};

	struct GlyphSet {
		Glyph symbols[kSymbolCount];
		int nDigitSpace = 0;
		int nUnitSpace = 0;
	};

	struct Skin {
		GlyphSet sets[kSetCount];
		Glyph critical;
		Glyph miss;
		int nBelowOrigin = 0; // Height of a normal digit below its origin
		bool bStraight = false;
		bool bUnits = false; // 10^4 and 10^8
		bool bZhao = false;
		bool bEveryUnit = false; // Also 10, 100 and 1000, for skins without arabic digits
	};

	// Loaded once and kept for the session, nullptr if it can't be used. The client never lets go of a picture it has read:
	// a skin takes 2 to 3 MB, and half of them would be more than a 32-bit process can have
	const int kMaxSkins = 100;
	static std::map<int, Skin*>& skins = *new std::map<int, Skin*>();
	static int nLoaded = 0;
	// Skin of every character the server has announced
	static std::map<DWORD, int>& owners = *new std::map<DWORD, int>();
	static int nDefaultSkin = 0;
	static bool bHooked = false;

	_variant_t Missing() {
		return _variant_t((long)DISP_E_PARAMNOTFOUND, VT_ERROR);
	}

#pragma region Load
	// A link such as "0" leads to another node of the same directory
	IUnknownPtr GetNode(IWzProperty* pParent, const std::wstring& sPath, const std::wstring& sName) {
		_variant_t value;
		if (pParent == nullptr || FAILED(pParent->get_item(_bstr_t(sName.c_str()), &value)) || value.vt != VT_UNKNOWN) {
			return nullptr;
		}
		IUnknownPtr pNode(value.punkVal);
		if (IWzUOLPtr(pNode) != nullptr) {
			_variant_t target = ResMan::GetObjectA(sPath + L"/" + sName);
			return IUnknownPtr(ResMan::GetUnknown(&target));
		}
		return pNode;
	}

	int GetInt(IWzProperty* pParent, const wchar_t* sName, int nDefault) {
		_variant_t value;
		if (pParent == nullptr || FAILED(pParent->get_item(_bstr_t(sName), &value)) || value.vt == VT_EMPTY ||
			FAILED(VariantChangeType(&value, &value, 0, VT_I4))) {
			return nDefault;
		}
		return value.lVal;
	}

	// Copies the frames of an animation to the same size if they are different
	bool AlignFrames(Glyph& glyph, const std::vector<Glyph>& frames) {
		int nRight = 0;
		int nBottom = 0;
		bool bSame = true;
		for (const Glyph& frame : frames) {
			bSame &= frame.nWidth == glyph.nWidth && frame.nHeight == glyph.nHeight &&
				frame.nOriginX == glyph.nOriginX && frame.nOriginY == glyph.nOriginY;
		}
		if (bSame) {
			return true;
		}
		for (const Glyph& frame : frames) {
			glyph.nOriginX = (std::max)(glyph.nOriginX, frame.nOriginX);
			glyph.nOriginY = (std::max)(glyph.nOriginY, frame.nOriginY);
			nRight = (std::max)(nRight, frame.nWidth - frame.nOriginX);
			nBottom = (std::max)(nBottom, frame.nHeight - frame.nOriginY);
		}
		glyph.nWidth = glyph.nOriginX + nRight;
		glyph.nHeight = glyph.nOriginY + nBottom;
		for (size_t i = 0; i < frames.size(); i++) {
			IWzCanvasPtr pCanvas;
			if (gCreateObject == nullptr || FAILED(gCreateObject(L"Canvas", &__uuidof(IWzCanvas), (void**)&pCanvas, nullptr)) ||
				FAILED(pCanvas->raw_Create(glyph.nWidth, glyph.nHeight, Missing(), _variant_t((long)CP_A8R8G8B8))) ||
				FAILED(pCanvas->raw_Copy(glyph.nOriginX - frames[i].nOriginX, glyph.nOriginY - frames[i].nOriginY, glyph.frames[i], _variant_t(255L)))) {
				return false;
			}
			glyph.frames[i]->Release();
			glyph.frames[i] = pCanvas.Detach();
		}
		return true;
	}

	bool ReadCanvas(IUnknown* pNode, Glyph& glyph) {
		IWzCanvasPtr pCanvas(pNode);
		UINT width = 0;
		UINT height = 0;
		if (pCanvas == nullptr || FAILED(pCanvas->get_width(&width)) || FAILED(pCanvas->get_height(&height)) ||
			FAILED(pCanvas->get_cx(&glyph.nOriginX)) || FAILED(pCanvas->get_cy(&glyph.nOriginY))) {
			return false;
		}
		glyph.nWidth = width;
		glyph.nHeight = height;
		IWzPropertyPtr pProperty;
		pCanvas->get_property(&pProperty);
		glyph.nDelay = GetInt(pProperty, L"delay", 0);
		_variant_t origin;
		glyph.bOrigin = pProperty != nullptr && SUCCEEDED(pProperty->get_item(_bstr_t(L"origin"), &origin)) && origin.vt != VT_EMPTY;
		if (!glyph.bOrigin) {
			glyph.nOriginX = glyph.nWidth / 2;
			glyph.nOriginY = glyph.nHeight;
		}
		glyph.frames.push_back(pCanvas.Detach());
		return true;
	}

	// A picture, or an animation with the frames 0, 1, 2...
	bool LoadGlyph(IWzProperty* pParent, const std::wstring& sPath, const std::wstring& sName, Glyph& glyph) {
		IUnknownPtr pNode = GetNode(pParent, sPath, sName);
		if (pNode == nullptr) {
			return false;
		}
		if (ReadCanvas(pNode, glyph)) {
			return true;
		}
		IWzPropertyPtr pAnimation(pNode);
		std::vector<Glyph> frames;
		while (pAnimation != nullptr) {
			Glyph frame;
			pNode = GetNode(pAnimation, sPath + L"/" + sName, std::to_wstring(frames.size()));
			if (pNode == nullptr || !ReadCanvas(pNode, frame)) {
				break;
			}
			frames.push_back(frame);
		}
		if (frames.empty()) {
			return false;
		}
		glyph = frames[0];
		for (size_t i = 1; i < frames.size(); i++) {
			glyph.frames.push_back(frames[i].frames[0]);
		}
		return AlignFrames(glyph, frames);
	}

	IWzPropertyPtr GetDirectory(IWzProperty* pParent, const std::wstring& sPath, const std::wstring& sName) {
		return IWzPropertyPtr(GetNode(pParent, sPath, sName));
	}

	bool LoadDigits(IWzProperty* pSet, const std::wstring& sPath, GlyphSet& set) {
		for (int i = 0; i < 10; i++) {
			if (!LoadGlyph(pSet, sPath, std::to_wstring(i), set.symbols[i])) {
				return false;
			}
		}
		set.nDigitSpace = GetInt(pSet, L"numberSpace", 0);
		return true;
	}

	void LoadUnits(IWzProperty* pCustom, const std::wstring& sPath, std::wstring sName, GlyphSet& set) {
		IWzPropertyPtr pSet = GetDirectory(pCustom, sPath, sName);
		if (pSet == nullptr) {
			sName[0] = L'n'; // One skin has noRed0
			pSet = GetDirectory(pCustom, sPath, sName);
		}
		for (int i = kTen; i < kSymbolCount; i++) {
			LoadGlyph(pSet, sPath + L"/" + sName, std::to_wstring(i - kTen), set.symbols[i]);
		}
		set.nUnitSpace = GetInt(pSet, L"numberSpace", set.nDigitSpace);
	}

	bool HasSymbol(const Skin& skin, int nSymbol) {
		for (const GlyphSet& set : skin.sets) {
			if (set.symbols[nSymbol].frames.empty()) {
				return false;
			}
		}
		return true;
	}

	bool LoadSkin(int nID, Skin& skin) {
		IWzPropertyPtr pImage = ResMan::GetWzImage(kImagePath);
		const std::wstring sID = std::to_wstring(nID);
		const std::wstring sPath = std::wstring(kImagePath) + L"/" + sID;
		IWzPropertyPtr pEffect = GetDirectory(GetDirectory(pImage, kImagePath, sID), sPath, L"effect");
		const std::wstring sEffectPath = sPath + L"/effect";
		IWzPropertyPtr sets[kSetCount];
		for (int i = 0; i < kSetCount; i++) {
			sets[i] = GetDirectory(pEffect, sEffectPath, kSetNames[i]);
			if (!LoadDigits(sets[i], sEffectPath + L"/" + kSetNames[i], skin.sets[i])) {
				return false;
			}
		}

		IWzPropertyPtr pCustom = GetDirectory(pEffect, sEffectPath, L"NoCustom");
		if (pCustom != nullptr) {
			for (int i = 0; i < kSetCount; i++) {
				LoadUnits(pCustom, sEffectPath + L"/NoCustom", kSetNames[i], skin.sets[i]);
			}
			skin.bUnits = HasSymbol(skin, kWan) && HasSymbol(skin, kYi);
			skin.bZhao = skin.bUnits && HasSymbol(skin, kZhao);
			skin.bEveryUnit = skin.bUnits && HasSymbol(skin, kTen) && HasSymbol(skin, kHundred) && HasSymbol(skin, kThousand);
		}

		for (int i : { kCriticalFirst, kCriticalRest }) {
			for (const wchar_t* sName : { L"effect3", L"effect" }) {
				if (skin.critical.frames.empty()) {
					LoadGlyph(sets[i], sEffectPath + L"/" + kSetNames[i], sName, skin.critical);
				}
			}
		}
		for (const wchar_t* sName : { L"Miss", L"miss" }) {
			if (skin.miss.frames.empty()) {
				LoadGlyph(sets[kNormalRest], sEffectPath + L"/" + kSetNames[kNormalRest], sName, skin.miss);
			}
		}

		// The origin is at the bottom of most skins, but in the middle of others. The normal digits end where
		// the client's digits do, everything else keeps its distance to them
		int below[10];
		for (int i = 0; i < 10; i++) {
			const Glyph& digit = skin.sets[kNormalRest].symbols[i];
			below[i] = digit.nHeight - digit.nOriginY;
		}
		std::nth_element(below, below + 5, below + 10);
		skin.nBelowOrigin = below[5];
		skin.bStraight = GetInt(sets[kNormalRest], L"bottomFix", 0) != 0;
		return true;
	}

	const Skin* GetSkin(int nID) {
		if (!bHooked || nID <= 0) {
			return nullptr;
		}
		const auto it = skins.find(nID);
		if (it != skins.end()) {
			return it->second;
		}
		Skin*& pResult = skins[nID]; // Stays nullptr if it fails, so it isn't tried again
		// The client throws when a path is missing, for example without Effect2.wz
		try {
			std::unique_ptr<Skin> pSkin(new Skin());
			if (nLoaded < kMaxSkins && LoadSkin(nID, *pSkin)) {
				pResult = pSkin.release();
				nLoaded++;
			}
		}
		catch (...) {
		}
		if (pResult == nullptr) {
			DEBUG(L"Unable to load damage skin " + std::to_wstring(nID));
		}
		return pResult;
	}

	const Skin* GetSkinOf(DWORD dwCharacterId, bool bPlayer) {
		const auto it = owners.find(dwCharacterId);
		return GetSkin(it != owners.end() ? it->second : bPlayer ? nDefaultSkin : 0);
	}
#pragma endregion

#pragma region Show
	struct Item {
		const Glyph* pGlyph;
		int x; // Of the origin
		int y;
	};

	// Parts that are 0 are left out, such as in 1 yi 234 wan
	std::vector<int> ToSymbols(const Skin& skin, __int64 nDamage) {
		std::vector<int> symbols;
		const auto addDigits = [&](__int64 nValue) {
			const std::string s = std::to_string(nValue);
			for (size_t i = 0; i < s.size(); i++) {
				const int nPlace = (int)(s.size() - i) - 1;
				const bool bUnit = skin.bEveryUnit && nPlace < 4;
				if (bUnit && s[i] == '0' && s.size() > 1) {
					continue;
				}
				symbols.push_back(s[i] - '0');
				if (bUnit && nPlace > 0) {
					symbols.push_back(kTen + nPlace - 1);
				}
			}
		};
		const struct {
			bool bUsed;
			__int64 nValue;
			Symbol symbol;
		} units[] = {
			{ skin.bZhao, 1000000000000, kZhao },
			{ skin.bUnits, 100000000, kYi },
			{ skin.bUnits, 10000, kWan },
		};
		for (const auto& unit : units) {
			if (unit.bUsed && nDamage >= unit.nValue) {
				addDigits(nDamage / unit.nValue);
				symbols.push_back(unit.symbol);
				nDamage %= unit.nValue;
			}
		}
		if (nDamage > 0 || symbols.empty()) {
			addDigits(nDamage);
		}
		return symbols;
	}

	int GetAlpha(int nTime) {
		return nTime <= kShowTime ? 255 : 255 * (kShowTime + kFadeTime - nTime) / kFadeTime;
	}

	bool InsertFrames(IWzGr2DLayer* pLayer, const Glyph& glyph) {
		const int nEnd = kShowTime + kFadeTime;
		const int nDelay = glyph.frames.size() == 1 ? nEnd : glyph.nDelay > 0 ? (std::max)(glyph.nDelay, 30) : 100;
		for (int nTime = 0; nTime < nEnd; ) {
			const int nFrame = nTime / nDelay;
			const int nNext = (std::min)((nFrame + 1) * nDelay, nTime < kShowTime ? kShowTime : nEnd);
			_variant_t result;
			if (FAILED(pLayer->raw_InsertCanvas(glyph.frames[nFrame % glyph.frames.size()], _variant_t((long)(nNext - nTime)),
				_variant_t((long)GetAlpha(nTime)), _variant_t((long)GetAlpha(nNext)), Missing(), Missing(), &result))) {
				return false;
			}
			nTime = nNext;
		}
		return true;
	}

	IWzGr2DLayerPtr CreateLayer(const Item& item) {
		IWzGr2DLayerPtr pLayer;
		const CreateLayer_t create = (*reinterpret_cast<CreateLayer_t**>(gGr2D))[kCreateLayerIndex];
		const int x = item.x - item.pGlyph->nOriginX;
		const int y = item.y - item.pGlyph->nOriginY;
		int nNow = 0;
		if (FAILED(create(gGr2D, 0, 0, 0, 0, 0, _variant_t(0L), Missing(), &pLayer)) || pLayer == nullptr ||
			FAILED(pLayer->put_z(kLayerZ)) || FAILED(pLayer->put_color(0xFFFFFFFF)) || !InsertFrames(pLayer, *item.pGlyph) ||
			FAILED(pLayer->raw_RelMove(x, y, Missing(), Missing())) || FAILED(pLayer->get_currentTime(&nNow)) ||
			FAILED(pLayer->raw_RelMove(x, y - kRise, _variant_t((long)(nNow + kShowTime + kFadeTime)), Missing())) ||
			FAILED(pLayer->raw_Animate(GA_NORMAL, Missing(), Missing()))) {
			return nullptr;
		}
		return pLayer;
	}

	// All or nothing. A later layer covers the earlier ones
	bool Show(void* pDisplayer, const std::vector<Item>& items) {
		if (gGr2D == nullptr) {
			return false;
		}
		std::vector<IWzGr2DLayerPtr> layers;
		for (const Item& item : items) {
			IWzGr2DLayerPtr pLayer = CreateLayer(item);
			if (pLayer == nullptr) {
				DEBUG(L"Unable to show a damage skin");
				return false;
			}
			layers.push_back(pLayer);
		}
		for (IWzGr2DLayerPtr& pLayer : layers) {
			RegisterLayer(pDisplayer, pLayer.Detach());
		}
		return true;
	}

	// The same distances as in the client, plus numberSpace. x is the center of the number
	std::vector<Item> Arrange(const Skin& skin, __int64 nDamage, bool bCritical, int x, int y) {
		std::vector<Item> items(1); // The critical picture is below the digits
		const int nOriginY = y + kBottom - skin.nBelowOrigin;
		int nPosition = 0;
		int nRight = 0;
		int nLeft = 0;
		for (int nSymbol : ToSymbols(skin, nDamage)) {
			const size_t nIndex = items.size() - 1;
			const GlyphSet& set = skin.sets[(bCritical ? kCriticalRest : kNormalRest) + (nIndex == 0 ? 1 : 0)];
			const Glyph& glyph = set.symbols[nSymbol];
			if (nIndex == 0) {
				nLeft = -glyph.nOriginX;
			}
			else {
				const Glyph& previous = *items.back().pGlyph;
				const int nWidth = previous.nWidth - previous.nOriginX;
				nPosition += nWidth - nWidth * 3 / 5 + glyph.nOriginX + (nSymbol >= kTen ? set.nUnitSpace : set.nDigitSpace);
			}
			nRight = (std::max)(nRight, nPosition + glyph.nWidth - glyph.nOriginX);
			const int nOffset = skin.bStraight ? 0 : (nIndex % 2 == 0 ? 0 : kOddDigitOffset) - rand() % 2;
			items.push_back({ &glyph, nPosition, nOriginY + nOffset });
		}
		for (Item& item : items) {
			item.x += x - (nLeft + nRight) / 2;
		}

		const Glyph& critical = skin.critical;
		if (!bCritical || critical.frames.empty()) {
			items.erase(items.begin());
			return items;
		}
		items[0] = items[1];
		items[0].pGlyph = &critical;
		if (!critical.bOrigin) {
			items[0].x += critical.nOriginX - items[1].pGlyph->nOriginX - kOldEffectLeft;
			items[0].y += critical.nOriginY - kOldEffectTop;
		}
		return items;
	}
#pragma endregion
}

namespace DamageSkin {
	bool Hook(const int defaultID) {
		const BYTE registerLayer[] = { 0xB8, 0x94, 0x30, 0xAA, 0x00, 0xE8, 0x3F, 0x42, 0x65, 0x00, 0x56, 0x83, 0x65, 0xFC, 0x00, 0x83, 0xC1, 0x30 };
		if (memcmp((const void*)kRegisterLayer, registerLayer, sizeof(registerLayer)) != 0) {
			DEBUG(L"Unable to match the animation displayer of the client");
			return false;
		}
		nDefaultSkin = defaultID;
		bHooked = true;
		return true;
	}

	void OnPacket(const BYTE* pData) {
		const DWORD dwCharacterId = *(const DWORD*)pData;
		const int nID = *(const int*)(pData + sizeof(DWORD));
		owners[dwCharacterId] = nID;
		GetSkin(nID); // Now, not in the middle of a fight
	}

	bool ShowNumber(void* pDisplayer, DWORD dwCharacterId, bool bPlayer, int x, int y, __int64 nDamage, bool bCritical) {
		const Skin* pSkin = GetSkinOf(dwCharacterId, bPlayer);
		return pSkin != nullptr && nDamage > 0 && Show(pDisplayer, Arrange(*pSkin, nDamage, bCritical, x, y));
	}

	bool ShowMiss(void* pDisplayer, DWORD dwCharacterId, bool bPlayer, int x, int y) {
		const Skin* pSkin = GetSkinOf(dwCharacterId, bPlayer);
		return pSkin != nullptr && !pSkin->miss.frames.empty() && Show(pDisplayer, { { &pSkin->miss, x, y - pSkin->nBelowOrigin } });
	}
}
