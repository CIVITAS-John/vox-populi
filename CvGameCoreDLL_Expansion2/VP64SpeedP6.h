// VP64SpeedP6.h: the P6 package of the x64 speedup work, "path finder kept values" (c5-64bit-patch, ticket 5325,
// epic 0562). x64 fork only. Seen only inside `#if defined(VP64_SPEED_P6)`: with the define off this file is not
// included and the DLL is the base's (perf/speed-p5-55).
//
// Every item is exact: the game with the define on is the game with it off. All three work only in the unit path
// finder (PT_UNIT_MOVEMENT: PathValid, PathCost, the two-layer finder's stop nodes).
//   PF1 (GetCostsForMove part)  PathCost asks VP64P6CostsForMove (CvUnitMovement.cpp) instead of
//                         CvUnitMovement::GetCostsForMove: the same expression, with every input that belongs to the unit,
//                         its owner, its team, its traits or the game options read once per search (MoveKeep, filled by
//                         UnitPathInitialize), the two isValidRoute answers taken from the two nodes' caches of this
//                         search (the same call with the same unit) and the plot distance PathCost needs anyway.
//   PF1 (end-turn part)   PathEndTurnCost's terms that do not depend on the turn count (all but the danger block) are kept
//                         per plot for the rest of the search (PlotMemo, stamped with the search's generation id), and
//                         its unit inputs are read once per search (EndKeep). The danger block is computed as before from
//                         the node's cached danger.
//   PF6                   CvAStar::CreateChildren in a unit path search: a "bound" neighbour (known cost > 0 and not above
//                         this node's) cannot be linked (LinkChild returns NS_OBSOLETE or NS_FORBIDDEN for every step
//                         cost, and changes nothing), so its PathCost is not asked; its PathValid is not asked either when
//                         no stop node can come of it (this node already has one, or AddStopNodeIfRequired's own tests on
//                         this node say no). A "dead" neighbour (revealed, its intermediate terrain or territory answer
//                         false) fails PathValid for every parent with no side effect, so PathValid is not asked.
//                         Not while path finder logging is on (the skipped calls would be missing from the log).
// Guard of all three: a search for a unit whose CanMoveInto Lua event can fire (MOD_EVENTS_CAN_MOVE_INTO and the unit
// class's SendCanMoveIntoEvent) runs the stock code throughout; that event is the only hook raise reachable from the
// unit path callbacks. The kept data are members of the finder object (CvAStar::m_kVP64P6) and live inside one search:
// with that guard no search lets go of the game-core lock or raises a hook, so no other thread can see or change them
// while they are live. The ui thread's unit path finder is its own object.
//
// The defines (compile time only, no environment switch):
//   VP64_SPEED_P6             the items above.
//   VP64_SPEED_P6_VERIFY      every fast answer is computed next to the stock one, compared and counted per item
//                             (VP64SpeedVerify.h, package names P6.GCM, P6.ETC, P6.PF6b, P6.PF6d, P6.PF6n; P6.PF6s counts the
//                             bound neighbours whose PathValid ran for a possible stop node); P6.PF6g checks, at each bound
//                             neighbour that P5's PF4 guard would not skip, that no danger rebuild is possible (P6.PF6gk
//                             counts those the guard lets go); the stock answer is played, so the game is the base's.
//                             Built over VP64_SPEED_P5 (P6.PF6g uses its guard function VP64P5PF4Skip).
//   VP64_SPEED_P6_SPOIL=n     negative control for the verify run: each item's n-th fast answer is made wrong.
//   VP64_SPEED_P6_SPOIL_EVERY=n  negative control for the identity job: every n-th fast answer wrong, no verify.
// Design, exactness, the statics list and the results: research/08-performance/speedup-second-tier-plan.md, the P6
// section (c5-64bit-patch).
#pragma once
#ifndef VP64_SPEED_P6_H
#define VP64_SPEED_P6_H

#include <vector>
#include <string.h>

// VP64SpeedVerify.h (verify and spoil builds) is included by CvAStar.cpp and CvUnitMovement.cpp, the files that check
// or spoil; this header is seen through CvAStar.h, which some headers include before CvGlobals.h

namespace VP64P6
{
	// PF1, GetCostsForMove part: the inputs of GetCostsForMove that cannot change during one search
	enum { kTypeCap = 64 }; // per-type answers kept for terrain and feature ids below this; others asked each time

	struct MoveKeep
	{
		int iMoveDenominator;
		int iOwner;              // PlayerTypes
		int iTeam;               // TeamTypes
		int iDomain;             // DomainTypes
		bool bHumanAIUnits;      // the owner's isHuman(ISHUMAN_AI_UNITS)
		bool bTraitRiver, bTraitWoodland, bTraitEmbarkFlat, bTraitHills, bTraitMountainPass;
		bool bAmphibious, bHover, bBridge, bCityNoEmbark, bCityLessEmbark, bCanEverEmbark;
		bool bDisembarkFlat, bEmbarkFlat, bCargo, bFlat, bRoughEnds, bConvert, bIgnoreTerrain, bRiverDouble, bSlowEnemy;
		bool bSane, bAltIroquois, bAltInca;
		bool bIgnoreInHill, bIgnoreInMountain, bIgnoreFromHill, bIgnoreFromMountain;
		int iBaseMovesLand;      // baseMoves(false)
		int iExtraMoveDiscount;
		int iIgnoreGlobalRivers, iIgnoreSpecificRivers, iHillsExtra, iRiverExtra;
		// isIgnoreTerrainCostIn / isIgnoreFeatureCostIn / isIgnoreTerrainCostFrom / isIgnoreFeatureCostFrom per type,
		// asked on first use in the search: 0 = not asked yet, 1 = false, 2 = true
		unsigned char aTerrainIn[kTypeCap], aFeatureIn[kTypeCap], aTerrainFrom[kTypeCap], aFeatureFrom[kTypeCap];
		void ClearTypes()
		{
			memset(aTerrainIn, 0, sizeof(aTerrainIn));
			memset(aFeatureIn, 0, sizeof(aFeatureIn));
			memset(aTerrainFrom, 0, sizeof(aTerrainFrom));
			memset(aFeatureFrom, 0, sizeof(aFeatureFrom));
		}
	};

	// PF1, end-turn part: PathEndTurnCost's unit inputs that cannot change during one search
	struct EndKeep
	{
		bool bCanAttack, bUnwelcome, bCanDefend, bNoDefBonus, bExplore, bCombatClass, bDoDanger;
		int iHP;
		int iDamageWeight;       // GD_INT_GET(PATH_DAMAGE_WEIGHT)
	};

	// PF1, end-turn part: one plot's turn-independent terms in one search
	struct PlotMemo
	{
		unsigned int uGen;       // the search's generation id (0 = none; never 0 during a search, A10)
		int iBase;
		unsigned char uKey;      // the node cache bits the terms read: 1 bIsNonNativeDomain, 2 bIsValidRoute
		unsigned char bNative;   // pUnit->isNativeDomain(plot), read by the danger block
		PlotMemo() : uGen(0), iBase(0), uKey(0), bNative(0) {}
	};

	// owned by one finder object (CvAStar::m_kVP64P6)
	struct FinderData
	{
		unsigned int uKeepGen;   // generation id of the search MoveKeep / EndKeep were filled for (0 = none)
		bool bAllowed;           // this search may use the items (no CanMoveInto event can fire)
		MoveKeep kMove;
		EndKeep kEnd;
		std::vector<PlotMemo> vMemo;
		FinderData() : uKeepGen(0), bAllowed(false) { memset(&kMove, 0, sizeof(kMove)); memset(&kEnd, 0, sizeof(kEnd)); }
	};
}

// a spoiled fast answer (negative controls only; false in every other build)
#if defined(VP64_SPEED_P6_SPOIL_EVERY)
#define VP64_P6_SPOIL(item) VP64_SPEED_SPOIL_EVERY(item, VP64_SPEED_P6_SPOIL_EVERY)
#elif defined(VP64_SPEED_P6_SPOIL)
#define VP64_P6_SPOIL(item) VP64_SPEED_SPOIL_NOW(item, VP64_SPEED_P6_SPOIL)
#else
#define VP64_P6_SPOIL(item) false
#endif

#endif // VP64_SPEED_P6_H
