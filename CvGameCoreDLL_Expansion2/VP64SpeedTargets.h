// VP64SpeedTargets.h: the tactical target distances without the detour over two general searches (c5-64bit-patch, epic
// 5628's finding of ticket 5635). Speed layer, x64 fork only, needs package P3 (its two distance arrays). Include it
// ONLY inside `#if defined(VP64_SPEED_TARGETS)`: with the define off it must not be seen.
//
// Origin: the capture and the floods are adapted from OberjarlMagnus's build "VP64 Multithreaded AI" v0.1.0-beta
// (github.com/OberjarlMagnus/Experimental-Build-VP64-5.5.1-, gameplay revision 676ffbfeb; BetaH2Targets.inl and
// BetaDistance.h), itself a derivative of the Vox Populi DLL and under its licence (License.rtf). Here they run on the
// calling thread: no executor, no lanes, no key.
//
// What it does: TacticalAIHelpers::UpdatePlotDistanceToTarget asks two breadth-first searches from the target, land and
// sea (GetPlotsInReachSimple). Each tests its plots anew, writes a record per plot, sorts an index and is copied into the
// map; P3 then copies the step counts into two arrays, which are all GetPlotDistanceToTarget reads. Here every plot is
// read once (one byte: may the land search enter, may the sea search enter) and two plain floods write the arrays.
//
// Why the game is the same:
//   - the answers are equal. The two tests (LandUnitSimplePlotValid, NavalUnitSimplePlotValid) read the plot, the player
//     and the flags only, and nothing changes while they run; a breadth-first flood gives every plot its least step
//     count, whatever the order of its neighbours. The start is at 0 whatever its own test says, as there.
//   - nothing is skipped but work: the tests are const reads (no cache, no counter, no random number). The map gets its
//     two entries, empty, so that GetPlotDistanceToTarget sees it filled and reads the arrays; with P3 in the build
//     nothing else reads the entries before the next clear().
//   - it runs in multiplayer too: it depends on the game's state alone, the same on every machine.
// A start or a search outside the model gets stock's code (Fill answers false before it writes anything).
//
// Defines:
//   VP64_SPEED_TARGETS            the package (product form: no file, no lock)
//   VP64_SPEED_TARGETS_VERIFY     both ways run, every plot of both arrays is compared, stock's arrays are used
//   VP64_SPEED_TARGETS_SPOIL=<n>  the negative control: one distance of the n-th call made wrong (a verify run must
//                                 report it)
// Off (stock runs) in P3's verify, count and spoil builds: they check the arrays against the entries left empty here.
#pragma once
#ifndef VP64_SPEED_TARGETS_H
#define VP64_SPEED_TARGETS_H

#include <algorithm>
#include <climits>
#include <cstring>
#include <vector>

// The kernel: plain data in, plain data out (the host test compiles it alone)
namespace VP64SpeedTargetsCore
{
	struct Neighbors { int id[6]; };	// CvMap::getNeighborsUnchecked as plot indices, -1 for none
	enum { CELL_LAND = 1, CELL_SEA = 2 };	// the search may enter the plot

	// vDist: the steps from iStart over plots with iMask in their cell, INT_MAX where the flood does not reach
	inline void Flood(const std::vector<Neighbors>& vEdges, const std::vector<unsigned char>& vCells, int iStart, int iMask,
		std::vector<int>& vDist, std::vector<int>& vQueue)
	{
		const int nPlots = (int)vCells.size();
		vDist.assign(nPlots, INT_MAX);
		vQueue.resize(nPlots);	// a plot enters the queue once
		vDist[iStart] = 0;
		vQueue[0] = iStart;
		int iTail = 1;
		for (int iHead = 0; iHead < iTail; iHead++)
		{
			const int iFrom = vQueue[iHead];
			const int iStep = vDist[iFrom] + 1;
			for (int k = 0; k < 6; k++)
			{
				const int iTo = vEdges[iFrom].id[k];
				if (iTo < 0 || vDist[iTo] != INT_MAX || !(vCells[iTo] & iMask))
					continue;
				vDist[iTo] = iStep;
				vQueue[iTail++] = iTo;
			}
		}
	}
}

#if !defined(VP64_SPEED_TARGETS_HOST_TEST)
#if defined(VP64_SPEED_P3) && !defined(VP64_SPEED_P3_VERIFY) && !defined(VP64_SPEED_P3_COUNT) && \
	!defined(VP64_SPEED_P3_SPOIL) && !defined(VP64_SPEED_P3_SPOIL_EVERY)
#define VP64_SPEED_TARGETS_ON 1
#else
#define VP64_SPEED_TARGETS_ON 0
#endif

#if VP64_SPEED_TARGETS_ON
static_assert(NUM_DIRECTION_TYPES == 6, "the flood's neighbour table holds six directions");
namespace VP64SpeedTargets
{
	// the map's neighbour table as plot indices, kept while the map's size, wrapping and direction tables stay
	// (CvMap::PrecalcNeighbors depends on nothing else). Used in the same place as P3's arrays, on the same thread.
	struct NeighborTable
	{
		std::vector<VP64SpeedTargetsCore::Neighbors> vEdges;
		int aiKey[16];
		NeighborTable() { memset(aiKey, 0, sizeof(aiKey)); }

		bool Prepare(CvMap& kMap, int nPlots)
		{
			int aiNext[16] = { kMap.getGridWidth(), kMap.getGridHeight(), kMap.isWrapX() ? 1 : 0, kMap.isWrapY() ? 1 : 0 };
			if ((long long)aiNext[0] * aiNext[1] != nPlots)
				return false;
			for (int k = 0; k < 6; k++)
			{
				aiNext[4 + k] = GC.getPlotDirectionX()[k];
				aiNext[10 + k] = GC.getPlotDirectionY()[k];
			}
			if ((int)vEdges.size() == nPlots && std::equal(aiNext, aiNext + 16, aiKey))
				return true;
			std::vector<VP64SpeedTargetsCore::Neighbors> vTable(nPlots);
			for (int i = 0; i < nPlots; i++)
			{
				if (kMap.plotByIndexUnchecked(i)->GetPlotIndex() != i)
					return false;
				CvPlot** apRow = kMap.getNeighborsUnchecked(i);
				for (int k = 0; k < 6; k++)
				{
					const int iTo = apRow[k] ? apRow[k]->GetPlotIndex() : -1;
					if (apRow[k] && (iTo < 0 || iTo >= nPlots))
						return false;
					vTable[i].id[k] = iTo;
				}
			}
			std::copy(aiNext, aiNext + 16, aiKey);
			vEdges.swap(vTable);
			return true;
		}
	};

	// LandUnitSimplePlotValid and NavalUnitSimplePlotValid (CvAStar.cpp) of every plot. A change to either test there
	// must be made here too. The ownership part depends on the plot's owner alone, so it is decided once per owner.
	inline bool CaptureCells(CvMap& kMap, PlayerTypes ePlayer, bool bNoEmbark, bool bNoOcean, std::vector<unsigned char>& vCells)
	{
		CvPlayer& kPlayer = GET_PLAYER(ePlayer);
		const TeamTypes eTeam = kPlayer.getTeam();
		const bool bCrossOcean = kPlayer.CanCrossOcean();
		const bool bCrossMountain = kPlayer.CanCrossMountain();
		const bool bCrossIce = kPlayer.CanCrossIce();
		unsigned char aAccess[MAX_PLAYERS];	// 0 unknown, 1 may enter, 2 may not
		memset(aAccess, 0, sizeof(aAccess));
		for (int i = 0, n = (int)vCells.size(); i < n; i++)
		{
			vCells[i] = 0;
			CvPlot* pPlot = kMap.plotByIndexUnchecked(i);
			//can't go into the dark
			if (!pPlot->isRevealed(eTeam))
				continue;
			//both tests refuse ice the player cannot cross
			if (pPlot->isIce() && !bCrossIce)
				continue;
			//check ownership: no owner, friendly territory, at war, or not a major
			const PlayerTypes eOwner = pPlot->getOwner();
			if (eOwner != NO_PLAYER)
			{
				if ((int)eOwner < 0 || (int)eOwner >= MAX_PLAYERS)
					return false;
				unsigned char& cAccess = aAccess[eOwner];
				if (cAccess == 0)
					cAccess = (pPlot->IsFriendlyTerritory(ePlayer) || kPlayer.IsAtWarWith(eOwner) ||
						!GET_PLAYER(eOwner).isMajorCiv()) ? 1 : 2;
				if (cAccess != 1)
					continue;
			}
			const bool bWater = pPlot->isWater();
			const bool bDeep = pPlot->isDeepWater();
			//land: no water without embarking, no deep water without crossing the ocean, no mountain without the pass
			if (!(bWater && bNoEmbark) && !(bDeep && !bCrossOcean) && !(pPlot->isMountain() && !bCrossMountain))
				vCells[i] |= VP64SpeedTargetsCore::CELL_LAND;
			//sea: water or a coastal city or passable improvement, no deep water with the no-ocean flag
			if (!(bDeep && bNoOcean) && (bWater || pPlot->isCoastalCityOrPassableImprovement(ePlayer, false, true)))
				vCells[i] |= VP64SpeedTargetsCore::CELL_SEA;
		}
		return true;
	}

	// True: vLand and vSea hold what the two searches and P3's fill would give. kLand is the land search's data; the sea
	// search's flags follow from it as in UpdatePlotDistanceToTarget. False: nothing was written, stock runs.
	inline bool Fill(const CvPlot* pStart, PlayerTypes ePlayer, const SPathFinderUserData& kLand, std::vector<int>& vLand,
		std::vector<int>& vSea)
	{
		CvMap& kMap = GC.getMap();
		const int nPlots = kMap.numPlots();
		// GetPlotsInReachSimple's own model (else it asks the step finder), for this player
		if (!pStart || kLand.ePath != PT_LAND_UNIT_SIMPLE || kLand.ePlayer != ePlayer || kLand.iMaxTurns != INT_MAX ||
			kLand.iMaxNormalizedDistance != INT_MAX || kLand.iMinMovesLeft > 0 || (int)ePlayer < 0 ||
			(int)ePlayer >= MAX_PLAYERS || nPlots <= 0)
			return false;
		const int iStart = pStart->GetPlotIndex();
		if (iStart < 0 || iStart >= nPlots || kMap.plotByIndexUnchecked(iStart) != pStart)
			return false;
		int iSeaFlags = kLand.iFlags;
		if (!GET_TEAM(GET_PLAYER(ePlayer).getTeam()).CanBuildOceanCrossingUnit())
			iSeaFlags |= CvUnit::MOVEFLAG_NO_OCEAN;
		const bool bNoEmbark = (kLand.iFlags & CvUnit::MOVEFLAG_NO_EMBARK) == CvUnit::MOVEFLAG_NO_EMBARK;
		const bool bNoOcean = (iSeaFlags & CvUnit::MOVEFLAG_NO_OCEAN) == CvUnit::MOVEFLAG_NO_OCEAN;

		static NeighborTable s_kTable;
		std::vector<unsigned char> vCells(nPlots, 0);
		if (!s_kTable.Prepare(kMap, nPlots) || !CaptureCells(kMap, ePlayer, bNoEmbark, bNoOcean, vCells))
			return false;
		std::vector<int> vQueue;
		VP64SpeedTargetsCore::Flood(s_kTable.vEdges, vCells, iStart, VP64SpeedTargetsCore::CELL_LAND, vLand, vQueue);
		VP64SpeedTargetsCore::Flood(s_kTable.vEdges, vCells, iStart, VP64SpeedTargetsCore::CELL_SEA, vSea, vQueue);
#if defined(VP64_SPEED_TARGETS_SPOIL)
		if (VP64_SPEED_SPOIL_NOW("TARGETS", VP64_SPEED_TARGETS_SPOIL))
			vLand[iStart] = 1;
#endif
		return true;
	}

#if defined(VP64_SPEED_TARGETS_VERIFY)
	inline void Check(const std::vector<int>& vFast, const std::vector<int>& vStock, int iDomain)
	{
		VP64_SPEED_CHECK_K("TARGETS", "UpdatePlotDistanceToTarget sizes", (int)vFast.size(), (int)vStock.size(), iDomain, 0, 0, 0);
		for (size_t i = 0; i < vFast.size() && i < vStock.size(); i++)
			VP64_SPEED_CHECK_K("TARGETS", "UpdatePlotDistanceToTarget flood vs search", vFast[i], vStock[i], (int)i, iDomain, 0, 0);
	}
#endif
}
#endif
#endif

#endif
