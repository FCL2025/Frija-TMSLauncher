#pragma once

// The buttons of the stat and skill window that spend points, TMS113 only
namespace PointAllocation {
	// Every click adds a point
	bool RemoveInterval();
	// The automatic distribution gives all points to the primary stat of the job. Off until EnablePrimaryStat, the server decides
	bool HookPrimaryStat();
	void EnablePrimaryStat(bool bEnable);
	// Skill points can be spent on a later job before those of the earlier jobs are used up.
	// Only checks the client, nothing is changed until EnableAnyJob. The server decides
	bool HookAnyJob();
	bool EnableAnyJob(bool bEnable);
}
