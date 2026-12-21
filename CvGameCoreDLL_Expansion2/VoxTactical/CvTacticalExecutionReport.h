#pragma once

#include <cstddef>
#include <vector>

// Vox Deorum: facts from one replay, independent of the caller's recovery policy.
enum ETacticalExecutionStop
{
	TACTICAL_COMPLETED,
	TACTICAL_FAILED,
	TACTICAL_FORMATION_REFUSED,
	TACTICAL_RESTART,
	TACTICAL_YIELDED
};

// Vox Deorum: plot indices and movement in native units. -1 means absent or unavailable.
struct STacticalUnitEffect
{
	int iOwner;
	int iUnitID;
	int iFromPlot;
	int iToPlot;
	int iMovesSpent;
};

struct STacticalActionEffect
{
	std::size_t iRow;
	STacticalUnitEffect actor;
	int iAttacksSpent;
	STacticalUnitEffect partner; // iUnitID is -1 unless a swap partner moved or spent movement.
};

struct STacticalExecutionReport
{
	ETacticalExecutionStop eStop;
	std::size_t iStopRow; // Zero-based. First unrun row on yield, size_t(-1) on completion.
	std::vector<STacticalActionEffect> actions;
	std::vector<int> processedUnits;

	// Vox Deorum: record the native exit without using the optional rows-run counter.
	void SetStop(ETacticalExecutionStop reason, std::size_t row)
	{
		eStop = reason;
		iStopRow = row;
	}
};
