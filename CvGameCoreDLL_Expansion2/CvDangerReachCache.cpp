// The cache described in CvDangerReachCache.h.
//
// Threads: kept answers are read and written only on the game core thread, because they come from that thread's path
// finder. Any other thread runs the original search, uncached. Change reports may come from any thread that
// holds the game core lock, which every write of game state needs. Each report takes the next value of one counter. The
// counter is read before a search, so a change made during the search also makes its answer stale.
#include "CvGameCoreDLLPCH.h"
#include "CvDangerReachCache.h"
#include "CvMinorCivAI.h"
#include "CvTacticalAI.h"
#include <map>
#include <vector>
#include <cstring>

// must be included after all other headers
#include "LintFree.h"

namespace CvDangerReachCache
{
namespace
{
	typedef unsigned int u32;
	typedef unsigned long long u64;

	// Which units can hide the units near them (CvUnit::IsHiddenByNearbyUnit), and from where, as one number. A hidden unit
	// has no zone of control, and the hiding unit can be far outside the region a search read.
	u64 GetHidingUnits()
	{
		u64 uHash = 14695981039346656037ull;
		if (!MOD_API_AREA_EFFECT_PROMOTIONS)
			return uHash;
		for (int iPlayer = 0; iPlayer < MAX_PLAYERS; iPlayer++)
		{
			const CvPlayer& kPlayer = GET_PLAYER((PlayerTypes)iPlayer);
			const std::vector<std::pair<int, int> >& units = kPlayer.GetAreaEffectPromotionUnits();
			for (std::vector<std::pair<int, int> >::const_iterator it = units.begin(); it != units.end(); ++it)
			{
				const CvUnit* pUnit = kPlayer.getUnit(it->first);
				if (!pUnit || !pUnit->isGiveInvisibility() || (pUnit->isGiveOnlyOnStartingTurn() && pUnit->getMoves() < pUnit->maxMoves()))
					continue;
				const int values[] = { iPlayer, it->first, pUnit->getX(), pUnit->getY(), pUnit->GetNearbyUnitPromotionsRange(), (int)pUnit->getGiveDomain() };
				for (int i = 0; i < 6; i++)
					uHash = (uHash ^ (u32)values[i]) * 1099511628211ull;
			}
		}
		return uHash;
	}

	// the parts of the question, the unit and its surroundings that no change report covers, compared by value
	struct ReachSnapshot
	{
		int iPlot, iFlags, iStartMoves, iMinMovesLeft, iMaxTurns, ePath;
		int iMoves, iMaxMoves, iBaseLand, iBaseWater, iDamage, eUnitType, eAIType, eDomain, iExotic;
		int eTeam;
		bool bEmbarked, bOutOfAttacks, bHuman, bAutomated, bCargo, bCanEverEmbark;
		u64 uHidingUnits;

		ReachSnapshot(const CvUnit* pUnit, const SPathFinderUserData& data) :
			iPlot(pUnit->plot()->GetPlotIndex()), iFlags(data.iFlags), iStartMoves(data.iStartMoves),
			iMinMovesLeft(data.iMinMovesLeft), iMaxTurns(data.iMaxTurns), ePath((int)data.ePath),
			iMoves(pUnit->getMoves()), iMaxMoves(pUnit->maxMoves()), iBaseLand(pUnit->baseMoves(false)),
			iBaseWater(pUnit->baseMoves(true)), iDamage(pUnit->getDamage()), eUnitType((int)pUnit->getUnitType()),
			eAIType((int)pUnit->AI_getUnitAIType()), eDomain((int)pUnit->getDomainType()),
			iExotic(pUnit->getNumExoticGoods()), eTeam((int)pUnit->getTeam()), bEmbarked(pUnit->isEmbarked()), bOutOfAttacks(pUnit->isOutOfAttacks()),
			bHuman(pUnit->isHuman(ISHUMAN_AI_UNITS)), bAutomated(pUnit->IsAutomated()), bCargo(pUnit->isCargo()),
			bCanEverEmbark(pUnit->CanEverEmbark()), uHidingUnits(GetHidingUnits())
		{
		}

		bool operator==(const ReachSnapshot& r) const
		{
			return iPlot == r.iPlot && iFlags == r.iFlags && iStartMoves == r.iStartMoves && iMinMovesLeft == r.iMinMovesLeft &&
				iMaxTurns == r.iMaxTurns && ePath == r.ePath && iMoves == r.iMoves && iMaxMoves == r.iMaxMoves &&
				iBaseLand == r.iBaseLand && iBaseWater == r.iBaseWater && iDamage == r.iDamage && eUnitType == r.eUnitType &&
				eAIType == r.eAIType && eDomain == r.eDomain && iExotic == r.iExotic && eTeam == r.eTeam && bEmbarked == r.bEmbarked &&
				bOutOfAttacks == r.bOutOfAttacks && bHuman == r.bHuman && bAutomated == r.bAutomated && bCargo == r.bCargo &&
				bCanEverEmbark == r.bCanEverEmbark && uHidingUnits == r.uHidingUnits;
		}
	};

	// more unit state that only the attack and capture tiles read
	struct TileSnapshot
	{
		int iRange, iVisRange, eFacing, iSeeThrough;
		bool bRanged, bIgnoreLOS, bNoAttackOcean, bEmbarkDeep, bAllTerrain, bConvert, bAlwaysHostile;

		TileSnapshot() : iRange(0), iVisRange(0), eFacing(0), iSeeThrough(0), bRanged(false), bIgnoreLOS(false),
			bNoAttackOcean(false), bEmbarkDeep(false), bAllTerrain(false), bConvert(false), bAlwaysHostile(false)
		{
		}

		explicit TileSnapshot(const CvUnit* pUnit) :
			iRange(pUnit->GetRange()), iVisRange(pUnit->visibilityRange()), eFacing((int)pUnit->getFacingDirection(true)),
			iSeeThrough(pUnit->GetSeeThrough()), bRanged(pUnit->IsCanAttackRanged()), bIgnoreLOS(pUnit->IsRangeAttackIgnoreLOS()),
			bNoAttackOcean(pUnit->isNoAttackInOcean()), bEmbarkDeep(pUnit->IsEmbarkDeepWater()),
			bAllTerrain(pUnit->canMoveAllTerrain()), bConvert(pUnit->isConvertUnit()),
			bAlwaysHostile(pUnit->getAlwaysHostileCount() > 0)
		{
		}

		bool operator==(const TileSnapshot& r) const
		{
			return iRange == r.iRange && iVisRange == r.iVisRange && eFacing == r.eFacing && iSeeThrough == r.iSeeThrough &&
				bRanged == r.bRanged && bIgnoreLOS == r.bIgnoreLOS && bNoAttackOcean == r.bNoAttackOcean &&
				bEmbarkDeep == r.bEmbarkDeep && bAllTerrain == r.bAllTerrain && bConvert == r.bConvert &&
				bAlwaysHostile == r.bAlwaysHostile;
		}
	};

	// the attack and capture tiles kept with one reach answer
	struct KeptTiles
	{
		bool bKept;
		TileSnapshot snap;
		u32 uCreated;               // the change counter before the tiles were worked out
		u32 uLandmassChanges;
		std::vector<int> region;    // ranged units: the plots within range + 1 of a reachable plot
		std::vector<int> attack;
		std::vector<int> capture;
		KeptTiles() : bKept(false), uCreated(0), uLandmassChanges(0) {}
	};

	// one unit's kept answer
	struct Entry
	{
		ReachSnapshot snap;
		int eTeam;
		int eOwner;
		u32 uCreated;               // the change counter before the search: a later stamp in the region is a change since
		u32 uTeamChanges;
		u32 uPlayerChanges;
		std::vector<int> region;    // the plots the search read
		ReachablePlots result;
		KeptTiles tiles;
		u64 uBytes;

		explicit Entry(const ReachSnapshot& s) : snap(s), eTeam(-1), eOwner(-1), uCreated(0), uTeamChanges(0), uPlayerChanges(0), uBytes(0) {}
	};

	struct State
	{
		volatile LONG iChangeCounter;           // every plot change takes the next value
		volatile LONG iNumPlots;                // the size of the arrays below, published after them; 0 = none
		u32* plotStamp;                         // [plot]: the counter at the plot's last change
		u32* teamPlotStamp;                     // [plot * MAX_TEAMS + team]: the same for one team's view of the plot
		volatile LONG teamChanges[MAX_TEAMS];
		volatile LONG playerChanges[MAX_PLAYERS];
		volatile LONG iLandmassChanges;

		// the rest is used on the game core thread only
		u32* mark;                              // [plot]: marks the plots already in the region being built
		u32 uMark;
		std::map<u64, Entry> cache;
		u64 uBytes;
		bool bWaitForTurn;                      // no caching until the first game turn start after a reset
		u64 uLastKey;                           // the entry the last GetReach used or stored
		bool bLastKeyValid;
		int iDepth;                             // nesting depth of the searches started here
		bool bNested;                           // a nested search ran inside the current one

		State() : iChangeCounter(0), iNumPlots(0), plotStamp(NULL), teamPlotStamp(NULL), iLandmassChanges(0), mark(NULL),
			uMark(0), uBytes(0), bWaitForTurn(true), uLastKey(0), bLastKeyValid(false), iDepth(0), bNested(false)
		{
			for (int i = 0; i < MAX_TEAMS; i++)
				teamChanges[i] = 0;
			for (int i = 0; i < MAX_PLAYERS; i++)
				playerChanges[i] = 0;
		}
	};

	// Created at the first game turn start and never freed, so that no change report can meet a destroyed cache at exit.
	// Changes before that are ignored because nothing is kept yet.
	State* volatile s_pState = NULL;

	inline State* GetState() { return s_pState; }

	// holds the game core lock unless the caller already does
	class CoreLock
	{
	public:
		CoreLock() : m_bHadLock(gDLL->HasGameCoreLock())
		{
			if (!m_bHadLock)
				gDLL->GetGameCoreLock();
		}
		~CoreLock()
		{
			if (!m_bHadLock)
				gDLL->ReleaseGameCoreLock();
		}
	private:
		CoreLock(const CoreLock&);
		CoreLock& operator=(const CoreLock&);
		bool m_bHadLock;
	};

	inline u32 NextChange(State* p) { return (u32)InterlockedIncrement(&p->iChangeCounter); }

	inline void StampPlot(State* p, int i)
	{
		const LONG n = p->iNumPlots;
		if (i >= 0 && i < n)
			p->plotStamp[i] = NextChange(p);
	}

	inline void StampTeamPlot(State* p, int i, int eTeam)
	{
		const LONG n = p->iNumPlots;
		if (i >= 0 && i < n && eTeam >= 0 && eTeam < MAX_TEAMS)
			p->teamPlotStamp[(size_t)i * MAX_TEAMS + eTeam] = NextChange(p);
	}

	void FreeArrays(State* p)
	{
		p->iNumPlots = 0;
		MemoryBarrier();
		delete[] p->plotStamp;
		delete[] p->teamPlotStamp;
		delete[] p->mark;
		p->plotStamp = NULL;
		p->teamPlotStamp = NULL;
		p->mark = NULL;
		p->uMark = 0;
	}

	// A 32-bit process has little address space to spare, so stamps, answers and tiles together stay below this estimate.
	const u64 MAX_BYTES_32BIT = 16u * 1024u * 1024u;

	inline bool FitsInMemory(int iNumPlots, u64 uEntryBytes)
	{
		return sizeof(void*) > 4 || (u64)iNumPlots * (MAX_TEAMS + 2) * sizeof(u32) + uEntryBytes <= MAX_BYTES_32BIT;
	}

	bool EnsureArrays(State* p)
	{
		if (p->iNumPlots > 0)
			return true;
		const int n = GC.getMap().numPlots();
		if (n <= 0 || !FitsInMemory(n, 1))
			return false;
		p->plotStamp = new u32[n];
		p->teamPlotStamp = new u32[(size_t)n * MAX_TEAMS];
		p->mark = new u32[n];
		memset(p->plotStamp, 0, sizeof(u32) * n);
		memset(p->teamPlotStamp, 0, sizeof(u32) * (size_t)n * MAX_TEAMS);
		memset(p->mark, 0, sizeof(u32) * n);
		p->uMark = 0;
		MemoryBarrier();
		p->iNumPlots = n;
		return true;
	}

	// the map node and the result's storage with its index
	u64 ReachBytes(const ReachablePlots& result) { return 64 + sizeof(Entry) + result.size() * (sizeof(SMovePlot) + 16); }

	u64 EntryBytes(const Entry& e)
	{
		return ReachBytes(e.result) + (e.region.capacity() + e.tiles.region.capacity() + e.tiles.attack.capacity() +
			e.tiles.capture.capacity()) * sizeof(int);
	}

	inline u64 UnitKey(const CvUnit* pUnit) { return ((u64)(u32)pUnit->getOwner() << 32) | (u64)(u32)pUnit->GetID(); }

	void EraseEntry(State* p, u64 uKey)
	{
		std::map<u64, Entry>::iterator it = p->cache.find(uKey);
		if (it == p->cache.end())
			return;
		p->uBytes -= it->second.uBytes;
		p->cache.erase(it);
	}

	void StartRegion(State* p, std::vector<int>& region)
	{
		region.clear();
		if (++p->uMark == 0)
		{
			memset(p->mark, 0, sizeof(u32) * (size_t)p->iNumPlots);
			p->uMark = 1;
		}
	}

	inline void AddToRegion(State* p, int i, std::vector<int>& region)
	{
		if (i >= 0 && i < p->iNumPlots && p->mark[i] != p->uMark)
		{
			p->mark[i] = p->uMark;
			region.push_back(i);
		}
	}

	// adds every plot within iRings steps of the region
	void GrowRegion(State* p, int iRings, std::vector<int>& region)
	{
		size_t begin = 0;
		for (int r = 0; r < iRings; r++)
		{
			const size_t end = region.size();
			for (size_t k = begin; k < end; k++)
			{
				const CvPlot* pPlot = GC.getMap().plotByIndexUnchecked(region[k]);
				for (int d = 0; d < NUM_DIRECTION_TYPES; d++)
				{
					const CvPlot* pAdj = plotDirection(pPlot->getX(), pPlot->getY(), (DirectionTypes)d);
					if (pAdj)
						AddToRegion(p, pAdj->GetPlotIndex(), region);
				}
			}
			begin = end;
		}
	}

	// GetPlotsInReach omits closed nodes where the unit cannot end its turn. Changes there can
	// still affect a path through them. Read the protected list on the actual finder, without
	// casting it to a derived type or modifying its state.
	struct ReachPathView : CvPathFinder
	{
		static const std::vector<CvAStarNode*>& ClosedNodes(const CvPathFinder& finder)
		{
			return finder.*(&ReachPathView::m_closedNodes);
		}
	};

	// The plots the last search read: the unit's own plot, the plots it closed and their neighbours. A search that can
	// airlift also reads two rings around every city of the owner and its allied city-states. Returns false for a search
	// that can sealift or move an admiral between ports, because it reads cities anywhere; its answer is not kept.
	bool BuildReachRegion(State* p, const CvUnit* pUnit, int iRings, std::vector<int>& region)
	{
		const std::vector<CvAStarNode*>& closed = ReachPathView::ClosedNodes(GC.GetPathFinder());
		StartRegion(p, region);
		region.reserve(closed.size() * 3 + 8);
		AddToRegion(p, pUnit->plot()->GetPlotIndex(), region);
		bool bAirlift = false;
		for (std::vector<CvAStarNode*>::const_iterator it = closed.begin(); it != closed.end(); ++it)
		{
			const CvPathNodeCacheData& c = (*it)->m_kCostCacheData;
			if (c.bCanSealiftFromPlotCity || c.bCanChangePortFromPlot)
				return false;
			if (c.bCanAirliftFromPlotCity)
				bAirlift = true;
			AddToRegion(p, GC.getMap().plotNum((*it)->m_iX, (*it)->m_iY), region);
		}
		GrowRegion(p, iRings, region);
		if (!bAirlift)
			return true;

		const PlayerTypes eOwner = pUnit->getOwner();
		for (int iPlayer = 0; iPlayer < MAX_PLAYERS; iPlayer++)
		{
			CvPlayer& kPlayer = GET_PLAYER((PlayerTypes)iPlayer);
			if (!kPlayer.isAlive())
				continue;
			if (iPlayer != (int)eOwner && !(kPlayer.isMinorCiv() && kPlayer.GetMinorCivAI()->GetAlly() == eOwner))
				continue;
			int iLoop = 0;
			for (CvCity* pCity = kPlayer.firstCity(&iLoop); pCity != NULL; pCity = kPlayer.nextCity(&iLoop))
			{
				for (int k = 0; k < RING2_PLOTS; k++)
				{
					const CvPlot* pRing = iterateRingPlots(pCity->plot(), k);
					if (pRing)
						AddToRegion(p, pRing->GetPlotIndex(), region);
				}
			}
		}
		return true;
	}

	bool HasRegionChanged(const State* p, const std::vector<int>& region, int eTeam, u32 uCreated)
	{
		for (std::vector<int>::const_iterator it = region.begin(); it != region.end(); ++it)
			if (p->plotStamp[*it] > uCreated || p->teamPlotStamp[(size_t)(*it) * MAX_TEAMS + eTeam] > uCreated)
				return true;
		return false;
	}

	bool IsReachCurrent(const State* p, const Entry& e, const ReachSnapshot& snap)
	{
		return e.snap == snap && (u32)p->teamChanges[e.eTeam] == e.uTeamChanges &&
			(u32)p->playerChanges[e.eOwner] == e.uPlayerChanges && !HasRegionChanged(p, e.region, e.eTeam, e.uCreated);
	}

	// the reach itself was just used or stored, so only what the tiles read in addition is checked
	bool AreTilesCurrent(const State* p, const Entry& e, const TileSnapshot& snap)
	{
		const KeptTiles& t = e.tiles;
		return t.bKept && t.snap == snap && (u32)p->iLandmassChanges == t.uLandmassChanges &&
			!HasRegionChanged(p, t.region, e.eTeam, t.uCreated);
	}

	ReachablePlots Search(const CvUnit* pUnit, int iFlags, const PlotIndexContainer& plotsToIgnoreForZOC)
	{
		return TacticalAIHelpers::GetAllPlotsInReachThisTurn(pUnit, pUnit->plot(), iFlags, 0, pUnit->maxMoves(), plotsToIgnoreForZOC, false /*bCreateIndex*/);
	}

#if defined(VPDEBUG)
	// Order matters as well as membership. Compare every value a caller can read.
	bool SameReach(const ReachablePlots& kept, const ReachablePlots& fresh)
	{
		if (kept.size() != fresh.size())
			return false;
		ReachablePlots::const_iterator b = fresh.begin();
		for (ReachablePlots::const_iterator a = kept.begin(); a != kept.end(); ++a, ++b)
			if (a->iPlotIndex != b->iPlotIndex || a->iPathLength != b->iPathLength ||
				a->iMovesLeft != b->iMovesLeft || a->iNormalizedDistanceRaw != b->iNormalizedDistanceRaw)
				return false;
		return true;
	}
#endif

	bool CanKeepReach(const State* p, const CvUnit* pUnit, const PlotIndexContainer& plotsToIgnoreForZOC)
	{
		if (p->iDepth > 0 || p->bWaitForTurn || p->iNumPlots <= 0 || !plotsToIgnoreForZOC.empty())
			return false;
		// move costs of explorers and missionaries read more about unexplored plots and other teams than is reported here
		if (pUnit->AI_getUnitAIType() == UNITAI_EXPLORE || pUnit->AI_getUnitAIType() == UNITAI_EXPLORE_SEA ||
			pUnit->isHasPromotion((PromotionTypes)GD_INT_GET(PROMOTION_UNWELCOME_EVANGELIST)))
			return false;
		// Lua may answer these events differently at any time
		if (MOD_EVENTS_AIRLIFT || MOD_EVENTS_SEALIFT || MOD_EVENTS_CITY_AIRLIFT || MOD_EVENTS_CITY_SEALIFT)
			return false;
		return !(MOD_EVENTS_CAN_MOVE_INTO && pUnit->getUnitInfo().IsSendCanMoveIntoEvent());
	}
}

void OnPlotChanged(const CvPlot* pPlot)
{
	State* p = GetState();
	if (p && pPlot)
		StampPlot(p, pPlot->GetPlotIndex());
}

void OnRiverChanged(const CvPlot* pPlot)
{
	State* p = GetState();
	if (!p || !pPlot)
		return;
	StampPlot(p, pPlot->GetPlotIndex());
	for (int d = 0; d < NUM_DIRECTION_TYPES; d++)
	{
		const CvPlot* pAdj = plotDirection(pPlot->getX(), pPlot->getY(), (DirectionTypes)d);
		if (pAdj)
			StampPlot(p, pAdj->GetPlotIndex());
	}
}

void OnTeamPlotChanged(const CvPlot* pPlot, int eTeam)
{
	State* p = GetState();
	if (p && pPlot)
		StampTeamPlot(p, pPlot->GetPlotIndex(), eTeam);
}

void OnUnitChanged(const CvUnit* pUnit)
{
	if (pUnit)
		OnPlotChanged(pUnit->plot());
}

void OnUnitMoved(const CvPlot* pOld, const CvPlot* pNew)
{
	OnPlotChanged(pOld);
	OnPlotChanged(pNew);
}

void OnTeamChanged(int eTeam)
{
	State* p = GetState();
	if (p && eTeam >= 0 && eTeam < MAX_TEAMS)
		InterlockedIncrement(&p->teamChanges[eTeam]);
}

void OnPlayerChanged(int ePlayer)
{
	State* p = GetState();
	if (!p || ePlayer < 0 || ePlayer >= MAX_PLAYERS)
		return;
	InterlockedIncrement(&p->playerChanges[ePlayer]);
	// units of team members share visibility and movement rules
	const CvPlayer& kPlayer = GET_PLAYER((PlayerTypes)ePlayer);
	OnTeamChanged((int)kPlayer.getTeam());
	// the ally of a city-state can airlift to its cities
	if (kPlayer.isMinorCiv())
	{
		const PlayerTypes eAlly = kPlayer.GetMinorCivAI()->GetAlly();
		if (eAlly != NO_PLAYER)
			OnTeamChanged((int)GET_PLAYER(eAlly).getTeam());
	}
}

void OnAllTeamsChanged()
{
	for (int i = 0; i < MAX_TEAMS; i++)
		OnTeamChanged(i);
}

void OnPlayerTerritoryChanged(int ePlayer)
{
	State* p = GetState();
	if (!p || ePlayer < 0 || ePlayer >= MAX_PLAYERS)
		return;
	const CvMap& kMap = GC.getMap();
	for (int i = 0; i < (int)p->iNumPlots && i < kMap.numPlots(); i++)
		if ((int)kMap.plotByIndexUnchecked(i)->getOwner() == ePlayer)
			StampPlot(p, i);
}

void OnTeamTerritoryChanged(int eTeam)
{
	State* p = GetState();
	if (!p || eTeam < 0 || eTeam >= MAX_TEAMS)
		return;
	const CvMap& kMap = GC.getMap();
	for (int i = 0; i < (int)p->iNumPlots && i < kMap.numPlots(); i++)
		if ((int)kMap.plotByIndexUnchecked(i)->getTeam() == eTeam)
			StampPlot(p, i);
}

void OnLandmassesChanged()
{
	State* p = GetState();
	if (p)
		InterlockedIncrement(&p->iLandmassChanges);
}

PlotChangeScope::PlotChangeScope(const CvPlot* pPlot) : m_iPlot(pPlot ? pPlot->GetPlotIndex() : -1)
{
	State* p = GetState();
	if (p)
		StampPlot(p, m_iPlot);
}

PlotChangeScope::~PlotChangeScope()
{
	State* p = GetState();
	if (p)
		StampPlot(p, m_iPlot);
}

PlayerChangeScope::PlayerChangeScope(int ePlayer) : m_ePlayer(ePlayer)
{
	OnPlayerChanged(m_ePlayer);
}

PlayerChangeScope::~PlayerChangeScope()
{
	OnPlayerChanged(m_ePlayer);
}

TeamChangeScope::TeamChangeScope(int eTeam) : m_eTeam(eTeam)
{
	OnTeamChanged(m_eTeam);
}

TeamChangeScope::~TeamChangeScope()
{
	OnTeamChanged(m_eTeam);
}

void StartTurn()
{
	State* p = GetState();
	if (!p)
	{
		p = new State();
		MemoryBarrier();
		s_pState = p;
	}
	p->cache.clear();
	p->uBytes = 0;
	p->bLastKeyValid = false;
	p->bWaitForTurn = !EnsureArrays(p);
	// restart the counter long before it can wrap; nothing is kept at this point, so the old stamps can go
	if (!p->bWaitForTurn && (u32)p->iChangeCounter > 0xF0000000u)
	{
		memset(p->plotStamp, 0, sizeof(u32) * (size_t)p->iNumPlots);
		memset(p->teamPlotStamp, 0, sizeof(u32) * (size_t)p->iNumPlots * MAX_TEAMS);
		p->iChangeCounter = 0;
	}
}

void Reset()
{
	State* p = GetState();
	if (!p)
		return;
	p->bWaitForTurn = true;
	p->cache.clear();
	p->uBytes = 0;
	p->bLastKeyValid = false;
	FreeArrays(p);
}

ReachablePlots GetReach(const CvUnit* pUnit, int iFlags, const PlotIndexContainer& plotsToIgnoreForZOC)
{
	State* p = GetState();
	if (!p || !pUnit->plot() || !gDLL->IsGameCoreThread())
		return Search(pUnit, iFlags, plotsToIgnoreForZOC);

	CoreLock kLock;
	p->bLastKeyValid = false;
	if (!CanKeepReach(p, pUnit, plotsToIgnoreForZOC))
	{
		if (p->iDepth > 0)
			p->bNested = true;
		p->iDepth++;
		ReachablePlots result = Search(pUnit, iFlags, plotsToIgnoreForZOC);
		p->iDepth--;
		return result;
	}

	// the same search data GetAllPlotsInReachThisTurn builds
	SPathFinderUserData data(pUnit, iFlags, 1);
	data.iMinMovesLeft = 0;
	if (pUnit->maxMoves() > -1)
		data.iStartMoves = pUnit->maxMoves();
	const ReachSnapshot snap(pUnit, data);
	const u64 uKey = UnitKey(pUnit);
	{
		std::map<u64, Entry>::const_iterator it = p->cache.find(uKey);
		if (it != p->cache.end() && IsReachCurrent(p, it->second, snap))
		{
			p->uLastKey = uKey;
			p->bLastKeyValid = true;
#if defined(VPDEBUG)
			// A nested search or a reset can invalidate the iterator. Play the fresh result.
			const ReachablePlots kept = it->second.result;
			p->iDepth++;
			ReachablePlots fresh = Search(pUnit, iFlags, plotsToIgnoreForZOC);
			p->iDepth--;
			ASSERT(SameReach(kept, fresh), "Stale danger reach for player %d unit %d", pUnit->getOwner(), pUnit->GetID());
			return fresh;
#else
			return it->second.result;
#endif
		}
	}

	// read the change counters first, so that a change during the search makes the new answer stale
	Entry e(snap);
	e.eTeam = (int)pUnit->getTeam();
	e.eOwner = (int)pUnit->getOwner();
	e.uCreated = (u32)p->iChangeCounter;
	e.uTeamChanges = (u32)p->teamChanges[e.eTeam];
	e.uPlayerChanges = (u32)p->playerChanges[e.eOwner];
	const unsigned int uSearchBefore = GC.GetPathFinder().GetCurrentGenerationID();
	p->bNested = false;
	p->iDepth++;
	ReachablePlots result = Search(pUnit, iFlags, plotsToIgnoreForZOC);
	p->iDepth--;
	const bool bNested = p->bNested;
	p->bNested = false;
	EraseEntry(p, uKey);

	// Exactly one search must have run, so that the finder's closed nodes are this unit's. When the finder's counter
	// wraps, the comparison fails and the answer is not kept; the next question searches again.
	if (bNested || GC.GetPathFinder().GetCurrentGenerationID() != uSearchBefore + 1 || p->bWaitForTurn || p->iNumPlots <= 0)
		return result;
	// skip building the region when even the reach alone does not fit
	if (!FitsInMemory(p->iNumPlots, p->uBytes + ReachBytes(result)))
		return result;
	if (!BuildReachRegion(p, pUnit, snap.bCanEverEmbark ? 2 : 1, e.region))
		return result;
	e.result = result;
	e.uBytes = EntryBytes(e);
	if (!FitsInMemory(p->iNumPlots, p->uBytes + e.uBytes))
		return result;
	p->uBytes += e.uBytes;
	p->cache.insert(std::make_pair(uKey, e));
	p->uLastKey = uKey;
	p->bLastKeyValid = true;
	return result;
}

// Aircraft threaten targets from their base, even beyond the precomputed five plot rings.
static void CollectAircraftThreats(const CvUnit* aircraft, std::vector<int>& attack)
{
	const CvPlot* base = aircraft->plot();
	const int radius = aircraft->GetRange();
	for (int dx = -radius; dx <= radius; ++dx)
		for (int dy = -radius; dy <= radius; ++dy)
		{
			const CvPlot* target = plotXYWithRangeCheck(base->getX(), base->getY(), dx, dy, radius);
			if (target && target != base && aircraft->canEverRangeStrikeAt(target->getX(), target->getY(), base, true))
				attack.push_back(target->GetPlotIndex());
		}
	// Wrapped coordinates can refer to the same plot.
	std::sort(attack.begin(), attack.end());
	attack.erase(std::unique(attack.begin(), attack.end()), attack.end());
}

void CollectAttackTiles(const CvUnit* pUnit, ReachablePlots& reach, std::vector<int>& attack, std::vector<int>& capture)
{
	attack.clear();
	capture.clear();

	//for ranged every tile we can enter with movement left is a base for attack
	const bool bRanged = pUnit->IsCanAttackRanged();
	if (bRanged && MOD_VOX_TACTICAL_AIR_SEARCH && pUnit->getDomainType() == DOMAIN_AIR)
		CollectAircraftThreats(pUnit, attack);
	else if (bRanged)
		attack = TacticalAIHelpers::GetPlotsUnderRangedAttackFrom(pUnit, reach, false, false);

	//ranged units can capture as well, and for melee every tile we can move into can be attacked
	for (ReachablePlots::iterator it = reach.begin(); it != reach.end(); ++it)
	{
		const CvPlot* pPlot = GC.getMap().plotByIndexUnchecked(it->iPlotIndex);
		if (!pUnit->isNativeDomain(pPlot))
			continue;
		if (!bRanged)
			attack.push_back(it->iPlotIndex);
		if (bRanged || !pPlot->isEnemyCity(*pUnit)) //only melee units can move into enemy cities
			capture.push_back(it->iPlotIndex);
	}
}

bool GetAttackTiles(const CvUnit* pUnit, ReachablePlots& reach, std::vector<int>& attack, std::vector<int>& capture)
{
	State* p = GetState();
	if (!p || !pUnit->plot() || !gDLL->IsGameCoreThread())
		return false;

	CoreLock kLock;
	const u64 uKey = UnitKey(pUnit);
	if (!p->bLastKeyValid || p->uLastKey != uKey || p->bWaitForTurn || p->iNumPlots <= 0)
		return false;
	std::map<u64, Entry>::iterator it = p->cache.find(uKey);
	if (it == p->cache.end())
		return false;

	const TileSnapshot snap(pUnit);
	if (AreTilesCurrent(p, it->second, snap))
	{
#if defined(VPDEBUG)
		const std::vector<int> keptAttack = it->second.tiles.attack;
		const std::vector<int> keptCapture = it->second.tiles.capture;
		CollectAttackTiles(pUnit, reach, attack, capture);
		ASSERT(attack == keptAttack && capture == keptCapture,
			"Stale danger attack or capture tiles for player %d unit %d", pUnit->getOwner(), pUnit->GetID());
#else
		attack = it->second.tiles.attack;
		capture = it->second.tiles.capture;
#endif
		return true;
	}

	// read the change counters first, and look the entry up again afterwards in case it went away meanwhile
	const u32 uCreated = (u32)p->iChangeCounter;
	const u32 uLandmassChanges = (u32)p->iLandmassChanges;
	CollectAttackTiles(pUnit, reach, attack, capture);
	it = p->cache.find(uKey);
	if (it == p->cache.end() || !p->bLastKeyValid || p->uLastKey != uKey)
		return true;

	Entry& e = it->second;
	KeptTiles& t = e.tiles;
	p->uBytes -= e.uBytes;
	t.bKept = false;
	t.region.clear();
	if (snap.bRanged)
	{
		StartRegion(p, t.region);
		for (ReachablePlots::const_iterator plot = reach.begin(); plot != reach.end(); ++plot)
			AddToRegion(p, plot->iPlotIndex, t.region);
		const bool aircraft = MOD_VOX_TACTICAL_AIR_SEARCH && pUnit->getDomainType() == DOMAIN_AIR;
		if (aircraft)
			AddToRegion(p, pUnit->plot()->GetPlotIndex(), t.region);
		GrowRegion(p, (aircraft ? snap.iRange : range(snap.iRange, 1, 5)) + 1, t.region);
	}
	t.snap = snap;
	t.uCreated = uCreated;
	t.uLandmassChanges = uLandmassChanges;
	t.attack = attack;
	t.capture = capture;
	t.bKept = true;
	e.uBytes = EntryBytes(e);
	p->uBytes += e.uBytes;
	if (!FitsInMemory(p->iNumPlots, p->uBytes))
	{
		EraseEntry(p, uKey);
		p->bLastKeyValid = false;
	}
	return true;
}

} // namespace CvDangerReachCache
