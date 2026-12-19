#pragma once

// Screen resolution chosen in the system option window, TMS113 only
namespace Resolution {
	bool Hook();

	int GetCount();
	const char* GetName(int index);
	// The chosen resolution. Login, cash shop and auction are always 800x600
	int GetIndex();
	// The resolution in use
	int GetWidth();
	int GetHeight();

	// Takes effect at the next frame
	void Select(int index);
	// Keeps the chosen resolution for the next start
	void Save();
}
