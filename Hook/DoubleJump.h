#pragma once

// Pressing the jump key again in the air uses flash jump, TMS113 only
namespace DoubleJump {
	// Off until Enable, the server decides
	bool Hook();
	void Enable(bool bEnable);
}
