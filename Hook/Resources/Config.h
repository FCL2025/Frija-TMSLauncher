#pragma once
#include <string>

namespace Config {
	// Loaded from Hook.ini, default values are in Config.cpp
	extern std::string ServerAddr;
	extern unsigned short LoginServerPort;
	extern std::string WindowTitle;
	// Double jump, melee swing, action lock and primary stat only are switched by the server, see ServerOptions
	bool Load();

	// Socket
	const bool IsSendConnectKey = false;
	const std::string ConnectKey = "secret";
	const unsigned char RecvXOR = 0x00; // 0xC
	const unsigned char SendXOR = 0x00; // 0xC0
	// ResMan
	// If set MapleWZKey 0 will use maple version as wz key
	// To prevent WZ file unpacking, it's recommended to save MapleWZKey greater than 2000
	const unsigned int MapleWZKey = 0;
	// DamageSkin
	// Your own damage skin on a server that doesn't send one, TMS113 only. Needs Effect2.wz, 0 keeps the original look
	const int DamageSkinID = 0;
	// DamageCap
	// Max damage on a server that doesn't announce its own, TMS113 only. Up to 2147483647, 0 keeps the original value
	const double MaxDamage = 0;
	// AttackLimit
	// Count a total attack or defense of more than 1999, weapon or magic, of the player and of monsters, accuracy and avoidability
	// of the player above 999, and hits of monsters above 199,999, TMS113 only. Limits the chance to avoid a magic attack to 80%, thieves 95%
	const bool IsNoAttackLimit = true;
	// MaxHp
	// HP and MP up to 999,999 instead of 30,000 on a server that sends it, TMS113 only
	const bool IsMoreHp = true;
	// MaxLevel
	// Levels up to 999 instead of 255 on a server that sends them, TMS113 only
	const bool IsHighLevel = true;
	// Wnd
	const bool IsMultipleClient = true;
	// Logo
	// Skip the opening logo, TMS113 only
	const bool IsSkipLogo = true;
	// LoginUI
	// Remove find account, find password, soft keyboard, join and official website, TMS113 only
	const bool IsRemoveLoginButtons = true;
	// Resolution
	// Add a resolution combo box to the system option window, TMS113 only. Needs UI2.wz
	const bool IsChangeResolution = true;
	// UiScale
	// Double the size of all windows at 2K and 4K, TMS113 only. If false, only the status bar and what belongs to it is larger
	const bool IsScaleWindows = true;
	// SkillEffect
	// Add the opacity of skill effects to the system option window, TMS113 only. Needs IsChangeResolution
	const bool IsChangeSkillEffect = true;
	// DamageNumber
	// Add the visibility of damage numbers to the system option window, TMS113 only. Needs IsChangeResolution
	const bool IsChangeDamageNumber = true;
	// BuffTime
	// Show the last 60 seconds of a buff on its icon, TMS113 only
	const bool IsShowBuffTime = true;
	// PointAllocation
	// Add ability and skill points as fast as the player clicks, TMS113 only
	const bool IsFastPointAllocation = true;
	// StatWindow
	// Write the numbers in the detail window of the stat window with Chinese units, TMS113 only
	const bool IsChineseStatDetail = true;
	// Use a wider background for the detail window of the stat window, TMS113 only. Needs UI2.wz
	const bool IsWideStatDetail = true;
	// NpcDialog
	// The NPC dialog grows with its text up to this percentage of the screen height, TMS113 only. 0 keeps the original limit
	const int NpcDialogHeight = 75;
	// Pixels that one notch of the mouse wheel scrolls in the NPC dialog, a multiple of 8, TMS113 only. 0 keeps the original 8
	const int NpcDialogWheel = 64;
	// MemorySaver
	// Don't map Character2.wz and the following ones into memory, TMS113 only. Leaves more addresses for everything else
	const bool IsUnmapCharacter = true;
	// Release resources that weren't used for 3 minutes, all unused ones when memory runs low, TMS113 only
	const bool IsReleaseMemory = true;
	// HighAddress
	// Let the client use addresses above 2GB from the start, to find code that can't handle them. Debug build only
	const bool IsHighAddressTest = false;
} 