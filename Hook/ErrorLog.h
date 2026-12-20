#pragma once

// Writes why the client closes itself or crashes to Error.log in the client directory, TMS113 only
namespace ErrorLog {
	bool Hook();
	// The resources that were read last. After ResMan::Extend, which looks for the unchanged code of both functions
	bool HookResources();

	// The packet that is being handled. The destructor also runs when the client throws
	class PacketScope {
	public:
		PacketScope(int nOpcode);
		~PacketScope();
	private:
		int nOld;
	};
}
