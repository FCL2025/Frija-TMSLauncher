#pragma once

// The gameplay switches that the server decides for every player, TMS113 only.
// The features are hooked at startup and do nothing until the server turns them on
namespace ServerOptions {
	// CLIENT_OPTIONS of the Frija-v113 server: one int with a bit per switch, see server.ClientOptions
	const WORD kOpcode = 0x7D03;
	const size_t kSize = sizeof(DWORD);
	void OnPacket(const BYTE* pData);
}
