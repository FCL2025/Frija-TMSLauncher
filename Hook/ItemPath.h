#pragma once
#include <string>

// Items of newer clients in images split by more digits, such as Install/03015.img and Install/030150.img. TMS113 only
namespace ItemPath {
	bool Hook();
	// The image that holds the item, for example Item/Install/030150.img, or the one of its first four digits
	std::wstring FindImage(const std::wstring& sDirectory, int nItemID);
}
