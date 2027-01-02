/*	-------------------------------------------------------------------------------------------------------
	Vox Deorum: the air search (VOX_TACTICAL_AIR_SEARCH). This file holds:
	- the helpers for launch plots, air targets, interceptors, the chance a strike lands and sweep damage;
	- the caches that keep those answers for one search, one search tree or one expansion;
	- the scorers for strikes, sweeps and standing down, and the cut that keeps an aircraft's best options;
	- the aircraft, interceptor and carrier state a CvTacticalPosition keeps, and the idle groups of a search.
	CvTacticalSearchShared.h declares the search internals from CvTacticalAI.cpp that the scorers use.
	------------------------------------------------------------------------------------------------------- */
#include "CvGameCoreDLLPCH.h"
#include "CvTacticalAI.h"
#include "CvTacticalSearchShared.h"
#include "CvGameCoreUtils.h"
#include "CvDangerPlots.h"
#include "CvUnitCombat.h"
#include "LintFree.h"

// Vox Deorum: a visible enemy interceptor near a target plot, with its plot distance to that target
struct SInterceptorCandidate
{
	CvUnit* pUnit;
	int iDistance;
	SInterceptorCandidate(CvUnit* pUnit_, int iDistance_) : pUnit(pUnit_), iDistance(iDistance_) {}
};
// Vox Deorum: the interceptor candidates per target plot, for this search (see GetInterceptorCandidates)
map<int, vector<SInterceptorCandidate> > gInterceptorCandidates;
// Vox Deorum: the air targets per (unit ID, base plot), for this search (see GetAirTargetPlots)
map<pair<int, int>, vector<int> > gAirTargetPlots;
// Vox Deorum: ship ID to the number of aircraft aboard that the search does not track (see recordCarrierCargo)
map<int, int> gUntrackedCargo;
// Vox Deorum: the plots a carrying ship can reach this turn, per (owner, ship). Kept for one recruitment or one search only,
// since moves executed in between change both the ship and the routes.
map<pair<int, int>, vector<int> > gCargoLaunchPlots;
// Vox Deorum: the group ID of each kind of interchangeable aircraft in this search (see initAircraftStats for the key)
map<vector<int>, int> gAirGroupKeys;
// Vox Deorum: scratch rows where ScoreAirOptions scores one aircraft's options before getPreferredAssignmentsForAirUnit
// keeps the best. Every call reuses the rows, so only the ones the last call counted are current.
vector<STacticalAssignment> gAirOptions;
// Vox Deorum: the inputs of one interception's damage to the attacker: both units, the target plot and the damage the position
// assumes for each. Real units and the map stay fixed while a search runs, so nothing else changes the result.
struct SInterceptionKey
{
	int iInterceptorID;
	int iAttackerID;
	int iPlotIndex;
	int iInterceptorDamage;
	int iAttackerDamage;
	int iRollPer200;

	bool operator==(const SInterceptionKey& rhs) const
	{
		return iInterceptorID == rhs.iInterceptorID && iAttackerID == rhs.iAttackerID && iPlotIndex == rhs.iPlotIndex &&
			iInterceptorDamage == rhs.iInterceptorDamage && iAttackerDamage == rhs.iAttackerDamage && iRollPer200 == rhs.iRollPer200;
	}
};

// Vox Deorum: hashes an SInterceptionKey, mixing its fields like AttackKeyHash
struct SInterceptionKeyHash
{
	size_t operator()(const SInterceptionKey& k) const
	{
		size_t h = (size_t)k.iInterceptorID;
		h ^= (size_t)k.iAttackerID + 0x9e3779b9 + (h << 6) + (h >> 2);
		h ^= (size_t)k.iPlotIndex + 0x9e3779b9 + (h << 6) + (h >> 2);
		h ^= (size_t)k.iInterceptorDamage + 0x9e3779b9 + (h << 6) + (h >> 2);
		h ^= (size_t)k.iAttackerDamage + 0x9e3779b9 + (h << 6) + (h >> 2);
		h ^= (size_t)k.iRollPer200 + 0x9e3779b9 + (h << 6) + (h >> 2);
		return h;
	}
};

// Vox Deorum: the inputs of an interceptor's value over a plot (CvPlot::GetInterceptorValue) that change during a search:
// the interceptor, the plot, and the damage and interceptions the position assumes for the interceptor
struct SInterceptorValueKey
{
	int iInterceptorID;
	int iPlotIndex;
	int iDamage;
	int iInterceptionsUsed;

	bool operator==(const SInterceptorValueKey& rhs) const
	{
		return iInterceptorID == rhs.iInterceptorID && iPlotIndex == rhs.iPlotIndex && iDamage == rhs.iDamage &&
			iInterceptionsUsed == rhs.iInterceptionsUsed;
	}
};

// Vox Deorum: hashes an SInterceptorValueKey, mixing its fields like AttackKeyHash
struct SInterceptorValueKeyHash
{
	size_t operator()(const SInterceptorValueKey& k) const
	{
		size_t h = (size_t)k.iInterceptorID;
		h ^= (size_t)k.iPlotIndex + 0x9e3779b9 + (h << 6) + (h >> 2);
		h ^= (size_t)k.iDamage + 0x9e3779b9 + (h << 6) + (h >> 2);
		h ^= (size_t)k.iInterceptionsUsed + 0x9e3779b9 + (h << 6) + (h >> 2);
		return h;
	}
};

// Vox Deorum: what ranking sweeps in the position being expanded has learned about one aircraft and one swept interceptor.
// A certain sweep child differs from that position only in the interceptor's damage and interceptions, so for an aircraft
// other than the sweeper the gain depends on the sweep's damage alone.
struct SGuardedAirStrikes
{
	// true once targets is filled
	bool bTargetsKnown;
	// the target plots the interceptor guards against the aircraft, each with the aircraft's strike value there
	vector<pair<const CvTacticalPlot*, int> > targets;
	// (sweep damage, best strike gain); -1 groups sweeps that spend a non-target's last interception
	vector<pair<int, int> > gainsByDamage;

	SGuardedAirStrikes() : bTargetsKnown(false) {}
};

// Vox Deorum: the position a search is expanding (see BeginAirExpansion), or NULL. The caches below are used only
// while it is set, since outside a search executed moves change the real units.
const CvTacticalPosition* gAirExpansion = NULL;
// Vox Deorum: interception damage to the attacker, for one search tree
tr1::unordered_map<SInterceptionKey, int, SInterceptionKeyHash> gInterceptionDamage;
// Vox Deorum: interceptor values over a plot, for one search tree
tr1::unordered_map<SInterceptorValueKey, int, SInterceptorValueKeyHash> gInterceptorValues;
// Vox Deorum: per (aircraft, target plot) in the position being expanded, the strike value (see GetAirStrikeValueInExpansion).
// Every sweep the position ranks compares against these same strikes.
tr1::unordered_map<pair<int, int>, int, SIntPairHash> gExpansionStrikeValues;
// Vox Deorum: strikes and sweeps share interceptor choices within one fixed position. Each hypothetical
// sweep gets separate answers because it spends an interception and can damage the defender.
struct SAirInterceptorChoices
{
	typedef tr1::unordered_map<pair<int, int>, CvUnit*, SIntPairHash> Choices;
	Choices parent;
	Choices afterSweep;
	const CvTacticalPosition* pChild;

	SAirInterceptorChoices() : pChild(NULL) {}
};
SAirInterceptorChoices gExpansionInterceptors;
// Vox Deorum: per (aircraft, swept interceptor) in the position being expanded, the aircraft's guarded strikes and the gains
// found so far (see GetAirSweepRankBonus)
tr1::unordered_map<pair<int, int>, SGuardedAirStrikes, SIntPairHash> gExpansionGuardedStrikes;
// Vox Deorum: a missile on a base about to be lost fires before an equal missile on a safe base. The bonus is the value of a
// unit that would otherwise be lost, on the scale of the bonus for sinking a ship with aircraft on board.
const int TACTSIM_ENDANGERED_MISSILE_BONUS = 15;
// Vox Deorum: an aircraft group with no positive option, whose best strike ranks below this when a search starts, only
// stands down until the interceptors over its targets change. RankScore counts 10 per damage point, so the margin is 10
// damage points. Closer calls wake on planned damage too.
const int TACTSIM_AIR_HOPELESS_RANK = -100;
// Vox Deorum: root facts used to decide when a group needs scoring again.
struct SIdleAirGroup
{
	int iBestStrikeRank;
	vector<int> interceptors;
};

// Vox Deorum: group ID of each idle aircraft group of the search to its best root strike rank and nearby interceptors
// (see getUnitsToDropWithAircraft and IsAirGroupIdle)
map<int, SIdleAirGroup> gIdleAirGroups;
// The retained roster's marginal credits, in order of interception priority within a group.
map<int, vector<int> > gPatrolHoldBonuses;
int gStartingAirPatrolValue = 0;

// Vox Deorum: several ground moves can leave every aircraft with the same choices.
// One slot holds the unsorted positive options for all leaders scored in that air state.
// Bound retained storage in the 32-bit DLL. Oversize states and lists just score normally.
struct SAirOptionCache
{
	struct Slot
	{
		vector<int> key;
		map<int, vector<STacticalAssignment> > leaders;
		size_t rows;
	};

	vector<Slot> slots;
	vector<int> key;
	int current;

	SAirOptionCache() : current(-1) {}

	// The map and unit attributes are fixed only for this search tree.
	void reset()
	{
		current = -1;
		for (size_t i = 0; i < slots.size(); i++)
			slots[i].key.clear();
	}

	// Preserve record boundaries even when a position has no damage of one kind.
	void append(const SUnitIDValueContainer& record)
	{
		size_t start = key.size();
		key.push_back(0);
		for (SUnitIDValueContainer::const_iterator it = record.begin(); it != record.end(); ++it)
		{
			key.push_back((*it).first);
			key.push_back((*it).second);
		}
		key[start] = (int)(key.size() - start);
	}

	// Hash only to select the slot. A collision discards rows, never aliases two states.
	void selectSlot()
	{
		if (key.size() > 1024)
			return;
		unsigned int hash = 0;
		for (size_t i = 0; i < key.size(); i++)
			hash = hash * 1000003u + key[i];
		hash ^= hash >> 16;
		hash *= 0x7feb352du;
		hash ^= hash >> 15;
		if (slots.empty())
			slots.resize(512);
		current = hash % slots.size();
		Slot& slot = slots[current];
		if (slot.key != key)
		{
			slot.key = key;
			slot.leaders.clear();
			slot.rows = 0;
		}
	}
};
SAirOptionCache gAirOptionCache;

// Vox Deorum: forgets the aircraft groups, the idle groups, and the cached interceptors, air targets, untracked cargo,
// carrier reach, interception damage and interceptor values. Every entry is built again on first use, so a recruitment or
// a search starts from the current units and routes.
void TacticalAIHelpers::ResetAirSearchCaches()
{
	gAirGroupKeys.clear();
	gInterceptorCandidates.clear();
	gAirTargetPlots.clear();
	gUntrackedCargo.clear();
	gCargoLaunchPlots.clear();
	gInterceptionDamage.clear();
	gInterceptorValues.clear();
	gIdleAirGroups.clear();
	gPatrolHoldBonuses.clear();
	gStartingAirPatrolValue = 0;
	gAirOptionCache.reset();
}

// Vox Deorum: marks the position a search is about to expand, so the air scorers can remember what stays fixed until
// EndAirExpansion. The expansion caches start empty. A position without a parent starts a new search tree, so the
// interception damage and interceptor values of the last tree are forgotten too.
void TacticalAIHelpers::BeginAirExpansion(const CvTacticalPosition& position)
{
	if (!position.getParent())
	{
		gAirOptionCache.reset();
		gInterceptionDamage.clear();
		gInterceptorValues.clear();
	}
	gExpansionStrikeValues.clear();
	gExpansionInterceptors.parent.clear();
	gExpansionGuardedStrikes.clear();
	gAirOptionCache.current = -1;
	gAirExpansion = &position;
}

// Vox Deorum: ends the expansion BeginAirExpansion marked, so later calls compute everything directly
void TacticalAIHelpers::EndAirExpansion()
{
	gAirExpansion = NULL;
}

// Vox Deorum: CvUnit::GetInterceptionDamage without randomness, remembered for the search tree while a search expands a position
static int GetInterceptionDamageInSearch(const CvUnit* pInterceptor, const CvUnit* pAttacker, const CvPlot* pTargetPlot,
	int iInterceptorDamage, int iAttackerDamage)
{
	if (!gAirExpansion)
		return pInterceptor->GetInterceptionDamage(pAttacker, false, pTargetPlot, iInterceptorDamage, iAttackerDamage);

	SInterceptionKey key;
	key.iInterceptorID = pInterceptor->GetID();
	key.iAttackerID = pAttacker->GetID();
	key.iPlotIndex = pTargetPlot->GetPlotIndex();
	key.iInterceptorDamage = iInterceptorDamage;
	key.iAttackerDamage = iAttackerDamage;
	key.iRollPer200 = gForecastRolls.iPer200;

	tr1::unordered_map<SInterceptionKey, int, SInterceptionKeyHash>::const_iterator it = gInterceptionDamage.find(key);
	if (it != gInterceptionDamage.end())
		return it->second;

	int iDamage = pInterceptor->GetInterceptionDamage(pAttacker, false, pTargetPlot, iInterceptorDamage, iAttackerDamage);
	gInterceptionDamage[key] = iDamage;
	return iDamage;
}

// Vox Deorum: CvPlot::GetInterceptorValue for the interceptor's distance to the plot, remembered for the search tree while a
// search expands a position
static int GetInterceptorValueInSearch(const CvPlot* pTargetPlot, const CvUnit* pInterceptor, int iDistance, int iDamage, int iInterceptionsUsed)
{
	if (!gAirExpansion)
		return pTargetPlot->GetInterceptorValue(pInterceptor, iDistance, false, iDamage, iInterceptionsUsed);

	SInterceptorValueKey key;
	key.iInterceptorID = pInterceptor->GetID();
	key.iPlotIndex = pTargetPlot->GetPlotIndex();
	key.iDamage = iDamage;
	key.iInterceptionsUsed = iInterceptionsUsed;

	tr1::unordered_map<SInterceptorValueKey, int, SInterceptorValueKeyHash>::const_iterator it = gInterceptorValues.find(key);
	if (it != gInterceptorValues.end())
		return it->second;

	int iValue = pTargetPlot->GetInterceptorValue(pInterceptor, iDistance, false, iDamage, iInterceptionsUsed);
	gInterceptorValues[key] = iValue;
	return iValue;
}

// Vox Deorum: the chance in 1/10000 that this interceptor stops this attacker: its interception probability from the HP it
// has left after iInterceptorExtraDamage, times the chance the attacker does not evade. With no extra damage this is
// interceptionProbability(), as the live game uses it.
static int GetAirInterceptionChance(const CvUnit* pInterceptor, const CvUnit* pAttacker, int iInterceptorExtraDamage)
{
	int iHitPoints = max(0, pInterceptor->GetCurrHitPoints() - iInterceptorExtraDamage);
	int iProbability = (pInterceptor->getInterceptChance() * iHitPoints) / max(1, pInterceptor->GetMaxHitPoints());
	return range(iProbability, 0, 100) * (100 - range(pAttacker->evasionProbability(), 0, 100));
}

// Vox Deorum: true if damage would leave an aircraft below the survival margin after what earlier sorties cost it
static bool IsAirDamageUnsafe(const CvUnit* pAircraft, int iExtraSelfDamage, int iDamage)
{
	return iDamage > 0 && pAircraft->GetCurrHitPoints() - iExtraSelfDamage - iDamage < STacticalAssignment::MIN_AIR_SURVIVAL_HP;
}

// Vox Deorum: the chance in 1/10000 that an air strike lands past the given interceptor (or none), with the attacker's
// expected losses: its losses are capped by the HP it has left, and its retaliation is weighted against the interception.
// The damage the strike deals is left alone, so each caller weights it after its own caps. Shared by the live estimate and
// the tactical simulation, which differ only in how they pick the interceptor and how much damage it has already taken.
int TacticalAIHelpers::GetAirStrikeChance(const CvUnit* pAttacker, const CvUnit* pInterceptor, const CvPlot* pTargetPlot, int iInterceptorExtraDamage,
	int iExtraSelfDamage, int& iAttackerDamage, bool* pbUnsafeInterception)
{
	if (pbUnsafeInterception)
		*pbUnsafeInterception = false;

	// Cap each possible loss before averaging, including damage assumed by the tactical simulation.
	int iRemainingHitPoints = max(0, pAttacker->GetCurrHitPoints() - iExtraSelfDamage);
	iAttackerDamage = min(iAttackerDamage, iRemainingHitPoints);
	if (!pInterceptor)
		return 10000;

	// both sides fight at their assumed HP; without the air search the live estimate keeps the attacker at full strength
	int iAssumedAttackerDamage = MOD_VOX_TACTICAL_AIR_SEARCH ? iExtraSelfDamage : 0;
	int iInterceptionDamage = min(GetInterceptionDamageInSearch(pInterceptor, pAttacker, pTargetPlot, iInterceptorExtraDamage, iAssumedAttackerDamage), iRemainingHitPoints);
	// Execution continues the strike when an interception does no damage.
	if (iInterceptionDamage <= 0)
		return 10000;

	int iInterceptionChance = GetAirInterceptionChance(pInterceptor, pAttacker, iInterceptorExtraDamage);
	if (iInterceptionChance <= 0)
		return 10000;

	int iStrikeChance = 10000 - iInterceptionChance;
	// If interception kills, only a landed strike leaves HP. Square its chance for the
	// survival check alone. Keep the linear mean below for scoring and later sorties.
	if (pbUnsafeInterception && iInterceptionDamage == iRemainingHitPoints)
	{
		const long long iLandWeight = 1LL * iStrikeChance * iStrikeChance;
		const int iRiskDamage = int((iInterceptionDamage * (100000000LL - iLandWeight) + iAttackerDamage * iLandWeight) / 100000000LL);
		*pbUnsafeInterception = iRemainingHitPoints - iRiskDamage < STacticalAssignment::MIN_AIR_SURVIVAL_HP;
	}
	iAttackerDamage = (iInterceptionDamage * iInterceptionChance + iAttackerDamage * iStrikeChance) / 10000;
	return iStrikeChance;
}

// Vox Deorum: the plots an aircraft can launch from this turn: its own plot, plus the plots its carrying ship can reach that
// a search around pSearchTarget can also move it to. The search only holds plots within TACTICAL_COMBAT_MAX_TARGET_DISTANCE + 1
// of its target, and never moves a ship farther from the target (with distances clamped at TACTICAL_COMBAT_MAX_TARGET_DISTANCE,
// see getPreferredAssignmentsForUnit). Plain plot distance stands in for the search's sea path distance.
vector<int> TacticalAIHelpers::GetCargoLaunchPlots(const CvUnit* pUnit, const CvPlot* pSearchTarget)
{
	vector<int> result;
	if (!pUnit || !pUnit->plot())
		return result;

	int iBasePlot = pUnit->plot()->GetPlotIndex();
	result.push_back(iBasePlot);

	const CvUnit* pShip = pUnit->getTransportUnit();
	// carriers belong to operations and are never tactical units on their own, so only the ship's state is checked
	if (!pShip || !pShip->canUseNow())
		return result;

	// every aircraft on the ship shares one pathfinder run within a recruitment or a search
	pair<int, int> shipKey((int)pShip->getOwner(), pShip->GetID());
	map<pair<int, int>, vector<int> >::iterator cached = gCargoLaunchPlots.find(shipKey);
	if (cached == gCargoLaunchPlots.end())
	{
		cached = gCargoLaunchPlots.insert(make_pair(shipKey, vector<int>())).first;
		ReachablePlots reachable = GetAllPlotsInReachThisTurn(pShip, pShip->plot(), CvUnit::MOVEFLAG_IGNORE_STACKING_SELF | CvUnit::MOVEFLAG_IGNORE_DANGER, 0);
		for (ReachablePlots::const_iterator it = reachable.begin(); it != reachable.end(); ++it)
			if (it->iPlotIndex != iBasePlot)
				cached->second.push_back(it->iPlotIndex);
	}

	if (!pSearchTarget)
		return result;

	const vector<int>& vShipPlots = cached->second;
	int iShipDistance = max(plotDistance(*pShip->plot(), *pSearchTarget), (int)TACTICAL_COMBAT_MAX_TARGET_DISTANCE);
	for (size_t i = 0; i < vShipPlots.size(); i++)
	{
		int iDistance = plotDistance(*GC.getMap().plotByIndexUnchecked(vShipPlots[i]), *pSearchTarget);
		if (iDistance > TACTICAL_COMBAT_MAX_TARGET_DISTANCE + 1 || max(iDistance, (int)TACTICAL_COMBAT_MAX_TARGET_DISTANCE) > iShipDistance)
			continue;

		result.push_back(vShipPlots[i]);
	}

	return result;
}

// Vox Deorum: the first plot the aircraft can launch from this turn (its base first) that lets it strike or sweep the target,
// or NULL if none does. Used at recruitment, where the target is also the search target that limits the launch plots.
const CvPlot* TacticalAIHelpers::GetFirstAirLaunchPlot(const CvUnit* pUnit, const CvPlot* pTarget, bool bStrike, bool bSweep)
{
	if (!pUnit || !pTarget)
		return NULL;

	vector<int> vLaunchPlots = GetCargoLaunchPlots(pUnit, pTarget);
	for (size_t i = 0; i < vLaunchPlots.size(); i++)
	{
		const CvPlot* pLaunchPlot = GC.getMap().plotByIndexUnchecked(vLaunchPlots[i]);
		if (bStrike && CanAirUnitStrikeFrom(pUnit, pLaunchPlot, pTarget))
			return pLaunchPlot;
		if (bSweep && pUnit->canAirSweepAt(pTarget->getX(), pTarget->getY(), pLaunchPlot))
			return pLaunchPlot;
	}
	return NULL;
}

// Vox Deorum: true if the aircraft can strike the target this turn, from where it stands or, with air search on, from a plot its carrier can reach.
bool TacticalAIHelpers::CanAircraftStrikeThisTurn(const CvUnit* pUnit, const CvPlot* pTarget)
{
	return pUnit->canRangeStrikeAt(pTarget->getX(), pTarget->getY()) ||
		(MOD_VOX_TACTICAL_AIR_SEARCH && GetFirstAirLaunchPlot(pUnit, pTarget, true, false));
}

// Vox Deorum: true if the aircraft's base is about to be lost, by the rule CvTacticalAI::ShouldRebase uses: a city in
// danger of falling, or a carrying ship projected to die next turn.
bool TacticalAIHelpers::IsAirBaseEndangered(const CvUnit* pUnit)
{
	if (!pUnit || !pUnit->plot())
		return false;

	if (pUnit->plot()->isCity())
		return pUnit->plot()->getPlotCity()->isInDangerOfFalling(true);

	const CvUnit* pCarrier = pUnit->getTransportUnit();
	return pCarrier && pCarrier->isProjectedToDieNextTurn();
}

// Vox Deorum: true if the aircraft can strike the target plot from the assumed base plot. The target must also pass the
// ranged-attack precondition in ExecuteUnitAssignments: an enemy city or a visible enemy that can defend. A plot whose only
// defender is a hidden submarine would otherwise be planned and refused on every attempt.
bool TacticalAIHelpers::CanAirUnitStrikeFrom(const CvUnit* pUnit, const CvPlot* pBasePlot, const CvPlot* pTarget)
{
	if (!pUnit || !pBasePlot || !pTarget)
		return false;
	if (!pTarget->isEnemyCity(*pUnit) && !pTarget->isEnemyUnit(pUnit->getOwner(), true, true))
		return false;
	return pUnit->canRangeStrikeAt(pTarget->getX(), pTarget->getY(), true, true, pBasePlot);
}

// Vox Deorum: true if the aircraft can strike or sweep the target plot from the assumed base plot
bool TacticalAIHelpers::CanAirUnitActAgainstPlot(const CvUnit* pUnit, const CvPlot* pBasePlot, const CvPlot* pTarget)
{
	if (!pUnit || !pBasePlot || !pTarget)
		return false;

	return CanAirUnitStrikeFrom(pUnit, pBasePlot, pTarget) || pUnit->canAirSweepAt(pTarget->getX(), pTarget->getY(), pBasePlot);
}

// Vox Deorum: the enemy plots of the search that the aircraft can strike from the assumed base plot. The enemy plots
// are checked by plot distance, so air ranges beyond the ring tables work. The list is built once per unit and base for
// the search, from the root position. Later positions can only lose enemy plots, so callers check isEnemy() in their own
// position.
const vector<int>& TacticalAIHelpers::GetAirTargetPlots(const CvUnit* pUnit, const CvPlot* pBasePlot, const CvTacticalPosition& position)
{
	static const vector<int> noTargets;
	if (!pUnit || !pBasePlot)
		return noTargets;

	pair<int, int> key(pUnit->GetID(), pBasePlot->GetPlotIndex());
	map<pair<int, int>, vector<int> >::const_iterator itCached = gAirTargetPlots.find(key);
	if (itCached != gAirTargetPlots.end())
		return itCached->second;

	const CvTacticalPosition* pRoot = &position;
	while (pRoot->getParent())
		pRoot = pRoot->getParent();

	vector<int>& result = gAirTargetPlots[key];
	const PlotIndexContainer& enemyPlots = pRoot->getEnemyPlots();
	for (PlotIndexContainer::const_iterator it = enemyPlots.begin(); it != enemyPlots.end(); ++it)
	{
		const CvPlot* pPlot = GC.getMap().plotByIndexUnchecked(*it);
		if (!pPlot || plotDistance(*pBasePlot, *pPlot) > pUnit->GetRange())
			continue;

		if (CanAirUnitStrikeFrom(pUnit, pBasePlot, pPlot))
			result.push_back(*it);
	}

	return result;
}

// Vox Deorum: the visible enemy interceptors that cover the target plot, using VP's cached ranges.
// The list is cached per plot for the search, since only one player searches at a time.
static const vector<SInterceptorCandidate>& GetInterceptorCandidates(const CvPlot* pTargetPlot, PlayerTypes eAttackingPlayer)
{
	map<int, vector<SInterceptorCandidate> >::const_iterator itCached = gInterceptorCandidates.find(pTargetPlot->GetPlotIndex());
	if (itCached != gInterceptorCandidates.end())
		return itCached->second;

	vector<SInterceptorCandidate>& candidates = gInterceptorCandidates[pTargetPlot->GetPlotIndex()];
	TeamTypes eAttackingTeam = GET_PLAYER(eAttackingPlayer).getTeam();
	const std::vector<PlayerTypes>& vEnemies = GET_PLAYER(eAttackingPlayer).GetPlayersAtWarWith();
	for (size_t iI = 0; iI < vEnemies.size(); iI++)
	{
		CvPlayerAI& kLoopPlayer = GET_PLAYER(vEnemies[iI]);
		const vector<SAreaEffectUnitInfo>& possibleUnits = kLoopPlayer.GetAreaEffectUnits();
		for (vector<SAreaEffectUnitInfo>::const_iterator it = possibleUnits.begin(); it != possibleUnits.end(); ++it)
		{
			if (it->iInterceptRange == 0)
				continue;
			int iDistance = plotDistance(pTargetPlot->getX(), pTargetPlot->getY(), it->iX, it->iY);
			if (iDistance > it->iInterceptRange)
				continue;

			// We only know about visible interceptors.
			CvPlot* pInterceptorPlot = GC.getMap().plotUnchecked(it->iX, it->iY);
			if (!pInterceptorPlot->isVisible(eAttackingTeam))
				continue;

			CvUnit* pInterceptorUnit = kLoopPlayer.getUnit(it->iUnitID);
			if (!pInterceptorUnit || pInterceptorUnit->isDelayedDeath())
				continue;

			candidates.push_back(SInterceptorCandidate(pInterceptorUnit, iDistance));
		}
	}

	return candidates;
}

// Vox Deorum: applies VP's land interceptor jamming to the board before the strike.
bool CvTacticalPosition::isInterceptorJammed(const CvUnit* pInterceptor, PlayerTypes eAttackingPlayer) const
{
	if (pInterceptor->getDomainType() != DOMAIN_LAND)
		return false;

	const CvPlot* pInterceptorPlot = pInterceptor->plot();
	const CivsList& teammates = GET_TEAM(GET_PLAYER(eAttackingPlayer).getTeam()).getPlayers();
	const vector<SUnitStats>* lists[3];
	getTrackedUnitLists(lists);
	for (CivsList::const_iterator it = teammates.begin(); it != teammates.end(); ++it)
	{
		// Other teammates do not move during this search.
		if (*it != getPlayer())
		{
			if (pInterceptorPlot->IsJammingActive(*it))
				return true;
			continue;
		}

		const vector<SAreaEffectUnitInfo>& effects = GET_PLAYER(*it).GetAreaEffectUnits();
		for (vector<SAreaEffectUnitInfo>::const_iterator itEffect = effects.begin(); itEffect != effects.end(); ++itEffect)
		{
			if (itEffect->iJammingRange == 0)
				continue;

			int iX = itEffect->iX, iY = itEffect->iY;
			bool bTracked = false, bDead = false;
			for (int iList = 0; iList < 3 && !bTracked; ++iList)
			{
				const vector<SUnitStats>& units = *lists[iList];
				for (size_t i = 0; i < units.size(); ++i)
				{
					const SUnitStats& unit = units[i];
					if (unit.iUnitID != itEffect->iUnitID)
						continue;
					bTracked = true;
					bDead = unit.iSelfDamage >= unit.pUnit->GetCurrHitPoints();
					const CvPlot* pPlot = GC.getMap().plotByIndexUnchecked(unit.iPlotIndex);
					iX = pPlot->getX();
					iY = pPlot->getY();
					break;
				}
			}

			if (!bDead && plotDistance(pInterceptorPlot->getX(), pInterceptorPlot->getY(), iX, iY) <= itEffect->iJammingRange)
				return true;
		}
	}
	return false;
}

// Vox Deorum: the interceptor that would engage the attacker over the plot, given what the plan has done so far, or NULL.
// Uses the visible interceptors only, skips any whose base the position has taken, and ranks with the game's own rule
// (CvPlot::GetInterceptorValue) against the HP and interceptions the position has left them. The nearer one wins a tie.
CvUnit* TacticalAIHelpers::GetBestInterceptorInPosition(const CvPlot* pTargetPlot, const CvUnit* pAttacker, const CvTacticalPosition& position)
{
	if (!pTargetPlot || !pAttacker)
		return NULL;

	// Vox Deorum: only the owner and visibility of the attacker enter selection. A stealth or
	// concealed aircraft needs the individual visibility checks below, even at the same base.
	SAirInterceptorChoices::Choices* choices = NULL;
	pair<int, int> key;
	if ((&position == gAirExpansion || &position == gExpansionInterceptors.pChild) &&
		pAttacker->getInvisibleType() == NO_INVISIBLE && !pAttacker->IsHiddenByNearbyUnit())
	{
		choices = &position == gAirExpansion ? &gExpansionInterceptors.parent : &gExpansionInterceptors.afterSweep;
		key = make_pair((int)pAttacker->getOwner(), pTargetPlot->GetPlotIndex());
		SAirInterceptorChoices::Choices::const_iterator it = choices->find(key);
		if (it != choices->end())
			return it->second;
	}

	CvUnit* pBestUnit = NULL;
	int iBestValue = 0;
	int iBestDistance = INT_MAX;

	const vector<SInterceptorCandidate>& candidates = GetInterceptorCandidates(pTargetPlot, pAttacker->getOwner());
	for (size_t i = 0; i < candidates.size(); i++)
	{
		CvUnit* pInterceptorUnit = candidates[i].pUnit;
		int iUnitID = pInterceptorUnit->GetID();

		//stealth unit? no intercept
		if (!choices && pAttacker->isInvisible(GET_PLAYER(pInterceptorUnit->getOwner()).getTeam(), false, false))
			continue;

		//what the plan has done to this one
		if (position.isInterceptorBaseLost(iUnitID) || position.isInterceptorJammed(pInterceptorUnit, pAttacker->getOwner()))
			continue;

		int iValue = GetInterceptorValueInSearch(pTargetPlot, pInterceptorUnit, candidates[i].iDistance, position.GetUnitDamage(iUnitID), position.getInterceptionsUsed(iUnitID));
		if (iValue < 0)
			continue;

		if (iValue > iBestValue || (iValue == iBestValue && candidates[i].iDistance < iBestDistance))
		{
			iBestDistance = candidates[i].iDistance;
			iBestValue = iValue;
			pBestUnit = pInterceptorUnit;
		}
	}

	if (choices)
		(*choices)[key] = pBestUnit;
	return pBestUnit;
}

// Collects the sweep victims of GetUnopposedSweepVictims from an index of the planned board
static void FindSweepVictims(const CvCombatPlacement& placement, const CvUnit* pUnit, const CvPlot* pTargetPlot, const CvTacticalPosition& position,
	vector<pair<const CvUnit*, int> >& victims)
{
	const SUnitIDValueContainer noHits;
	vector<SPlacedUnit> known;
	for (int i = 0; i < RING1_PLOTS; i++)
	{
		const CvPlot* pPlot = iterateRingPlots(pTargetPlot, i);
		if (!pPlot)
			continue;

		GetKnownUnitsAt(placement, pPlot, position, noHits, pUnit->getTeam(), known);
		for (size_t j = 0; j < known.size(); j++)
		{
			const CvUnit* pVictim = known[j].pUnit;
			if (!pUnit->IsGroundSweepTarget(*pVictim, *pPlot) || position.isInterceptorBaseLost(pVictim->GetID()))
				continue;

			const int iHitPoints = pVictim->GetCurrHitPoints() - position.GetUnitDamage(pVictim->GetID());
			victims.push_back(make_pair(pVictim, min(pUnit->getGroundAttackDamage(), iHitPoints)));
		}
	}
}

// The units an air sweep over the target plot would damage in this position when no interceptor meets it, each with the HP it
// would lose: the known units the plan leaves alive on the target and its neighbors, unless it has taken their base.
// Defenders the plan has pushed away count on their new plot.
void TacticalAIHelpers::GetUnopposedSweepVictims(const CvUnit* pUnit, const CvPlot* pTargetPlot, const CvTacticalPosition& position,
	vector<pair<const CvUnit*, int> >& victims)
{
	victims.clear();
	if (!MOD_BALANCE_AIR_UNIT_CHANGES || pUnit->getGroundAttackDamage() <= 0)
		return;

	// A held position shares one index of its planned board between all its units
	if (gTactPosStorage.isHeld(position))
	{
		CvCombatPlacement& placement = gTactPosStorage.getHeldPlacement();
		if (!placement.isBound())
			placement.bind(position, gTactPosStorage.getNeighborhoodCache());
		placement.setAttacker(NULL, NULL);
		FindSweepVictims(placement, pUnit, pTargetPlot, position, victims);
	}
	else
	{
		SNeighborhoodCache cache;
		CvCombatPlacement placement;
		placement.bind(position, cache);
		FindSweepVictims(placement, pUnit, pTargetPlot, position, victims);
	}
}

// True if a unit we can see on the target plot or next to it would lose HP to the aircraft's sweep right now, should no
// interceptor meet it. Execution asks this, since the board may differ from the plan.
bool TacticalAIHelpers::HasVisibleGroundSweepTarget(const CvUnit* pUnit, const CvPlot* pTargetPlot)
{
	if (!MOD_BALANCE_AIR_UNIT_CHANGES || pUnit->getGroundAttackDamage() <= 0)
		return false;

	for (int i = 0; i < RING1_PLOTS; i++)
	{
		const CvPlot* pPlot = iterateRingPlots(pTargetPlot, i);
		if (!pPlot || !pPlot->isVisible(pUnit->getTeam()))
			continue;

		for (int j = 0; j < pPlot->getNumUnits(); j++)
		{
			const CvUnit* pLoopUnit = pPlot->getUnitByIndex(j);
			if (pLoopUnit && !pLoopUnit->isInvisible(pUnit->getTeam(), false) && pUnit->IsGroundSweepTarget(*pLoopUnit, *pPlot))
				return true;
		}
	}
	return false;
}

// Sorts the enemy plots the aircraft can sweep from the assumed base into those an interceptor covers and, on request, those
// without one where the sweep would damage somebody. Each interceptor, and each set of victims, keeps the plot nearest the
// real target, the lower plot index breaking ties.
static void CollectAirSweepPlots(const CvUnit* pUnit, const CvPlot* pBasePlot, const CvTacticalPosition& position,
	vector<pair<int, const CvUnit*> >& opposed, vector<int>* pUnopposed)
{
	//interceptor ID -> ((distance to target, plot), interceptor)
	map<int, pair<pair<int, int>, const CvUnit*> > sweepPlots;
	//sorted victim IDs -> (distance to target, plot)
	map<vector<int>, pair<int, int> > unopposedPlots;
	vector<pair<const CvUnit*, int> > victims;
	const PlotIndexContainer& enemies = position.getEnemyPlots();
	for (PlotIndexContainer::const_iterator it = enemies.begin(); it != enemies.end(); ++it)
	{
		const CvTacticalPlot* enemyPlot = position.getTactPlot(*it);
		if (!enemyPlot || !enemyPlot->isEnemy())
			continue;

		const CvPlot* pEnemyPlot = enemyPlot->getPlot();
		if (!pUnit->canAirSweepAt(pEnemyPlot->getX(), pEnemyPlot->getY(), pBasePlot))
			continue;

		const CvUnit* pInterceptor = TacticalAIHelpers::GetBestInterceptorInPosition(pEnemyPlot, pUnit, position);
		pair<int, int> value(plotDistance(*pEnemyPlot, *position.getTarget()), *it);
		if (!pInterceptor)
		{
			if (!pUnopposed)
				continue;
			TacticalAIHelpers::GetUnopposedSweepVictims(pUnit, pEnemyPlot, position, victims);
			if (victims.empty())
				continue;

			vector<int> victimIDs;
			for (size_t i = 0; i < victims.size(); i++)
				victimIDs.push_back(victims[i].first->GetID());
			std::sort(victimIDs.begin(), victimIDs.end());
			map<vector<int>, pair<int, int> >::iterator known = unopposedPlots.find(victimIDs);
			if (known == unopposedPlots.end())
				unopposedPlots[victimIDs] = value;
			else
				known->second = min(known->second, value);
			continue;
		}

		int key = pInterceptor->GetID();
		map<int, pair<pair<int, int>, const CvUnit*> >::iterator found = sweepPlots.find(key);
		if (found == sweepPlots.end() || value < found->second.first)
			sweepPlots[key] = make_pair(value, pInterceptor);
	}

	opposed.clear();
	for (map<int, pair<pair<int, int>, const CvUnit*> >::const_iterator it = sweepPlots.begin(); it != sweepPlots.end(); ++it)
		opposed.push_back(make_pair(it->second.first.second, it->second.second));
	if (!pUnopposed)
		return;
	pUnopposed->clear();
	for (map<vector<int>, pair<int, int> >::const_iterator it = unopposedPlots.begin(); it != unopposedPlots.end(); ++it)
		pUnopposed->push_back(it->second.second);
}

// Vox Deorum: one sweep for each distinct interceptor that covers an enemy plot the aircraft can sweep from the assumed base,
// over the covered plot nearest the real target, the lower plot index breaking ties. The pairs are (plot, interceptor),
// ordered by interceptor ID. The simulator's command checks and tokens use the same list.
vector<pair<int, const CvUnit*> > TacticalAIHelpers::GetAirSweepPlots(const CvUnit* pUnit, const CvPlot* pBasePlot, const CvTacticalPosition& position)
{
	vector<pair<int, const CvUnit*> > opposed;
	CollectAirSweepPlots(pUnit, pBasePlot, position, opposed, NULL);
	return opposed;
}

// The plots where the aircraft's sweep expects no interceptor and damages at least one unit we know of
vector<int> TacticalAIHelpers::GetUnopposedSweepPlots(const CvUnit* pUnit, const CvPlot* pBasePlot, const CvTacticalPosition& position)
{
	vector<pair<int, const CvUnit*> > opposed;
	vector<int> unopposed;
	CollectAirSweepPlots(pUnit, pBasePlot, position, opposed, &unopposed);
	return unopposed;
}

// Both lists of sweep plots from one pass over the enemy plots
void TacticalAIHelpers::GetAirSweepPlotLists(const CvUnit* pUnit, const CvPlot* pBasePlot, const CvTacticalPosition& position,
	vector<pair<int, const CvUnit*> >& opposed, vector<int>& unopposed)
{
	CollectAirSweepPlots(pUnit, pBasePlot, position, opposed, &unopposed);
}

// Vox Deorum: the chance in 1/10000 that an air strike lands, against the interceptor state of the position, using the same
// rule as AdjustAirAttackDamageForInterception (GetAirStrikeChance). The strike is uncertain when the chance is below 10000.
// ScoreAttackDamage weights the strike's damage by it after capping that damage at the HP the target has left.
// The city or unit that shoots back rolls its damage. The expected losses use the average roll, and the survival check also
// uses the highest one: a city dealing 29 to 38 costs 33 HP on average, but a 32 HP bomber would usually die.
int TacticalAIHelpers::GetAirStrikeChanceInPosition(const CvUnit* pAttacker, const CvPlot* pTargetPlot, const CvTacticalPosition& position,
	int& iAttackerDamage, int iExtraSelfDamage, bool* pbUnsafeAttack, const CvCity* pCity, const CvUnit* pDefender)
{
	// A missile is spent either way.
	int iMaxAttackerDamage = 0;
	if ((pCity || pDefender) && !pAttacker->isSuicide())
	{
		const int iCityRolls = 10; // the random part in CvCity::GetAirStrikeDefenseDamage
		iMaxAttackerDamage = pCity ? pCity->GetAirStrikeDefenseDamage(pAttacker, false, iCityRolls - 1) :
			pDefender->GetAirStrikeDefenseDamage(pAttacker, false, NULL, pDefender->GetAirStrikeDefenseRolls(pAttacker) - 1);
		// A strike always costs at least 1 HP when it is resolved.
		iMaxAttackerDamage = max(1, iMaxAttackerDamage);
		iAttackerDamage = max(1, (iAttackerDamage + iMaxAttackerDamage) / 2);
	}

	CvUnit* pInterceptor = GetBestInterceptorInPosition(pTargetPlot, pAttacker, position);
	int iInterceptorDamage = pInterceptor ? position.GetUnitDamage(pInterceptor->GetID()) : 0;
	const int iStrikeChance = GetAirStrikeChance(pAttacker, pInterceptor, pTargetPlot, iInterceptorDamage, iExtraSelfDamage, iAttackerDamage, pbUnsafeAttack);
	if (pbUnsafeAttack && IsAirDamageUnsafe(pAttacker, iExtraSelfDamage, iMaxAttackerDamage))
		*pbUnsafeAttack = true;
	return iStrikeChance;
}

// Vox Deorum: the damage an air sweep trades with the interceptor it engages, without randomness. Ground AA takes no damage
// and hits the sweeper with reduced interception damage; an air interceptor trades melee-style damage. The sweeper fights
// from the assumed launch plot, which differs from its real plot when a carrier is planned to move. On request it also gives
// the most the sweeper can take: the highest roll against it, with the lowest roll for its own damage, because killing the
// interceptor cuts the damage taken. The most the interceptor can take is the highest roll against it, with no such cut.
void TacticalAIHelpers::GetSimulatedAirSweepDamage(const CvUnit* pAttacker, const CvUnit* pInterceptor, const CvPlot* pAttackerPlot, const CvPlot* pTargetPlot,
	int iAttackerExtraDamage, int iInterceptorExtraDamage, int& iDamageToInterceptor, int& iDamageToAttacker, int* piMaxDamageToAttacker,
	int* piMaxDamageToInterceptor)
{
	iDamageToInterceptor = 0;
	iDamageToAttacker = 0;
	if (piMaxDamageToInterceptor)
		*piMaxDamageToInterceptor = 0;
	if (piMaxDamageToAttacker)
		*piMaxDamageToAttacker = 0;
	if (!pAttacker || !pInterceptor)
		return;

	int iAttackerHP = max(0, pAttacker->GetCurrHitPoints() - iAttackerExtraDamage);
	int iInterceptorHP = max(0, pInterceptor->GetCurrHitPoints() - iInterceptorExtraDamage);

	// Ground AA interceptor
	if (pInterceptor->getDomainType() != DOMAIN_AIR)
	{
		int iInterceptionDamage = GetInterceptionDamageInSearch(pInterceptor, pAttacker, pTargetPlot, iInterceptorExtraDamage, iAttackerExtraDamage);

		// Reduce damage for performing a sweep
		iInterceptionDamage *= 100 + /*-50*/ GD_INT_GET(AIR_SWEEP_INTERCEPTION_DAMAGE_MOD);
		iInterceptionDamage /= 100;

		iDamageToAttacker = min(max(0, iInterceptionDamage), iAttackerHP);

		if (piMaxDamageToAttacker)
		{
			ForecastRollScope highestRoll(200);
			int iMaxDamage = GetInterceptionDamageInSearch(pInterceptor, pAttacker, pTargetPlot, iInterceptorExtraDamage, iAttackerExtraDamage);
			iMaxDamage = iMaxDamage * (100 + GD_INT_GET(AIR_SWEEP_INTERCEPTION_DAMAGE_MOD)) / 100;
			*piMaxDamageToAttacker = min(max(0, iMaxDamage), iAttackerHP);
		}
		return;
	}

	// Air interceptor
	int iAttackerStrength = pAttacker->GetMaxRangedCombatStrength(pInterceptor, NULL, true, pAttackerPlot, NULL, false, false, iAttackerExtraDamage, iInterceptorExtraDamage);

	// Mod to air sweep strength
	iAttackerStrength *= (100 + pAttacker->GetAirSweepCombatModifier());
	iAttackerStrength /= 100;

	int iDefenderStrength = pInterceptor->GetMaxRangedCombatStrength(pAttacker, NULL, false, NULL, pAttackerPlot, false, false, iInterceptorExtraDamage, iAttackerExtraDamage);

	int iDefenderDamageInflicted = 0;
	int iAttackerDamageInflicted = pAttacker->getMeleeCombatDamage(iAttackerStrength, iDefenderStrength, iDefenderDamageInflicted, false, pInterceptor, iAttackerExtraDamage, iInterceptorExtraDamage);

	iDamageToInterceptor = min(max(0, iAttackerDamageInflicted), iInterceptorHP);
	iDamageToAttacker = min(max(0, iDefenderDamageInflicted), iAttackerHP);

	if (piMaxDamageToAttacker)
	{
		// Each side's damage taken, before the correction for a kill
		int iMaxDamage = 0;
		int iMinDamageToInterceptor = 0;
		{
			ForecastRollScope highestRoll(200);
			pAttacker->getMeleeCombatDamage(iAttackerStrength, iDefenderStrength, iMaxDamage, false, NULL);
		}
		{
			ForecastRollScope lowestRoll(0);
			pInterceptor->getMeleeCombatDamage(iDefenderStrength, iAttackerStrength, iMinDamageToInterceptor, false, NULL);
		}

		// The correction from getMeleeCombatDamage, when every roll kills the interceptor and none kills the sweeper
		if (iMaxDamage < iAttackerHP && iMinDamageToInterceptor > 0 && iMinDamageToInterceptor >= iInterceptorHP)
			iMaxDamage = iMaxDamage * iInterceptorHP / iMinDamageToInterceptor;
		*piMaxDamageToAttacker = min(max(0, iMaxDamage), iAttackerHP);
	}
	if (piMaxDamageToInterceptor)
	{
		ForecastRollScope highestRoll(200);
		int iMaxDamage = 0;
		pInterceptor->getMeleeCombatDamage(iDefenderStrength, iAttackerStrength, iMaxDamage, false, NULL);
		*piMaxDamageToInterceptor = min(max(0, iMaxDamage), iInterceptorHP);
	}
}

// Vox Deorum: aircraft and missiles carried by a ship that the player can see, for the bonus when sinking it
int TacticalAIHelpers::CountVisibleAircraftCargo(const CvUnit* pShip, TeamTypes eViewerTeam)
{
	int iCount = 0;
	if (!pShip || !pShip->hasCargo() || !pShip->plot())
		return iCount;

	const CvPlot* pShipPlot = pShip->plot();
	for (int i = 0; i < pShipPlot->getNumUnits(); i++)
	{
		const CvUnit* pCargo = pShipPlot->getUnitByIndex(i);
		if (pCargo && pCargo->getDomainType() == DOMAIN_AIR && pCargo->getTransportUnit() == pShip && !pCargo->isDelayedDeath() && !pCargo->isInvisible(eViewerTeam, false, false))
			iCount++;
	}
	return iCount;
}

// applies the damage of a strike to the certain record, or to the uncertain record when an interceptor may stop it.
// An uncertain strike that kills if it lands also adds to the chance that its target is already dead.
void CvTacticalPosition::applyStrikeDamage(const STacticalAssignment& strike)
{
	if (strike.bUncertain && strike.iUncertainKillChance > 0)
	{
		const CvTacticalPlot* pTargetPlot = getTactPlot(strike.iToPlotIndex);
		const CvUnit* pTarget = pTargetPlot ? pTargetPlot->getEnemyUnit() : NULL;
		if (pTarget)
			uncertainKillChance.write().ChangeValue(pTarget->GetID(), strike.iUncertainKillChance);
	}

	for (SUnitIDValueContainer::const_iterator it = strike.unitDamage.begin(); it != strike.unitDamage.end(); ++it)
	{
		if (strike.bUncertain)
			ChangeUncertainUnitDamage((*it).first, (*it).second);
		else
			ChangeUnitDamage((*it).first, (*it).second);
	}
	if (strike.iDamagedCityId != -1)
	{
		if (strike.bUncertain)
			ChangeUncertainCityDamage(strike.iDamagedCityId, strike.iCityDamage);
		else
			ChangeCityDamage(strike.iDamagedCityId, strike.iCityDamage);
	}
}

// the interceptions the plan has used up of this interceptor
int CvTacticalPosition::getInterceptionsUsed(int iUnitID) const
{
	const vector<SInterceptorState>& states = interceptorStates.read();
	vector<SInterceptorState>::const_iterator it = std::lower_bound(states.begin(), states.end(), SInterceptorState(iUnitID));
	return (it != states.end() && it->iUnitID == iUnitID) ? it->iInterceptionsUsed : 0;
}

// true if the plan has taken this interceptor's base
bool CvTacticalPosition::isInterceptorBaseLost(int iUnitID) const
{
	const vector<SInterceptorState>& states = interceptorStates.read();
	vector<SInterceptorState>::const_iterator it = std::lower_bound(states.begin(), states.end(), SInterceptorState(iUnitID));
	return it != states.end() && it->iUnitID == iUnitID && it->bBaseLost;
}

// finds the entry for an interceptor in the sorted list, adding a fresh one if the plan has not touched it yet
static SInterceptorState& GetOrAddInterceptorState(vector<SInterceptorState>& states, int iUnitID)
{
	SInterceptorState key(iUnitID);
	vector<SInterceptorState>::iterator it = std::lower_bound(states.begin(), states.end(), key);
	if (it == states.end() || it->iUnitID != iUnitID)
		it = states.insert(it, key);
	return *it;
}

// adds to the interceptions the plan has used up of this interceptor
void CvTacticalPosition::changeInterceptionsUsed(int iUnitID, int iChange)
{
	GetOrAddInterceptorState(interceptorStates.write(), iUnitID).iInterceptionsUsed += (short)iChange;
}

// records that the plan has taken this interceptor's base
void CvTacticalPosition::markInterceptorBaseLost(int iUnitID)
{
	GetOrAddInterceptorState(interceptorStates.write(), iUnitID).bBaseLost = true;
}

// an air sweep or an air strike uses up one interception of the interceptor the game would pick, whether or not the
// interception succeeds (CvUnitCombat spends it either way). Any damage goes through the assignment's damage record.
// An assignment does not carry its interceptor, so it is picked again here. The pick matches the scored one, because the
// state is the one the row was scored against: a combo move only pairs such a row with a later stand-down, finish or
// blocked row (makeNextAssignments), and none of those touch the interceptor state. Call it before the row's damage is
// applied, since the game picks the interceptor before the attack resolves. Returns whether there was one, which tells an
// opposed sweep from an unopposed one.
bool CvTacticalPosition::applyAirInterception(const STacticalAssignment& row)
{
	bool bAirStrike = row.eMoveType == MS_AIR && (row.eAssignmentType == A_RANGEATTACK || row.eAssignmentType == A_RANGEKILL);
	if (row.eAssignmentType != A_AIRSWEEP && !bAirStrike)
		return false;

	CvUnit* pAttacker = GET_PLAYER(ePlayer).getUnit(row.iUnitID);
	const CvPlot* pTarget = GC.getMap().plotByIndexUnchecked(row.iToPlotIndex);
	if (!pAttacker || !pTarget)
		return false;

	CvUnit* pInterceptor = TacticalAIHelpers::GetBestInterceptorInPosition(pTarget, pAttacker, *this);
	if (pInterceptor)
		changeInterceptionsUsed(pInterceptor->GetID(), 1);
	return pInterceptor != NULL;
}

// true for a unit without an aircraft group or missing from the available units, and for the lowest-ID member of its
// group that is still available
bool CvTacticalPosition::isAirGroupLeader(int iUnitID) const
{
	const vector<SUnitStats>& units = availableUnits.read();
	const SUnitStats* pStats = NULL;
	for (size_t i = 0; i < units.size(); i++)
		if (units[i].iUnitID == iUnitID)
		{
			pStats = &units[i];
			break;
		}

	if (!pStats || pStats->iAirGroup < 0)
		return true;

	for (size_t i = 0; i < units.size(); i++)
		if (units[i].iAirGroup == pStats->iAirGroup && units[i].iUnitID < iUnitID)
			return false;

	return true;
}

// removes a fired missile or a predicted-dead aircraft, which get no later strike, sweep or finish row
void CvTacticalPosition::removeSpentAircraft(int iUnitID)
{
	vector<SUnitStats>& availableUnits_w = availableUnits.write();
	vector<SUnitStats>::iterator it = find_if(availableUnits_w.begin(), availableUnits_w.end(), PrMatchingUnit(iUnitID));
	if (it != availableUnits_w.end())
		availableUnits_w.erase(it);
}

// a ship that is predicted to die takes the aircraft it carries with it
void CvTacticalPosition::removeCargoOfCarrier(int iCarrierID)
{
	moveCargoWithCarrier(iCarrierID, -1);
}

// Vox Deorum: counts the tracked aircraft aboard each carrier in one pass over the unit lists
void CvTacticalPosition::getTrackedCargoCounts(map<int, int>& out) const
{
	out.clear();
	const vector<SUnitStats>* lists[3];
	getTrackedUnitLists(lists);
	for (int iList = 0; iList < 3; iList++)
		for (size_t i = 0; i < lists[iList]->size(); i++)
			if ((*lists[iList])[i].eMoveStrategy == MS_AIR)
				out[(*lists[iList])[i].iCarrierID]++;
}

// Vox Deorum: the aircraft aboard a ship in this position: the ones the search tracks, which drop out when the plan spends them. Unless
// bTrackedOnly, also the ones it never tracked (already acted, dropped by the cap, or not recruited), which
// recordCarrierCargo counts once at the root. A snapshot keeps the tracked counts across carriers.
int CvTacticalPosition::countCargoAircraft(int iCarrierID, bool bTrackedOnly, SCargoCountSnapshot* pSnapshot) const
{
	int iCount = 0;
	// Vox Deorum: a provided snapshot scans the unit lists once, then every carrier lookup reads the counts
	if (pSnapshot)
	{
		if (!pSnapshot->bBuilt)
		{
			getTrackedCargoCounts(pSnapshot->trackedCounts);
			pSnapshot->bBuilt = true;
		}

		map<int, int>::const_iterator itTracked = pSnapshot->trackedCounts.find(iCarrierID);
		if (itTracked != pSnapshot->trackedCounts.end())
			iCount = itTracked->second;
	}
	else
	{
		const vector<SUnitStats>* lists[3];
		getTrackedUnitLists(lists);
		for (int iList = 0; iList < 3; iList++)
			for (size_t i = 0; i < lists[iList]->size(); i++)
				if ((*lists[iList])[i].eMoveStrategy == MS_AIR && (*lists[iList])[i].iCarrierID == iCarrierID)
					iCount++;
	}

	if (!bTrackedOnly)
	{
		map<int, int>::const_iterator itUntracked = gUntrackedCargo.find(iCarrierID);
		if (itUntracked != gUntrackedCargo.end())
			iCount += itUntracked->second;
	}

	return iCount;
}

// called on the root once the cap has run: for every ship in the search, the aircraft aboard that the search does not track
void CvTacticalPosition::recordCarrierCargo() const
{
	gUntrackedCargo.clear();
	TeamTypes eTeam = GET_PLAYER(ePlayer).getTeam();
	const vector<SUnitStats>* lists[3];
	getTrackedUnitLists(lists);
	for (int iList = 0; iList < 3; iList++)
	{
		for (size_t i = 0; i < lists[iList]->size(); i++)
		{
			const SUnitStats& unit = (*lists[iList])[i];
			if (!unit.pUnit || unit.pUnit->getDomainType() != DOMAIN_SEA)
				continue;

			int iUntracked = TacticalAIHelpers::CountVisibleAircraftCargo(unit.pUnit, eTeam) - countCargoAircraft(unit.iUnitID, true);
			if (iUntracked > 0)
				gUntrackedCargo[unit.iUnitID] = iUntracked;
		}
	}
}

// A carrier takes held aircraft with it too. A lost carrier has no destination.
void CvTacticalPosition::moveCargoWithCarrier(int iCarrierID, int iToPlotIndex)
{
	SCoWField<vector<SUnitStats> >* lists[] = { &availableUnits, &notQuiteFinishedUnits };
	for (size_t j = 0; j < 2; ++j)
		for (size_t i = lists[j]->read().size(); i-- > 0; )
		{
			const SUnitStats& unit = lists[j]->read()[i];
			if (unit.eMoveStrategy != MS_AIR || unit.iCarrierID != iCarrierID)
				continue;
			vector<SUnitStats>& units = lists[j]->write();
			if (iToPlotIndex < 0)
				units.erase(units.begin() + i);
			else
				units[i].iPlotIndex = iToPlotIndex;
		}
}

// the visible enemy aircraft in a captured city, or carried by a ship the plan sank, have lost their base and no longer intercept
void CvTacticalPosition::markAircraftBasesLost(const CvPlot* pPlot, const CvUnit* pKilledShip)
{
	const CvPlot* pBasePlot = pKilledShip ? pKilledShip->plot() : pPlot;
	if (!pBasePlot)
		return;

	TeamTypes eTeam = GET_PLAYER(ePlayer).getTeam();
	for (int i = 0; i < pBasePlot->getNumUnits(); i++)
	{
		const CvUnit* pAircraft = pBasePlot->getUnitByIndex(i);
		if (!pAircraft || pAircraft->getDomainType() != DOMAIN_AIR || pAircraft->isDelayedDeath() || !CvDangerPlots::IsAircraftDetected(pAircraft, eTeam))
			continue;
		if (!GET_PLAYER(ePlayer).IsAtWarWith(pAircraft->getOwner()))
			continue;
		if (pKilledShip && pAircraft->getTransportUnit() != pKilledShip)
			continue;

		markInterceptorBaseLost(pAircraft->GetID());
	}
}

// a kill on the plot, ranged or melee, called before the enemy leaves the plot: a captured city loses its aircraft,
// and a sunk ship takes its cargo down with it, also in a city that holds
void CvTacticalPosition::markBasesLostForKill(int iPlotIndex, bool bCityCaptured)
{
	const CvPlot* pPlot = GC.getMap().plotByIndexUnchecked(iPlotIndex);
	if (bCityCaptured && pPlot->isCity())
	{
		markAircraftBasesLost(pPlot, NULL);
		return;
	}

	const CvTacticalPlot* pTactPlot = getTactPlot(iPlotIndex);
	const CvUnit* pKilledUnit = pTactPlot ? pTactPlot->getEnemyUnit() : NULL;
	if (pKilledUnit && pKilledUnit->getDomainType() == DOMAIN_SEA)
		markAircraftBasesLost(NULL, pKilledUnit);
}

// the number of nonzero rows in a damage record, counted up to two, and the first of them
static int CountNonzeroDamageRows(const SUnitIDValueContainer& record, SUnitIDValueContainer::value_type& first)
{
	int iCount = 0;
	for (SUnitIDValueContainer::const_iterator it = record.begin(); it != record.end() && iCount < 2; ++it)
	{
		if ((*it).second == 0)
			continue;
		if (iCount == 0)
			first = *it;
		++iCount;
	}
	return iCount;
}

// the nonzero rows of a damage record, sorted
static void GetSortedNonzeroDamageRows(const SUnitIDValueContainer& record, vector<pair<int, int> >& rows)
{
	for (SUnitIDValueContainer::const_iterator it = record.begin(); it != record.end(); ++it)
		if ((*it).second != 0)
			rows.push_back(*it);
	std::sort(rows.begin(), rows.end());
}

// true if two damage records hold the same nonzero rows: empty and single-row records compare directly, and
// records with two or more rows compare as a sorted multiset
static bool DamageRecordsEqual(const SUnitIDValueContainer& lhs, const SUnitIDValueContainer& rhs)
{
	SUnitIDValueContainer::value_type lhsFirst(0, 0);
	SUnitIDValueContainer::value_type rhsFirst(0, 0);
	int iCount = CountNonzeroDamageRows(lhs, lhsFirst);
	if (iCount != CountNonzeroDamageRows(rhs, rhsFirst))
		return false;
	if (iCount == 0)
		return true;
	if (iCount == 1)
		return lhsFirst == rhsFirst;

	vector<pair<int, int> > lhsRows;
	vector<pair<int, int> > rhsRows;
	GetSortedNonzeroDamageRows(lhs, lhsRows);
	GetSortedNonzeroDamageRows(rhs, rhsRows);
	return lhsRows == rhsRows;
}

// two positions with matching assignments are only equivalent if the sweeps left the same interceptors, and the same damage, behind
bool CvTacticalPosition::airStateEquals(const CvTacticalPosition& other) const
{
	if (!(interceptorStates.read() == other.interceptorStates.read()))
		return false;

	return DamageRecordsEqual(unitDamageDealt.read(), other.unitDamageDealt.read())
		&& DamageRecordsEqual(uncertainDamage.read(), other.uncertainDamage.read())
		&& DamageRecordsEqual(uncertainKillChance.read(), other.uncertainKillChance.read());
}

// Vox Deorum: what an aircraft has left after a strike or sweep from its base. Attacks end the turn for aircraft that cannot
// move after attacking, unless they have another attack, and each attack costs a move.
static int GetAirRemainingMovesAfterAttack(const SUnitStats& unit)
{
	if (AttackEndsTurn(unit.pUnit, unit.iAttacksLeft))
		return 0;

	if (unit.pUnit->IsFreeAttackMoves())
		return unit.iMovesLeft;

	return unit.iMovesLeft - min(unit.iMovesLeft, (int)GD_INT_GET(MOVE_DENOMINATOR));
}

// Project aircraft healing at the starting base. canHeal() rejects an undamaged live
// unit, so also handle a plane wounded for the first time in this position.
static int GetAirHealing(const CvUnit* pUnit, int iDamage, bool bAttacked)
{
	if (iDamage <= 0 || iDamage >= pUnit->GetMaxHitPoints())
		return 0;

	const CvPlot* pBase = pUnit->plot();
	if (pUnit->getDamage() > 0 ? !pUnit->canHeal(pBase) :
		pUnit->IsCannotHeal(true) || pUnit->isBarbarian() || (pBase->isCity() && pBase->getPlotCity()->IsBlockadedWaterAndLand()))
		return 0;

	int iHeal = pUnit->GetFlatHealRate() + pUnit->GetTerrainHeal(pBase->getTerrainType()) +
		GET_PLAYER(pUnit->getOwner()).GetAreaEffectModifier(AE_PASSIVE_HEAL, DOMAIN_AIR, pBase);
	if (pUnit->isAlwaysHeal() || (!bAttacked && !pUnit->hasMoved() && !pUnit->getMadeInterceptionCount() && !pUnit->getNumAttacksMadeThisTurn()))
		iHeal += max(0, pUnit->healRate(pBase));
	return min(iDamage, iHeal);
}

// A strike or sweep leaves its group even if it spends no attack. Only the first one costs healing.
static int GetAirHealingCost(const SUnitStats& unit)
{
	const CvUnit* pUnit = unit.pUnit;
	if (unit.iAirGroup < 0 || pUnit->hasMoved() || pUnit->getMadeInterceptionCount() ||
		pUnit->getNumAttacksMadeThisTurn() || pUnit->isAlwaysHeal())
		return 0;

	const int iDamage = pUnit->getDamage() + unit.iSelfDamage;
	return GetAirHealing(pUnit, iDamage, false) - GetAirHealing(pUnit, iDamage, true);
}

// Total damage at the start of the enemy turn. The safety check and the patrol score use the same HP.
int TacticalAIHelpers::GetPatrolDamage(const CvUnit* pUnit, const CvTacticalPosition* pPosition)
{
	const SUnitStats* pStats = pPosition ? pPosition->GetUnitStats(pUnit->GetID()) : NULL;
	const int iDamage = pUnit->getDamage() + (pStats ? pStats->iSelfDamage : 0);
	return iDamage - GetAirHealing(pUnit, iDamage, pStats && pStats->iAirGroup < 0);
}

// Forecasts here belong to one board. Adding another patrol changes which interceptor
// answers a sweep and which strikes are left, but never the damage of a given exchange.
struct SPatrolBoard
{
	struct Defender
	{
		const CvUnit* unit;
		const CvPlot* base;
		int extraDamage;
		int priority;
		bool active;

		// Try the strongest fighter first. Ties between responders over a tile also use distance.
		bool operator<(const Defender& other) const
		{
			return priority != other.priority ? priority > other.priority : unit->GetID() < other.unit->GetID();
		}
	};

	struct Target
	{
		const CvPlot* plot;
		int damage;
		int retaliation;
	};

	struct Exchange
	{
		double strike;
		int distance;
		int gain;
		int cost;
		bool lethal;
	};

	struct Aircraft
	{
		const CvUnit* unit;
		double flight;
		int bestStrike;
		vector<Exchange> exchanges;
		// Tiles with the same order of responders only need the lowest plot index.
		map<vector<int>, int> sweepTiles;
	};

	struct Sortie
	{
		int aircraft;
		int responder;
		int gain;
		double sweep;
		int id;
		// Sweepers with the most to gain go first. Break ties by ID, then sortie order.
		bool operator<(const Sortie& other) const { return gain != other.gain ? gain > other.gain : id < other.id; }
	};

	vector<Defender> defenders;
	vector<Aircraft> aircraft;
	typedef map<int, vector<SPlacedUnit> > Targets;

	// Use planned bases for all cargo, including patrols the search does not control.
	void collect(PlayerTypes ePlayer, const CvTacticalPosition* position, const vector<int>& candidates, Targets& targets)
	{
		const SUnitIDValueContainer empty;
		const SUnitIDValueContainer& damage = position ? position->GetUnitDamageDealt() : empty;
		int iter;
		for (const CvCity* city = GET_PLAYER(ePlayer).firstCity(&iter); city; city = GET_PLAYER(ePlayer).nextCity(&iter))
			targets[city->plot()->GetPlotIndex()];

		for (const CvUnit* unit = GET_PLAYER(ePlayer).firstUnit(&iter); unit; unit = GET_PLAYER(ePlayer).nextUnit(&iter))
		{
			if (unit->isDelayedDeath() || !unit->plot())
				continue;
			const bool air = unit->getDomainType() == DOMAIN_AIR;
			const bool candidate = air && std::find(candidates.begin(), candidates.end(), unit->GetID()) != candidates.end();
			if (air && !candidate && !unit->canIntercept())
				continue;

			const SUnitStats* stats = position ? position->GetUnitStats(unit->GetID()) : NULL;
			const CvPlot* plot = stats ? GC.getMap().plotByIndexUnchecked(stats->iPlotIndex) : unit->plot();
			int extra = stats ? stats->iSelfDamage : 0;
			if (air)
			{
				const CvUnit* ship = unit->getTransportUnit();
				const SUnitStats* carrier = position && ship ? position->GetUnitStats(ship->GetID()) : NULL;
				if (ship && (ship->isDelayedDeath() || (carrier && carrier->iSelfDamage >= ship->GetCurrHitPoints())))
					continue;
				if (carrier)
					plot = GC.getMap().plotByIndexUnchecked(carrier->iPlotIndex);
				extra = TacticalAIHelpers::GetPatrolDamage(unit, position) - unit->getDamage();
			}
			if (extra >= unit->GetCurrHitPoints())
				continue;

			if (!air && !unit->isCargo())
			{
				SPlacedUnit placed(unit, plot, stats ? stats->iMovesLeft : unit->getMoves(),
					plot == unit->plot() ? unit->isEmbarked() : plot->needsEmbarkation(unit));
				placed.iExtraDamage = extra;
				targets[plot->GetPlotIndex()].push_back(placed);
			}
			if (unit->GetAirInterceptRange() <= 0 || unit->GetNumInterceptions() <= 0 ||
				(candidate ? !unit->canAirPatrol(plot) : !unit->GetInterceptChanceAt(*plot, damage, extra)))
				continue;
			Defender defender = {unit, plot, extra, unit->GetAirInterceptionValue(extra), !candidate || unit->canIntercept()};
			defenders.push_back(defender);
		}
		std::sort(defenders.begin(), defenders.end());
	}

	// Price one strike on the city or the defender the attack would actually hit. A missile
	// targets a unit even in a city and never earns extra damage for destroying the missile.
	static Target strike(const CvUnit* enemy, int extra, const CvPlot* plot, const vector<SPlacedUnit>& occupants)
	{
		Target result = {plot, 0, 0};
		int shared = 0;
		const CvCity* city = plot->getPlotCity();
		if (city && enemy->AI_getUnitAIType() != UNITAI_MISSILE_AIR)
		{
			const CvUnit* garrison = NULL;
			int hp = 0;
			for (size_t j = 0; j < occupants.size(); ++j)
			{
				const CvUnit* unit = occupants[j].pUnit;
				if (unit->getDomainType() == DOMAIN_LAND && unit->CanGarrison())
				{
					garrison = unit;
					hp = unit->GetCurrHitPoints() - occupants[j].iExtraDamage;
					break;
				}
			}
			const int dealt = enemy->GetAirCombatDamage(NULL, city, garrison ? garrison->GetMaxHitPoints() : 0,
				shared, false, extra, 0, plot, enemy->plot(), false, true, garrison);
			result.damage = min(dealt, max(0, city->GetMaxHitPoints() - city->getDamage() - 1)) + min(hp, shared);
			result.retaliation = (city->GetAirStrikeDefenseDamage(enemy, false) + city->GetAirStrikeDefenseDamage(enemy, false, 9)) / 2;
		}
		else
		{
			vector<SPlacedUnit> eligible;
			for (size_t i = 0; i < occupants.size(); ++i)
				if (!occupants[i].pUnit->isInvisible(enemy->getTeam(), false))
					eligible.push_back(occupants[i]);
			if (eligible.empty())
				return result;
			const CvUnit* unit = plot->getBestDefender(NO_PLAYER, NO_PLAYER, enemy, false, false, false, true, NULL, &eligible);
			if (!unit)
				return result;
			int self = 0;
			for (size_t i = 0; i < eligible.size(); ++i)
				if (eligible[i].pUnit == unit)
					self = eligible[i].iExtraDamage;
			result.damage = min(unit->GetCurrHitPoints() - self,
				enemy->GetAirCombatDamage(unit, NULL, 0, shared, false, extra, self, plot));
			result.retaliation = (unit->GetAirStrikeDefenseDamage(enemy, false, plot) +
				unit->GetAirStrikeDefenseDamage(enemy, false, plot, unit->GetAirStrikeDefenseRolls(enemy) - 1)) / 2;
		}
		result.retaliation = min(enemy->GetCurrHitPoints() - extra, max(1, result.retaliation));
		return result;
	}

	// A strike that is intercepted does not reach the target and gets no retaliation from it.
	static void priceStrike(const CvUnit* enemy, int extra, const vector<Target>& strikes, const Defender& defender, Exchange& exchange)
	{
		const Target* covered = NULL;
		int uncovered = 0;
		for (size_t i = 0; i < strikes.size(); ++i)
		{
			const int distance = plotDistance(*strikes[i].plot, *defender.base);
			if (distance > defender.unit->GetAirInterceptRange())
				uncovered = max(uncovered, strikes[i].damage);
			else if (!covered || strikes[i].damage > covered->damage)
			{
				covered = &strikes[i];
				exchange.distance = distance;
			}
		}
		if (!covered)
			return;
		const int hit = min(enemy->GetCurrHitPoints() - extra,
			defender.unit->GetInterceptionDamage(enemy, false, covered->plot, defender.extraDamage, extra));
		if (hit <= 0)
			return;
		const double share = double(covered->damage) / (covered->damage + uncovered);
		const int added = enemy->isSuicide() ? 0 : hit - covered->retaliation;
		const int exchangeWeight = 5;
		exchange.strike = share * (GetAirInterceptionChance(defender.unit, enemy, defender.extraDamage) / 10000.0) *
			(covered->damage + exchangeWeight * added);
	}

	// Cache all possible responses in game order. Ground AA can shield a fighter from
	// a sweep, but a sweep against ground AA itself has no positive gain.
	void priceSweeps(Aircraft& plane, int extra)
	{
		const CvUnit* enemy = plane.unit;
		if (!enemy->IsAirSweepCapable())
			return;

		const int radius = enemy->GetRange();
		const CvPlot* origin = enemy->plot();
		const PlayerTypes player = defenders.front().unit->getOwner();
		for (int dx = -radius; dx <= radius; ++dx)
			for (int dy = -radius; dy <= radius; ++dy)
			{
				const CvPlot* tile = plotXYWithRangeCheck(origin->getX(), origin->getY(), dx, dy, radius);
				if (!tile || (tile->isOwned() && !GET_PLAYER(player).IsAtWarWith(tile->getOwner()) && !tile->IsFriendlyTerritory(player)))
					continue;
				vector<int> order;
				for (int i = 0; i < (int)defenders.size(); ++i)
				{
					const int distance = plotDistance(*tile, *defenders[i].base);
					if (distance > defenders[i].unit->GetAirInterceptRange())
						continue;
					vector<int>::iterator at = order.end();
					while (at != order.begin() && defenders[*(at - 1)].priority == defenders[i].priority &&
						plotDistance(*tile, *defenders[*(at - 1)].base) > distance)
						--at;
					order.insert(at, i);
				}
				if (order.empty())
					continue;
				const int index = tile->GetPlotIndex();
				pair<map<vector<int>, int>::iterator, bool> inserted = plane.sweepTiles.insert(make_pair(order, index));
				if (!inserted.second)
					inserted.first->second = min(inserted.first->second, index);
			}

		for (size_t i = 0; i < defenders.size(); ++i)
		{
			const Defender& defender = defenders[i];
			if (defender.unit->getDomainType() != DOMAIN_AIR ||
				plotDistance(*origin, *defender.base) > radius + defender.unit->GetAirInterceptRange())
				continue;
			int loss = 0, dealt = 0, maxLoss = 0;
			TacticalAIHelpers::GetSimulatedAirSweepDamage(enemy, defender.unit, origin, defender.base, extra,
				defender.extraDamage, loss, dealt, NULL, &maxLoss);
			Exchange& exchange = plane.exchanges[i];
			exchange.gain = max(0, loss - dealt);
			// Lost HP counts the same as HP a patrol protects. Losing the fighter costs 10 points per HP,
			// whenever the highest roll could kill it.
			exchange.lethal = maxLoss >= defender.unit->GetCurrHitPoints() - defender.extraDamage;
			exchange.cost = exchange.lethal ? 10 * (defender.unit->GetMaxHitPoints() - dealt) : loss - dealt;
		}
	}

	// Assume a fresh attack budget next turn.
	void forecast(const CvUnit* enemy, const CvTacticalPosition* position, const Targets& targets)
	{
		if ((position && position->isInterceptorBaseLost(enemy->GetID())) || enemy->isDelayedDeath() ||
			!enemy->IsCanAttackRanged() || enemy->getNumAttacks() <= 0)
			return;
		const int extra = position ? position->GetUnitDamage(enemy->GetID()) : 0;
		const int hp = enemy->GetCurrHitPoints() - extra;
		if (hp <= 0)
			return;

		aircraft.push_back(Aircraft());
		Aircraft& plane = aircraft.back();
		plane.unit = enemy;
		// Estimates from recorded AI games, where bombers with a target in reach struck 46% of the time and fighters
		// 12%. Fighters get more because they also sweep. Wounded bombers flew no less often. Missiles were not
		// measured, so they still go by HP.
		const double bomberFlightChance = 0.5;
		const double fighterFlightChance = 0.35;
		const double health = double(hp) / enemy->GetMaxHitPoints();
		plane.flight = enemy->isSuicide() ? health * health :
			enemy->IsAirSweepCapable() ? fighterFlightChance : bomberFlightChance;
		plane.bestStrike = 0;
		vector<Target> strikes;
		for (Targets::const_iterator it = targets.begin(); it != targets.end(); ++it)
		{
			const CvPlot* plot = GC.getMap().plotByIndexUnchecked(it->first);
			if (plot == enemy->plot() || !enemy->canEverRangeStrikeAt(plot->getX(), plot->getY(), enemy->plot(), true))
				continue;
			const Target target = strike(enemy, extra, plot, it->second);
			if (target.damage > 0)
			{
				plane.bestStrike = max(plane.bestStrike, target.damage);
				strikes.push_back(target);
			}
		}
		plane.exchanges.resize(defenders.size(), Exchange());
		for (size_t i = 0; i < defenders.size(); ++i)
			priceStrike(enemy, extra, strikes, defenders[i], plane.exchanges[i]);
		priceSweeps(plane, extra);
	}

	// One choice per sortie: sweep the most profitable active defender, strike, or stay home.
	void chooseSorties(vector<Sortie>& sorties) const
	{
		for (int a = 0; a < (int)aircraft.size(); ++a)
		{
			const Aircraft& plane = aircraft[a];
			Sortie sortie = {a, -1, 0, 0.0, plane.unit->GetID()};
			int bestTile = INT_MAX;
			for (map<vector<int>, int>::const_iterator it = plane.sweepTiles.begin(); it != plane.sweepTiles.end(); ++it)
			{
				for (size_t j = 0; j < it->first.size(); ++j)
				{
					const int i = it->first[j];
					if (!defenders[i].active)
						continue;
					const int gain = plane.exchanges[i].gain;
					if (gain > 0 && (gain > sortie.gain || (gain == sortie.gain && it->second < bestTile)))
					{
						sortie.responder = i;
						sortie.gain = gain;
						sortie.sweep = plane.flight * gain / (gain + plane.bestStrike);
						bestTile = it->second;
					}
					break;
				}
			}
			sorties.insert(sorties.end(), plane.unit->getNumAttacks(), sortie);
		}
		std::stable_sort(sorties.begin(), sorties.end());
	}

	// slots[k] is the probability of exactly k remaining interceptions. Process counts
	// from low to high so the probability just moved cannot answer the same sweep twice.
	double answerSweeps(int i, const vector<Sortie>& sorties, int omit, vector<double>& slots) const
	{
		slots.assign(defenders[i].unit->GetNumInterceptions() + 1, 0.0);
		slots.back() = 1.0;
		double cost = 0;
		for (int s = 0; s < (int)sorties.size(); ++s)
		{
			const Sortie& sortie = sorties[s];
			if (s == omit || sortie.responder != i)
				continue;
			const Exchange& exchange = aircraft[sortie.aircraft].exchanges[i];
			for (size_t k = 1; k < slots.size(); ++k)
			{
				const double used = slots[k] * sortie.sweep;
				cost += used * exchange.cost;
				slots[k] -= used;
				slots[exchange.lethal ? 0 : k - 1] += used;
			}
		}
		return cost;
	}

	// An interceptor claims a sortie once, even when the interception can fail. At equal
	// priority, the closer responder has first choice over each strike.
	double score() const
	{
		vector<Sortie> sorties;
		chooseSorties(sorties);
		vector<bool> taken(sorties.size(), false);
		double total = 0;
		for (int first = 0, end; first < (int)defenders.size(); first = end)
		{
			end = first + 1;
			while (end < (int)defenders.size() && defenders[end].priority == defenders[first].priority)
				++end;

			vector<vector<double> > slots(end - first);
			vector<int> assigned(end - first, 0);
			for (int i = first; i < end; ++i)
				if (defenders[i].active)
					total -= answerSweeps(i, sorties, -1, slots[i - first]);

			for (;;)
			{
				int best = -1, responder = -1;
				double value = 0;
				for (int s = 0; s < (int)sorties.size(); ++s)
				{
					if (taken[s])
						continue;
					const Sortie& sortie = sorties[s];
					const Aircraft& plane = aircraft[sortie.aircraft];
					const double strike = plane.flight - sortie.sweep;
					if (strike <= 0)
						continue;
					int nearest = INT_MAX;
					int chosen = -1;
					double credit = 0;
					for (int i = first; i < end; ++i)
					{
						const Exchange& exchange = plane.exchanges[i];
						const int k = assigned[i - first] + 1;
						if (!defenders[i].active || exchange.strike == 0 || exchange.distance >= nearest ||
							k > defenders[i].unit->GetNumInterceptions())
							continue;
						// Conditional on this sortie striking, it cannot have swept us.
						vector<double> conditional;
						if (sortie.responder == i)
							answerSweeps(i, sorties, s, conditional);
						const vector<double>& left = conditional.empty() ? slots[i - first] : conditional;
						double available = 0;
						for (size_t j = k; j < left.size(); ++j)
							available += left[j];
						if (available <= 0)
							continue;
						nearest = exchange.distance;
						chosen = i;
						credit = available * strike * exchange.strike;
					}
					if (chosen >= 0 && (best < 0 || credit > value))
					{
						best = s;
						responder = chosen;
						value = credit;
					}
				}
				if (best < 0)
					break;
				taken[best] = true;
				++assigned[responder - first];
				total += value;
			}
		}
		return total;
	}
};

// Compare each candidate against all previously accepted ones and existing cover.
// A rejected candidate never consumes an enemy sortie or a slot in a later trial.
int TacticalAIHelpers::ScoreAirPatrols(PlayerTypes ePlayer, const CvTacticalPosition* pPosition,
	const vector<int>& candidates, vector<int>& selected, map<int, double>* pCredits)
{
	selected.clear();
	if (pCredits)
		pCredits->clear();
	if (candidates.empty() || !MOD_VOX_TACTICAL_AIR_SEARCH)
		return 0;
	const vector<const CvUnit*> enemies = GET_PLAYER(ePlayer).GetDangerPlots()->GetKnownAircraft();
	if (enemies.empty())
		return 0;

	SPatrolBoard board;
	SPatrolBoard::Targets targets;
	board.collect(ePlayer, pPosition, candidates, targets);
	if (board.defenders.empty())
		return 0;
	ForecastRollScope average(100);
	for (size_t i = 0; i < enemies.size(); ++i)
		board.forecast(enemies[i], pPosition, targets);

	const double baseline = board.score();
	double previous = baseline;
	for (size_t i = 0; i < board.defenders.size(); ++i)
	{
		SPatrolBoard::Defender& defender = board.defenders[i];
		if (defender.active)
			continue;
		defender.active = true;
		const double value = board.score();
		if (value <= previous)
		{
			defender.active = false;
			continue;
		}

		const int id = defender.unit->GetID();
		selected.push_back(id);
		if (pCredits)
			(*pCredits)[id] = value - previous;
		previous = value;
	}
	return int(previous - baseline + 0.5);
}

// Compute one joint allocation after trimming. Index the credits by remaining group
// size, so spending a fighter first gives up the last interchangeable fighter's share.
void TacticalAIHelpers::InitAirPatrolEstimates(const CvTacticalPosition& position)
{
	gPatrolHoldBonuses.clear();
	const vector<SUnitStats>& available = position.getAvailableUnits();
	vector<int> candidates, selected;
	for (size_t i = 0; i < available.size(); ++i)
		if (available[i].iAirGroup >= 0 && available[i].iMovesLeft > 0 && available[i].pUnit->canAirPatrol(NULL))
			candidates.push_back(available[i].iUnitID);

	map<int, double> credits;
	gStartingAirPatrolValue = ScoreAirPatrols(position.getPlayer(), &position, candidates, selected, &credits);
	std::sort(candidates.begin(), candidates.end());
	for (size_t i = 0; i < candidates.size(); ++i)
	{
		const SUnitStats* stats = position.getAvailableUnitStats(candidates[i]);
		gPatrolHoldBonuses[stats->iAirGroup].push_back(int(credits[candidates[i]] + 0.5));
	}
}

// Remove the value of standing patrols from both sides of the no-progress comparison.
int TacticalAIHelpers::GetStartingAirPatrolValue()
{
	return gStartingAirPatrolValue;
}

// Return a rank estimate only. The actual hold scores zero until the board is final.
static int GetPatrolHoldBonus(int iGroup, int nRemaining)
{
	map<int, vector<int> >::const_iterator it = gPatrolHoldBonuses.find(iGroup);
	if (it == gPatrolHoldBonuses.end() || nRemaining <= 0 || nRemaining > (int)it->second.size())
		return 0;
	return it->second[nRemaining - 1];
}

// Vox Deorum: an aircraft strike from its base, scored into the given row. ScoreAttackDamage weights the damage once by the
// chance the strike lands past the interceptors the position has left. A strike an interceptor may stop stays A_RANGEATTACK,
// even when it would kill, and scores its expected damage only. Not static, so the VDRL policy readers can call it through
// CvTacticalSearchShared.h.
void ScorePlotForAirStrike(const SUnitStats& unit, const CvTacticalPlot* assumedUnitPlot, const CvTacticalPlot* enemyPlot, const CvTacticalPosition& assumedPosition, STacticalAssignment& result)
{
	result.init(unit.iPlotIndex, enemyPlot->getPlotIndex(), unit.iUnitID, unit.iMovesLeft, unit.eMoveStrategy, A_RANGEATTACK, GetPrevPlotScore(unit.iUnitID, assumedPosition));

	// missiles need a unit to hit, a city without a garrison is not a target
	if (unit.pUnit->AI_getUnitAIType() == UNITAI_MISSILE_AIR && !enemyPlot->getEnemyUnit())
		return;

	ScoreAttackDamage(enemyPlot, unit.pUnit, assumedUnitPlot, assumedPosition, gTactPosStorage.getAttackCache(), &result, unit.iSelfDamage);
	if (!result.IsAcceptable())
		return;

	result.iRemainingMoves = GetAirRemainingMovesAfterAttack(unit);

	//a slight boost for attacking the "real" target
	if (enemyPlot->getPlotIndex() == assumedPosition.getTarget()->GetPlotIndex())
		result.AddScore(0, 2, 0);

	//a missile whose base is about to be lost would be wasted, so firing it is a gain of its own
	if (unit.bBaseEndangered)
		result.AddScore(0, TACTSIM_ENDANGERED_MISSILE_BONUS, 0);
	result.AddScore(0, -GetAirHealingCost(unit), 0);
}

// Vox Deorum: apply the melee survival margin to planned strikes and sweeps, including damage from earlier
// sorties. The scorers set bUnsafeAirAttack from the highest damage roll, so a wounded aircraft needs no HP limit of its
// own. This guides the search and sweep bonus without changing which commands the game allows.
static bool CanRiskAirAttack(const SUnitStats& unit, const STacticalAssignment& attack, const CvTacticalPosition& position)
{
	if (position.getAggressionLevel() == AL_BRAVEHEART || unit.pUnit->isSuicide())
		return true;

	return !attack.bUnsafeAirAttack && !IsAirDamageUnsafe(unit.pUnit, unit.iSelfDamage, attack.iSelfDamage);
}

// Vox Deorum: the score of an air strike from the assumed plot in the given position, or 0 if it is impossible or a loss.
// It is the strike scorer's own result, missile rule included, in a row of its own.
static int GetAirStrikeValue(const SUnitStats& unit, const CvTacticalPlot* unitPlot, const CvTacticalPlot* targetPlot, const CvTacticalPosition& position)
{
	STacticalAssignment strike;
	ScorePlotForAirStrike(unit, unitPlot, targetPlot, position, strike);
	return strike.IsAcceptable() && CanRiskAirAttack(unit, strike, position) ? max(0, strike.Score()) : 0;
}

// Vox Deorum: GetAirStrikeValue, remembered for the position a search is expanding. ScoreAirOptions also fills the memo with
// the strikes it scores there. Other positions are scored directly.
static int GetAirStrikeValueInExpansion(const SUnitStats& unit, const CvTacticalPlot* unitPlot, const CvTacticalPlot* targetPlot, const CvTacticalPosition& position)
{
	if (&position != gAirExpansion)
		return GetAirStrikeValue(unit, unitPlot, targetPlot, position);

	pair<int, int> key(unit.iUnitID, targetPlot->getPlotIndex());
	tr1::unordered_map<pair<int, int>, int, SIntPairHash>::const_iterator it = gExpansionStrikeValues.find(key);
	if (it != gExpansionStrikeValues.end())
		return it->second;

	int iValue = GetAirStrikeValue(unit, unitPlot, targetPlot, position);
	gExpansionStrikeValues[key] = iValue;
	return iValue;
}

// Vox Deorum: appends defenders moved by earlier certain escapes to the root air target list when the aircraft can
// reach them from `pBasePlot`. Returns `live` unchanged when no enemy has moved.
static const vector<int>& GetPlannedAirTargetPlots(const CvUnit* pUnit, const CvPlot* pBasePlot,
	const CvTacticalPosition& position, vector<int>& planned)
{
	const vector<int>& live = TacticalAIHelpers::GetAirTargetPlots(pUnit, pBasePlot, position);
	const PlannedEnemyContainer& moved = position.getPlannedEnemies();
	if (moved.empty())
		return live;
	planned = live;
	for (size_t i = 0; i < moved.size(); ++i)
	{
		const int index = moved[i].iPlotIndex;
		const CvPlot* plot = GC.getMap().plotByIndexUnchecked(index);
		if (pUnit->canRangeStrike() && plotDistance(*pBasePlot, *plot) <= pUnit->GetRange() &&
			pUnit->canEverRangeStrikeAt(plot->getX(), plot->getY(), pBasePlot, false) &&
			std::find(planned.begin(), planned.end(), index) == planned.end())
			planned.push_back(index);
	}
	return planned;
}

// Vox Deorum: the target plots where the swept interceptor is the one an aircraft's strike meets in the parent position,
// each with the aircraft's strike value there. Only these strikes can change when the interceptor is swept.
static void GetGuardedAirStrikes(const SUnitStats& before, const CvTacticalPlot* plotBefore, const CvUnit* pInterceptor,
	const CvTacticalPosition& parent, vector<pair<const CvTacticalPlot*, int> >& result)
{
	vector<int> planned;
	const vector<int>& targets = GetPlannedAirTargetPlots(before.pUnit, plotBefore->getPlot(), parent, planned);
	for (size_t j = 0; j < targets.size(); j++)
	{
		const CvTacticalPlot* targetPlot = parent.getTactPlot(targets[j]);
		if (!targetPlot || !targetPlot->isEnemy())
			continue;

		const CvUnit* pParentBest = TacticalAIHelpers::GetBestInterceptorInPosition(targetPlot->getPlot(), before.pUnit, parent);
		if (!pParentBest || pParentBest != pInterceptor)
			continue;

		result.push_back(make_pair(targetPlot, GetAirStrikeValueInExpansion(before, plotBefore, targetPlot, parent)));
	}
}

// Vox Deorum: the best gain, in damage points, of an aircraft's strike once the swept interceptor is out of the way, over
// the guarded strikes. The strike is scored with the aircraft's state in the child position, which differs from the parent
// state only for the sweeper, whose attack, moves and damage change with the sweep. A child shares the parent's plots, so
// the plots work for both.
static int GetBestAirStrikeGain(const vector<pair<const CvTacticalPlot*, int> >& guarded, const SUnitStats& after, const CvTacticalPlot* plotAfter,
	const CvTacticalPosition& child)
{
	int iBestGain = 0;
	for (size_t j = 0; j < guarded.size(); j++)
		iBestGain = max(iBestGain, GetAirStrikeValue(after, plotAfter, guarded[j].first, child) - guarded[j].second);
	return iBestGain;
}

// Vox Deorum: the sweep's ranking bonus: how much the best strike of each remaining aircraft gains from it, summed. Gains are
// in damage points (the unit of iDamageDelta; RankScore scales it by 10), and cover both the higher landing chance and the
// lower interception damage. Only the strikes the swept interceptor guards can change (GetGuardedAirStrikes).
// - A group of identical aircraft counts once per available member, through its lowest-ID member other than the sweeper,
//   so the sweeper's own group mates count too.
// - The sweeper counts through its remaining attack, from its state after the sweep.
// - In the position a search is expanding, the guarded strikes are remembered per aircraft and interceptor. For a certain
//   sweep that damages only the interceptor, other aircraft reuse their gain for the same damage. Once the interceptor
//   is spent, damage only matters if a strike can also hit that unit.
static int GetAirSweepRankBonus(const SUnitStats& sweeper, const CvUnit* pInterceptor, const STacticalAssignment* sweep, const CvTacticalPosition& parent)
{
	//the child is built only when a gain is not remembered
	CvTacticalPosition child;
	bool bChildBuilt = false;

	//a certain sweep that damages only the interceptor gives a child that its damage fixes for every other aircraft
	bool bRemember = &parent == gAirExpansion && !sweep->bUncertain && sweep->iDamagedCityId == -1;
	int iSweepDamage = 0;
	for (SUnitIDValueContainer::const_iterator it = sweep->unitDamage.begin(); it != sweep->unitDamage.end(); ++it)
	{
		if ((*it).first == pInterceptor->GetID())
			iSweepDamage += (*it).second;
		else
			bRemember = false;
	}

	// Vox Deorum: once the sweep spends the last interception, the defender's remaining HP can
	// only affect air strike scoring as a direct or splash target. Both read getEnemyUnit().
	// Keep the actual damage in the child; only the lookup for other aircraft uses this key.
	if (bRemember && pInterceptor->getMadeInterceptionCount() + parent.getInterceptionsUsed(pInterceptor->GetID()) + 1 >= pInterceptor->GetNumInterceptions())
	{
		const CvTacticalPlot* base = parent.getTactPlot(pInterceptor->plot()->GetPlotIndex());
		if (!base || base->getEnemyUnit() != pInterceptor)
			iSweepDamage = -1;
	}

	int iBonus = 0;
	const vector<SUnitStats>& units = parent.getAvailableUnits();
	for (size_t i = 0; i < units.size(); i++)
	{
		const SUnitStats& other = units[i];
		if (other.eMoveStrategy != MS_AIR || other.iUnitID == sweeper.iUnitID || other.iAttacksLeft <= 0 || other.iMovesLeft <= 0)
			continue;
		if (!other.pUnit->IsCanAttackRanged())
			continue;

		//one representative per group, the lowest ID once the sweeper is left out; it counts for the whole group
		bool bRepresentative = true;
		int iGroupSize = 1;
		if (other.iAirGroup >= 0)
		{
			iGroupSize = 0;
			for (size_t k = 0; k < units.size(); k++)
			{
				if (units[k].iAirGroup != other.iAirGroup || units[k].iUnitID == sweeper.iUnitID)
					continue;
				iGroupSize++;
				if (units[k].iUnitID < other.iUnitID)
					bRepresentative = false;
			}
		}
		if (!bRepresentative)
			continue;

		const CvTacticalPlot* otherPlot = parent.getTactPlot(other.iPlotIndex);
		if (!otherPlot)
			continue;

		//the remembered gain for this damage if there is one, and the guarded strikes to score it from otherwise
		int iBestGain = -1;
		vector<pair<const CvTacticalPlot*, int> > localGuarded;
		SGuardedAirStrikes* pRemembered = NULL;
		if (bRemember)
		{
			pRemembered = &gExpansionGuardedStrikes[make_pair(other.iUnitID, pInterceptor->GetID())];
			for (size_t k = 0; k < pRemembered->gainsByDamage.size(); k++)
				if (pRemembered->gainsByDamage[k].first == iSweepDamage)
					iBestGain = pRemembered->gainsByDamage[k].second;
			if (!pRemembered->bTargetsKnown)
			{
				GetGuardedAirStrikes(other, otherPlot, pInterceptor, parent, pRemembered->targets);
				pRemembered->bTargetsKnown = true;
			}
		}
		else
			GetGuardedAirStrikes(other, otherPlot, pInterceptor, parent, localGuarded);

		if (iBestGain < 0)
		{
			const vector<pair<const CvTacticalPlot*, int> >& guarded = pRemembered ? pRemembered->targets : localGuarded;
			iBestGain = 0;
			if (!guarded.empty())
			{
				if (!bChildBuilt)
				{
					GetNextPosition(parent, sweep, child);
					bChildBuilt = true;
					// Vox Deorum: share only after the sweep has been applied, never during GetNextPosition.
					if (&parent == gAirExpansion)
					{
						gExpansionInterceptors.afterSweep.clear();
						gExpansionInterceptors.pChild = &child;
					}
				}
				iBestGain = GetBestAirStrikeGain(guarded, other, otherPlot, child);
			}
			if (pRemembered)
				pRemembered->gainsByDamage.push_back(make_pair(iSweepDamage, iBestGain));
		}
		iBonus += (iBestGain * iGroupSize) / 10;
	}

	//the sweeper's own next attack, with the attack, moves and damage the sweep leaves it, if it survives the sweep
	SUnitStats sweeperAfter = sweeper;
	sweeperAfter.iAirGroup = -1;
	sweeperAfter.iAttacksLeft--;
	sweeperAfter.iMovesLeft = sweep->iRemainingMoves;
	sweeperAfter.iSelfDamage += sweep->iSelfDamage;
	if (sweeperAfter.iAttacksLeft > 0 && sweeperAfter.iMovesLeft > 0 && sweeper.pUnit->IsCanAttackRanged() &&
		sweeper.pUnit->GetCurrHitPoints() > sweeperAfter.iSelfDamage)
	{
		const CvTacticalPlot* sweeperPlot = parent.getTactPlot(sweeper.iPlotIndex);
		vector<pair<const CvTacticalPlot*, int> > guarded;
		if (sweeperPlot)
			GetGuardedAirStrikes(sweeper, sweeperPlot, pInterceptor, parent, guarded);
		if (!guarded.empty())
		{
			if (!bChildBuilt)
			{
				GetNextPosition(parent, sweep, child);
				bChildBuilt = true;
			}
			iBonus += GetBestAirStrikeGain(guarded, sweeperAfter, sweeperPlot, child) / 10;
		}
	}

	gExpansionInterceptors.pChild = NULL;
	return iBonus;
}

// Scores a sweep that expects no interceptor into the given row. It damages every known victim around the target plot and costs
// a move but no attack. The score is the HP removed, less what earlier uncertain strikes have earned already, scaled by the
// sweeper's own health: a hidden interceptor is a bigger risk to a wounded aircraft. The recorded damage is neither reduced nor
// scaled, since the game deals it in full.
static void ScorePlotForUnopposedSweep(const SUnitStats& unit, const CvPlot* pTarget, const CvTacticalPosition& assumedPosition, STacticalAssignment& result)
{
	const CvUnit* pUnit = unit.pUnit;
	vector<pair<const CvUnit*, int> > victims;
	TacticalAIHelpers::GetUnopposedSweepVictims(pUnit, pTarget, assumedPosition, victims);
	if (victims.empty())
		return;

	int iTotalDamage = 0;
	for (size_t i = 0; i < victims.size(); i++)
	{
		const CvUnit* pVictim = victims[i].first;
		const int iHitPoints = pVictim->GetCurrHitPoints() - assumedPosition.GetUnitDamage(pVictim->GetID());
		iTotalDamage += min(victims[i].second, max(0, iHitPoints - assumedPosition.GetUncertainUnitDamage(pVictim->GetID())));
		result.unitDamage.ChangeValue(pVictim->GetID(), victims[i].second);

		// A kill can heal the sweeper, under the conditions of CvUnitCombat::ApplyPostKillTraitEffects
		if (victims[i].second >= iHitPoints && pUnit->getHPHealedIfDefeatEnemy() > 0 && !pUnit->IsCannotHeal(true) &&
			(pVictim->getOwner() != BARBARIAN_PLAYER || !pUnit->IsHealIfDefeatExcludeBarbarians()))
			result.iSelfDamage = max(result.iSelfDamage - pUnit->getHPHealedIfDefeatEnemy(), -(pUnit->getDamage() + unit.iSelfDamage));
	}

	result.iRemainingMoves = pUnit->canMoveAfterAttacking() ? unit.iMovesLeft - min(unit.iMovesLeft, (int)GD_INT_GET(MOVE_DENOMINATOR)) : 0;
	result.SetScore(0, -GetAirHealingCost(unit), max(1, iTotalDamage * (pUnit->GetCurrHitPoints() - unit.iSelfDamage) / pUnit->GetMaxHitPoints()));
}

// Vox Deorum: an air sweep against the best interceptor over the target plot, scored into the given row. The score is the
// damage the sweep trades with that interceptor and nothing else, so a sweep followed by no strike earns only its fight.
// Its ranking bonus is how much the remaining aircraft's strikes gain afterwards (GetAirSweepRankBonus). The bonus steers
// exploration but never enters a plan score. Not static, so the VDRL policy readers can call it through
// CvTacticalSearchShared.h. Without an interceptor it scores what the sweep hits on the ground (ScorePlotForUnopposedSweep).
void ScorePlotForAirSweep(const SUnitStats& unit, const CvTacticalPlot* assumedUnitPlot, const CvTacticalPlot* targetPlot, const CvTacticalPosition& assumedPosition, STacticalAssignment& result)
{
	result.init(unit.iPlotIndex, targetPlot->getPlotIndex(), unit.iUnitID, unit.iMovesLeft, unit.eMoveStrategy, A_AIRSWEEP, GetPrevPlotScore(unit.iUnitID, assumedPosition));

	const CvUnit* pUnit = unit.pUnit;
	const CvPlot* pTarget = targetPlot->getPlot();
	if (!pUnit->canAirSweepAt(pTarget->getX(), pTarget->getY(), assumedUnitPlot->getPlot()))
		return;

	CvUnit* pInterceptor = TacticalAIHelpers::GetBestInterceptorInPosition(pTarget, pUnit, assumedPosition);
	if (!pInterceptor)
	{
		ScorePlotForUnopposedSweep(unit, pTarget, assumedPosition, result);
		return;
	}

	int iDamageToInterceptor = 0;
	int iDamageToAttacker = 0;
	int iMaxDamageToAttacker = 0;
	TacticalAIHelpers::GetSimulatedAirSweepDamage(pUnit, pInterceptor, assumedUnitPlot->getPlot(), pTarget, unit.iSelfDamage, assumedPosition.GetUnitDamage(pInterceptor->GetID()), iDamageToInterceptor, iDamageToAttacker,
		&iMaxDamageToAttacker);

	// Scores use the average roll. The survival check uses the most the sweeper can take, as for strikes.
	result.iSelfDamage = iDamageToAttacker;
	result.bUnsafeAirAttack = IsAirDamageUnsafe(pUnit, unit.iSelfDamage, iMaxDamageToAttacker);
	if (iDamageToInterceptor > 0)
		result.unitDamage.ChangeValue(pInterceptor->GetID(), iDamageToInterceptor);

	result.iRemainingMoves = GetAirRemainingMovesAfterAttack(unit);
	result.SetScore(0, -GetAirHealingCost(unit), iDamageToInterceptor - iDamageToAttacker);

	// Vox Deorum: a legal-command trial reads only the score, so it skips the ranking bonus
	if (gVoxSkipSweepRankBonus)
		return;

	int iRankBonus = GetAirSweepRankBonus(unit, pInterceptor, &result, assumedPosition);
	if (iRankBonus > 0)
		result.SetRankBonus(iRankBonus);
}

// Vox Deorum: aircraft act from their base and never occupy a plot, so every plot is neutral for them. Staying
// is the stand-down option (A_FINISH_TEMP), with no plot score to gain or lose.
STacticalAssignment* ScorePlotForAirUnitMove(const SUnitStats& unit, const CvTacticalPlot* testPlot, const CvTacticalPosition& assumedPosition, eUnitMoveEvalMode evalMode)
{
	STacticalAssignment* result = gAssignmentStorage.peekNext();
	result->init(unit.iPlotIndex, testPlot->getPlotIndex(), unit.iUnitID, unit.iMovesLeft, unit.eMoveStrategy, A_FINISH_TEMP, GetPrevPlotScore(unit.iUnitID, assumedPosition));
	if (evalMode == EM_INITIAL)
		result->eAssignmentType = A_INITIAL;
	else if (evalMode == EM_FINAL)
		result->eAssignmentType = A_FINISH;

	result->SetScore(0, 0, 0);
	if (result->eAssignmentType == A_FINISH_TEMP && unit.iAirGroup >= 0 && !gPatrolHoldBonuses.empty())
	{
		int nRemaining = 0;
		const vector<SUnitStats>& available = assumedPosition.getAvailableUnits();
		for (size_t i = 0; i < available.size(); ++i)
			if (available[i].iAirGroup == unit.iAirGroup)
				++nRemaining;
		result->SetRankBonus(GetPatrolHoldBonus(unit.iAirGroup, nRemaining));
	}
	return result;
}

// Vox Deorum: orders air options by their ranking value, best first
static bool RankScoreDescending(const STacticalAssignment& lhs, const STacticalAssignment& rhs)
{
	return lhs.RankScore() > rhs.RankScore();
}

// the damage to a unit from strikes an interceptor may stop
int CvTacticalPosition::GetUncertainUnitDamage(int iUnitID) const
{
	return uncertainDamage.read().GetValue(iUnitID);
}

// the damage to a city from strikes an interceptor may stop
int CvTacticalPosition::GetUncertainCityDamage(int iCityID) const
{
	return uncertainDamage.read().GetValue(-iCityID);
}

// adds damage to a unit from a strike an interceptor may stop
void CvTacticalPosition::ChangeUncertainUnitDamage(int iUnitID, int iChange)
{
	uncertainDamage.write().ChangeValue(iUnitID, iChange);
}

// adds damage to a city from a strike an interceptor may stop
void CvTacticalPosition::ChangeUncertainCityDamage(int iCityID, int iChange)
{
	uncertainDamage.write().ChangeValue(-iCityID, iChange);
}

// the chance in 1/10000 that strikes an interceptor may stop have already killed the unit
int CvTacticalPosition::GetUncertainKillChance(int iUnitID) const
{
	return uncertainKillChance.read().GetValue(iUnitID);
}

// adds a stand-down row for every remaining member of an aircraft group, in unit ID order. Each row is valid by itself
// under the leader rule, because the member before it has left the available units.
void CvTacticalPosition::standDownAirGroup(int iGroup)
{
	if (iGroup < 0)
		return;

	vector<int> memberIds;
	const vector<SUnitStats>& units = availableUnits.read();
	for (size_t i = 0; i < units.size(); i++)
		if (units[i].eMoveStrategy == MS_AIR && units[i].iAirGroup == iGroup)
			memberIds.push_back(units[i].iUnitID);
	std::sort(memberIds.begin(), memberIds.end());

	for (size_t i = 0; i < memberIds.size(); i++)
	{
		const SUnitStats* pStats = getAvailableUnitStats(memberIds[i]);
		if (!pStats)
			continue;

		STacticalAssignment standDown;
		standDown.init(pStats->iPlotIndex, pStats->iPlotIndex, pStats->iUnitID, pStats->iMovesLeft, MS_AIR, A_FINISH_TEMP, GetPrevPlotScore(pStats->iUnitID, *this));
		standDown.SetScore(0, 0, 0);
		standDown.SetRankBonus(GetPatrolHoldBonus(iGroup, (int)(memberIds.size() - i)));
		addAssignment(standDown);
	}
}

// the aircraft group a row stands down, read before the unit leaves the available units, or -1
static int GetStandDownAirGroup(const CvTacticalPosition& position, const STacticalAssignment* pRow)
{
	if (!MOD_VOX_TACTICAL_AIR_SEARCH || !pRow || pRow->eMoveType != MS_AIR || pRow->eAssignmentType != A_FINISH_TEMP)
		return -1;

	const SUnitStats* pStats = position.getAvailableUnitStats(pRow->iUnitID);
	return pStats ? pStats->iAirGroup : -1;
}

// adds the assignment of a combo move and its optional second one, as addAssignment does. When both are added and either
// stands down the leader of a group of interchangeable aircraft, the rest of that group stands down after them in unit ID
// order, so search never tries their permutations. Without the air search this is addAssignment alone.
void CvTacticalPosition::addAssignmentsWithAirGroups(const STacticalAssignment& first, const STacticalAssignment* pSecond, AddAssignmentResult& resultFirst, AddAssignmentResult& resultSecond)
{
	int iGroupFirst = GetStandDownAirGroup(*this, &first);
	int iGroupSecond = GetStandDownAirGroup(*this, pSecond);

	resultFirst = addAssignment(first);
	resultSecond = pSecond ? addAssignment(*pSecond) : RESULT_NOOP;

	if (resultFirst == RESULT_NOT_ADDED || resultSecond == RESULT_NOT_ADDED)
		return;

	standDownAirGroup(iGroupFirst);
	if (iGroupSecond != iGroupFirst)
		standDownAirGroup(iGroupSecond);
}

// Vox Deorum: scores an aircraft's strikes and sweeps from the assumed base into gAirOptions. The acceptable options that
// rank above zero fill the first rows, and the return value counts them. When asked, also gives the rank of the best
// acceptable strike before the survival check, INT_MIN for none. Only attacks passing that check enter the list.
static size_t ScoreAirOptions(const SUnitStats& unit, const CvUnit* pUnit, const CvTacticalPlot* assumedUnitPlot, const CvTacticalPosition& position, int* piBestStrikeRank)
{
	if (piBestStrikeRank)
		*piBestStrikeRank = INT_MIN;

	if (unit.iAttacksLeft <= 0 || unit.iMovesLeft <= 0)
		return 0;

	const CvPlot* pBasePlot = assumedUnitPlot->getPlot();
	size_t nOptions = 0;

	//strikes
	if (pUnit->IsCanAttackRanged())
	{
		// Vox Deorum: the shared target list only knows defenders at their live locations.
		vector<int> planned;
		const vector<int>& targets = GetPlannedAirTargetPlots(pUnit, pBasePlot, position, planned);
		for (size_t i = 0; i < targets.size(); i++)
		{
			const CvTacticalPlot* enemyPlot = position.getTactPlot(targets[i]);
			if (!enemyPlot || !enemyPlot->isEnemy())
				continue;

			if (gAirOptions.size() <= nOptions)
				gAirOptions.resize(nOptions + 1);
			STacticalAssignment& strike = gAirOptions[nOptions];
			ScorePlotForAirStrike(unit, assumedUnitPlot, enemyPlot, position, strike);
			bool bKeep = strike.IsAcceptable() && CanRiskAirAttack(unit, strike, position);
			//the sweeps ranked in this expansion compare against this same value (GetAirStrikeValueInExpansion)
			if (&position == gAirExpansion)
				gExpansionStrikeValues[make_pair(unit.iUnitID, targets[i])] = bKeep ? max(0, strike.Score()) : 0;
			if (piBestStrikeRank && strike.IsAcceptable())
				// The idle cutoff measures combat alone. A wounded plane may still find a better target later.
				*piBestStrikeRank = max(*piBestStrikeRank, strike.RankScore() + 10 * GetAirHealingCost(unit));
			if (bKeep && strike.RankScore() > 0)
				nOptions++;
		}
	}

	//sweeps, one for each distinct interceptor that covers an enemy plot in range, over the plot nearest the real target
	if (pUnit->canAirSweep())
	{
		// A hidden interceptor can turn an unopposed sweep into a fight, so an aircraft below the search's minimum HP
		// does not look for one
		const bool bAllowUnopposed = pUnit->GetCurrHitPoints() - unit.iSelfDamage >= gMinHpForTactsim;
		vector<pair<int, const CvUnit*> > opposed;
		vector<int> sweepPlots;
		CollectAirSweepPlots(pUnit, pBasePlot, position, opposed, bAllowUnopposed ? &sweepPlots : NULL);
		for (size_t i = 0; i < opposed.size(); i++)
			sweepPlots.insert(sweepPlots.begin() + i, opposed[i].first);

		for (size_t i = 0; i < sweepPlots.size(); i++)
		{
			const CvTacticalPlot* sweepPlot = position.getTactPlot(sweepPlots[i]);
			if (!sweepPlot)
				continue;

			if (gAirOptions.size() <= nOptions)
				gAirOptions.resize(nOptions + 1);
			STacticalAssignment& sweep = gAirOptions[nOptions];
			ScorePlotForAirSweep(unit, assumedUnitPlot, sweepPlot, position, sweep);
			if (sweep.RankScore() > 0 && sweep.IsAcceptable() && CanRiskAirAttack(unit, sweep, position))
				nOptions++;
		}
	}

	return nOptions;
}

// Vox Deorum: the IDs of the visible interceptors near any target the aircraft can strike or sweep from its base, sorted
// and without repeats
static vector<int> GetAirGroupInterceptors(const SUnitStats& unit, const CvTacticalPosition& position)
{
	vector<int> result;
	const CvTacticalPlot* basePlot = position.getTactPlot(unit.iPlotIndex);
	if (!unit.pUnit || !basePlot)
		return result;

	const PlotIndexContainer& enemies = position.getEnemyPlots();
	for (PlotIndexContainer::const_iterator it = enemies.begin(); it != enemies.end(); ++it)
	{
		const CvPlot* pTarget = GC.getMap().plotByIndexUnchecked(*it);
		if (!TacticalAIHelpers::CanAirUnitActAgainstPlot(unit.pUnit, basePlot->getPlot(), pTarget))
			continue;

		const vector<SInterceptorCandidate>& candidates = GetInterceptorCandidates(pTarget, unit.pUnit->getOwner());
		for (size_t i = 0; i < candidates.size(); i++)
			result.push_back(candidates[i].pUnit->GetID());
	}

	std::sort(result.begin(), result.end());
	result.erase(std::unique(result.begin(), result.end()), result.end());
	return result;
}

// Vox Deorum: true while an idle group's interceptors are as the search found them: none has spent an interception, lost
// its base or taken damage. Groups close to breaking even also wake on target damage or a possible blockade.
static bool IsAirGroupIdle(const SUnitStats& unit, const CvTacticalPosition& position, const SUnitIDValueContainer& killChance)
{
	if (unit.iAirGroup < 0)
		return false;

	map<int, SIdleAirGroup>::const_iterator itIdle = gIdleAirGroups.find(unit.iAirGroup);
	if (itIdle == gIdleAirGroups.end())
		return false;

	if (itIdle->second.iBestStrikeRank >= TACTSIM_AIR_HOPELESS_RANK)
	{
		// A softened target or a surrounded city can tip a marginal strike into profit.
		const SUnitIDValueContainer& damage = position.GetUnitDamageDealt();
		const SUnitIDValueContainer& uncertain = position.getUncertainDamage();
		if (damage.begin() != damage.end() || uncertain.begin() != uncertain.end() || killChance.begin() != killChance.end())
			return false;

		const PlotIndexContainer& enemies = position.getEnemyPlots();
		for (PlotIndexContainer::const_iterator it = enemies.begin(); it != enemies.end(); ++it)
		{
			const CvTacticalPlot* plot = position.getTactPlot(*it);
			if (plot && plot->isEnemyCity() && plot->getNumAdjacentFriendlies(CvTacticalPlot::TD_BOTH, -1) == plot->getPlot()->countPassableNeighbors(NO_DOMAIN))
				return false;
		}
	}

	const vector<int>& interceptors = itIdle->second.interceptors;
	for (size_t i = 0; i < interceptors.size(); i++)
		if (position.getInterceptionsUsed(interceptors[i]) > 0 || position.isInterceptorBaseLost(interceptors[i]) || position.GetUnitDamage(interceptors[i]) > 0)
			return false;

	return true;
}

// Build once per expansion. Sweep bonuses depend on the rest of the fleet, including
// aircraft launched from moving carriers. Damage and interceptor use can change either score.
static void SelectAirOptionSlot(const CvTacticalPosition& position, const SUnitIDValueContainer& kills, const vector<SUnitStats>* lists[3])
{
	SAirOptionCache& cache = gAirOptionCache;
	cache.current = -2; // bypass for the rest of this expansion unless selectSlot succeeds
	vector<int>& key = cache.key;
	key.clear();
	cache.append(position.GetUnitDamageDealt());
	cache.append(position.getUncertainDamage());
	cache.append(kills);
	const vector<SInterceptorState>& states = position.getInterceptorStates();
	key.push_back((int)states.size());
	for (size_t i = 0; i < states.size(); i++)
	{
		key.push_back(states[i].iUnitID);
		key.push_back(states[i].iInterceptionsUsed);
		key.push_back(states[i].bBaseLost);
	}

	const vector<SUnitStats>& units = position.getAvailableUnits();
	size_t start = key.size();
	key.push_back(0);
	for (size_t i = 0; i < units.size(); i++)
	{
		const SUnitStats& u = units[i];
		if (u.eMoveStrategy != MS_AIR)
			continue;
		// VP aircraft have no splash. A modded one could hit a newly revealed neighbour
		// outside the enemy list below, even when scoring another aircraft's sweep.
		if (u.pUnit->getSplashDamage() > 0)
			return;
		key.push_back(u.iUnitID);
		key.push_back(u.iPlotIndex);
		key.push_back(u.iMovesLeft);
		key.push_back(u.iAttacksLeft);
		key.push_back(u.iSelfDamage);
		key.push_back(u.iAirGroup);
		key.push_back(u.bBaseEndangered);
		key.push_back(GetPrevPlotScore(u.iUnitID, position));
	}
	key[start] = (int)(key.size() - start);

	// A different defender or a blockade can change the score at the same target.
	const PlotIndexContainer& enemies = position.getEnemyPlots();
	key.push_back((int)enemies.size());
	for (PlotIndexContainer::const_iterator it = enemies.begin(); it != enemies.end(); ++it)
	{
		const CvTacticalPlot* p = position.getTactPlot(*it);
		key.push_back(*it);
		key.push_back(p && p->getEnemyUnit() ? p->getEnemyUnit()->GetID() : -1);
		key.push_back(p && p->isEnemyCity() ? p->getNumAdjacentFriendlies(CvTacticalPlot::TD_BOTH, -1) : -1);
	}

	// A defender the plan has moved can enter or leave the reach of an unopposed sweep
	const PlannedEnemyContainer& moved = position.getPlannedEnemies();
	key.push_back((int)moved.size());
	for (size_t i = 0; i < moved.size(); i++)
	{
		key.push_back(moved[i].pUnit->GetID());
		key.push_back(moved[i].iPlotIndex);
	}

	// Only tracked jammers can move or die during this search (see isInterceptorJammed).
	const vector<SAreaEffectUnitInfo>& effects = GET_PLAYER(position.getPlayer()).GetAreaEffectUnits();
	for (size_t i = 0; i < effects.size(); i++)
	{
		if (!effects[i].iJammingRange)
			continue;
		for (int j = 0; j < 3; j++)
			for (size_t k = 0; k < lists[j]->size(); k++)
			{
				const SUnitStats& u = (*lists[j])[k];
				if (u.iUnitID == effects[i].iUnitID)
				{
					key.push_back(u.iUnitID);
					key.push_back(u.iPlotIndex);
					key.push_back(u.iSelfDamage);
				}
			}
	}
	cache.selectSlot();
}

// Strikes, sweeps and standing down for an aircraft, into gPossibleMoves. Aircraft act from their base at full air range; a
// group of interchangeable aircraft acts through its leader only. Every ranking here uses RankScore, so a sweep that
// protects strikes survives the cuts. piBestStrikeRank is passed to ScoreAirOptions, and stays as the caller set it when
// no option is scored: a missing unit or plot, a group member that is not the leader, a full pool, or an idle group.
void CvTacticalPosition::getPreferredAssignmentsForAirUnit(const SUnitStats& unit, int nMaxCount, int* piBestStrikeRank) const
{
	gPossibleMoves.clear();

	const CvTacticalPlot* assumedUnitPlot = getTactPlot(unit.iPlotIndex);
	CvUnit* pUnit = GET_PLAYER(getPlayer()).getUnit(unit.iUnitID);
	if (!pUnit || !assumedUnitPlot)
		return;

	//the other members of a group wait without any rows while the leader acts or stands down
	if (!isAirGroupLeader(unit.iUnitID))
		return;

	//options are scored into rows of their own and only the kept ones are copied into the shared pool, since an
	//aircraft can reach more targets than the pool holds; standing down always takes a row there
	if (!gAssignmentStorage.peekNext())
		return;

	//an idle group has nothing but standing down until a change can make an attack worthwhile
	size_t nOptions = 0;
	if (!IsAirGroupIdle(unit, *this, uncertainKillChance.read()))
	{
		// Importance also needs rejected ranks. Only reuse ordinary expansion scores.
		SAirOptionCache::Slot* slot = NULL;
		bool bReuseScores = !piBestStrikeRank && gAirExpansion == this && gForecastRolls.IsAverage();
		if (bReuseScores)
		{
			if (gAirOptionCache.current == -1)
			{
				const vector<SUnitStats>* lists[3];
				getTrackedUnitLists(lists);
				SelectAirOptionSlot(*this, uncertainKillChance.read(), lists);
			}
			if (gAirOptionCache.current >= 0)
				slot = &gAirOptionCache.slots[gAirOptionCache.current];
		}

		if (slot && slot->leaders.count(unit.iUnitID))
		{
			const vector<STacticalAssignment>& rows = slot->leaders[unit.iUnitID];
			nOptions = rows.size();
			if (gAirOptions.size() < nOptions)
				gAirOptions.resize(nOptions);
			std::copy(rows.begin(), rows.end(), gAirOptions.begin());
		}
		else
		{
			nOptions = ScoreAirOptions(unit, pUnit, assumedUnitPlot, *this, piBestStrikeRank);
			// An empty list is a hit too. Keep the original order for the stable cut below.
			if (slot && slot->leaders.size() < 32 && slot->rows + nOptions <= 64)
			{
				slot->leaders[unit.iUnitID].assign(gAirOptions.begin(), gAirOptions.begin() + nOptions);
				slot->rows += nOptions;
			}
		}
	}

	//keep the best attacks, ties cut in option order like ranged attacks, so a group takes a bounded share of the
	//pool the later units are scored in; a row always stays free for standing down
	std::stable_sort(gAirOptions.begin(), gAirOptions.begin() + nOptions, RankScoreDescending);
	size_t nKeep = min(nOptions, (size_t)nMaxCount);
	nKeep = min(nKeep, (size_t)(gAssignmentStorage.getSizeLimit() - gAssignmentStorage.getSize() - 1));

	for (size_t i = 0; i < nKeep; i++)
	{
		STacticalAssignment* option = gAssignmentStorage.peekNext();
		*option = gAirOptions[i];
		gAssignmentStorage.consumeOne();
		gPossibleMoves.push_back(OptionWithScore<STacticalAssignment*>(option, option->RankScore()));
	}

	STacticalAssignment* standDown = ScorePlotForAirUnitMove(unit, assumedUnitPlot, *this, EM_INTERMEDIATE);
	gAssignmentStorage.consumeOne();
	gPossibleMoves.push_back(OptionWithScore<STacticalAssignment*>(standDown, standDown->RankScore()));
}

// Vox Deorum: score units in search order. Each aircraft group shares its leader's importance.
// Keep the leader's strike rank separately to identify idle groups before applying the cap.
void CvTacticalPosition::rankUnitGroups(vector<SUnitStats>& availableUnits_w, int iMaxUnitsToKeep, map<int, int>& bestStrikeRanks, map<int, int>& patrolRanks) const
{
	map<int, int> groupImportance;
	for (size_t i = 0; i < availableUnits_w.size() && iMaxUnitsToKeep>0; i++)
	{
		bool bAirGroup = MOD_VOX_TACTICAL_AIR_SEARCH && availableUnits_w[i].eMoveStrategy == MS_AIR;
		if (bAirGroup && !isAirGroupLeader(availableUnits_w[i].iUnitID))
			continue;

		if (bAirGroup)
		{
			int iBestStrikeRank = INT_MAX;
			getPreferredAssignmentsForAirUnit(availableUnits_w[i], 1, &iBestStrikeRank);
			bestStrikeRanks[availableUnits_w[i].iUnitID] = iBestStrikeRank;
		}
		else
			getPreferredAssignmentsForUnit(availableUnits_w[i], 1);
		availableUnits_w[i].iImportanceScore = gPossibleMoves.empty() ? SHRT_MIN : gPossibleMoves.front().score;
		gAssignmentStorage.reset(false);

		if (bAirGroup)
		{
			const SUnitStats& unit = availableUnits_w[i];
			groupImportance[unit.iAirGroup] = unit.iImportanceScore;
			// A useful attack always competes on its own rank. Only the other fighters need a patrol estimate here.
			if (unit.iImportanceScore <= 0 && unit.pUnit->canAirPatrol(NULL))
			{
				vector<int> selected;
				patrolRanks[unit.iAirGroup] = TacticalAIHelpers::ScoreAirPatrols(getPlayer(), this, vector<int>(1, unit.iUnitID), selected);
			}
		}
	}
	if (MOD_VOX_TACTICAL_AIR_SEARCH)
		for (size_t i = 0; i < availableUnits_w.size(); i++)
			if (availableUnits_w[i].eMoveStrategy == MS_AIR && !isAirGroupLeader(availableUnits_w[i].iUnitID))
				availableUnits_w[i].iImportanceScore = groupImportance[availableUnits_w[i].iAirGroup];
}

// With the air search the cap counts land and sea units and aircraft groups together, each group once, as the group
// acts through its leader. A group that can only act after its ship moves keeps that ship, and the ship's cargo
// goes if the ship cannot be kept. Reads the units in order of importance and returns the ones over the cap.
// Record groups without a positive option during the importance pass. A moving carrier can change
// strike targets and sweep bonuses; a moving jammer can change which interceptors defend them.
// In those searches keep only the original deep-loss shortcut. Never park ship-based groups.
vector<SUnitStats> CvTacticalPosition::getUnitsToDropWithAircraft(int iMaxUnitsToKeep, const map<int, int>& bestStrikeRanks, const map<int, int>& patrolRanks) const
{
	const vector<SUnitStats>& availableUnits_r = availableUnits.read();

	bool bFixedCoverage = true;
	const vector<SAreaEffectUnitInfo>& effects = GET_PLAYER(getPlayer()).GetAreaEffectUnits();
	for (size_t i = 0; i < effects.size(); i++)
		if (effects[i].iJammingRange != 0)
			bFixedCoverage = false;
	for (size_t i = 0; i < availableUnits_r.size(); i++)
		if (availableUnits_r[i].eMoveStrategy == MS_AIR && availableUnits_r[i].iCarrierID >= 0)
			bFixedCoverage = false;

	set<int> presentIds;
	set<int> unproductive;
	gIdleAirGroups.clear();
	for (size_t i = 0; i < availableUnits_r.size(); i++)
	{
		const SUnitStats& unit = availableUnits_r[i];
		presentIds.insert(unit.iUnitID);
		if (unit.eMoveStrategy != MS_AIR || unit.iImportanceScore > 0 || !isAirGroupLeader(unit.iUnitID))
			continue;

		map<int, int>::const_iterator itRank = bestStrikeRanks.find(unit.iUnitID);
		if (itRank == bestStrikeRanks.end())
			continue;
		const bool bHopeless = itRank->second < TACTSIM_AIR_HOPELESS_RANK;
		map<int, int>::const_iterator patrol = patrolRanks.find(unit.iAirGroup);
		// Keep marginal strikes and groups that can wake after a carrier move or a change of interceptors.
		if (patrol != patrolRanks.end() && patrol->second <= 0 && bHopeless && !unit.bNeedsCarrierMove &&
			GetAirGroupInterceptors(unit, *this).empty())
		{
			unproductive.insert(unit.iAirGroup);
			continue;
		}
		if (unit.iCarrierID < 0 && (bHopeless || (bFixedCoverage && itRank->second <= 0)))
		{
			SIdleAirGroup& idle = gIdleAirGroups[unit.iAirGroup];
			idle.iBestStrikeRank = itRank->second;
			idle.interceptors = GetAirGroupInterceptors(unit, *this);
		}
	}

	// Reserve slots for ordinary participants and their ships before considering patrol-only groups.
	vector<size_t> order;
	vector<pair<int, size_t> > spare;
	for (size_t i = 0; i < availableUnits_r.size(); ++i)
	{
		const SUnitStats& unit = availableUnits_r[i];
		if (unproductive.count(unit.iAirGroup))
			continue;
		map<int, int>::const_iterator patrol = patrolRanks.find(unit.iAirGroup);
		if (patrol != patrolRanks.end() && patrol->second > 0)
			spare.push_back(make_pair(-patrol->second, i));
		else
			order.push_back(i);
	}
	std::sort(spare.begin(), spare.end());
	for (size_t i = 0; i < spare.size(); ++i)
		order.push_back(spare[i].second);

	set<int> keptIds;
	map<int, bool> groupKept;
	int iKept = 0;
	for (size_t i = 0; i < order.size(); i++)
	{
		const SUnitStats& unit = availableUnits_r[order[i]];
		bool bKeep = false;

		if (unit.eMoveStrategy == MS_AIR)
		{
			map<int, bool>::const_iterator itGroup = groupKept.find(unit.iAirGroup);
			if (itGroup != groupKept.end())
				bKeep = itGroup->second;
			else
			{
				//a new group; if it depends on its ship moving, the ship has to be kept as well
				int iSlotsNeeded = 1;
				bool bShipUsable = true;
				if (unit.bNeedsCarrierMove && unit.iCarrierID >= 0)
				{
					bShipUsable = presentIds.count(unit.iCarrierID) > 0;
					if (bShipUsable && keptIds.count(unit.iCarrierID) == 0)
						iSlotsNeeded = 2;
				}

				if (bShipUsable && iKept + iSlotsNeeded <= iMaxUnitsToKeep)
				{
					bKeep = true;
					iKept += iSlotsNeeded;
					if (unit.bNeedsCarrierMove && unit.iCarrierID >= 0)
						keptIds.insert(unit.iCarrierID);
				}
				groupKept[unit.iAirGroup] = bKeep;
			}
		}
		else if (keptIds.count(unit.iUnitID) > 0)
			//a ship that was kept for its cargo
			bKeep = true;
		else if (iKept < iMaxUnitsToKeep)
		{
			bKeep = true;
			iKept++;
		}

		if (bKeep)
			keptIds.insert(unit.iUnitID);
	}

	vector<SUnitStats> unitsToDrop;
	for (size_t i = 0; i < availableUnits_r.size(); ++i)
		if (!keptIds.count(availableUnits_r[i].iUnitID))
			unitsToDrop.push_back(availableUnits_r[i]);
	return unitsToDrop;
}

// Vox Deorum: the air search fields of an aircraft joining the position: the ship carrying it, whether it can only act
// after that ship moves, whether it is a missile on an endangered base, and its group of interchangeable aircraft
void CvTacticalPosition::initAircraftStats(SUnitStats& unit) const
{
	const CvUnit* pShip = unit.pUnit->getTransportUnit();
	unit.iCarrierID = pShip ? pShip->GetID() : -1;

	if (pShip)
	{
		bool bActsFromBase = false;
		const PlotIndexContainer& enemies = enemyPlots.read();
		for (PlotIndexContainer::const_iterator it = enemies.begin(); it != enemies.end() && !bActsFromBase; ++it)
			bActsFromBase = TacticalAIHelpers::CanAirUnitActAgainstPlot(unit.pUnit, unit.pUnit->plot(), GC.getMap().plotByIndexUnchecked(*it));

		if (!bActsFromBase)
		{
			vector<int> vLaunchPlots = TacticalAIHelpers::GetCargoLaunchPlots(unit.pUnit, getTarget());
			for (size_t iPlot = 1; iPlot < vLaunchPlots.size() && !unit.bNeedsCarrierMove; iPlot++)
				for (PlotIndexContainer::const_iterator it = enemies.begin(); it != enemies.end() && !unit.bNeedsCarrierMove; ++it)
					unit.bNeedsCarrierMove = TacticalAIHelpers::CanAirUnitActAgainstPlot(unit.pUnit, GC.getMap().plotByIndexUnchecked(vLaunchPlots[iPlot]), GC.getMap().plotByIndexUnchecked(*it));
		}
	}

	// a missile on a base about to be lost fires first; planes can still rebase, so they get no such priority
	unit.bBaseEndangered = unit.pUnit->isSuicide() && TacticalAIHelpers::IsAirBaseEndangered(unit.pUnit);

	// same owner, type, base, promotions, hit points, moves and attacks made: the aircraft are interchangeable.
	// The base also fixes bBaseEndangered, so every member of a group shares it.
	vector<int> groupKey;
	groupKey.push_back(unit.pUnit->getOwner());
	groupKey.push_back(unit.pUnit->getUnitType());
	groupKey.push_back(unit.iCarrierID >= 0 ? -1 - unit.iCarrierID : unit.pUnit->plot()->GetPlotIndex());
	groupKey.push_back(unit.bNeedsCarrierMove ? 1 : 0);
	groupKey.push_back(unit.pUnit->GetCurrHitPoints());
	groupKey.push_back(unit.pUnit->getMoves());
	groupKey.push_back(unit.pUnit->getNumAttacksMadeThisTurn());
	groupKey.push_back(unit.pUnit->hasMoved() || unit.pUnit->getMadeInterceptionCount() > 0);
	for (int iPromotion = 0; iPromotion < GC.getNumPromotionInfos(); iPromotion++)
		if (unit.pUnit->isHasPromotion((PromotionTypes)iPromotion))
			groupKey.push_back(iPromotion);

	map<vector<int>, int>::const_iterator itGroup = gAirGroupKeys.find(groupKey);
	if (itGroup == gAirGroupKeys.end())
	{
		int iGroup = (int)gAirGroupKeys.size();
		gAirGroupKeys[groupKey] = iGroup;
		unit.iAirGroup = iGroup;
	}
	else
		unit.iAirGroup = itGroup->second;
}
