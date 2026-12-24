#pragma once

// Gr2D_DX8.dll of TMS113. It has no function to change the screen size, so the fields are set
// and the device is reset the same way as its own window mode switch does
namespace Gr2D {
	// Starts the client in a window on every monitor. Only changes the client, HookDisplayMode follows when it loads the dll
	bool FixDisplayMode();
	bool HookDisplayMode(void* pGr2D);

	// The dll is loaded by the client, not at startup
	bool Hook(void* pGr2D);
	bool SetScreenSize(void* pGr2D, int width, int height);

	// Draws layers with a smaller alpha than the client has set
	bool HookLayer(void* pGr2D);
	// The percentage is read at every frame, so the pointer must stay valid
	void SetLayerOpacity(void* pLayer, const int* pPercent);

	// Draws some layers larger. Their positions are UI positions: a pixel of the UI is nScale pixels of the screen
	bool HookScale(void* pGr2D);
	void SetScale(int nScale);
	// Everything that hangs on this vector is drawn larger. It must never be freed
	void AddScaledOrigin(void* pVector);
	// Until the layer is freed. Without it a layer is the same as the one it hangs on or lies on
	void SetLayerScaled(void* pLayer, bool bScaled);
	bool IsLayerScaled(void* pLayer);

	// The window is smaller than the screen size if the monitor is too small
	void WindowToScreen(HWND hWnd, POINT& point);
	void ScreenToWindow(HWND hWnd, POINT& point);
}
