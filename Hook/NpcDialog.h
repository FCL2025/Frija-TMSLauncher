#pragma once

// The NPC dialog grows with its text before it gets a scroll bar, TMS113 only
namespace NpcDialog {
	// The highest dialog in percent of the screen height
	bool RaiseHeight(int percent);
	// How far one notch of the mouse wheel scrolls, in pixels
	bool HookWheel(int distance);
}
