#include "pch.h"
#include "ActionLock.h"
#include "AntiCheat.h"
#include "AttackLimit.h"
#include "AutoSkill.h"
#include "AvatarPath.h"
#include "BuffTime.h"
#include "CashGender.h"
#include "CashShop.h"
#include "Chair.h"
#include "ChatBalloon.h"
#include "DamageCap.h"
#include "DamageNumber.h"
#include "DamageSkin.h"
#include "DoubleJump.h"
#include "EquipSkill.h"
#include "ErrorLog.h"
#include "Gr2D.h"
#include "HighAddress.h"
#include "Hook.h"
#include "ItemMaker.h"
#include "ItemPath.h"
#include "JumpAttack.h"
#include "LoginUI.h"
#include "Logo.h"
#include "LongValue.h"
#include "NewAction.h"
#include "NewSkill.h"
#include "MaxHp.h"
#include "MaxLevel.h"
#include "MeleeSwing.h"
#include "MemorySaver.h"
#include "NameTag.h"
#include "Network.h"
#include "NpcDialog.h"
#include "PointAllocation.h"
#include "QuickSlot.h"
#include "ResMan.h"
#include "Resolution.h"
#include "SameSexMarriage.h"
#include "ScreenShake.h"
#include "SkillCast.h"
#include "StatWindow.h"
#include "SysOpt.h"
#include "UiScale.h"
#include "Wnd.h"

#include "Resources/Config.h"

#include <imm.h>
#pragma comment(lib, "imm32.lib")

namespace {
	static Rosemary gMapleR;
	static bool bGetStartupInfoALoaded = false;
	static bool bInitialized = false;

	// Make sure the executable unpacks itself.
	bool IsEXECaller(void* pReturnAddress) {
		if (!IsModuleCalled(L"MapleStory.exe", pReturnAddress)) {
			return false;	
		}
		if (gMapleR.IsSectionInitialized()) {
			DEBUG(L"Maple section list was already initialized");
			return true;
		}
		gMapleR.InitSectionList(L"MapleStory.exe");
		if (!gMapleR.IsSectionInitialized()) {
			DEBUG(L"Failed to init maple section list");
			return false;
		}
		DEBUG(L"Maple section list init ok");
		return true;
	}

	static auto _GetStartupInfoA = decltype(&GetStartupInfoA)(GetProcAddress(GetModuleHandleW(L"KERNEL32"), "GetStartupInfoA"));
	VOID WINAPI GetStartupInfoA_Hook(LPSTARTUPINFOA lpStartupInfo) {
		if (!bGetStartupInfoALoaded && IsEXECaller(_ReturnAddress())) {
			bGetStartupInfoALoaded = true;
			// Before all other patches, so that it also records their errors
			if (!ErrorLog::Hook()) {
				DEBUG(L"Unable to record why the client closes");
			}
			// Before the client converts its first text
			if (!HighAddress::FixConversions()) {
				DEBUG(L"Unable to fix conversions above 2GB");
			}
			// Click MapleStory.exe
			if (!Network::InitWSAData()) {
				DEBUG(L"Unable to init WSAData");
			}
			if (!Network::FixDomain(gMapleR)) {
				DEBUG(L"Unable to fix domain");
			}
			if (!AntiCheat::RemoveLocaleCheck(gMapleR)) {
				DEBUG(L"Unable to remove locale check");
			}
			// Click Play button
			if (Config::IsSendConnectKey) {
				Network::SetConnectKey(Config::ConnectKey);
			}
			if (!Network::Redirect(Config::ServerAddr, Config::LoginServerPort)) {
				DEBUG(L"Unable to redirect the connection");
			}
			if (!Network::RecvXOR(Config::RecvXOR)) {
				DEBUG(L"Unable to hook recv");
			}
			if (!Network::SendXOR(Config::SendXOR)) {
				DEBUG(L"Unable to hook send");
			}
			// Load AntiCheat 
			if (!AntiCheat::RemoveSecurityClient(gMapleR)) {
				DEBUG(L"Unable to remove SecurityClient");
			}
			// Open the wz files
			// Check if base.wz exists? wz default mode or img mode
			// Check if multiple.wz exists? wz multiple mode or wz default mode
			if (!HookEx::Mount(gMapleR, Network::GetMapleVersion(), &Config::MapleWZKey)) {
				DEBUG(L"Unable to mount ResMan");
			}
			if (!ResMan::Extend(gMapleR)) {
				DEBUG(L"Unable to extend ResMan");
			}
			if (!ErrorLog::HookResources()) {
				DEBUG(L"Unable to record the resources for the error log");
			}
			if (!ErrorLog::HookConnection()) {
				DEBUG(L"Unable to record the connection for the error log");
			}
			if (Config::IsReleaseMemory && !MemorySaver::HookRelease()) {
				DEBUG(L"Unable to release unused resources");
			}
			if (!DamageCap::Hook(Config::MaxDamage)) {
				DEBUG(L"Unable to change the damage cap");
			}
			if (Config::IsNoAttackLimit && !AttackLimit::Remove()) {
				DEBUG(L"Unable to remove the attack limit");
			}
			if (Config::IsMoreHp && !MaxHp::Raise()) {
				DEBUG(L"Unable to raise the HP and MP limit");
			}
			if (!MaxLevel::FixExp()) {
				DEBUG(L"Unable to fix the experience of level 200");
			}
			if (Config::IsHighLevel && !MaxLevel::Raise()) {
				DEBUG(L"Unable to raise the level limit");
			}
			// Game window is loaded
			if (!Wnd::FixWindowMode(gMapleR)) {
				DEBUG(L"Unable to fix window mode");
			}
			if (!Gr2D::FixDisplayMode()) {
				DEBUG(L"Unable to fix the display mode");
			}
			// Opening logo is played
			if (Config::IsSkipLogo && !Logo::Skip(gMapleR)) {
				DEBUG(L"Unable to skip logo");
			}
			// Animation displayer is created
			if (!ScreenShake::FixInit(gMapleR)) {
				DEBUG(L"Unable to fix the screen shake");
			}
			// Login UI is loaded
			if (Config::IsRemoveLoginButtons && !LoginUI::RemoveButtons(gMapleR)) {
				DEBUG(L"Unable to remove login buttons");
			}
			// Enter field, or choose a resolution in the system option window
			if (Config::IsChangeResolution) {
				if (!Resolution::Hook() || !SysOpt::Hook()) {
					DEBUG(L"Unable to add the resolution option");
				}
				else {
					if (!UiScale::Hook()) {
						DEBUG(L"Unable to enlarge the status bar");
					}
					if (!QuickSlot::Hook()) {
						DEBUG(L"Unable to dock the quick slots");
					}
					if (Config::IsChangeSkillEffect && !SysOpt::HookSkillEffect()) {
						DEBUG(L"Unable to add the skill effect options");
					}
					if (Config::IsChangeDamageNumber && !SysOpt::HookDamageNumber()) {
						DEBUG(L"Unable to add the damage number options");
					}
				}
			}
			if (!AntiCheat::RemoveRenderFrameCheck(gMapleR)) {
				DEBUG(L"Unable to remove Render Frame Check");
			}
			if (!ItemPath::Hook()) {
				DEBUG(L"Unable to find items in split images");
			}
			// Select character
			if (!AvatarPath::Hook()) {
				DEBUG(L"Unable to add the hairs and faces of newer clients");
			}
			if (!AntiCheat::RemoveEnterFieldCheck(gMapleR)) {
				DEBUG(L"Unable to remove Enter Field Check");
			}
			// Jump
			if (!DoubleJump::Hook()) {
				DEBUG(L"Unable to hook the jump key");
			}
			// Sit on a chair
			if (!Chair::Hook()) {
				DEBUG(L"Unable to add the offset and riding chairs");
			}
			// Name tag and chat balloon rings
			if (!NameTag::Hook()) {
				DEBUG(L"Unable to add the name tags of newer clients");
			}
			if (!ChatBalloon::Hook()) {
				DEBUG(L"Unable to correct the chat balloons of newer clients");
			}
			// Attack
			if (!DamageNumber::Hook() || !DamageSkin::Hook(Config::DamageSkinID)) {
				DEBUG(L"Unable to add the damage skins");
			}
			if (!JumpAttack::Hook()) {
				DEBUG(L"Unable to enable attacks while jumping");
			}
			if (!MeleeSwing::Hook()) {
				DEBUG(L"Unable to remove the melee swing");
			}
			if (!ActionLock::Hook()) {
				DEBUG(L"Unable to remove the action lock");
			}
			// Put on an equipment
			if (!CashGender::Hook()) {
				DEBUG(L"Unable to allow the cash equipment of the other gender");
			}
			// Load the skills at startup
			if (!NewSkill::Hook()) {
				DEBUG(L"Unable to read the skills of newer clients");
			}
			if (!NewAction::Hook()) {
				DEBUG(L"Unable to add the actions of newer clients");
			}
			// Use a skill
			if (!SkillCast::Hook()) {
				DEBUG(L"Unable to use the skills of newer clients");
			}
			// Get a buff
			if (Config::IsShowBuffTime && !BuffTime::Hook()) {
				DEBUG(L"Unable to show the time of the buffs");
			}
			// Open the skill window
			if (!EquipSkill::Hook()) {
				DEBUG(L"Unable to show the skills of the equipment");
			}
			if (!AutoSkill::Hook()) {
				DEBUG(L"Unable to use skills automatically");
			}
			// Use the Maker skill
			if (!ItemMaker::Hook()) {
				DEBUG(L"Unable to change the recipes of the Maker skill");
			}
			// Propose with an engagement ring box
			if (!SameSexMarriage::Hook()) {
				DEBUG(L"Unable to allow same-sex marriage");
			}
			// Add ability or skill points
			if (Config::IsFastPointAllocation && !PointAllocation::RemoveInterval()) {
				DEBUG(L"Unable to remove the interval of point allocation");
			}
			if (!PointAllocation::HookPrimaryStat()) {
				DEBUG(L"Unable to change the automatic point allocation");
			}
			if (!PointAllocation::HookAnyJob()) {
				DEBUG(L"Unable to allow skill points for every job");
			}
			// Open the stat window
			if (Config::IsWideStatDetail && !StatWindow::WidenDetail()) {
				DEBUG(L"Unable to widen the detail window");
			}
			if (Config::IsChineseStatDetail && !StatWindow::HookNumbers()) {
				DEBUG(L"Unable to change the numbers in the detail window");
			}
			// Talk to an NPC
			if (Config::NpcDialogHeight > 0 && !NpcDialog::RaiseHeight(Config::NpcDialogHeight)) {
				DEBUG(L"Unable to raise the height of the NPC dialog");
			}
			if (Config::NpcDialogWheel > 0 && !NpcDialog::HookWheel(Config::NpcDialogWheel)) {
				DEBUG(L"Unable to change the mouse wheel in the NPC dialog");
			}
			// Enter cash shop
			if (!CashShop::HookSaleInfo(gMapleR)) {
				DEBUG(L"Unable to hook cash shop sale info");
			}
			// Exit game
			if (!AntiCheat::RemoveTerminationError(gMapleR)) {
				DEBUG(L"Unable to remove termination error");
			}
			// After all patches: the client allocates almost everything later
			if (IS_DEBUG_MODE && Config::IsHighAddressTest && !HighAddress::OccupyLow()) {
				DEBUG(L"Unable to test high addresses");
			}
		}
		// The runtime of the client calls it again right before WinMain. Its global objects exist now, but no WZ file is open yet
		else if (bGetStartupInfoALoaded && !bInitialized && IsEXECaller(_ReturnAddress())) {
			bInitialized = true;
			if (Config::IsUnmapCharacter && !MemorySaver::HookFiles()) {
				DEBUG(L"Unable to read the large WZ files from the disk");
			}
			if (!LongValue::Hook()) {
				DEBUG(L"Unable to read the LONG values of newer clients");
			}
		}
		_GetStartupInfoA(lpStartupInfo);
	}

	// CreateMutexA is the first Windows library call after the executable unpacks itself. 
	static auto _CreateMutexA = decltype(&CreateMutexA)(GetProcAddress(GetModuleHandleW(L"KERNEL32"), "CreateMutexA"));
	HANDLE WINAPI CreateMutexA_Hook(LPSECURITY_ATTRIBUTES lpMutexAttributes, BOOL bInitialOwner, LPCSTR lpName) {
		if (Config::IsMultipleClient) {
			// Put this condition at the bottom
			if (lpName && strstr(lpName, "WvsClientMtx")) {
				// MultiClient: faking HANDLE is 0xBADF00D(BadFood)
				SetLastError(ERROR_SUCCESS); // An old ERROR_ALREADY_EXISTS would look like a running client
				return (HANDLE)0xBADF00D;
			}
		}
		return _CreateMutexA(lpMutexAttributes, bInitialOwner, lpName);
	}

	// The class can also be given as an atom, which must not be read as a string
	bool IsWindowClass(LPCSTR lpClassName, const char* name) {
		return !IS_INTRESOURCE(lpClassName) && strstr(lpClassName, name) != nullptr;
	}

	// The taskbar reads the icon as soon as the window appears. If the client doesn't answer it,
	// it falls back to the class icon and keeps it: WM_SETICON alone only changes the title bar
	template <typename T>
	void SetClassIcon(T& wndClass) {
		HICON hIcon = Wnd::GetIcon(false);
		if (hIcon == NULL) {
			DEBUG(L"Unable to load the class icon");
			return;
		}
		wndClass.hIcon = hIcon;
	}

	static auto _RegisterClassA = decltype(&RegisterClassA)(GetProcAddress(GetModuleHandleW(L"USER32"), "RegisterClassA"));
	ATOM WINAPI RegisterClassA_Hook(const WNDCLASSA* lpWndClass) {
		if (lpWndClass && IsWindowClass(lpWndClass->lpszClassName, "MapleStoryClass")) {
			WNDCLASSA wndClass = *lpWndClass;
			SetClassIcon(wndClass);
			return _RegisterClassA(&wndClass);
		}
		return _RegisterClassA(lpWndClass);
	}

	static auto _RegisterClassExA = decltype(&RegisterClassExA)(GetProcAddress(GetModuleHandleW(L"USER32"), "RegisterClassExA"));
	ATOM WINAPI RegisterClassExA_Hook(const WNDCLASSEXA* lpWndClass) {
		if (lpWndClass && lpWndClass->cbSize == sizeof(WNDCLASSEXA) && IsWindowClass(lpWndClass->lpszClassName, "MapleStoryClass")) {
			WNDCLASSEXA wndClass = *lpWndClass;
			SetClassIcon(wndClass);
			wndClass.hIconSm = Wnd::GetIcon(true);
			return _RegisterClassExA(&wndClass);
		}
		return _RegisterClassExA(lpWndClass);
	}

	static auto _CreateWindowExA = decltype(&CreateWindowEx)(GetProcAddress(GetModuleHandleW(L"USER32"), "CreateWindowExA"));
	HWND WINAPI CreateWindowExA_Hook(DWORD dwExStyle, LPCTSTR lpClassName, LPCTSTR lpWindowName, DWORD dwStyle, int x, int y, int nWidth, int nHeight, HWND hWndParent, HMENU hMenu, HINSTANCE hInstance, LPVOID lpParam) {
		// AOB 68 00 00 04 80
		if (IsWindowClass(lpClassName, "StartUpDlgClass")) {
			// Found in ShowADBalloon 
			return NULL;
		}
		if (IsWindowClass(lpClassName, "MapleStoryClass")) {
			// Found in ShowStartUpWnd
			lpWindowName = Config::WindowTitle.c_str(); //Customize game window title 	
			Wnd::FixMinimizeButton(dwStyle); // Show minimize button for TMS113 - TMS118
			// Place the game window in the center of the screen
			RECT screenRect;
			GetWindowRect(GetDesktopWindow(), &screenRect);
			int centerX = screenRect.right / 2 - nWidth / 2;
			int centerY = screenRect.bottom / 2 - nHeight / 2;
			HWND hWnd = _CreateWindowExA(dwExStyle, lpClassName, lpWindowName, dwStyle, centerX, centerY, nWidth, nHeight, hWndParent, hMenu, hInstance, lpParam);
			if (hWnd != NULL) {
				DWORD dwError = GetLastError();
				Wnd::SetIcon(hWnd);
				SetLastError(dwError);
			}
			return hWnd;
		}
		return _CreateWindowExA(dwExStyle, lpClassName, lpWindowName, dwStyle, x, y, nWidth, nHeight, hWndParent, hMenu, hInstance, lpParam);
	}

	static auto _ImmAssociateContext = decltype(&ImmAssociateContext)(GetProcAddress(GetModuleHandleW(L"IMM32"), "ImmAssociateContext"));
	HIMC WINAPI ImmAssociateContext_Hook(HWND hWnd, HIMC hIMC) {
		// Enable IME input
		HIMC overrideHIMC = ImmGetContext(hWnd);
		ImmSetOpenStatus(overrideHIMC, TRUE);
		return _ImmAssociateContext(hWnd, overrideHIMC);
	}
}

namespace Hook {
	void Install() {
		bool ok = SHOOK(true, &_GetStartupInfoA, GetStartupInfoA_Hook) &&
			SHOOK(true, &_CreateMutexA, CreateMutexA_Hook) &&
			SHOOK(true, &_RegisterClassA, RegisterClassA_Hook) &&
			SHOOK(true, &_RegisterClassExA, RegisterClassExA_Hook) &&
			SHOOK(true, &_CreateWindowExA, CreateWindowExA_Hook) &&
			SHOOK(true, &_ImmAssociateContext, ImmAssociateContext_Hook);
		if (!ok) {
			DEBUG(L"Failed to install hook");
		}
	}

	void Uninstall() {
		bool ok = SHOOK(false, &_GetStartupInfoA, GetStartupInfoA_Hook) &&
			SHOOK(false, &_CreateMutexA, CreateMutexA_Hook) &&
			SHOOK(false, &_RegisterClassA, RegisterClassA_Hook) &&
			SHOOK(false, &_RegisterClassExA, RegisterClassExA_Hook) &&
			SHOOK(false, &_CreateWindowExA, CreateWindowExA_Hook) &&
			SHOOK(false, &_ImmAssociateContext, ImmAssociateContext_Hook);
		if (!ok) {
			DEBUG(L"Failed to uninstall hook");
		}
		Network::ClearupWSA();
	}
}
