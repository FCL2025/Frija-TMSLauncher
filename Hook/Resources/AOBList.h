#pragma once
#include <string>
#include <array>

#pragma region AntiCheat
// Locale Check
const std::wstring AOB_Scan_WinMain_Big5_Check = L"3D B6 03 00 00"; // TMS113-TMS194
// Remove TMS Anti-Cheat(NGS/HS/X3)
// TMS92-TMS183 turn on HS
// TMS157 turn on NGS
// TMS184 replace HS by X3
// TMS202 turn off X3
// The Calls couldn't work after TMS222
const std::array<std::wstring, 6> AOB_Scan_CSecurityClient__IsInstantiated_Calls = {

	L"74 21 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? E8", // TMS113-TMS121

	L"83 25 ?? ?? ?? 00 00 C3 33 C0 39 05 ?? ?? ?? 00 0F 95 C0 C3 8B ?? ?? ?? 85 C0", // TMS142-TMS148

	L"E8 ?? ?? ?? ?? 85 C0 74 22 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? E8", // TMS122-TMS134

	L"E8 ?? ?? ?? ?? 85 C0 74 0A E8 ?? ?? ?? ?? E8 ?? ?? ?? ?? 83 ?? ?? 00 0F", // TMS152-TMS183

	L"E8 ?? ?? ?? ?? 0F ?? ?? 85 ?? 74 ?? E8 ?? ?? ?? ?? E8 ?? ?? ?? ?? 83", // TMS184-TMS192

	L"E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 8D ?? ?? 50 8B ?? ?? E8", // TMS194

};

// Remove C++ Runtime Error: abnormal program termination
// CSecurityClient::ClearModule called by CWvsApp::ZtlExceptionHandler(68 00 00 00 80 6A 02)
const std::array<std::wstring, 2> AOB_Scan_CSecurityClient__ClearModule_Addrs = {
	L"B8 ?? ?? ?? ?? E8 ?? ?? ?? ?? 83 EC 10 56 68 ?? ?? ?? ?? 68", // TMS113-TMS121

	L"6A 10 B8 ?? ?? ?? ?? E8 ?? ?? ?? ?? 68 ?? ?? ?? ?? 68 80 00 00 00 FF", // TMS122-TMS148
};

// HS Version
const std::wstring AOB_Scan_HS_Key_Crypt = L"E8 ?? ?? ?? ?? EB 05 E8 ?? ?? ?? ?? 66"; // TMS113-TMS183
const std::wstring AOB_Scan_HS_Enter_Character_Page_TMS157 = L"83 ?? ?? ?? ?? ?? 00 74 45 83 ?? ?? 00 A1 ?? ?? ?? ?? FF ?? ?? ?? ?? ?? 8D ?? EC 68 ?? ?? ?? ?? 50 C6 ?? ?? 02 E8";
// Remove CRC
// MSCRC1 make game client crash every 30s
const std::wstring AOB_Scan_IWzGr2D__RenderFrame = L"56 8B F1 8B 06 57 56 FF 50 1C 8B F8 85 FF 7D 0C"; // TMS113-TMS182
const std::wstring AOB_Scan_IWzGr2D__RenderFrame_JMP_CWvsApp__Run = L"6A 01 FF 15 ?? ?? ?? ?? 8B ?? ?? 83 ?? 00 75"; // TMS113-TMS182
// MSCRC2 uneable enter or leave field in game
const std::wstring AOB_Scan_CWvsContext__OnEnterField = L"68 BA 00 00 00 8B ?? ?? ?? ?? ?? E8"; // TMS177-TMS192
#pragma endregion

#pragma region ResMan
const std::array<std::wstring, 2> AOB_Scan_IWzResMan__GetObjectA_Addrs = {
	L"B8 ?? ?? ?? ?? E8 ?? ?? ?? ?? 83 EC 14 83 ?? ?? 00 53 56 57 8B D9", // TMS113-TMS121
	L"6A 14 B8 ?? ?? ?? ?? E8 ?? ?? ?? ?? 8B D9 83 ?? ?? 00 83", // TMS122-TMS194
};
const std::array<std::wstring, 2> AOB_Scan_IWzProperty__GetItem_Addrs = {
	L"B8 ?? ?? ?? 00 E8 ?? ?? ?? 00 83 EC 14 83 65 F0 00 56 57 8B F1", // TMS113-TMS121
	L"6A 14 B8 ?? ?? ?? ?? E8 ?? ?? ?? 00 8B F1 83 65 F0 00 83", // TMS122-TMS194
};
#pragma endregion

#pragma region Wnd
// Client WindowMode TMS113-TMS122
const std::wstring AOB_Scan_Window_Mode = L"C7 ?? ?? 10 00 00 00 6A 03";
#pragma endregion

#pragma region Logo
// 5DC is the time(ms) between a click and the end of the logo
const std::wstring AOB_Scan_CLogo__Update = L"56 8B F1 83 7E 30 00 57 75 09 FF 15 ?? ?? ?? ?? 89 46 30 FF 15 ?? ?? ?? ?? 8B F8 8B 46 34 85 C0 74 14 2B F8 81 FF DC 05 00 00 76 07 8B CE E8"; // TMS113
#pragma endregion

#pragma region LoginUI
// push decClickArea, push top, push left, push id, push esi, call CCtrlButton::CreateCtrl
// Every pattern must end with the call, LoginUI::RemoveButtons replaces it
const std::array<std::wstring, 5> AOB_Scan_CUITitle__OnCreate_Buttons = {
	L"6A 00 6A 41 6A 78 68 EA 03 00 00 56 FF 50 20", // Find account, TMS113
	L"6A 00 6A 41 68 B9 00 00 00 68 EB 03 00 00 56 FF 50 20", // Find password, TMS113
	L"6A 00 6A 41 68 F0 00 00 00 68 EF 03 00 00 56 FF 50 20", // Soft keyboard, TMS113
	L"6A 00 6A 70 6A 0E 68 EC 03 00 00 56 FF 50 20", // Join, TMS113
	L"6A 00 6A 70 6A 72 68 ED 03 00 00 56 FF 50 20", // Official website, TMS113
};
#pragma endregion

#pragma region ScreenShake
const std::wstring AOB_Scan_CAnimationDisplayer__ctor = L"B8 ?? ?? ?? ?? E8 ?? ?? ?? ?? 83 EC 54 53 56 8B F1 8D 4E 04 8B C1 F7 D8 8D 51 FC 1B C0 23 C2 C7 06"; // TMS113
// 190 and 198 are the offsets of the shake force and start time, ScreenShake.cpp uses the same ones
const std::wstring AOB_Scan_CAnimationDisplayer__Update = L"DD 83 90 01 00 00 DC 1D ?? ?? ?? ?? 8B F8 89 7D EC DF E0 9E 0F 86 ?? ?? ?? ?? 8B C7 2B 83 98 01 00 00"; // TMS113
#pragma endregion

#pragma region CashShop
// 342C is the offset of the commodity list in CWvsContext, CashShop.cpp uses the same one
const std::wstring AOB_Scan_CWvsContext__SetSaleInfo = L"B8 ?? ?? ?? ?? E8 ?? ?? ?? ?? 81 EC 5C 04 00 00 53 8B D9 56 8D 8B 30 34 00 00 57 89 5D DC 89 4D D0 E8 ?? ?? ?? ?? 83 65 F0 00 8B 83 2C 34 00 00"; // TMS113
#pragma endregion

#pragma region Code
const std::wstring AOB_Code_Ret = L"31 C0 C3"; // xor eax,eax ret
const std::wstring AOB_Code_Ret1 = L"B8 01 00 00 00 C3"; // mov eax, 1 retn
const std::wstring AOB_Code_Pop_CreateCtrl_Args = L"83 C4 18"; // add esp, 18 (6 arguments)
#pragma endregion