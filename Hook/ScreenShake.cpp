#include "pch.h"
#include "ScreenShake.h"

#include "Resources/AOBList.h"

namespace {
	// TMS113 CAnimationDisplayer, the shake is the end of the object: double force, int start time,
	// int end time, double decay
	const size_t kShakeOffset = 0x190;
	const size_t kShakeSize = 0x18;

	// TMS113 CAnimationDisplayer *__thiscall CAnimationDisplayer::CAnimationDisplayer(void *this)
	// The client doesn't initialize the shake and its allocator doesn't clear the memory. With unlucky old data
	// the camera jumps between the edges of the map until the client is closed, because the object is created
	// only once. GMS95 sets these members to 0 in the constructor
	static void* (__thiscall* _CAnimationDisplayer__ctor)(void* ecx) = nullptr;
	void* __fastcall CAnimationDisplayer__ctor_Hook(void* ecx, void* edx) {
		void* pDisplayer = _CAnimationDisplayer__ctor(ecx);
		memset((BYTE*)pDisplayer + kShakeOffset, 0, kShakeSize);
		return pDisplayer;
	}
}

namespace ScreenShake {
	bool FixInit(Rosemary& r) {
		// This pattern contains the offsets of the shake, so another layout is never changed
		if (r.Scan(AOB_Scan_CAnimationDisplayer__Update) == 0) {
			DEBUG(L"Unable find CAnimationDisplayer::Update");
			return false;
		}
		ULONG_PTR uConstructor = r.Scan(AOB_Scan_CAnimationDisplayer__ctor);
		if (uConstructor == 0) {
			DEBUG(L"Unable find CAnimationDisplayer::CAnimationDisplayer");
			return false;
		}
		SADDR(&_CAnimationDisplayer__ctor, uConstructor); // TMS113(00435CA8)
		return SHOOK(true, &_CAnimationDisplayer__ctor, CAnimationDisplayer__ctor_Hook);
	}
}
