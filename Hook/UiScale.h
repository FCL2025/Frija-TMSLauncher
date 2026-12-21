#pragma once

// Larger status bar on large screens, TMS113 only. Gr2D draws the layers, this gives the windows a matching mouse.
// A scaled window has its position in the UI size, which is the screen size divided by Resolution::GetScale()
namespace UiScale {
	bool Hook();
	bool IsHooked();

	// While a scaled window handles the mouse, its tooltips are placed in the UI size and become scaled layers.
	// The destructor also runs when the client throws
	class InputScope {
	public:
		InputScope(bool bUi);
		~InputScope();
		InputScope(const InputScope&) = delete;
		InputScope& operator=(const InputScope&) = delete;
	private:
		bool bOld;
	};
}
