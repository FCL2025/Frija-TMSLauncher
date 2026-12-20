#pragma once

// Places the quick slots next to the status bar if the screen is wide enough, TMS113 only
namespace QuickSlot {
	bool Hook();

	// After the status bar is created or the screen size has changed
	void AdjustPosition(void* pStatusBar);
}
