#pragma once

// Gr2D_DX8.dll of TMS113. It has no function to change the screen size, so the fields are set
// and the device is reset the same way as its own window mode switch does
namespace Gr2D {
	// The dll is loaded by the client, not at startup
	bool Hook(void* pGr2D);
	bool SetScreenSize(void* pGr2D, int width, int height);

	// Draws layers with a smaller alpha than the client has set
	bool HookLayer(void* pGr2D);
	// The percentage is read at every frame, so the pointer must stay valid
	void SetLayerOpacity(void* pLayer, const int* pPercent);

	// The window is smaller than the screen size if the monitor is too small
	void WindowToScreen(HWND hWnd, POINT& point);
	void ScreenToWindow(HWND hWnd, POINT& point);
}
