#include "pch.h"
#include "ActionLock.h"
#include "AutoSkill.h"
#include "CashGender.h"
#include "DoubleJump.h"
#include "JumpAttack.h"
#include "MeleeSwing.h"
#include "PointAllocation.h"
#include "SameSexMarriage.h"
#include "ServerOptions.h"

namespace {
	// The bits of server.ClientOptions.Option in Frija-v113
	const DWORD kDoubleJump = 1 << 0;
	const DWORD kNoMeleeSwing = 1 << 1;
	const DWORD kNoActionLock = 1 << 2;
	const DWORD kPrimaryStatOnly = 1 << 3;
	const DWORD kSameSexMarriage = 1 << 4;
	const DWORD kNoSkillJobLimit = 1 << 5;
	const DWORD kNoCashGenderLimit = 1 << 6;
	const DWORD kAutoSkill = 1 << 7;
	const DWORD kJumpAttack = 1 << 8;
}

namespace ServerOptions {
	// Comes on entering a channel and whenever the server changes a switch
	void OnPacket(const BYTE* pData) {
		const DWORD dwFlags = *(const DWORD*)pData;
		DoubleJump::Enable((dwFlags & kDoubleJump) != 0);
		MeleeSwing::Enable((dwFlags & kNoMeleeSwing) != 0);
		if (!ActionLock::Enable((dwFlags & kNoActionLock) != 0)) {
			DEBUG(L"Unable to switch the action lock");
		}
		PointAllocation::EnablePrimaryStat((dwFlags & kPrimaryStatOnly) != 0);
		if (!SameSexMarriage::Enable((dwFlags & kSameSexMarriage) != 0)) {
			DEBUG(L"Unable to switch same-sex marriage");
		}
		if (!PointAllocation::EnableAnyJob((dwFlags & kNoSkillJobLimit) != 0)) {
			DEBUG(L"Unable to switch the job check of the skill points");
		}
		CashGender::Enable((dwFlags & kNoCashGenderLimit) != 0);
		AutoSkill::Enable((dwFlags & kAutoSkill) != 0);
		JumpAttack::Enable((dwFlags & kJumpAttack) != 0);
	}
}
