#pragma once

// TMS113 code immediates that hold a value made from the 800x600 screen size.
// New value = (w * width + h * height) / 2 + offset + area * width * height, which gives the old value at 800x600
namespace {
	struct ScreenValue {
		DWORD address;
		int old;
		signed char w;
		signed char h;
		short offset;
		signed char area;
	};

	const ScreenValue kScreenValues[] = {
		{ 0x00437647, 600, 0, 2, 0, 0 }, // CAnimationDisplayer::RegisterFadeInOutAnimation canvas h
		{ 0x0043764D, 800, 2, 0, 0, 0 }, // CAnimationDisplayer::RegisterFadeInOutAnimation canvas w
		{ 0x0043777D, -300, 0, -1, 0, 0 }, // CAnimationDisplayer::RegisterFadeInOutAnimation y
		{ 0x00437782, -400, -1, 0, 0, 0 }, // CAnimationDisplayer::RegisterFadeInOutAnimation x
		{ 0x0043D6F7, 260, 0, 1, -40, 0 }, // Effect_RewardRullet y (CC
		{ 0x0043D6FC, 400, 1, 0, 0, 0 }, // Effect_RewardRullet x
		{ 0x0043D879, 260, 0, 1, -40, 0 }, // Effect_RewardRullet variant y (CC
		{ 0x0043D87E, 400, 1, 0, 0, 0 }, // Effect_RewardRullet variant x
		{ 0x0043DA5F, 260, 0, 1, -40, 0 }, // Effect_RewardRullet variant y (CC
		{ 0x0043DA64, 400, 1, 0, 0, 0 }, // Effect_RewardRullet variant x
		{ 0x0045B4EE, 800, 2, 0, 0, 0 }, // CAvatarMegaphone create off-screen x
		{ 0x0045C100, 900, 2, 0, 100, 0 }, // CAvatarMegaphone::Hello start x
		{ 0x0045C1E2, 575, 2, 0, -225, 0 }, // CAvatarMegaphone::Hello end x
		{ 0x0045C698, 575, 2, 0, -225, 0 }, // CAvatarMegaphone::Bye start x
		{ 0x0045C77E, 900, 2, 0, 100, 0 }, // CAvatarMegaphone::Bye end x
		{ 0x0046CEB4, 600, 0, 2, 0, 0 }, // centred dialog layer (cash shop) y
		{ 0x0046CEC6, 800, 2, 0, 0, 0 }, // centred dialog layer (cash shop) x
		{ 0x0048E183, 800, 2, 0, 0, 0 }, // CChatBalloon::MakeScreenBalloon x=(W-w)/2
		{ 0x004A47B5, 600, 2, 0, -200, 0 }, // CConfig::LoadCharacter default x wnd 13
		{ 0x004A47F9, 730, 2, 0, -70, 0 }, // CConfig::LoadCharacter default x wnd 14
		{ 0x004A482B, 720, 2, 0, -80, 0 }, // CConfig::LoadCharacter default x wnd 20
		{ 0x004A486A, 769, 2, 0, -31, 0 }, // CConfig::LoadCharacter default x wnd 30
		{ 0x004A48C7, 784, 2, 0, -16, 0 }, // CConfig::LoadCharacter saved wnd x max
		{ 0x004A4917, 584, 0, 2, -16, 0 }, // CConfig::LoadCharacter saved wnd y max
		{ 0x004D9453, 800, 2, 0, 0, 0 }, // CCtrlEdit::CreateIMECandWnd right clamp
		{ 0x004D9469, 600, 0, 2, 0, 0 }, // CCtrlEdit::CreateIMECandWnd bottom clamp
		{ 0x004E2C7A, 800, 2, 0, 0, 0 }, // CCtrlMLEdit::CreateIMECandWnd right clamp
		{ 0x004E2C90, 600, 0, 2, 0, 0 }, // CCtrlMLEdit::CreateIMECandWnd bottom clamp
		{ 0x004FB4E6, 600, 0, 2, 0, 0 }, // CDialog::CreateDlg(w h) y
		{ 0x004FB4FF, 800, 2, 0, 0, 0 }, // CDialog::CreateDlg(w h) x
		{ 0x004FB59F, 600, 0, 2, 0, 0 }, // CDialog::CreateDlg(UOL) y
		{ 0x004FB5B0, 800, 2, 0, 0, 0 }, // CDialog::CreateDlg(UOL) x
		{ 0x0051FF58, 600, 0, 2, 0, 0 }, // CUIWnd centred y (51ff38)
		{ 0x0051FF6B, 267, 1, 0, -133, 0 }, // CUIWnd centred x (51ff38)
		{ 0x00531A6F, 508, 0, 2, -92, 0 }, // CUIFadeYesNo toast y
		{ 0x00531A83, 464, 1, 0, 64, 0 }, // CUIFadeYesNo toast x
		{ 0x00531C61, 508, 0, 2, -92, 0 }, // CUIFadeYesNo toast y
		{ 0x00531C75, 464, 1, 0, 64, 0 }, // CUIFadeYesNo toast x
		{ 0x00531E7A, 508, 0, 2, -92, 0 }, // CUIFadeYesNo toast y
		{ 0x00531E8E, 464, 1, 0, 64, 0 }, // CUIFadeYesNo toast x
		{ 0x00531F50, 498, 0, 2, -102, 0 }, // CUIFadeYesNo type 4 toast y
		{ 0x00531F58, 588, 1, 0, 188, 0 }, // CUIFadeYesNo type 4 toast x
		{ 0x00532155, 508, 0, 2, -92, 0 }, // CUIFadeYesNo toast y
		{ 0x00532169, 464, 1, 0, 64, 0 }, // CUIFadeYesNo toast x
		{ 0x00532391, 508, 0, 2, -92, 0 }, // CUIFadeYesNo toast y
		{ 0x005323A5, 464, 1, 0, 64, 0 }, // CUIFadeYesNo toast x
		{ 0x00532587, 508, 0, 2, -92, 0 }, // CUIFadeYesNo toast y
		{ 0x0053259B, 464, 1, 0, 64, 0 }, // CUIFadeYesNo toast x
		{ 0x00532779, 508, 0, 2, -92, 0 }, // CUIFadeYesNo toast y
		{ 0x0053278D, 464, 1, 0, 64, 0 }, // CUIFadeYesNo toast x
		{ 0x005329AD, 508, 0, 2, -92, 0 }, // CUIFadeYesNo toast y
		{ 0x005329C1, 464, 1, 0, 64, 0 }, // CUIFadeYesNo toast x
		{ 0x00532BA1, 508, 0, 2, -92, 0 }, // CUIFadeYesNo toast y
		{ 0x00532BC1, 464, 1, 0, 64, 0 }, // CUIFadeYesNo toast x
		{ 0x00532D9F, 508, 0, 2, -92, 0 }, // CUIFadeYesNo toast y
		{ 0x00532DB3, 464, 1, 0, 64, 0 }, // CUIFadeYesNo toast x
		{ 0x00532F88, 498, 0, 2, -102, 0 }, // CUIFadeYesNo toast y
		{ 0x00532F9C, 464, 1, 0, 64, 0 }, // CUIFadeYesNo toast x
		{ 0x005331D7, 508, 0, 2, -92, 0 }, // CUIFadeYesNo toast y
		{ 0x005331EB, 464, 1, 0, 64, 0 }, // CUIFadeYesNo toast x
		{ 0x00545B8C, 800, 2, 0, 0, 0 }, // CField::ShowMobHPTag layer width
		{ 0x005463F9, 793, 2, 0, -7, 0 }, // CField::ShowMobHPTag gauge length
		{ 0x0054701A, 260, 0, 1, -40, 0 }, // CField::ShowScreenEffect y (CC
		{ 0x0054701F, 400, 1, 0, 0, 0 }, // CField::ShowScreenEffect x
		{ 0x00548CF4, 344, 1, 0, -56, 0 }, // timer x (w 112)
		{ 0x00548D98, 271, 1, 0, -129, 0 }, // timer x (w 258)
		{ 0x00551090, 400, 1, 0, 0, 0 }, // CField_AriantArena::OnShowResult x
		{ 0x00558225, 292, 1, 0, -108, 0 }, // CField_Battlefield scoreboard x
		{ 0x00564729, 535, 2, 0, -265, 0 }, // CField_Coconut score layer x
		{ 0x0056BBA4, 307, 1, 0, -93, 0 }, // CField_CookieHouse layer x
		{ 0x0056F260, 169, 1, 0, -231, 0 }, // CField_Dojang layer x
		{ 0x0056F2E8, 400, 1, 0, 0, 0 }, // CField_Dojang layer x
		{ 0x0056F36E, 631, 1, 0, 231, 0 }, // CField_Dojang layer x
		{ 0x0056F610, 317, 1, 0, -83, 0 }, // CField_Dojang HP gauge x
		{ 0x0056F69B, 482, 1, 0, 82, 0 }, // CField_Dojang HP gauge x
		{ 0x0056FDC0, 318, 1, 0, -82, 0 }, // CField_Dojang ::Update left gauge right edge
		{ 0x00570760, 345, 1, 0, -55, 0 }, // CField_Dojang ::OnClock x
		{ 0x0057408A, 600, 2, 0, -200, 0 }, // FishingKing ScoreSign x
		{ 0x005745AF, 600, 0, 2, 0, 0 }, // FishingKing ScoreBoard y
		{ 0x005745C6, 800, 2, 0, 0, 0 }, // FishingKing ScoreBoard x
		{ 0x0057DB4C, 600, 0, 2, 0, 0 }, // CField_LimitedView canvas h
		{ 0x0057DB51, 800, 2, 0, 0, 0 }, // CField_LimitedView canvas w
		{ 0x0057DBC8, 600, 0, 2, 0, 0 }, // CField_LimitedView fill h
		{ 0x0057DE73, -300, 0, -1, 0, 0 }, // CField_LimitedView y
		{ 0x0057DE79, -400, -1, 0, 0, 0 }, // CField_LimitedView x
		{ 0x0057E1F2, 237, 1, 0, -163, 0 }, // CField_LimitedView hole x
		{ 0x0057E391, 237, 1, 0, -163, 0 }, // CField_LimitedView hole x
		{ 0x0057E4D8, 237, 1, 0, -163, 0 }, // CField_LimitedView hole x
		{ 0x00581E71, 251, 1, 0, -149, 0 }, // CField_Massacre gauge x
		{ 0x00581EFD, 251, 1, 0, -149, 0 }, // CField_Massacre gauge x
		{ 0x00582051, 540, 1, 0, 140, 0 }, // CField_Massacre gauge right end x
		{ 0x005820D9, 251, 1, 0, -149, 0 }, // CField_Massacre gauge x
		{ 0x00582161, 251, 1, 0, -149, 0 }, // CField_Massacre gauge x
		{ 0x005822B9, 222, 1, 0, -178, 0 }, // CField_Massacre gauge x
		{ 0x0058242F, 251, 1, 0, -149, 0 }, // CField_Massacre gauge x
		{ 0x00582708, 304, 1, 0, -96, 0 }, // CField_Massacre timer x
		{ 0x0058304C, 540, 1, 0, 140, 0 }, // CField_Massacre gauge update x
		{ 0x00583159, 530, 1, 0, 130, 0 }, // CField_Massacre gauge update x
		{ 0x00583C2C, 158, 0, 1, -142, 0 }, // CField_MassacreResult board y
		{ 0x00583C31, 207, 1, 0, -193, 0 }, // CField_MassacreResult board x
		{ 0x00583FAB, 247, 0, 1, -53, 0 }, // CField_MassacreResult rank y
		{ 0x00583FB0, 233, 1, 0, -167, 0 }, // CField_MassacreResult rank x
		{ 0x0058421E, 247, 0, 1, -53, 0 }, // CField_MassacreResult rank y
		{ 0x00584223, 233, 1, 0, -167, 0 }, // CField_MassacreResult rank x
		{ 0x005918AA, 600, 0, 2, 0, 0 }, // event field board 591421 y
		{ 0x005918C2, 800, 2, 0, 0, 0 }, // event field board 591421 x
		{ 0x00594CE2, 260, 1, 0, -140, 0 }, // event field score layer x (59487a)
		{ 0x0059833A, 535, 2, 0, -265, 0 }, // event field score layer x (597ed2)
		{ 0x0059CDDA, 400, 2, 0, -400, 0 }, // versus HP right layer x
		{ 0x005BD077, 800, 2, 0, 0, 0 }, // screen message layer A
		{ 0x005BD7D1, 800, 2, 0, 0, 0 }, // screen message layer B
		{ 0x005CEE56, 400, 1, 0, 0, 0 }, // CInputSystem::Init cursor
		{ 0x005CEE60, 300, 0, 1, 0, 0 }, // CInputSystem::Init cursor
		{ 0x005CF07B, -300, 0, -1, 0, 0 }, // CInputSystem::SetCursorVectorPos
		{ 0x005CF087, -400, -1, 0, 0, 0 }, // CInputSystem::SetCursorVectorPos
		{ 0x005CF7BF, 800, 2, 0, 0, 0 }, // CInputSystem::SetCursorPos clamp
		{ 0x005CF7D8, 600, 0, 2, 0, 0 }, // CInputSystem::SetCursorPos clamp
		{ 0x005CFB77, 800, 2, 0, 0, 0 }, // CInputSystem::UpdateMouse clamp
		{ 0x005CFB90, 600, 0, 2, 0, 0 }, // CInputSystem::UpdateMouse clamp
		{ 0x0062690A, 600, 0, 2, 0, 0 }, // centred item dialog 626822 ctor
		{ 0x00626914, 800, 2, 0, 0, 0 }, // centred item dialog 626822 ctor
		{ 0x0066F214, 400, 1, 0, 0, 0 }, // CMapLoadable::TransientLayer_Weather
		{ 0x0066F219, 300, 0, 1, 0, 0 }, // CMapLoadable::TransientLayer_Weather
		{ 0x0066F223, 400, 1, 0, 0, 0 }, // CMapLoadable::TransientLayer_Weather
		{ 0x0066F228, 300, 0, 1, 0, 0 }, // CMapLoadable::TransientLayer_Weather
		{ 0x0066F2DD, 800, 2, 0, 0, 0 }, // CMapLoadable::TransientLayer_Weather
		{ 0x0066F2EF, 600, 0, 2, 0, 0 }, // CMapLoadable::TransientLayer_Weather
		{ 0x0066F30E, 390, 1, 0, -10, 0 }, // CMapLoadable::TransientLayer_Weather
		{ 0x0066F32F, 290, 0, 1, -10, 0 }, // CMapLoadable::TransientLayer_Weather
		{ 0x0066F37F, 390, 1, 0, -10, 0 }, // CMapLoadable::TransientLayer_Weather
		{ 0x0066F3A0, 590, 0, 2, -10, 0 }, // CMapLoadable::TransientLayer_Weather
		{ 0x0066F3EB, 800, 2, 0, 0, 0 }, // CMapLoadable::TransientLayer_Weather
		{ 0x0066F3FD, 600, 0, 2, 0, 0 }, // CMapLoadable::TransientLayer_Weather
		{ 0x0066F40B, 400, 1, 0, 0, 0 }, // CMapLoadable::TransientLayer_Weather
		{ 0x0066F41E, 800, 2, 0, 0, 0 }, // CMapLoadable::TransientLayer_Weather
		{ 0x0066F430, 600, 0, 2, 0, 0 }, // CMapLoadable::TransientLayer_Weather
		{ 0x0066F43C, -400, -1, 0, 0, 0 }, // CMapLoadable::TransientLayer_Weather
		{ 0x0066F463, 800, 2, 0, 0, 0 }, // CMapLoadable::TransientLayer_Weather
		{ 0x0066F475, 600, 0, 2, 0, 0 }, // CMapLoadable::TransientLayer_Weather
		{ 0x0066F49B, -300, 0, -1, 0, 0 }, // CMapLoadable::TransientLayer_Weather
		{ 0x0066F4A8, 800, 2, 0, 0, 0 }, // CMapLoadable::TransientLayer_Weather
		{ 0x0066F4BA, 600, 0, 2, 0, 0 }, // CMapLoadable::TransientLayer_Weather
		{ 0x0066F4E0, 300, 0, 1, 0, 0 }, // CMapLoadable::TransientLayer_Weather
		{ 0x0066FE83, 600, 0, 2, 0, 0 }, // CMapLoadable::TransientLayer_Weather
		{ 0x0066FE8A, 800, 2, 0, 0, 0 }, // CMapLoadable::TransientLayer_Weather
		{ 0x0066FE92, -300, 0, -1, 0, 0 }, // CMapLoadable::TransientLayer_Weather
		{ 0x0066FE9A, -400, -1, 0, 0, 0 }, // CMapLoadable::TransientLayer_Weather
		{ 0x00670A30, 800, 2, 0, 0, 0 }, // CMapLoadable::TransientLayer_FireCracker
		{ 0x00670A37, 600, 0, 2, 0, 0 }, // CMapLoadable::TransientLayer_FireCracker
		{ 0x00670B4C, 800, 2, 0, 0, 0 }, // CMapLoadable::TransientLayer_NewYear
		{ 0x00670B56, 600, 0, 2, 0, 0 }, // CMapLoadable::TransientLayer_NewYear
		{ 0x00670DF3, 400, 1, 0, 0, 0 }, // CMapLoadable::RestoreViewRange
		{ 0x00670E5A, 300, 0, 1, 0, 0 }, // CMapLoadable::RestoreViewRange
		{ 0x00670F21, 300, 0, 1, 0, 0 }, // CMapLoadable::RestoreViewRange
		{ 0x006C21CC, 400, 1, 0, 0, 0 }, // text-line vectors x (RelMove; 5 lines; object made at a1fc6a)
		{ 0x006F794B, 255, 1, 0, -145, 0 }, // centred window 6f7828 x (w 290)
		{ 0x00739BE0, 797, 2, 0, -3, 0 }, // state icon layer +0x3b0 x (right edge)
		{ 0x0074E132, 1920000, 0, 0, 0, 4 }, // screenshot: snapshot buffer size in bytes (32-bit pixels)
		{ 0x0074E1B6, 1440000, 0, 0, 0, 3 }, // screenshot: RGB buffer size in bytes
		{ 0x0074E1CF, 480000, 0, 0, 0, 1 }, // screenshot: pixel count of the conversion loop
		{ 0x0074E240, 800, 2, 0, 0, 0 }, // screenshot: JPEG width
		{ 0x0074E245, 600, 0, 2, 0, 0 }, // screenshot: JPEG height
		{ 0x007B67AC, 297, 0, 1, -3, 0 }, // CTemporaryStatView::AdjustPosition icon y
		{ 0x007B67CB, 397, 1, 0, -3, 0 }, // CTemporaryStatView::AdjustPosition icon x
		{ 0x007B68B5, 297, 0, 1, -3, 0 }, // CTemporaryStatView::AdjustPosition shadow y
		{ 0x007B68D4, 397, 1, 0, -3, 0 }, // CTemporaryStatView::AdjustPosition shadow x
		{ 0x007B69B6, -797, -2, 0, 3, 0 }, // CTemporaryStatView::ShowToolTip hit test
		{ 0x007B6B9C, -797, -2, 0, 3, 0 }, // CTemporaryStatView::FindIcon hit test
		{ 0x007D5278, 600, 0, 2, 0, 0 }, // centred RelMove of a window layer; y
		{ 0x007D5286, 800, 2, 0, 0, 0 }, // centred RelMove of a window layer; x
		{ 0x007DCC36, 600, 0, 2, 0, 0 }, // centred dialog 7dca63 y
		{ 0x007DCC44, 800, 2, 0, 0, 0 }, // centred dialog 7dca63 x
		{ 0x007E31A8, 800, 2, 0, 0, 0 }, // CSlideNotice window width (top bar)
		{ 0x007E32A3, 600, 0, 2, 0, 0 }, // slide notice Draw: clear rect height
		{ 0x007E32A8, 800, 2, 0, 0, 0 }, // slide notice Draw: clear rect width
		{ 0x007E35B5, 800, 2, 0, 0, 0 }, // slide notice scroll duration (text width + W) * 15 ms
		{ 0x007E38A1, 800, 2, 0, 0, 0 }, // slide notice scroll start x
		{ 0x007E39F2, 800, 2, 0, 0, 0 }, // slide notice WrapClip width (text width + W)
		{ 0x007E5EFA, 197, 1, 0, -203, 0 }, // CUIChangingLicenseNotice-like dialog x
		{ 0x007E796B, 760, 2, 0, -40, 0 }, // notice window 7e788a x (right anchored)
		{ 0x007E89F2, 760, 2, 0, -40, 0 }, // notice window 7e8911 x (right anchored)
		{ 0x007EAC36, 600, 0, 2, 0, 0 }, // centred notice window 7eab38 y
		{ 0x007EAC47, 800, 2, 0, 0, 0 }, // centred notice window 7eab38 x
		{ 0x007EC55C, 600, 0, 2, 0, 0 }, // centred notice window 7ec458 y
		{ 0x007EC56D, 800, 2, 0, 0, 0 }, // centred notice window 7ec458 x
		{ 0x007EDC1E, 600, 0, 2, 0, 0 }, // centred notice window 7edafc y
		{ 0x007EDC2F, 800, 2, 0, 0, 0 }, // centred notice window 7edafc x
		{ 0x007EE76A, 600, 0, 2, 0, 0 }, // centred notice window 7ee26e y
		{ 0x007EE77B, 800, 2, 0, 0, 0 }, // centred notice window 7ee26e x
		{ 0x007F1C86, 197, 1, 0, -203, 0 }, // CUITransferWorldLicenseNotice-like dialog x
		{ 0x007F33F2, 600, 0, 2, 0, 0 }, // centred notice window 7f3312 y (minus 80)
		{ 0x007F3406, 800, 2, 0, 0, 0 }, // centred notice window 7f3312 x
		{ 0x007FAD26, 780, 2, 0, -20, 0 }, // window 7fac51 saved position clamp x
		{ 0x007FAD33, 580, 0, 2, -20, 0 }, // window 7fac51 saved position clamp y
		{ 0x00805A93, 800, 2, 0, 0, 0 }, // dialog clamp right edge
		{ 0x00805AA6, 600, 0, 2, 0, 0 }, // dialog clamp bottom edge
		{ 0x0085664D, 374, 0, 2, -226, 0 }, // CUIGameMenu y (bar block)
		{ 0x00856653, 653, 1, 0, 253, 0 }, // CUIGameMenu x (bar block) [0xbf6140]
		{ 0x00856F1D, 322, 0, 2, -278, 0 }, // CUIShortCutMenu y (bar block)
		{ 0x00856F23, 707, 1, 0, 307, 0 }, // CUIShortCutMenu x (bar block) [0xbf6144]
		{ 0x0086328C, 780, 2, 0, -20, 0 }, // CUIMiniMap saved position clamp x
		{ 0x0086329F, 580, 0, 2, -20, 0 }, // CUIMiniMap saved position clamp y
		{ 0x0086BDD7, 600, 0, 2, 0, 0 }, // 100x39 dialog bottom limit (compare)
		{ 0x0086BDF6, 561, 0, 2, -39, 0 }, // 100x39 dialog bottom limit (value)
		{ 0x0086BE02, 800, 2, 0, 0, 0 }, // 100x39 dialog right limit (compare)
		{ 0x0086BE09, 700, 2, 0, -100, 0 }, // 100x39 dialog right limit (value)
		{ 0x008ADB94, 257, 1, 0, -143, 0 }, // centred window 8ada99 x (w 286)
		{ 0x008B13DB, 443, 0, 2, -157, 0 }, // CUIScreenMsg message y (static)
		{ 0x008B1499, 504, 2, 0, -296, 0 }, // CUIScreenMsg message x (static)
		{ 0x008B1538, 443, 0, 2, -157, 0 }, // CUIScreenMsg message y (animated)
		{ 0x008B17A5, 504, 2, 0, -296, 0 }, // CUIScreenMsg message x (animated)
		{ 0x008B8645, 600, 0, 2, 0, 0 }, // centred RelMove of a window layer; y
		{ 0x008B8653, 800, 2, 0, 0, 0 }, // centred RelMove of a window layer; x
		{ 0x008CFB01, 286, 0, 1, -14, 0 }, // CUISoftKeyboard 315x127 y
		{ 0x008CFB12, 242, 1, 0, -158, 0 }, // CUISoftKeyboard 315x127 x
		{ 0x008CFB27, 329, 0, 1, 29, 0 }, // CUISoftKeyboard 291x121 y
		{ 0x008CFB3C, 254, 1, 0, -146, 0 }, // CUISoftKeyboard 291x121 x
		{ 0x008EFA15, 580, 0, 2, -20, 0 }, // CUIStatusBar HP flash layer y
		{ 0x008EFA1A, 218, 1, 0, -182, 0 }, // CUIStatusBar::FlashHP effect x (bar block)
		{ 0x008EFCB1, 580, 0, 2, -20, 0 }, // CUIStatusBar MP flash layer y
		{ 0x008EFCB6, 326, 1, 0, -74, 0 }, // CUIStatusBar::FlashMP effect x (bar block)
		{ 0x008FF888, 800, 2, 0, 0, 0 }, // CUIToolTip clamp x
		{ 0x008FF8A6, 600, 0, 2, 0, 0 }, // CUIToolTip clamp y
		{ 0x008FFB53, 800, 2, 0, 0, 0 }, // CUIToolTip clamp x
		{ 0x008FFB71, 600, 0, 2, 0, 0 }, // CUIToolTip clamp y
		{ 0x008FFE9D, 800, 2, 0, 0, 0 }, // CUIToolTip clamp x
		{ 0x008FFEB9, 600, 0, 2, 0, 0 }, // CUIToolTip clamp y
		{ 0x009076C7, 799, 2, 0, -1, 0 }, // CUIToolTip 90753b clamp x
		{ 0x009076DA, 599, 0, 2, -1, 0 }, // CUIToolTip 90753b clamp y
		{ 0x0097F3E1, 750, 2, 0, -50, 0 }, // combo counter first digit x
		{ 0x0097F692, 750, 2, 0, -50, 0 }, // combo counter Combo text x
		{ 0x0097FAC0, 800, 2, 0, 0, 0 }, // combo counter skill layer x
		{ 0x0097FC46, 800, 2, 0, 0, 0 }, // combo counter skill layer x
		{ 0x009B177A, 600, 0, 2, 0, 0 }, // CUtilDlg 9b172b y (centred)
		{ 0x009B178D, 267, 1, 0, -133, 0 }, // CUtilDlg 9b172b x (w 266)
		{ 0x009B5017, 600, 0, 2, 0, 0 }, // centred dialog 9b4f58 y
		{ 0x009B5030, 182, 1, 0, -218, 0 }, // centred dialog 9b4f58 x (w 436)
		{ 0x009B6A0C, 600, 0, 2, 0, 0 }, // dropdown 9b688d clamp y
		{ 0x009B6A22, 800, 2, 0, 0, 0 }, // dropdown 9b688d test x
		{ 0x009B6A29, 700, 2, 0, -100, 0 }, // dropdown 9b688d clamped x
		{ 0x009B78AE, 600, 0, 2, 0, 0 }, // dropdown 9b76fb clamp y
		{ 0x009B78C4, 800, 2, 0, 0, 0 }, // dropdown 9b76fb test x
		{ 0x009B78CB, 700, 2, 0, -100, 0 }, // dropdown 9b76fb clamped x
		{ 0x009B8DF8, 600, 0, 2, 0, 0 }, // dropdown 9b8dd2 test y
		{ 0x009B8E17, 525, 0, 2, -75, 0 }, // dropdown 9b8dd2 clamped y
		{ 0x009B8E24, 800, 2, 0, 0, 0 }, // dropdown 9b8dd2 test x
		{ 0x009B8E2C, 700, 2, 0, -100, 0 }, // dropdown 9b8dd2 clamped x
		{ 0x009C38C8, 800, 2, 0, 0, 0 }, // CUtilDlgEx::CreateUtilDlgEx (NPC dialog) clamp x
		{ 0x009C38D5, 600, 0, 2, 0, 0 }, // CUtilDlgEx::CreateUtilDlgEx (NPC dialog) clamp y
		{ 0x009FBC24, -800, -2, 0, 0, 0 }, // CWnd::OnMoveWnd snap right
		{ 0x009FBC8E, 800, 2, 0, 0, 0 }, // CWnd::OnMoveWnd snap right
		{ 0x009FBD9C, -600, 0, -2, 0, 0 }, // CWnd::OnMoveWnd snap bottom
		{ 0x009FBE04, 600, 0, 2, 0, 0 }, // CWnd::OnMoveWnd snap bottom
		{ 0x00A2C45D, 797, 2, 0, -3, 0 }, // CWvsContext state icon x (right edge)
		{ 0x00A2C9D7, 797, 2, 0, -3, 0 }, // CWvsContext state icon x (right edge)
		{ 0x00A41325, 271, 1, 0, -129, 0 }, // CField::OnClock x
		{ 0x00A722D8, 168, 0, 1, -132, 0 }, // centred window a721c5 y (h 263)
		{ 0x00A722DD, 286, 1, 0, -114, 0 }, // centred window a721c5 x (w 227)
		{ 0x00A7429D, 206, 0, 1, -94, 0 }, // window a741ed y (h 188)
		{ 0x00A742A2, 221, 1, 0, -179, 0 }, // window a741ed x
		{ 0x00A77B76, 235, 0, 1, -65, 0 }, // centred window a77a40 y (h 129)
		{ 0x00A77B7B, 266, 1, 0, -134, 0 }, // centred window a77a40 x (w 267)
	};
}
