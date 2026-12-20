#pragma once

// The buttons of the stat and skill window that spend points, TMS113 only
namespace PointAllocation {
	// Every click adds a point
	bool RemoveInterval();
	// The automatic distribution gives all points to the primary stat of the job
	bool HookPrimaryStat();
}
