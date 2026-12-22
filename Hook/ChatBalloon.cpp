#include "pch.h"
#include "ChatBalloon.h"
#include "com/com.h"

#include <algorithm>

namespace {
	// In the function that draws a balloon (0x48B8DC). Its variables are reached through its ebp
	const DWORD kBalloon = 0x0048B8DC;
	// mov ecx, [ebp-70h]; imul ecx, [ebp-0B8h], after the text is split into lines and before the size is calculated
	const DWORD kSize = 0x0048C55C;
	// call dword ptr [eax+80h], IWzCanvas::Copy of the head, n, the arrow, s and c. The sides and corners follow kMiddle by themselves
	const DWORD kTileCopies[] = { 0x0048C767, 0x0048C803, 0x0048C8DD, 0x0048C981, 0x0048CB16 };

	const BYTE kSizeCode[10] = { 0x8B, 0x4D, 0x90, 0x0F, 0xAF, 0x8D, 0x48, 0xFF, 0xFF, 0xFF };
	const BYTE kCopyCode[6] = { 0xFF, 0x90, 0x80, 0x00, 0x00, 0x00 };

	enum Variable {
		kN = -0x40,
		kNE = -0x28,
		kC = -0x7C,
		kE = -0x4C,
		kS = -0x38,
		kSE = -0x2C,
		kHead = -0x6C, // nullptr if the balloon has none
		kArrow = -0x3C, // nullptr if the balloon has none
		kLeft = -0x64, // Width of the left side
		kTop = -0x48,
		kTileWidth = -0x98, // Of n
		kTileCount = -0x50, // Tiles in a row, with the head or the arrow as one of them
		kMiddle = -0x9C, // Width between the sides, tile width * tile count
		kRowHeight = -0x70,
		kRowCount = -0xB8,
	};

	struct Piece {
		IWzCanvas* pCanvas = nullptr;
		int nWidth = 0;
		int nHeight = 0;
		int nX = 0; // Origin
		int nY = 0;
	};

	// The balloon that is being drawn, if the client can't do it by itself. It draws one at a time, in the main thread
	struct Frame {
		bool bActive = false;
		bool bDrawn = false;
		Piece n, ne, c, e, s, se, head, arrow;
		int nLeft = 0;
		int nTop = 0;
		int nMiddle = 0;
		int nBeforeCenter = 0; // Width of the tiles before the head and the arrow
		int nRowHeight = 0;
		int nRowCount = 0;
	};
	static Frame frame;

	template <typename T>
	T& Local(BYTE* pEbp, Variable nOffset) {
		return *reinterpret_cast<T*>(pEbp + nOffset);
	}

	_variant_t Missing() {
		return _variant_t((long)DISP_E_PARAMNOTFOUND, VT_ERROR);
	}

	bool Read(BYTE* pEbp, Variable nOffset, Piece& piece) {
		IWzCanvas* pCanvas = Local<IWzCanvas*>(pEbp, nOffset);
		UINT width = 0;
		UINT height = 0;
		if (pCanvas == nullptr || FAILED(pCanvas->get_width(&width)) || FAILED(pCanvas->get_height(&height)) ||
			FAILED(pCanvas->get_cx(&piece.nX)) || FAILED(pCanvas->get_cy(&piece.nY)) || width == 0 || height == 0) {
			return false;
		}
		piece.pCanvas = pCanvas;
		piece.nWidth = width;
		piece.nHeight = height;
		return true;
	}

	// The client gives every tile, the head and the arrow the width of n, and draws a tile over what is wider.
	// Newer balloons are made for another layout:
	// - A head that is wider than a tile makes the balloon wider.
	// - An arrow that is one pixel narrower makes the lower edge one pixel shorter than the upper one, and ne and e
	//   make up for it with an origin of -1
	// So the width between the sides follows from the upper edge, which has to end where ne starts
	void __cdecl SetSize(BYTE* pEbp) {
		frame = Frame();
		if (!Read(pEbp, kN, frame.n) || !Read(pEbp, kNE, frame.ne) || !Read(pEbp, kC, frame.c) ||
			!Read(pEbp, kE, frame.e) || !Read(pEbp, kS, frame.s) || !Read(pEbp, kSE, frame.se)) {
			return;
		}
		const bool bHead = Read(pEbp, kHead, frame.head);
		const bool bArrow = Read(pEbp, kArrow, frame.arrow);
		const int nTile = Local<int>(pEbp, kTileWidth);
		const int nHead = bHead ? frame.head.nWidth : nTile;
		// Every other balloon looks the way it always did
		if (nHead <= nTile && frame.ne.nX >= 0 && (!bArrow || frame.arrow.nWidth >= frame.s.nWidth) &&
			frame.c.nX == 0 && frame.c.nWidth >= nTile) {
			return;
		}
		const int nCount = Local<int>(pEbp, kTileCount);
		frame.nLeft = Local<int>(pEbp, kLeft);
		frame.nTop = Local<int>(pEbp, kTop);
		frame.nRowHeight = Local<int>(pEbp, kRowHeight);
		frame.nRowCount = Local<int>(pEbp, kRowCount);
		frame.nBeforeCenter = nCount / 2 * nTile;
		frame.nMiddle = (nCount - 1) * nTile + nHead + (std::min)(frame.ne.nX, 0);
		frame.bActive = true;
		Local<int>(pEbp, kMiddle) = frame.nMiddle;
	}

	void Copy(IWzCanvas* pCanvas, const Piece& piece, int x, int y) {
		pCanvas->raw_Copy(x, y, piece.pCanvas, _variant_t(255L));
	}

	// Tiles from x to nEnd. The last one is cut off, because the pieces are transparent and would show through each other
	void Fill(IWzCanvas* pCanvas, const Piece& tile, int x, int nEnd, int y) {
		for (; x + tile.nWidth <= nEnd; x += tile.nWidth) {
			Copy(pCanvas, tile, x, y - tile.nY);
		}
		if (x < nEnd) {
			const int nWidth = nEnd - x;
			pCanvas->raw_CopyEx(x, y - tile.nY, tile.pCanvas, (CANVAS_ALPHATYPE)255, nWidth, tile.nHeight,
				0, 0, nWidth, tile.nHeight, Missing());
		}
	}

	void DrawEdge(IWzCanvas* pCanvas, const Piece& tile, const Piece& center, int y, int nEnd) {
		int x = frame.nLeft;
		if (center.pCanvas != nullptr) {
			const int nCenter = x + frame.nBeforeCenter - center.nX;
			Fill(pCanvas, tile, x, nCenter, y);
			Copy(pCanvas, center, nCenter, y - center.nY);
			x = nCenter + center.nWidth;
		}
		Fill(pCanvas, tile, x, nEnd, y);
	}

	// Draws everything between the sides at the first tile and skips the tiles of the client. The corners come later
	bool __cdecl DrawTiles(IWzCanvas* pCanvas) {
		if (!frame.bActive) {
			return false;
		}
		if (!frame.bDrawn) {
			frame.bDrawn = true;
			const int nRight = frame.nLeft + frame.nMiddle;
			const int nBottom = frame.nTop + frame.nRowCount * frame.nRowHeight;
			DrawEdge(pCanvas, frame.n, frame.head, frame.nTop, nRight - frame.ne.nX);
			DrawEdge(pCanvas, frame.s, frame.arrow, nBottom, nRight - frame.se.nX);
			for (int y = frame.nTop; y < nBottom; y += frame.nRowHeight) {
				Fill(pCanvas, frame.c, frame.nLeft, nRight - frame.e.nX, y);
			}
		}
		return true;
	}

	__declspec(naked) void Size_Hook() {
		__asm {
			push ebp
			call SetSize
			add esp, 4
			mov ecx, [ebp - 0x70]
			imul ecx, [ebp - 0xB8]
			ret
		}
	}

	// HRESULT __stdcall IWzCanvas::Copy(IWzCanvas *this, int nLeft, int nTop, IWzCanvas *pSource, VARIANT vAlpha)
	__declspec(naked) void TileCopy_Hook() {
		__asm {
			push dword ptr [esp + 4]
			call DrawTiles
			add esp, 4
			test al, al
			jnz drawn
			mov eax, [esp + 4]
			mov eax, [eax]
			jmp dword ptr [eax + 0x80]
		drawn:
			xor eax, eax
			ret 0x20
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
		const BYTE entry[] = { 0xB8, 0xE1, 0x9C, 0xAA, 0x00, 0xE8, 0x36, 0xEF, 0x5F, 0x00, 0x81, 0xEC, 0xDC, 0x00, 0x00, 0x00 };
		if (memcmp((const void*)kBalloon, entry, sizeof(entry)) != 0 || memcmp((const void*)kSize, kSizeCode, sizeof(kSizeCode)) != 0) {
			return false;
		}
		for (DWORD dwAddress : kTileCopies) {
			if (memcmp((const void*)dwAddress, kCopyCode, sizeof(kCopyCode)) != 0) {
				return false;
			}
		}
		return true;
	}
}

namespace ChatBalloon {
	bool Hook() {
		if (!CheckClient()) {
			DEBUG(L"Unable to match the chat balloon function of the client");
			return false;
		}
		// The size last: without it no balloon is active and the tiles are copied as before
		for (DWORD dwAddress : kTileCopies) {
			if (!WriteCall(dwAddress, TileCopy_Hook, sizeof(kCopyCode))) {
				return false;
			}
		}
		return WriteCall(kSize, Size_Hook, sizeof(kSizeCode));
	}
}
