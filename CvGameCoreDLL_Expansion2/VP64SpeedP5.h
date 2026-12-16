// VP64SpeedP5.h: the P5 package of the x64 speedup work, "path finder and units, quick" (c5-64bit-patch, ticket 5322,
// epic 0562). x64 fork only. Seen only inside `#if defined(VP64_SPEED_P5)`: with the define off this file is not
// included and the DLL is the base's.
//
// Every item is exact: the game with the define on is the game with it off.
//   PF1 (PathValid part)  PathValid no longer calls canEnterTerritoryAndTerrain for a visible plot without units: the
//                         node cache test a few lines above has already returned FALSE unless bCanEnterTerrainIntermediate
//                         and bCanEnterTerritoryIntermediate are both true, and those are the same two calls with the same
//                         arguments (same unit, plot, team and the node's iMoveFlags, filled in this search).
//   PF2                   UpdateNodeCacheData asks CvUnit::canEnterTerrain once for both answers (without and with
//                         MOVEFLAG_DESTINATION): CvUnit::VP64CanEnterTerrainBoth evaluates every test once and splits
//                         only where canEnterTerrain reads MOVEFLAG_DESTINATION (high seas for sea units, ice, ocean).
//   PF9                   the build-route searches (PT_BUILD_ROUTE, PT_BUILD_ROUTE_MIXED): BuildRouteCost ignores the
//                         parent, so its answer per plot is kept for the rest of the search (a per-plot memo stamped
//                         with the search's generation id).
//   PF13                  the army searches (PT_ARMY_LAND, _WATER, _MIXED): a child whose known cost is already at most
//                         the parent's known cost plus the smallest army step (PATH_BASE_COST * 54 / 100) cannot be
//                         linked (LinkChild would return NS_OBSOLETE or NS_FORBIDDEN and change nothing), so it is not
//                         tested; a step finder adds no stop nodes, so nothing else reads that test.
//   PF14                  the army searches: ArmyStepValidLand / _Water answer per plot (the parent is read only for
//                         NULL), ArmyStepValidMixed per land plot, and ArmyStepCost's per-plot part (route, rough, water,
//                         city, near an enemy city) are kept for the rest of the search, stamped as PF9.
//   PF15 + TR5            CvPathFinder::GetMultiplePaths finds a closed node among the destinations by a per-plot
//                         count stamped per call instead of a stable_sort and an equal_range per closed node; the count
//                         keeps the stock list's multiplicity (one erase per match).
//   PF4                   the unit path finder (PathCost): LinkChild does not compute the step cost of a child whose
//                         known cost is already at most the parent's (bound 0: any cost >= 0 leaves it NS_OBSOLETE, a
//                         negative one NS_FORBIDDEN; neither changes anything and the callers tell only NS_VALID apart).
//                         Guards: PathCost would not fill the child's end-turn danger lazily (PathEndTurnCost ->
//                         GetDanger, which can search again): skipped only for a unit the AI does not control, a search
//                         without danger or a child whose danger is already known; not while the path log is on (it
//                         records the returned state). PathCost's other write, SetTempResult, is read only by
//                         NodeAddedToPath right after the cost call on the same pair, which a skipped call never is.
//   PF12                  the city-connection and build-route searches: a plot repeated in one node's extra-children
//                         list (rivers list a plot once per hex side and per river) is not tested and linked again when
//                         it already has a known cost: the repeat would be NS_OBSOLETE (same cost, same node) or
//                         invalid again (the validity reads only the two plots and the search's data); the destination
//                         hit count is still counted per repeat, as with the repeats tested.
// The memos are members of the finder object (CvAStar::m_kVP64P5) and live inside one search: no search lets go of the
// game-core lock or raises a hook, so no other thread can see or change them while they are live.
//
// The defines (compile time only, no environment switch):
//   VP64_SPEED_P5             the items above.
//   VP64_SPEED_P5_VERIFY      every fast answer is computed next to the stock one, compared and counted per item
//                             (VP64SpeedVerify.h, package names P5.PF1 ... P5.PF15); the stock answer is played, so the
//                             game is the base's. PF4: P5.PF4 (each skip: the child was not linked), P5.PF4d (its
//                             danger cache unchanged by the stock call), P5.PF4t (every temp result read comes from the
//                             cost call on the same pair); counts P5.PF4calls / P5.PF4bound0 / P5.PF4obsolete and
//                             P5.PF4guard (bound 0 but refused by the danger guard). PF12: P5.PF12 (each skipped repeat:
//                             not linked); counts P5.PF12children / P5.PF12dups and P5.PF12k0 (a repeat tested because
//                             the plot has no known cost yet).
//   VP64_SPEED_P5_SPOIL=n     negative control for the verify run: each item's n-th fast answer is made wrong.
//   VP64_SPEED_P5_SPOIL_EVERY=n  negative control for the identity job: every n-th fast answer wrong, no verify.
// Design, the census and the two-thread answers: research/08-performance/speedup-second-tier-plan.md section 8
// (c5-64bit-patch).
#pragma once
#ifndef VP64_SPEED_P5_H
#define VP64_SPEED_P5_H

#include <vector>

// VP64SpeedVerify.h (verify and spoil builds) is included by CvAStar.cpp, the only file that checks or spoils: this
// header is seen through CvAStar.h, which some headers include before CvGlobals.h, and the logger needs GC

namespace VP64P5
{
	// one plot of one finder: PF9 and PF14's kept answers, each stamped with the search's generation id (0 = none;
	// the id is never 0 during a search and only grows, A10)
	struct PlotMemo
	{
		unsigned int uValidGen;
		unsigned int uCostGen;
		int iCost;
		unsigned int uSeen; // PF12: the extra-children list (stamp of one CreateChildren call) that already holds this plot
		unsigned char bValid;
		unsigned char uFlags;
	};

	// PF15: how many copies of a plot are still in the destination list of the current GetMultiplePaths call
	struct DestSlot
	{
		unsigned int uStamp;
		int iCount;
	};

	// owned by one finder object (CvAStar::m_kVP64P5)
	struct FinderData
	{
		std::vector<PlotMemo> vMemo;
		std::vector<DestSlot> vDest;
		unsigned int uDestStamp;
		unsigned int uSeenStamp; // PF12: one more per extra-children list of a city-connection or build-route search
		const void* pTempParent; // PF4, verify builds only: the node pair of the last PathCost call (its temp result)
		const void* pTempNode;
		FinderData() : uDestStamp(0), uSeenStamp(0), pTempParent(0), pTempNode(0) {}
	};

	// PF14: ArmyStepCost's per-plot part
	enum
	{
		kArmyRoute = 1,
		kArmyRough = 2,
		kArmyWater = 4,
		kArmyCity = 8,
		kArmyEnemyNear = 16
	};
}

// a spoiled fast answer (negative controls only; false in every other build)
#if defined(VP64_SPEED_P5_SPOIL_EVERY)
#define VP64_P5_SPOIL(item) VP64_SPEED_SPOIL_EVERY(item, VP64_SPEED_P5_SPOIL_EVERY)
#elif defined(VP64_SPEED_P5_SPOIL)
#define VP64_P5_SPOIL(item) VP64_SPEED_SPOIL_NOW(item, VP64_SPEED_P5_SPOIL)
#else
#define VP64_P5_SPOIL(item) false
#endif

#endif // VP64_SPEED_P5_H
