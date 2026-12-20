#pragma once

// The detail window of the stat window, TMS113 only
namespace StatWindow {
	// Use the wide background of UI2.wz. Without it the window keeps its original look
	bool WidenDetail();
	// Write attack and magic attack with Chinese units, such as 1(wan)3250 ~ 4(wan)4565
	bool HookAttack();
}
