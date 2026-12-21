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
	// A pixel of the status bar is this many pixels of the screen
	int GetScale();
	// The screen size divided by the scale. Scaled layers and windows have their position in it
	int GetUiWidth();
	int GetUiHeight();
	// The client keeps tooltips and the IME window inside of the screen, or of the UI size
	void SetUiLimits(bool bUi);
	// Whether windows are as large as the status bar
	bool IsWindowsScaled();
	// The screen in the coordinates of a normal window
	int GetWindowAreaWidth();
	int GetWindowAreaHeight();

	// Takes effect at the next frame
	void Select(int index);
	// Keeps the chosen resolution for the next start
	void Save();
}
