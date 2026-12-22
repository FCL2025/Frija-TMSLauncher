#include "pch.h"
#include "NameTag.h"
#include "ResMan.h"

#include <algorithm>
#include <map>

// The client puts a name tag together from w, c and e (UI/NameTag.img/<id>) and writes the name on it. An animated tag has the
// complete picture instead, as the animations 0, 1, 2... for names of different width. Its w, c and e are only a stand-in.
// The client still builds that one, and the finished frames take its place when it is put into the layer
namespace {
	const wchar_t* const kImagePath = L"UI/NameTag.img/";

	// Types of CLife::MakeNameTag
	const int kCharacterName = 1000;
	const int kGuildName = 1004;
	const int kBattleTeamName = 1005;
	const int kMedalName = 1006;

	// CLife, the layers of the name, of the guild or team below it and of the medal
	const size_t kLayersOffset = 0x7C;

	const int kMaxFrames = 512; // One tag repeats 55 pictures in 415 frames
	const int kDefaultDelay = 100;
	const size_t kMaxTagSize = 4 << 20;
	const size_t kMaxCacheSize = 16 << 20;

	// TMS113 HRESULT (__cdecl *)(const wchar_t *sName, const IID *, void **ppObject, IUnknown *pOuter), PcCreateObject of PCOM.dll
	typedef HRESULT(__cdecl* CreateObject_t)(const wchar_t* sName, const IID* iid, void** ppObject, IUnknown* pOuter);
	CreateObject_t& gCreateObject = *reinterpret_cast<CreateObject_t*>(0x00BF5ED0);

	// TMS113 long __thiscall CLife::MakeNameTag(CLife *this, const char *sName, IWzGr2DLayerPtr pOverlay, IWzVector2DPtr pOrigin,
	//     long nType, long nID, long, long, long, long), the last four for the guild mark
	const DWORD kMakeNameTag = 0x0062D04A;
	static int(__thiscall* _CLife__MakeNameTag)(void* ecx, const char* sName, void* pOverlay, void* pOrigin, int nType, int nID,
		int a6, int a7, int a8, int a9) = nullptr;
	// TMS113 unsigned int __thiscall IWzCanvas::DrawTextA(IWzCanvas *this, int nLeft, int nTop, Ztl_bstr_t sText, IWzFont *pFont,
	//     const Ztl_variant_t &vAlpha, const Ztl_variant_t &vTabOrg)
	static auto _IWzCanvas__DrawText = reinterpret_cast<UINT(__thiscall*)(IWzCanvas* ecx, int nLeft, int nTop, const wchar_t** sText,
		IWzFont* pFont, VARIANT* pAlpha, VARIANT* pTabOrg)>(0x00429545);
	// TMS113 Ztl_variant_t *__thiscall IWzGr2DLayer::InsertCanvas(IWzGr2DLayer *this, Ztl_variant_t *result, IWzCanvas *pCanvas,
	//     const Ztl_variant_t &vDelay, vAlpha0, vAlpha1, vZoom0, vZoom1)
	static auto _IWzGr2DLayer__InsertCanvas = reinterpret_cast<VARIANT * (__thiscall*)(IWzGr2DLayer * ecx, VARIANT * pResult, IWzCanvas * pCanvas,
		VARIANT * pDelay, VARIANT * pAlpha0, VARIANT * pAlpha1, VARIANT * pZoom0, VARIANT * pZoom1)>(0x0042893B);

	// In CLife::MakeNameTag
	const DWORD kRightEndCopy = 0x0062DA42; // call dword ptr [eax+80h], IWzCanvas::Copy of e
	const DWORD kDrawTextCall = 0x0062DAD1;
	const DWORD kInsertCanvasCall = 0x0062E471;

	struct Ring {
		bool bAnimated = false;
		int nHeightOffset = 0; // From the feet to the origin of the frames, which is where the name is written
		int nBottomOffset = 0; // Moves what is below the tag
		std::vector<int> widths; // Smallest width of the name for every animation
	};
	static std::map<int, Ring>& rings = *new std::map<int, Ring>();

	// The frames with the name on them
	struct Tag {
		std::vector<IWzCanvas*> pictures; // All of the same size and origin
		std::vector<std::pair<int, int>> frames; // Index of the picture and delay
		int nBottomOffset = 0;
		size_t nSize = 0;
	};
	// A tag is made again whenever the look of the character changes. Not released at exit, because the client's COM DLLs
	// are unloaded before this one
	static std::map<std::pair<int, std::wstring>, Tag>& tags = *new std::map<std::pair<int, std::wstring>, Tag>();
	static size_t nCacheSize = 0;

	// The name tag that is being made. The client makes one at a time, in the main thread
	struct Current {
		int nRing = 0; // 0 for everything but an animated tag
		IWzFont* pFont = nullptr;
		std::wstring sName;
		IWzGr2DLayer* pLayer = nullptr; // Set when the animation is in the layer
		int nBottomOffset = 0;
	};
	static Current current;
	// Also when the client leaves with an exception
	struct CurrentScope {
		~CurrentScope() { current = Current(); }
	};

	// CLife -> the layer of its animated tag and the offset for what is below it
	struct Below {
		IWzGr2DLayer* pLayer;
		int nOffset;
	};
	static std::map<void*, Below>& below = *new std::map<void*, Below>();

	_variant_t Missing() {
		return _variant_t((long)DISP_E_PARAMNOTFOUND, VT_ERROR);
	}

	int GetInt(IWzProperty* pParent, const wchar_t* sName, int nDefault) {
		_variant_t value;
		if (pParent == nullptr || FAILED(pParent->get_item(_bstr_t(sName), &value)) || value.vt == VT_EMPTY ||
			FAILED(VariantChangeType(&value, &value, 0, VT_I4))) {
			return nDefault;
		}
		return value.lVal;
	}

	IUnknownPtr GetNode(IWzProperty* pParent, const wchar_t* sName) {
		_variant_t value;
		if (pParent == nullptr || FAILED(pParent->get_item(_bstr_t(sName), &value)) || value.vt != VT_UNKNOWN) {
			return nullptr;
		}
		return IUnknownPtr(value.punkVal);
	}

	const Ring& GetRing(int nID) {
		const auto it = rings.find(nID);
		if (it != rings.end()) {
			return it->second;
		}
		Ring& ring = rings[nID];
		const std::wstring sPath = kImagePath + std::to_wstring(nID);
		if (!ResMan::Exists(sPath.c_str())) {
			return ring;
		}
		try {
			IWzPropertyPtr pRing = ResMan::GetWzImage(sPath);
			// Some tags have the flag under the second name
			ring.bAnimated = GetInt(pRing, L"aniNameTag", 0) != 0 || GetInt(pRing, L"wz2_aniNameTag", 0) != 0;
			if (!ring.bAnimated) {
				return ring;
			}
			int nMiddle = 0;
			IWzCanvasPtr pMiddle(GetNode(pRing, L"c"));
			if (pMiddle != nullptr) {
				pMiddle->get_cy(&nMiddle);
			}
			ring.nHeightOffset = GetInt(pRing, L"heightoffset", nMiddle);
			ring.nBottomOffset = GetInt(pRing, L"bottomoffset", 0);
			IWzPropertyPtr pWidths(GetNode(pRing, L"aniNameTagSize"));
			for (int nWidth; (nWidth = GetInt(pWidths, std::to_wstring(ring.widths.size()).c_str(), -1)) >= 0;) {
				ring.widths.push_back(nWidth);
			}
			if (ring.widths.empty()) {
				// Most tags don't say. These are the numbers of 648, and the pictures of the others have the same widths
				ring.widths = { 0, 45, 69 };
			}
		}
		catch (...) {
			ring.bAnimated = false;
			DEBUG(L"Unable to read the name tag " + std::to_wstring(nID));
		}
		return ring;
	}

	struct Source {
		IWzCanvasPtr pCanvas;
		int nWidth = 0;
		int nHeight = 0;
		int nX = 0; // Origin
		int nY = 0;
		int nDelay = 0;
	};

	bool ReadCanvas(IUnknown* pNode, Source& source) {
		source.pCanvas = IWzCanvasPtr(pNode);
		UINT width = 0;
		UINT height = 0;
		if (source.pCanvas == nullptr || FAILED(source.pCanvas->get_width(&width)) || FAILED(source.pCanvas->get_height(&height)) ||
			FAILED(source.pCanvas->get_cx(&source.nX)) || FAILED(source.pCanvas->get_cy(&source.nY)) || width == 0 || height == 0) {
			return false;
		}
		source.nWidth = width;
		source.nHeight = height;
		IWzPropertyPtr pProperty;
		source.pCanvas->get_property(&pProperty);
		source.nDelay = GetInt(pProperty, L"delay", kDefaultDelay);
		return true;
	}

	// The frames 0, 1, 2... of an animation. A link such as "0" repeats an earlier frame
	void ReadFrames(const std::wstring& sPath, std::vector<Source>& sources, std::vector<std::pair<int, int>>& frames) {
		IWzPropertyPtr pAnimation = ResMan::GetWzImage(sPath);
		std::map<IWzCanvas*, int> indexes;
		while (frames.size() < kMaxFrames) {
			const std::wstring sFrame = std::to_wstring(frames.size());
			IUnknownPtr pNode = GetNode(pAnimation, sFrame.c_str());
			if (IWzUOLPtr(pNode) != nullptr) {
				_variant_t target = ResMan::GetObjectA(sPath + L"/" + sFrame);
				pNode = IUnknownPtr(ResMan::GetUnknown(&target));
			}
			Source source;
			if (pNode == nullptr || !ReadCanvas(pNode, source)) {
				break;
			}
			const auto it = indexes.emplace(source.pCanvas.GetInterfacePtr(), (int)sources.size());
			frames.emplace_back(it.first->second, source.nDelay);
			if (it.second) {
				sources.push_back(source);
			}
		}
	}

	void Release(Tag& tag) {
		for (IWzCanvas* pCanvas : tag.pictures) {
			pCanvas->Release();
		}
		tag = Tag();
	}

	// Every picture gets the same size and origin, otherwise the tag moves with the animation
	bool Compose(const Ring& ring, const std::vector<Source>& sources, const std::wstring& sName, IWzFont* pFont, UINT nameWidth, Tag& tag) {
		int nLeft = 0;
		int nRight = 0;
		int nAbove = 0;
		int nBelow = 0;
		for (const Source& source : sources) {
			nLeft = (std::max)(nLeft, source.nX);
			nRight = (std::max)(nRight, source.nWidth - source.nX);
			nAbove = (std::max)(nAbove, source.nY);
			nBelow = (std::max)(nBelow, source.nHeight - source.nY);
		}
		// A layer ignores a negative y of the origin, so a tag is moved down with empty rows
		const int nOriginY = (std::max)(nAbove - ring.nHeightOffset, 0);
		nAbove += (std::max)(ring.nHeightOffset - nAbove, 0);
		const int nWidth = nLeft + nRight;
		const int nHeight = nAbove + nBelow;
		// The client places what is below the tag by the height of the first picture
		tag.nBottomOffset = ring.nBottomOffset + sources[0].nHeight - sources[0].nY - nBelow;
		tag.nSize = sources.size() * nWidth * nHeight * 4;
		if (nWidth <= 0 || nHeight <= 0 || tag.nSize > kMaxTagSize || gCreateObject == nullptr) {
			return false;
		}
		const _bstr_t sText(sName.c_str());
		for (const Source& source : sources) {
			IWzCanvasPtr pCanvas;
			UINT width;
			if (FAILED(gCreateObject(L"Canvas", &__uuidof(IWzCanvas), (void**)&pCanvas, nullptr)) ||
				FAILED(pCanvas->raw_Create(nWidth, nHeight, Missing(), _variant_t((long)CP_A8R8G8B8))) ||
				FAILED(pCanvas->raw_Copy(nLeft - source.nX, nAbove - source.nY, source.pCanvas, _variant_t(255L))) ||
				FAILED(pCanvas->raw_DrawText(nLeft - (int)nameWidth / 2, nAbove, sText, pFont, Missing(), Missing(), &width)) ||
				FAILED(pCanvas->put_cx(nLeft)) || FAILED(pCanvas->put_cy(nOriginY))) {
				return false;
			}
			tag.pictures.push_back(pCanvas.Detach());
		}
		return true;
	}

	// The widest animation made for a name of this width
	std::wstring FindAnimation(int nID, const Ring& ring, int nWidth) {
		const std::wstring sPath = kImagePath + std::to_wstring(nID) + L"/";
		for (int i = (int)ring.widths.size() - 1; i > 0; i--) {
			const std::wstring sAnimation = sPath + std::to_wstring(i);
			if (nWidth >= ring.widths[i] && ResMan::Exists((sAnimation + L"/0").c_str())) {
				return sAnimation;
			}
		}
		return sPath + L"0";
	}

	// Without frames if the tag can't be made
	const Tag& GetTag(int nID, const std::wstring& sName, IWzFont* pFont) {
		const auto key = std::make_pair(nID, sName);
		const auto it = tags.find(key);
		if (it != tags.end()) {
			return it->second;
		}
		Tag tag;
		try {
			const Ring& ring = GetRing(nID);
			UINT width = 0;
			std::vector<Source> sources;
			const bool bRead = SUCCEEDED(pFont->raw_CalcTextWidth(_bstr_t(sName.c_str()), Missing(), &width));
			if (bRead) {
				ReadFrames(FindAnimation(nID, ring, width), sources, tag.frames);
			}
			if (sources.empty() || !Compose(ring, sources, sName, pFont, width, tag)) {
				DEBUG(L"Unable to make the name tag " + std::to_wstring(nID));
				Release(tag);
			}
		}
		catch (...) {
			DEBUG(L"Unable to load the name tag " + std::to_wstring(nID));
			Release(tag);
		}
		// The layers keep the pictures they show
		if (nCacheSize + tag.nSize > kMaxCacheSize) {
			for (auto& entry : tags) {
				Release(entry.second);
			}
			tags.clear();
			nCacheSize = 0;
		}
		nCacheSize += tag.nSize;
		return tags[key] = std::move(tag);
	}

	// Moves the guild name, or the medal without a guild, to where the ring wants it. What is below follows,
	// because the client places every tag by the one above it
	void MoveBelow(void* pLife, int nType) {
		const auto it = below.find(pLife);
		if (it == below.end()) {
			return;
		}
		IWzGr2DLayer** layers = reinterpret_cast<IWzGr2DLayer**>((BYTE*)pLife + kLayersOffset);
		if (layers[0] != it->second.pLayer) {
			below.erase(it); // Another object at the same address
			return;
		}
		if (nType == kMedalName && layers[1] != nullptr) {
			return;
		}
		IWzGr2DLayer* pLayer = layers[nType == kMedalName ? 2 : 1];
		int x = 0;
		int y = 0;
		if (pLayer != nullptr && SUCCEEDED(pLayer->get_rx(&x)) && SUCCEEDED(pLayer->get_ry(&y))) {
			pLayer->raw_RelMove(x, y + it->second.nOffset, Missing(), Missing());
		}
	}

	int __fastcall CLife__MakeNameTag_Hook(void* ecx, void* edx, const char* sName, void* pOverlay, void* pOrigin, int nType, int nID,
		int a6, int a7, int a8, int a9) {
		current = Current();
		CurrentScope scope;
		if (nType == kCharacterName) {
			below.erase(ecx);
			if (nID > 0 && sName != nullptr && *sName != '\0' && GetRing(nID).bAnimated) {
				current.nRing = nID;
			}
		}
		const int nHeight = _CLife__MakeNameTag(ecx, sName, pOverlay, pOrigin, nType, nID, a6, a7, a8, a9);
		if (current.pLayer != nullptr) {
			if (current.nBottomOffset != 0) {
				below[ecx] = { current.pLayer, current.nBottomOffset };
			}
		}
		else if (nType == kGuildName || nType == kBattleTeamName || nType == kMedalName) {
			MoveBelow(ecx, nType);
		}
		return nHeight;
	}

	// Only to get the font with the color of the ring, and the name as the client writes it
	UINT __fastcall DrawText_Hook(IWzCanvas* ecx, void* edx, int nLeft, int nTop, const wchar_t** sText, IWzFont* pFont,
		VARIANT* pAlpha, VARIANT* pTabOrg) {
		if (current.nRing != 0 && sText != nullptr && *sText != nullptr) {
			current.pFont = pFont;
			current.sName = *sText;
		}
		return _IWzCanvas__DrawText(ecx, nLeft, nTop, sText, pFont, pAlpha, pTabOrg);
	}

	VARIANT* __fastcall InsertCanvas_Hook(IWzGr2DLayer* ecx, void* edx, VARIANT* pResult, IWzCanvas* pCanvas, VARIANT* pDelay,
		VARIANT* pAlpha0, VARIANT* pAlpha1, VARIANT* pZoom0, VARIANT* pZoom1) {
		const Tag* pTag = current.nRing != 0 && current.pFont != nullptr ? &GetTag(current.nRing, current.sName, current.pFont) : nullptr;
		if (pTag == nullptr || pTag->frames.empty()) {
			return _IWzGr2DLayer__InsertCanvas(ecx, pResult, pCanvas, pDelay, pAlpha0, pAlpha1, pZoom0, pZoom1);
		}
		for (size_t i = 0; i < pTag->frames.size(); i++) {
			if (i > 0) {
				VariantClear(pResult); // The client frees only the last one
			}
			_variant_t delay((long)pTag->frames[i].second);
			_IWzGr2DLayer__InsertCanvas(ecx, pResult, pTag->pictures[pTag->frames[i].first], &delay, pAlpha0, pAlpha1, pZoom0, pZoom1);
		}
		if (pTag->frames.size() > 1) {
			ecx->raw_Animate(GA_REPEAT, Missing(), Missing());
		}
		current.pLayer = ecx;
		current.nBottomOffset = pTag->nBottomOffset;
		return pResult;
	}

	// The client puts e at the top of the tag, which is only right if no other part is higher.
	// w and c are placed by their origin: y = [ebp+20h], the highest origin of the three, minus their own
	void __cdecl PlaceRightEnd(const BYTE* pEbp, int* pTop, IWzCanvas* pRightEnd) {
		int nOrigin;
		if (SUCCEEDED(pRightEnd->get_cy(&nOrigin))) {
			*pTop = *(const int*)(pEbp + 0x20) - nOrigin;
		}
	}

	// HRESULT __stdcall IWzCanvas::Copy(IWzCanvas *this, int nLeft, int nTop, IWzCanvas *pSource, VARIANT vAlpha)
	__declspec(naked) void RightEndCopy_Hook() {
		__asm {
			lea eax, [esp + 0x0C]
			push dword ptr [esp + 0x10]
			push eax
			push ebp
			call PlaceRightEnd
			add esp, 0x0C
			mov eax, [esp + 4]
			mov eax, [eax]
			jmp dword ptr [eax + 0x80]
		}
	}

	// call pTarget, then nop
	bool WriteCall(DWORD dwAddress, void* pTarget, size_t nSize) {
		DWORD dwProtect;
		if (!VirtualProtect((void*)dwAddress, nSize, PAGE_EXECUTE_READWRITE, &dwProtect)) {
			return false;
		}
		memset((void*)dwAddress, 0x90, nSize);
		*(BYTE*)dwAddress = 0xE8;
		*(DWORD*)(dwAddress + 1) = (DWORD)pTarget - (dwAddress + 5);
		VirtualProtect((void*)dwAddress, nSize, dwProtect, &dwProtect);
		FlushInstructionCache(GetCurrentProcess(), (void*)dwAddress, nSize);
		return true;
	}

	// Nothing is changed unless all of the code is where it should be
	bool CheckClient() {
		const struct {
			DWORD dwAddress;
			size_t nSize;
			BYTE code[10];
		} codes[] = {
			{ kMakeNameTag, 10, { 0xB8, 0xFD, 0x30, 0xAC, 0x00, 0xE8, 0xC8, 0xD7, 0x45, 0x00 } },
			{ kRightEndCopy, 6, { 0xFF, 0x90, 0x80, 0x00, 0x00, 0x00 } },
			// call IWzCanvas::DrawTextA and call IWzGr2DLayer::InsertCanvas
			{ kDrawTextCall, 5, { 0xE8, 0x6F, 0xBA, 0xDF, 0xFF } },
			{ kInsertCanvasCall, 5, { 0xE8, 0xC5, 0xA4, 0xDF, 0xFF } },
			// mov ecx, [ebp-58h]; lea ebx, [eax+ecx*4+7Ch]
			{ 0x0062E23C, 7, { 0x8B, 0x4D, 0xA8, 0x8D, 0x5C, 0x88, 0x7C } },
		};
		for (const auto& code : codes) {
			if (memcmp((const void*)code.dwAddress, code.code, code.nSize) != 0) {
				return false;
			}
		}
		return true;
	}
}

namespace NameTag {
	bool Hook() {
		if (!CheckClient()) {
			DEBUG(L"Unable to match the name tag function of the client");
			return false;
		}
		SADDR(&_CLife__MakeNameTag, kMakeNameTag);
		// The function last: without it no ring is set and the two calls do what they did before
		return WriteCall(kRightEndCopy, RightEndCopy_Hook, 6) &&
			WriteCall(kDrawTextCall, DrawText_Hook, 5) &&
			WriteCall(kInsertCanvasCall, InsertCanvas_Hook, 5) &&
			SHOOK(true, &_CLife__MakeNameTag, CLife__MakeNameTag_Hook);
	}
}
