#pragma once

// Writes why the client closes itself, crashes or loses the connection to Error.log in the client directory, TMS113 only
namespace ErrorLog {
	bool Hook();
	// The resources that were read last. After ResMan::Extend, which looks for the unchanged code of both functions
	bool HookResources();
	// Why a connection ended and the packets before it
	bool HookConnection();

	void OnConnecting(const char* sAddress, unsigned short uPort);
	void OnReceive(int nOpcode, DWORD dwSize); // The size is without the opcode

	// The packet that is being handled. The destructor also runs when the client throws
	class PacketScope {
	public:
		PacketScope(int nOpcode);
		~PacketScope();
	private:
		int nOld;
	};
}
