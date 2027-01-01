/*	-------------------------------------------------------------------------------------------------------
	© 1991-2012 Take-Two Interactive Software and its subsidiaries.  Developed by Firaxis Games.  
	Sid Meier's Civilization V, Civ, Civilization, 2K Games, Firaxis Games, Take-Two Interactive Software 
	and their respective logos are all trademarks of Take-Two interactive Software, Inc.  
	All other marks and trademarks are the property of their respective owners.  
	All rights reserved. 
	------------------------------------------------------------------------------------------------------- */
#include "CvGameCoreDLLPCH.h"
#include "CvDangerPlots.h"
#include "CvGameCoreUtils.h"
#include "CvAStar.h"
#include "CvEnumSerialization.h"
#include "CvDiplomacyAI.h"
#include "CvMilitaryAI.h"
#include "CvMinorCivAI.h"

// must be included after all other headers
#include "VoxDeorumRL/VoxRlCapture.h"
#include "LintFree.h"
#ifdef _MSC_VER
#pragma warning ( disable : 4505 ) // unreferenced local function has been removed.. needed by REMARK below
#endif//_MSC_VER

//this adds up quickly if there multiple invisible tiles around ...
#define FOG_DEFAULT_DANGER (1)

/// Constructor
CvDangerPlots::CvDangerPlots(void)
	: m_ePlayer(NO_PLAYER)
	, m_bDirty(false)
	, m_iTurnBuilt(-1)
	, m_bVanishedUnitsPlaced(false)
	, m_iStateFromSave(-1)
	, m_iTurnLoaded(-1)
	, m_DangerPlots()
{
}

/// Destructor
CvDangerPlots::~CvDangerPlots(void)
{
	Uninit();
}

/// Initialize
void CvDangerPlots::Init(PlayerTypes ePlayer)
{
	Uninit();
	m_ePlayer = ePlayer;
	//cannot allocate anything yet because the map might not exist yet
}

/// Uninitialize
void CvDangerPlots::Uninit()
{
	m_ePlayer = NO_PLAYER;
	m_bDirty = false;
	m_iTurnBuilt = -1;
	m_bVanishedUnitsPlaced = false;
	m_iStateFromSave = -1;
	m_iTurnLoaded = -1;
	vector<CvDangerPlotContents>().swap(m_DangerPlots);
	m_aircraft.clear();
	m_knownUnits.clear();
	m_vanishedUnits.clear();
}

// the plots a unit can attack and capture from an origin, without changing the danger map
static void CollectDangerTiles(const CvUnit* pLoopUnit, const CvPlot* origin, const PlotIndexContainer& plotsToIgnoreForZOC,
	vector<int>& attack, vector<int>& capture)
{
	//the IGNORE_DANGER flag is extremely important here, otherwise we can get into endless loops
	//(when the pathfinder does a lazy danger update)
	int iFlags = CvUnit::MOVEFLAG_IGNORE_STACKING_SELF | CvUnit::MOVEFLAG_IGNORE_STACKING_NEUTRAL | CvUnit::MOVEFLAG_IGNORE_ENEMIES | CvUnit::MOVEFLAG_IGNORE_DANGER;
	if (MOD_COMBATAI_TWO_PASS_DANGER)
		iFlags |= CvUnit::MOVEFLAG_SELECTIVE_ZOC;
	else
		iFlags |= CvUnit::MOVEFLAG_IGNORE_ZOC;

	// Only live origins can use the retained reach and tile lists.
	ReachablePlots reachablePlots = origin == pLoopUnit->plot() ?
		CvDangerReachCache::GetReach(pLoopUnit,iFlags,plotsToIgnoreForZOC) :
		TacticalAIHelpers::GetAllPlotsInReachThisTurn(pLoopUnit,origin,iFlags,0,pLoopUnit->maxMoves(),plotsToIgnoreForZOC, false /*bCreateIndex*/);
	if (origin != pLoopUnit->plot() || !CvDangerReachCache::GetAttackTiles(pLoopUnit, reachablePlots, attack, capture))
		CvDangerReachCache::CollectAttackTiles(pLoopUnit, reachablePlots, attack, capture);
}

bool CvDangerPlots::UpdateDangerSingleUnit(const CvUnit* pLoopUnit, bool bIgnoreVisibility, const PlotIndexContainer& plotsToIgnoreForZOC)
{
	if(ShouldIgnoreUnit(pLoopUnit, bIgnoreVisibility))
		return false;

	if (MOD_VOX_TACTICAL_AIR_SEARCH && pLoopUnit->getDomainType() == DOMAIN_AIR)
		m_aircraft.insert(make_pair(pLoopUnit->getOwner(), pLoopUnit->GetID()));

	vector<int> attack, capture;
	CollectDangerTiles(pLoopUnit, pLoopUnit->plot(), plotsToIgnoreForZOC, attack, capture);
	for (size_t i = 0; i < attack.size(); ++i)
		AssignUnitDangerValue(pLoopUnit, GC.getMap().plotByIndexUnchecked(attack[i]));
	DangerUnitVector::value_type element(pLoopUnit->getOwner(), pLoopUnit->GetID());
	for (size_t i = 0; i < capture.size(); ++i)
	{
		DangerUnitVector& v = m_DangerPlots[capture[i]].m_apCaptureUnits;
		if (std::find(v.begin(),v.end(),element) == v.end())
			v.push_back(element);
	}
	return true;
}

// where an attacker stands on the branch being scored
static CvPlot* DangerOrigin(const CvUnit* unit, const CvTacticalPosition* plan)
{
	if (plan)
	{
		const PlannedEnemyContainer& moved = plan->getPlannedEnemies();
		for (size_t i = 0; i < moved.size(); ++i)
			if (moved[i].pUnit == unit)
				return GC.getMap().plotByIndexUnchecked(moved[i].iPlotIndex);
	}
	return unit->plot();
}

// copies the threats other than the defenders whose reach changed
static void CopyUnmoved(DangerUnitVector& out, const DangerUnitVector& live, const CvTacticalPosition& plan)
{
	out.clear();
	for (DangerUnitVector::const_iterator it = live.begin(); it != live.end(); ++it)
	{
		const CvUnit* unit = GET_PLAYER(it->first).getUnit(it->second);
		if (unit && !plan.hasMovedDefender(unit) && !plan.isInterceptorBaseLost(unit->GetID()))
			out.push_back(*it);
	}
}

// the reach of a unit from its predicted retreat tile, shared by all danger checks of one search
const CDangerCache::Coverage& CDangerCache::getCoverage(const SPlannedEnemy& moved)
{
	const std::pair<const CvUnit*, int> key(moved.pUnit, moved.iPlotIndex);
	std::map<std::pair<const CvUnit*, int>, Coverage>::iterator it = coverage.find(key);
	if (it != coverage.end())
		return it->second;

	Coverage& tiles = coverage[key];
	CollectDangerTiles(moved.pUnit, GC.getMap().plotByIndexUnchecked(moved.iPlotIndex), PlotIndexContainer(), tiles.attack, tiles.capture);
	return tiles;
}

// the plot's threats with each defender a predicted escape moved seen from its new tile
void CvDangerPlots::GetPlannedContents(const CvPlot& plot, const CvTacticalPosition& plan, CDangerCache& cache, CvDangerPlotContents& local) const
{
	const int index = plot.GetPlotIndex();
	const CvDangerPlotContents& live = m_DangerPlots[index];
	local = live;
	CopyUnmoved(local.m_apUnits, live.m_apUnits, plan);
	CopyUnmoved(local.m_apCaptureUnits, live.m_apCaptureUnits, plan);

	const PlannedEnemyContainer& moved = plan.getPlannedEnemies();
	for (size_t i = 0; i < moved.size(); ++i)
	{
		const CvUnit* enemy = moved[i].pUnit;
		if (plan.isInterceptorBaseLost(enemy->GetID()))
			continue;
		const CDangerCache::Coverage& tiles = cache.getCoverage(moved[i]);
		if (std::find(tiles.attack.begin(), tiles.attack.end(), index) != tiles.attack.end())
			local.m_apUnits.push_back(make_pair(enemy->getOwner(), enemy->GetID()));
		if (std::find(tiles.capture.begin(), tiles.capture.end(), index) != tiles.capture.end())
			local.m_apCaptureUnits.push_back(make_pair(enemy->getOwner(), enemy->GetID()));
	}
}

// applies the planned reach to a copy of the plot, keeping live danger and sibling branches intact
int CvDangerPlots::GetPlannedDanger(const CvPlot& plot, const CvUnit* unit, const CvTacticalPosition& plan, int damage,
	CDangerCache& cache, CDangerCache* attacks, int* piAirDamage)
{
	if (piAirDamage)
		*piAirDamage = 0;
	if (m_DangerPlots.empty() || !unit)
		return 0;

	CvDangerPlotContents local;
	GetPlannedContents(plot, plan, cache, local);
	int iAirDamage = 0;
	const int iDanger = local.GetDanger(unit, plan.GetUnitDamageDealt(), damage, AIR_ACTION_ATTACK, attacks, &plan, &iAirDamage);
	return FinishUnitDanger(plot, unit, plan.GetUnitDamageDealt(), damage, iDanger, iAirDamage, piAirDamage);
}

// Vox Deorum: the planned damage of one source on a unit, or without a unit on a city, for observations
int CvDangerPlots::GetPlannedSourceDanger(CvDangerPlotContents& source, const CvUnit* unit, const CvCity* city,
	const SUnitIDValueContainer& unitDamageDealt, int damage, const CvTacticalPosition& plan)
{
	return unit ? source.GetUnitDanger<false>(unit, unitDamageDealt, damage, AIR_ACTION_ATTACK, NULL, NULL, &plan)
		: source.GetCityDanger<false>(city, NULL, unitDamageDealt, damage, NULL, &plan);
}

/// Updates the danger plots values to reflect threats across the map
void CvDangerPlots::UpdateDanger()
{
	// Vox Deorum: the two-pass rebuild can query an intermediate forecast, before the search gets its danger.
	VoxRlStartingDangerTrace* pSuspendedTrace = gVoxRlDangerTraceEnabled && gDLL != NULL && gDLL->IsGameCoreThread()
		? VoxRlStartingDangerTrace::Suspend() : NULL;
	//we call this function in three situations
	// * save game loaded (need to reconstruct m_DangerPlots). do not change m_knownUnits / m_vanishedUnits --> called from ui thread!
	// * new turn (enemy units moved). update both both m_knownUnits / m_vanishedUnits
	// * dirty flag (war state change, new enemies). update m_knownUnits, keep m_vanishedUnits

	//a player who was dead when the game was loaded can return in a later turn. that is a normal turn change
	if (m_iTurnBuilt == -1 && m_iStateFromSave != -1 && m_iTurnLoaded != GC.getGame().getGameTurn())
	{
		m_iTurnBuilt = m_iStateFromSave / SAVED_TURN;
		m_iStateFromSave = -1;
	}

	bool bReload = (m_iTurnBuilt == -1);
	bool bTurnChange = !bReload && (m_iTurnBuilt != GC.getGame().getGameTurn());
	bool bWarChange = !bReload && !bTurnChange;
	bool bRestore = bReload && m_iStateFromSave != -1; //older savegames have no state

	//note: we do not do a dirty check here, that is done in GetDanger()

	//allocate on demand
	if (m_DangerPlots.empty())
	{
		int iGridSize = GC.getMap().numPlots();
		m_DangerPlots = vector<CvDangerPlotContents>(iGridSize);
		for (int i = 0; i < iGridSize; i++)
		{
			CvPlot* pPlot = GC.getMap().plotByIndexUnchecked(i);
			m_DangerPlots[i].m_pPlot = pPlot;
		}
	}

	// Vox Deorum: stage inputs once before either native refresh path.
	#if defined(MOD_IPC_CHANNEL)
	if (MOD_IPC_CHANNEL && gVoxRlCaptureEnabled) VoxRlCapture::GetInstance().OnDangerRefreshBegin(*this);
	#endif

	//two pass danger is dangerous ... it might happen that a covering unit moves away, leaving other exposed
	if (MOD_COMBATAI_TWO_PASS_DANGER)
	{
		CvPlayer& thisPlayer = GET_PLAYER(m_ePlayer);
		PlotIndexContainer plotsWithOwnedUnitsLikelyToBeKilled;

		//first pass
		UpdateDangerInternal(plotsWithOwnedUnitsLikelyToBeKilled, bTurnChange, bWarChange);

		//find out which units might die and therefore won't have a ZOC
		int iLoop = 0;
		for (CvUnit* pLoopUnit = thisPlayer.firstUnit(&iLoop); pLoopUnit != NULL; pLoopUnit = thisPlayer.nextUnit(&iLoop))
		{
			if (pLoopUnit->IsCombatUnit() && pLoopUnit->GetDanger() > pLoopUnit->GetCurrHitPoints())
				plotsWithOwnedUnitsLikelyToBeKilled.push_back(pLoopUnit->plot()->GetPlotIndex());
		}

		//second pass
		if (!plotsWithOwnedUnitsLikelyToBeKilled.empty())
		{
			UpdateDangerInternal(plotsWithOwnedUnitsLikelyToBeKilled, false, !bRestore); //turn change already processed
		}
	}
	else
	{
		PlotIndexContainer dummy;
		UpdateDangerInternal(dummy, bTurnChange, bWarChange);
	}

	//keep the saved build turn. with the current turn, a player who has yet to move would skip the turn change and its vanished units
	if (bRestore)
	{
		m_iTurnBuilt = m_iStateFromSave / SAVED_TURN;
		m_bDirty = (m_iStateFromSave & SAVED_DIRTY) != 0;
		m_iStateFromSave = -1;
	}

	// Vox Deorum: the complete refresh publishes its staged request.
	#if defined(MOD_IPC_CHANNEL)
	if (MOD_IPC_CHANNEL && gVoxRlCaptureEnabled) VoxRlCapture::GetInstance().OnDangerRefreshComplete(*this);
	#endif
	// Vox Deorum: resume tracing once the native cache and capture hooks are done.
	if (pSuspendedTrace != NULL) VoxRlStartingDangerTrace::Restore(pSuspendedTrace);
}

//fog of war is dangerous, but we don't know whether we will take the damage or not ...
void CvDangerPlots::AddFogDanger(CvPlot* pOrigin, TeamTypes eEnemyTeam, int iRange, bool bCheckOwnership)
{
	if (m_DangerPlots.empty()) //nothing to do
		return;

	iRange = range(iRange, 1, 5);
	CvPlayer& thisPlayer = GET_PLAYER(m_ePlayer);
	TeamTypes thisTeam = thisPlayer.getTeam();

	//if there are invisible plots next to this unit/city, other enemies might be hiding there
	for (int i = 0; i < RING_PLOTS[iRange]; i++)
	{
		CvPlot* pPotentialHiddedUnitPlot = iterateRingPlots(pOrigin, i);
		if (pPotentialHiddedUnitPlot && 
			!pPotentialHiddedUnitPlot->isVisible(thisTeam) && 
			!pPotentialHiddedUnitPlot->isImpassable(eEnemyTeam))
		{
			if (bCheckOwnership && pPotentialHiddedUnitPlot->getTeam() != eEnemyTeam)
				continue;

			//for simplicity assume each hidden unit can hit a target within range 2
			for (int j = 0; j < RING_PLOTS[2]; j++)
			{
				CvPlot* pAttackPlot = iterateRingPlots(pPotentialHiddedUnitPlot, j);
				if (pAttackPlot && pAttackPlot->getDomain() == pOrigin->getDomain())
					//todo: split between low-danger fog and high-danger fog depending on distance to closest enemy city 
					m_DangerPlots[pAttackPlot->GetPlotIndex()].m_iFogCount++;
			}
		}
	}
}

void CvDangerPlots::UpdateDangerInternal(const PlotIndexContainer& plotsToIgnoreForZOC, bool bTurnChange, bool bWarChange)
{
	// danger plots have not been initialized yet, so no need to update
	if (m_DangerPlots.empty())
		return;

	// wipe out values
	int iGridSize = GC.getMap().numPlots();
	for (int i = 0; i < iGridSize; i++)
	{
		m_DangerPlots[i].reset();
		m_DangerPlots[i].m_observerTeam = (signed char)GET_PLAYER(m_ePlayer).getTeam();
	}
	m_aircraft.clear();

	//it's fair to call this function with both turnChange and warChange false! this would be the reload case
	bool bRestore = !bTurnChange && !bWarChange && m_iStateFromSave != -1;
	m_bVanishedUnitsPlaced = bTurnChange || (bRestore && (m_iStateFromSave & SAVED_VANISHED_UNITS) != 0);
	UnitSet knownUnitsPrevUpdate = m_knownUnits;
	if (bTurnChange)
		m_vanishedUnits.clear();
	if (bWarChange || bTurnChange)
		m_knownUnits.clear();

	// important. do this first to avoid recursion
	m_bDirty = false;
	m_iTurnBuilt = GC.getGame().getGameTurn();

	CvPlayer& thisPlayer = GET_PLAYER(m_ePlayer);
	TeamTypes thisTeam = thisPlayer.getTeam();
	// for each opposing civ
	for (int iPlayer = 0; iPlayer < MAX_PLAYERS; iPlayer++)
	{
		PlayerTypes ePlayer = (PlayerTypes)iPlayer;
		CvPlayer& loopPlayer = GET_PLAYER(ePlayer);
		TeamTypes eLoopTeam = loopPlayer.getTeam();

		if (!loopPlayer.isAlive())
			continue;

		if (eLoopTeam == thisTeam)
			continue;

		if (ShouldIgnorePlayer(ePlayer))
			continue;

		//for each unit
		int iLoop = 0;
		for (CvUnit* pLoopUnit = loopPlayer.firstUnit(&iLoop); pLoopUnit != NULL; pLoopUnit = loopPlayer.nextUnit(&iLoop))
		{
			//with a saved state, use the saved units and those we guess at, not the ones that are visible by now
			bool bSaved = bRestore && m_knownUnits.find(std::make_pair(pLoopUnit->getOwner(), pLoopUnit->GetID())) != m_knownUnits.end();
			if (bRestore && !bSaved && pLoopUnit->plot() && pLoopUnit->plot()->isVisible(thisTeam))
				continue;

			if (UpdateDangerSingleUnit(pLoopUnit, bSaved, plotsToIgnoreForZOC))
			{
				//a unit we only guess at is not known, so that we can't follow it when it leaves
				if ((bTurnChange || bWarChange) && pLoopUnit->plot()->isVisible(thisTeam))
					m_knownUnits.insert(std::make_pair(pLoopUnit->getOwner(), pLoopUnit->GetID()));
				AddFogDanger(pLoopUnit->plot(), eLoopTeam, 2, false);
			}
		}

		// for each city
		for (CvCity* pLoopCity = loopPlayer.firstCity(&iLoop); pLoopCity != NULL; pLoopCity = loopPlayer.nextCity(&iLoop))
		{
			if (ShouldIgnoreCity(pLoopCity, false))
				continue;

			bool bIndirectFireAllowed = false; //this is an OUT parameter ...
			int iRange = pLoopCity->getBombardRange(bIndirectFireAllowed);
			CvPlot* pCityPlot = pLoopCity->plot();
			for (int i = RING0_PLOTS; i < RING_PLOTS[iRange]; i++)
			{
				CvPlot* pLoopPlot = iterateRingPlots(pCityPlot, i);
				if (pLoopPlot)
				{

					if (!bIndirectFireAllowed && !pCityPlot->canSeePlot(pLoopPlot, NO_TEAM, iRange, NO_DIRECTION))
						continue;
					AssignCityDangerValue(pLoopCity, pLoopPlot);
				}
			}

			AddFogDanger(pLoopCity->plot(), eLoopTeam, 3, true);
		}
	}

	// now compare the new known units with the previous known units
	if (bTurnChange)
	{
		for (UnitSet::iterator it = knownUnitsPrevUpdate.begin(); it != knownUnitsPrevUpdate.end(); ++it)
		{
			//might have made peace ...
			if (ShouldIgnorePlayer(it->first))
				continue;

			if (m_knownUnits.find(*it) == m_knownUnits.end())
			{
				//it's still there, but moved out of sight - nevertheless count it, a human would do that as well
				CvUnit* pVanishedUnit = GET_PLAYER(it->first).getUnit(it->second);

				//do not add it to the known units though, so next turn we will have forgotten about it
				//skip a unit that was already counted in a city or camp
				if (pVanishedUnit && ShouldIgnoreUnit(pVanishedUnit, false))
				{
					if (UpdateDangerSingleUnit(pVanishedUnit, true, plotsToIgnoreForZOC))
						m_vanishedUnits.insert(*it);
				}
			}
		}
	}
	else if ((bRestore && m_bVanishedUnitsPlaced) || MOD_VOX_TACTICAL_AIR_SEARCH)
	{
		for (UnitSet::iterator it = m_vanishedUnits.begin(); it != m_vanishedUnits.end(); ++it)
		{
			if (ShouldIgnorePlayer(it->first))
				continue;

			CvUnit* pVanishedUnit = GET_PLAYER(it->first).getUnit(it->second);
			// A cargo sight change can force a rebuild during the turn. Keep the remembered city aircraft.
			if (pVanishedUnit && ((bRestore && m_bVanishedUnitsPlaced) || (pVanishedUnit->getDomainType() == DOMAIN_AIR && !IsKnownAttacker(pVanishedUnit))))
				UpdateDangerSingleUnit(pVanishedUnit, true, plotsToIgnoreForZOC);
		}
	}

	for(int iPlotLoop = 0; iPlotLoop < GC.getMap().numPlots(); iPlotLoop++)
	{
		CvPlot* pPlot = GC.getMap().plotByIndexUnchecked(iPlotLoop);

		if(pPlot->isRevealed(thisTeam))
		{
			//remember the plot based damage, but it depends on the unit's promotions also, so we won't apply it directly
			int iPlotDamage = 0;
			if (pPlot->getFeatureType() != NO_FEATURE)
				iPlotDamage += (GC.getFeatureInfo(pPlot->getFeatureType())->getTurnDamage());
			if (pPlot->getTerrainType() != NO_TERRAIN)
				iPlotDamage += (GC.getTerrainInfo(pPlot->getTerrainType())->getTurnDamage());

			if (pPlot->isWater())
			{
				CvCity* pOwner = pPlot->getEffectiveOwningCity();
				if (pOwner != NULL)
				{
					int iTempDamage = pPlot->getEffectiveOwningCity()->GetDeepWaterTileDamage();
					if (iTempDamage > 0)
					{
						//only affected BY adjacent plots
						for (int iI = 0; iI < NUM_DIRECTION_TYPES; iI++)
						{
							CvPlot* pAdjacentPlot = plotDirection(pPlot->getX(), pPlot->getY(), ((DirectionTypes)iI));

							if (pAdjacentPlot != NULL && pAdjacentPlot->isWater() && pAdjacentPlot->getEffectiveOwningCity() == pOwner && pAdjacentPlot->isBeingWorked())
							{
								iPlotDamage += iTempDamage;
								break;
							}
						}
					}
				}
			}

			//will we take damage here for sure?
			m_DangerPlots[iPlotLoop].m_bFlatPlotDamage = (iPlotDamage>0);

			ImprovementTypes eImprovement = pPlot->getRevealedImprovementType(thisTeam);
			if(eImprovement != NO_IMPROVEMENT)
			{
				int iDamage = GC.getImprovementInfo(eImprovement)->GetNearbyEnemyDamage();
				if (iDamage > /*10 in CP, 5 in VP*/ GD_INT_GET(ENEMY_HEAL_RATE) && !ShouldIgnoreCitadel(pPlot, false))
				{
					//citadel only affects adjacent plots, not this plot
					for(int iI = 0; iI < NUM_DIRECTION_TYPES; iI++)
					{
						CvPlot* pAdjacentPlot = plotDirection(pPlot->getX(), pPlot->getY(), ((DirectionTypes)iI));

						if(pAdjacentPlot != NULL)
							//unlike the rest, citadel damage applies with 100% certainty, so add twice the amount to drive the point home
							m_DangerPlots[pAdjacentPlot->GetPlotIndex()].m_iImprovementDamage += iDamage*2;
					}
				}

				//if we know there's a camp with units there but we can't see it, assume some danger
				ImprovementTypes eCamp = (ImprovementTypes)GD_INT_GET(BARBARIAN_CAMP_IMPROVEMENT);
				if (eImprovement == eCamp && !pPlot->isVisible(thisTeam))
					AddFogDanger(pPlot, BARBARIAN_TEAM, 3, false);
			}
		}
	}
}

/// Return the maximum amount of damage that could be dealt to a non-specific unit at this plot
int CvDangerPlots::GetDanger(const CvPlot& Plot, bool bFixedDamageOnly)
{
	if(m_DangerPlots.empty())
		return 0;

	return m_DangerPlots[Plot.GetPlotIndex()].GetDanger(bFixedDamageOnly);
}

/// Return the maximum amount of damage a city could take at this plot
int CvDangerPlots::GetDanger(const CvCity* pCity, const CvUnit* pPretendGarrison, const SUnitIDValueContainer& unitDamageDealt)
{
	if(m_DangerPlots.empty() || !pCity)
		return 0;

	return m_DangerPlots[pCity->plot()->GetPlotIndex()].GetDanger(pCity, pPretendGarrison, unitDamageDealt);
}

/// The part of an attacker's damage that our interceptors could stop: all of it for an aircraft, less its chance to evade them
int CvDangerPlots::GetInterceptableDamage(const CvUnit* pAttacker, int iDamage)
{
	if (pAttacker->getDomainType() != DOMAIN_AIR)
		return 0;

	return iDamage * (100 - min(100, pAttacker->evasionProbability())) / 100;
}

/// Lowers the danger by the damage our interceptors are expected to stop. Danger already adds up every aircraft in range although each
/// strikes only once, so every strike gets the full chance and nobody counts how many interceptions are left. The cap keeps one very
/// good interceptor from hiding any number of bombers.
int CvDangerPlots::ApplyAirCover(int iDanger, int iAirDamage, int iCoverChance)
{
	return iDanger - iAirDamage * range(iCoverChance, 0, (int)MAX_AIR_COVER_CHANCE) / 100;
}

/// Applies an enemy missile to the unit it would hit in a friendly city. Like combat, it picks the best defender, which can differ from the garrison.
/// Returns that unit and its damage, or NULL if the attacker sees no surviving defender. The caller keeps the defenders and their damage for the next missile.
const CvUnit* CvDangerPlots::ApplyMissileToCity(const CvCity* pCity, const CvUnit* pMissile, int iMissileSelfDamage, const CvUnit* pPretendGarrison,
	std::vector<SPlacedUnit>& defenders, int& iGarrisonHPLeft, int& iDamage)
{
	iDamage = 0;
	CvPlot* pCityPlot = pCity->plot();
	if (defenders.empty())
	{
		CvCombatPlacement().getUnitsAt(pCityPlot, defenders);

		// A unit that would move in replaces the defender of its own domain. Insert it where the plot would list it.
		if (pPretendGarrison && pPretendGarrison->getTeam() == pCity->getTeam() && pPretendGarrison->plot() != pCityPlot)
		{
			size_t iInsert = 0;
			for (size_t i = 0; i < defenders.size(); )
			{
				const CvUnit* pDefender = defenders[i].pUnit;
				if (pDefender->IsCanDefend() && pDefender->getDomainType() == pPretendGarrison->getDomainType())
				{
					defenders.erase(defenders.begin() + i);
					continue;
				}
				++i;
				if (isBeforeUnitCycle(pDefender, pPretendGarrison))
					iInsert = i;
			}
			defenders.insert(defenders.begin() + iInsert, SPlacedUnit(pPretendGarrison, pCityPlot, pPretendGarrison->getMoves(), false));
		}
	}

	const CvUnit* pGarrison = pCity->GetGarrisonedUnit();
	std::vector<SPlacedUnit> targets;
	for (size_t i = 0; i < defenders.size(); ++i)
	{
		// The garrison also shares the damage of other attacks on the city
		if (defenders[i].pUnit == pGarrison)
			defenders[i].iExtraDamage = pGarrison->GetCurrHitPoints() - iGarrisonHPLeft;
		// A submarine that the attacker cannot see is no target
		if (!defenders[i].pUnit->isInvisible(pMissile->getTeam(), false))
			targets.push_back(defenders[i]);
	}

	const CvUnit* pTarget = pCityPlot->getBestDefender(NO_PLAYER, NO_PLAYER, pMissile, false, false, false, false, NULL, &targets);
	for (size_t i = 0; i < defenders.size(); ++i)
	{
		if (!pTarget || defenders[i].pUnit != pTarget)
			continue;

		int iUnusedReferenceVariable = 0;
		iDamage = pMissile->GetAirCombatDamage(pTarget, NULL, 0, iUnusedReferenceVariable, false, iMissileSelfDamage, defenders[i].iExtraDamage, pCityPlot);
		defenders[i].iExtraDamage += iDamage;
		if (pTarget == pGarrison)
			iGarrisonHPLeft -= iDamage;
	}
	return pTarget;
}

/// Hands the full danger and its aircraft part to a caller that applies the cover itself, or applies the cover from the live board
int CvDangerPlots::FinishUnitDanger(const CvPlot& Plot, const CvUnit* pUnit, const SUnitIDValueContainer& unitDamageDealt, int iExtraDamage, int iDanger, int iAirDamage, int* piAirDamage) const
{
	if (piAirDamage)
	{
		*piAirDamage = iAirDamage;
		return iDanger;
	}
	if (iAirDamage <= 0)
		return iDanger;

	return ApplyAirCover(iDanger, iAirDamage, Plot.GetAirCoverChance(m_ePlayer, pUnit, MAX_AIR_COVER_CHANCE, unitDamageDealt, iExtraDamage));
}

/// Return the maximum amount of damage a unit could take at this plot
int CvDangerPlots::GetDanger(const CvPlot& Plot, const CvUnit* pUnit, const SUnitIDValueContainer& extraUnitDamage, int iExtraDamage, AirActionType iAirAction, CDangerCache* pCache, int* piAirDamage)
{
	if (piAirDamage)
		*piAirDamage = 0;
	if (!pUnit)
		return 0;

	int iAirDamage = 0;

	// Vox Deorum: only the opted-in first starting query collects attacker shares.
	if (gVoxRlDangerTraceEnabled)
	{
		VoxRlStartingDangerTrace* pTrace = VoxRlStartingDangerTrace::Claim(m_ePlayer, *pUnit, Plot);
		if (pTrace != NULL)
		{
			const int iDanger = m_DangerPlots.empty() ? 0 :
				m_DangerPlots[Plot.GetPlotIndex()].GetUnitDanger<true>(pUnit, extraUnitDamage, iExtraDamage, iAirAction, pTrace, pCache, NULL, &iAirDamage);
			//the shares and their total leave out our interceptors
			pTrace->SetTotal(iDanger);
			return FinishUnitDanger(Plot, pUnit, extraUnitDamage, iExtraDamage, iDanger, iAirDamage, piAirDamage);
		}
	}
	if (m_DangerPlots.empty())
		return 0;
	const int iDanger = m_DangerPlots[Plot.GetPlotIndex()].GetDanger(pUnit, extraUnitDamage, iExtraDamage, iAirAction, pCache, NULL, &iAirDamage);
	return FinishUnitDanger(Plot, pUnit, extraUnitDamage, iExtraDamage, iDanger, iAirDamage, piAirDamage);
}

std::vector<CvUnit*> CvDangerPlots::GetPossibleAttackers(const CvPlot& Plot, TeamTypes eTeamForVisibilityCheck) const
{
	if(m_DangerPlots.empty())
		return std::vector<CvUnit*>();

	return m_DangerPlots[Plot.GetPlotIndex()].GetPossibleAttackers(eTeamForVisibilityCheck);
}

// Vox Deorum: the known enemy units that can move onto the plot this turn, in its native domain, melee or ranged. Unlike the
// attackers, a ranged unit counts only where it can move, not where it can shoot. Dead units are left out.
std::vector<CvUnit*> CvDangerPlots::GetPossibleCapturers(const CvPlot& Plot) const
{
	std::vector<CvUnit*> vResult;
	if (m_DangerPlots.empty())
		return vResult;

	const DangerUnitVector& vCaptureUnits = m_DangerPlots[Plot.GetPlotIndex()].m_apCaptureUnits;
	for (DangerUnitVector::const_iterator it = vCaptureUnits.begin(); it != vCaptureUnits.end(); ++it)
	{
		CvUnit* pUnit = GET_PLAYER(it->first).getUnit(it->second);
		if (pUnit && !pUnit->isDelayedDeath() && !pUnit->IsDead())
			vResult.push_back(pUnit);
	}
	return vResult;
}

/// How often do plots that we cannot see count as a possible threat to this plot? The same hidden plot can count for several known enemies.
int CvDangerPlots::GetFogCount(const CvPlot& Plot) const
{
	if (m_DangerPlots.empty())
		return 0;

	return m_DangerPlots[Plot.GetPlotIndex()].m_iFogCount;
}

// Cargo loses its automatic concealment only while the observer can detect the transport itself.
bool CvDangerPlots::IsAircraftDetected(const CvUnit* unit, TeamTypes team)
{
	if (!unit->isCargo())
		return !unit->isInvisible(team, false);
	const CvUnit* ship = unit->getTransportUnit();
	return ship && ship->plot() && ship->plot()->isVisible(team) && !ship->isInvisible(team, false)
		&& !unit->isInvisible(team, false, false);
}

// Detection may have changed since this plot was built, including in the middle of a turn.
CvUnit* CvDangerPlotContents::GetAttacker(PlayerTypes owner, int id) const
{
	CvUnit* unit = GET_PLAYER(owner).getUnit(id);
	if (unit && unit->getDomainType() == DOMAIN_AIR && MOD_VOX_TACTICAL_AIR_SEARCH && m_observerTeam != NO_TEAM
		&& !CvDangerPlots::IsAircraftDetected(unit, (TeamTypes)m_observerTeam))
		return NULL;
	return unit;
}

// Use only aircraft that contributed to this forecast, including its one-turn memory.
std::vector<const CvUnit*> CvDangerPlots::GetKnownAircraft() const
{
	std::vector<const CvUnit*> result;
	for (UnitSet::const_iterator it = m_aircraft.begin(); it != m_aircraft.end(); ++it)
	{
		const CvUnit* unit = GET_PLAYER(it->first).getUnit(it->second);
		if (unit && !unit->IsDead() && !unit->isDelayedDeath() && unit->plot()
			&& IsAircraftDetected(unit, GET_PLAYER(m_ePlayer).getTeam()))
			result.push_back(unit);
	}
	return result;
}

bool CvDangerPlots::IsKnownAttacker(const CvUnit* pUnit) const
{
	if (m_DangerPlots.empty()  || !pUnit || !pUnit->IsCanAttack())
		return false;

	return m_knownUnits.find(std::make_pair(pUnit->getOwner(), pUnit->GetID())) != m_knownUnits.end();
}

bool CvDangerPlots::AddKnownAttacker(const CvUnit* pUnit)
{
	if (m_DangerPlots.empty()  || !pUnit || !pUnit->IsCanAttack())
		return false;

	if (IsKnownAttacker(pUnit))
		return false;
	if (MOD_VOX_TACTICAL_AIR_SEARCH && pUnit->getDomainType() == DOMAIN_AIR && pUnit->isCargo()
		&& !IsAircraftDetected(pUnit, GET_PLAYER(m_ePlayer).getTeam()))
		return false;

	// Vox Deorum: capture stages the discovery inputs immediately before
	// AddKnownAttacker consumes them, and records the incremental
	// operation in knownAttackerRange after the call.
	#if defined(MOD_IPC_CHANNEL)
	const bool bStagedDiscovery = MOD_IPC_CHANNEL && gVoxRlCaptureEnabled &&
		VoxRlCapture::GetInstance().OnDangerDiscoveryBegin(*this, pUnit);
	#endif
	UpdateDangerSingleUnit(pUnit, false, PlotIndexContainer()); //for simplicity, assume no ZOC by owned units
	m_knownUnits.insert(std::make_pair(pUnit->getOwner(), pUnit->GetID()));
	#if defined(MOD_IPC_CHANNEL)
	if (bStagedDiscovery) VoxRlCapture::GetInstance().OnDangerDiscoveryEnd(*this);
	#endif
	return true;
}

/// Should this player be ignored when creating the danger plots?
bool CvDangerPlots::ShouldIgnorePlayer(PlayerTypes ePlayer)
{
	//if one is major and the other a minor (but no barbarian)
	if(GET_PLAYER(m_ePlayer).isMinorCiv() != GET_PLAYER(ePlayer).isMinorCiv() && !GET_PLAYER(ePlayer).isBarbarian() && !GET_PLAYER(m_ePlayer).isBarbarian())
	{
		CvPlayer* pMinor = NULL;
		CvPlayer* pMajor = NULL;

		if(GET_PLAYER(m_ePlayer).isMinorCiv())
		{
			pMinor = &GET_PLAYER(m_ePlayer);
			pMajor = &GET_PLAYER(ePlayer);
		}
		else
		{
			pMinor = &GET_PLAYER(ePlayer);
			pMajor = &GET_PLAYER(m_ePlayer);
		}

		if(pMinor->GetMinorCivAI()->IsFriends(pMajor->GetID()))
		{
			return true;
		}

		// if we're a major, we should ignore minors that are not at war with us
		if (!GET_PLAYER(m_ePlayer).isMinorCiv())
		{
			TeamTypes eMajorTeam = pMajor->getTeam();
			TeamTypes eMinorTeam = pMinor->getTeam();
			if (!GET_TEAM(eMajorTeam).isAtWar(eMinorTeam))
			{
				return true;
			}
		}
	}

	//ignore if at peace
	if ( !GET_TEAM(GET_PLAYER(m_ePlayer).getTeam()).isAtWar(GET_PLAYER(ePlayer).getTeam()) )
		 return true;

	return false;
}

/// Should this unit be ignored when creating the danger plots?
bool CvDangerPlots::ShouldIgnoreUnit(const CvUnit* pUnit, bool bIgnoreVisibility)
{
	//watch out: if this is called for a half-initialized unit, the pointer may be valid but the plot invalid
	if(m_DangerPlots.empty() || m_ePlayer==NO_PLAYER || !pUnit || !pUnit->plot())
		return true;

	if(!pUnit->IsCanAttack())
		return true;

	if (MOD_VOX_TACTICAL_AIR_SEARCH && pUnit->getDomainType() == DOMAIN_AIR
		? !IsAircraftDetected(pUnit, GET_PLAYER(m_ePlayer).getTeam())
		: pUnit->isInvisible(GET_PLAYER(m_ePlayer).getTeam(), false))
		return true;

	//a land unit in a revealed city or camp that we can't see. count it anyway (for AI), humans would guess so
	if (pUnit->getDomainType() == DOMAIN_LAND && !GET_PLAYER(m_ePlayer).isHuman(ISHUMAN_AI_UNITS))
	{
		TeamTypes eTeam = GET_PLAYER(m_ePlayer).getTeam();
		bIgnoreVisibility |= pUnit->plot()->isCity() && pUnit->plot()->isRevealed(eTeam);
		bIgnoreVisibility |= pUnit->plot()->getRevealedImprovementType(eTeam) == GD_INT_GET(BARBARIAN_CAMP_IMPROVEMENT);
	}

	if(!pUnit->plot()->isVisible(GET_PLAYER(m_ePlayer).getTeam()) && !bIgnoreVisibility)
		return true;

	return false;
}

/// Should this city be ignored when creating the danger plots?
bool CvDangerPlots::ShouldIgnoreCity(const CvCity* pCity, bool bIgnoreVisibility)
{
	//ignore nonexistent cities
	if(!pCity)
		return true;

	//never ignore then
	if (bIgnoreVisibility)
		return false;

	//ignore if neither the city plot nor an adjacent plot is revealed
	TeamTypes eTeam = GET_PLAYER(m_ePlayer).getTeam();
	return !pCity->isRevealed(eTeam, false, true);
}

/// Should this city be ignored when creating the danger plots?
bool CvDangerPlots::ShouldIgnoreCitadel(CvPlot* pCitadelPlot, bool bIgnoreVisibility)
{
	//ignore nonexistent citadels
	if(!pCitadelPlot)
		return true;

	//never ignore then
	if (bIgnoreVisibility)
		return false;

	// ignore unseen citadels
	if(!pCitadelPlot->isRevealed(GET_PLAYER(m_ePlayer).getTeam()))
		return true;

	// cannot be pillaged
	if (pCitadelPlot->IsImprovementPillaged())
		return true;

	// our own citadels aren't dangerous
	PlayerTypes eOwner = pCitadelPlot->getOwner();
	if(eOwner == m_ePlayer)
		return true;

	// must be at war
	if(eOwner != NO_PLAYER && !atWar(GET_PLAYER(m_ePlayer).getTeam(), GET_PLAYER(eOwner).getTeam()))
		return true;

	return false;
}

//	-----------------------------------------------------------------------------------------------
/// Contains the calculations to do the danger value for the plot according to the unit
void CvDangerPlots::AssignUnitDangerValue(const CvUnit* pUnit, CvPlot* pPlot)
{
	if (m_DangerPlots.empty() || !pUnit || !pPlot)
		return;

	DangerUnitVector& v = m_DangerPlots[pPlot->GetPlotIndex()].m_apUnits;
	DangerUnitVector::value_type element(pUnit->getOwner(), pUnit->GetID());

	//it may happen that we try to add an attacker that is already noted
	//the IsKnownAttacker() does not contain the units we didn't want to remember for next turn
	//because technically they are invisible, AI only tracks them because they were visible the turn before
	//but now we rediscovered the attacker. so, do a double check:
	if (std::find(v.begin(),v.end(),element) == v.end())
		v.push_back(element);
}

//	-----------------------------------------------------------------------------------------------
/// Contains the calculations to do the danger value for the plot according to the city
void CvDangerPlots::AssignCityDangerValue(const CvCity* pCity, CvPlot* pPlot)
{
	if (m_DangerPlots.empty() || !pCity || !pPlot)
		return;

	m_DangerPlots[pPlot->GetPlotIndex()].m_apCities.push_back( std::make_pair(pCity->getOwner(),pCity->GetID()) );
}

///
template<typename DangerPlots, typename Visitor>
void CvDangerPlots::Serialize(DangerPlots& dangerPlots, Visitor& visitor)
{
	visitor(dangerPlots.m_ePlayer);
	visitor(dangerPlots.m_knownUnits);
	//Read and Write handle m_vanishedUnits, which also carries the saved state
}

/// the build turn and flags of the plots as one number, or -1 if they were never built
int CvDangerPlots::GetStateForSave() const
{
	//a loaded state that was not used yet stays valid
	if (m_iTurnBuilt == -1)
		return m_iStateFromSave;

	return m_iTurnBuilt * SAVED_TURN + (m_bVanishedUnitsPlaced ? SAVED_VANISHED_UNITS : 0) + (m_bDirty ? SAVED_DIRTY : 0);
}

/// reads in danger plots info
void CvDangerPlots::Read(FDataStream& kStream)
{
	CvStreamLoadVisitor serialVisitor(kStream);
	CvDangerPlots::Serialize(*this, serialVisitor);
	kStream >> m_vanishedUnits;

	//take the state out of the units again, see Write. NO_PLAYER sorts first
	m_iStateFromSave = -1;
	if (!m_vanishedUnits.empty() && m_vanishedUnits.begin()->first == NO_PLAYER)
	{
		m_iStateFromSave = m_vanishedUnits.begin()->second;
		m_vanishedUnits.erase(m_vanishedUnits.begin());
	}
	m_iTurnLoaded = GC.getGame().getGameTurn();

	//need to update, after all only the known units were serialized
	m_bDirty = true;
	//use this as a marker for the update mode
	m_iTurnBuilt = -1;
}

/// writes out danger plots info
void CvDangerPlots::Write(FDataStream& kStream) const
{
	CvStreamSaveVisitor serialVisitor(kStream);
	CvDangerPlots::Serialize(*this, serialVisitor);

	//store the state as a vanished unit of NO_PLAYER, which no real unit can be. this keeps the savegame format
	UnitSet vanishedUnits = m_vanishedUnits;
	int iState = GetStateForSave();
	if (iState != -1)
		vanishedUnits.insert(std::make_pair(NO_PLAYER, iState));
	kStream << vanishedUnits;
}

FDataStream& operator>>(FDataStream& stream, CvDangerPlots& dangerPlots)
{
	dangerPlots.Read(stream);
	return stream;
}
FDataStream& operator<<(FDataStream& stream, const CvDangerPlots& dangerPlots)
{
	dangerPlots.Write(stream);
	return stream;
}

//	-----------------------------------------------------------------------------------------------
void CvDangerPlots::SetDirty()
{
	m_bDirty = true;

	// Vox Deorum: capture records the pending dirty danger event; the next
	// refresh consumes it.
	#if defined(MOD_IPC_CHANNEL)
	if (MOD_IPC_CHANNEL && gVoxRlCaptureEnabled) VoxRlCapture::GetInstance().NoteDangerDirty(m_ePlayer);
	#endif
}

// Get the maximum damage a non-specified unit could receive at this plot in the next turn
int CvDangerPlotContents::GetDanger(bool bFixedDamageOnly)
{
	if (!m_pPlot)
		return 0;

	int iPlotDamage = m_iImprovementDamage;
	
	// Damage from terrain & features (eg fallout) - since we don't know the unit, just assume 20
	if (m_bFlatPlotDamage)
		iPlotDamage += 20;

	if (bFixedDamageOnly)
		return iPlotDamage;

	//now add the contribution from units, ignore cities & fog, this is just an estimation anyway
	for (DangerUnitVector::iterator it = m_apUnits.begin(); it < m_apUnits.end(); ++it)
	{
		CvUnit* pUnit = GetAttacker(it->first, it->second);

		if ( !pUnit || pUnit->isDelayedDeath() || pUnit->IsDead())
		{
			continue;
		}

		int iUnusedReferenceVariable = 0;
		CvPlot* pAttackerPlot = NULL;
		if (pUnit->IsCanAttackRanged())
		{
			if (pUnit->getDomainType() == DOMAIN_AIR)
			{
				iPlotDamage += pUnit->GetAirCombatDamage(NULL, NULL, 0, iUnusedReferenceVariable, false, 0, 0, m_pPlot, NULL, true);
			}
			else
			{
				iPlotDamage += pUnit->GetRangeCombatDamage(NULL, NULL, 0, iUnusedReferenceVariable, false, 0, 0, m_pPlot, NULL, true, true);
			}
		}
		else
		{
			if (m_pPlot->isAdjacent(pUnit->plot()))
				pAttackerPlot = pUnit->plot();

			//we don't know the defender strength, so assume it's equal to attacker strength!
			int iSelfDamage = 0;
			iPlotDamage += pUnit->getMeleeCombatDamage(
				pUnit->GetMaxAttackStrength(pAttackerPlot, m_pPlot, NULL, true, true),
				pUnit->GetBaseCombatStrength()*100,
				iSelfDamage,
				false, NULL);

			if (pUnit->isRangedSupportFire())
			{
				iPlotDamage += pUnit->GetRangeCombatDamage(NULL, NULL, 0, iUnusedReferenceVariable, false, 0, 0, m_pPlot, pAttackerPlot, true, true);
			}
		}
	}
		
	return iPlotDamage;
}

// Vox Deorum: estimates air danger without collecting diagnostics.
int CvDangerPlotContents::GetAirUnitDamage(const CvUnit* pUnit, AirActionType iAirAction)
{
	return GetAirDanger<false>(pUnit, iAirAction, NULL);
}

// Vox Deorum: uses the same preferred sweep or interception when tracing its damage.
template<bool Trace>
int CvDangerPlotContents::GetAirDanger(const CvUnit* pUnit, AirActionType iAirAction, VoxRlStartingDangerTrace* pTrace)
{
	if (pUnit->getDomainType() != DOMAIN_AIR || pUnit->isSuicide())
		return 0;
	
	if (iAirAction == AIR_ACTION_INTERCEPT) // Max damage from a potential air sweep against our intercept
	{
		int iBestAirSweepDamage = 0;
		int iCurrentAirSweepDamage = 0;
		const CvUnit* pBestSweeper = NULL; // Vox Deorum: keeps the identity of the winning sweep for the trace.
		for (DangerUnitVector::iterator it = m_apUnits.begin(); it < m_apUnits.end(); ++it)
		{
			CvUnit* pAttacker = GetAttacker(it->first, it->second);

			if (!pAttacker || !pAttacker->canAirSweep() || pAttacker->isDelayedDeath() || pAttacker->IsDead())
				continue;

			int iAttackerStrength = pAttacker->GetMaxRangedCombatStrength(pUnit, /*pCity*/ NULL, true);
			iAttackerStrength *= (100 + pAttacker->GetAirSweepCombatModifier());
			iAttackerStrength /= 100;

			int iDefenderStrength = pUnit->GetMaxRangedCombatStrength(pAttacker, /*pCity*/ NULL, false);
			int iAttackerDamageTaken = 0;
			iCurrentAirSweepDamage = pAttacker->getMeleeCombatDamage(iAttackerStrength, iDefenderStrength, iAttackerDamageTaken,
				/*bIncludeRand*/ false, pUnit);

			if (iCurrentAirSweepDamage > iBestAirSweepDamage)
			{
				iBestAirSweepDamage = iCurrentAirSweepDamage;
				if (Trace) pBestSweeper = pAttacker;
			}
		}
		if (Trace && pBestSweeper != NULL) pTrace->AddUnit(*pBestSweeper, iBestAirSweepDamage);
		return iBestAirSweepDamage;
	}
	else
	{
		CvUnit* pInterceptor = m_pPlot->GetBestInterceptor(pUnit->getOwner(), pUnit);
		if (pInterceptor)
		{
			// Air sweeps take modified damage from interceptors
			if (iAirAction == AIR_ACTION_SWEEP)
			{
				if (pInterceptor->getDomainType() != DOMAIN_AIR)
				{
					const int iDamage = (pInterceptor->GetInterceptionDamage(pUnit, false, m_pPlot) * (100 + /*-50*/ GD_INT_GET(AIR_SWEEP_INTERCEPTION_DAMAGE_MOD)))/100;
					if (Trace) pTrace->AddUnit(*pInterceptor, iDamage);
					return iDamage;
				}
				else
				{
					int iAttackerStrength = pUnit->GetMaxRangedCombatStrength(pInterceptor, /*pCity*/ NULL, true);
					iAttackerStrength *= (100 + pUnit->GetAirSweepCombatModifier());
					iAttackerStrength /= 100;
					int iDefenderStrength = pInterceptor->GetMaxRangedCombatStrength(pUnit, /*pCity*/ NULL, false);
					int iDamageDealt = 0; // referemce variable
					int iReceiveDamage = pInterceptor->getMeleeCombatDamage(iDefenderStrength, iAttackerStrength, iDamageDealt,
						/*bIncludeRand*/ false, pUnit);
					if (iReceiveDamage >= pUnit->GetCurrHitPoints() && iDamageDealt >= pInterceptor->GetCurrHitPoints())
					{
						if (iDamageDealt + pInterceptor->getDamage() > iReceiveDamage + pUnit->getDamage())
						{
							iReceiveDamage = pUnit->GetCurrHitPoints() - 1;
						}
					}
					if (Trace) pTrace->AddUnit(*pInterceptor, iReceiveDamage);
					return iReceiveDamage;
				}
			}
			else
			{
				// Always assume interception is successful
				const int iDamage = pInterceptor->GetInterceptionDamage(pUnit, false);
				if (Trace) pTrace->AddUnit(*pInterceptor, iDamage);
				return iDamage;
			}
		}
	}

	return 0;
}

// Get the maximum damage unit could receive at this plot in the next turn (update this with CvUnitCombat changes!)
int CvDangerPlotContents::GetDanger(const CvUnit* pUnit, const SUnitIDValueContainer& extraUnitDamage, int iExtraDamage, AirActionType iAirAction, CDangerCache* pCache, const CvTacticalPosition* plan, int* piAirDamage)
{
	return GetUnitDanger<false>(pUnit, extraUnitDamage, iExtraDamage, iAirAction, NULL, pCache, plan, piAirDamage);
}

// Vox Deorum: records shares at the point where the native unit forecast charges them.
template<bool Trace>
int CvDangerPlotContents::GetUnitDanger(const CvUnit* pUnit, const SUnitIDValueContainer& extraUnitDamage,
	int iExtraDamage, AirActionType iAirAction, VoxRlStartingDangerTrace* pTrace, CDangerCache* pCache, const CvTacticalPosition* plan, int* piAirDamage)
{
	if (piAirDamage)
		*piAirDamage = 0;
	if (!m_pPlot || !pUnit)
		return 0;

	// Air units only take damage from interceptions
	if (pUnit->getDomainType() == DOMAIN_AIR)
		return GetAirDanger<Trace>(pUnit, iAirAction, pTrace);

	//otherwise calculate from scratch
	int iPlotDamage = 0;
	int iAirDamage = 0; //what our interceptors could stop

	CvCity* pFriendlyCity = m_pPlot->isFriendlyCity(*pUnit) ? m_pPlot->getPlotCity() : NULL;

	// Civilians can be captured
	if (pUnit->IsCivilianUnit())
	{
		// If plot contains an enemy unit, mark it as max danger
		// (a defender that a tactical position saw escape no longer occupies its live plot)
		const CvTacticalPlot* planned = plan ? plan->getTactPlot(m_pPlot->GetPlotIndex()) : NULL;
		if (planned ? planned->getEnemyUnit() != NULL : m_pPlot->isEnemyUnit(pUnit->getOwner(),true,true))
		{
			// Vox Deorum: identify the occupant behind the capture sentinel when tracing.
			if (Trace)
			{
				for (int i = 0; i < m_pPlot->getNumUnits(); ++i)
				{
					const CvUnit* pAttacker = m_pPlot->getUnitByIndex(i);
					if (CvPlot::IsEnemyUnitFor(pAttacker, pUnit->getTeam(), true))
					{
						pTrace->AddUnit(*pAttacker, MAX_INT);
						break;
					}
				}
			}
			return MAX_INT;
		}

		if (pFriendlyCity)
		{
			// Can't hide in a city forever
			if (pFriendlyCity->isInDangerOfFalling())
				return MAX_INT;
			else
				return 0;
		}

		//need to differentiate between plots that the enemy can move into and those merely under ranged attack
		for (DangerUnitVector::iterator it = m_apCaptureUnits.begin(); it < m_apCaptureUnits.end(); ++it)
		{
			CvUnit* pAttacker = GetAttacker(it->first, it->second);
			if (pAttacker && !pAttacker->isDelayedDeath() && !pAttacker->IsDead())
			{
				if (Trace) pTrace->AddUnit(*pAttacker, MAX_INT);
				return MAX_INT;
			}
		}

		//attacks are less important for civilians ...
		for (DangerUnitVector::iterator it = m_apUnits.begin(); it < m_apUnits.end(); ++it)
		{
			CvUnit* pAttacker = GetAttacker(it->first, it->second);
			if ( pAttacker && !pAttacker->isDelayedDeath() && !pAttacker->IsDead() )
			{
				int iDummy = 0;
				int iDamage = TacticalAIHelpers::GetSimulatedDamageFromAttackOnUnit(pUnit, pAttacker, m_pPlot, DangerOrigin(pAttacker, plan), iDummy, false, plan ? extraUnitDamage.GetValue(it->second) : 0, 0, true);
				if (!m_pPlot->IsKnownVisibleToTeam(pAttacker->getTeam()))
					iDamage = (iDamage * 80) / 100; //there's a chance they won't spot us
				iPlotDamage += iDamage;
				iAirDamage += CvDangerPlots::GetInterceptableDamage(pAttacker, iDamage);
				if (Trace) pTrace->AddUnit(*pAttacker, iDamage);
			}
		}

		// Static damage
		iPlotDamage += m_iImprovementDamage;
		iPlotDamage += m_bFlatPlotDamage ? m_pPlot->getTurnDamage(pUnit->ignoreTerrainDamage(), pUnit->ignoreFeatureDamage(), pUnit->extraTerrainDamage(), pUnit->extraFeatureDamage()) : 0;

		// Potential damage from enemy units in fog 
		// Note: Visibility might have changed but tracking this is too expensive, this should be good enough
		iPlotDamage += m_iFogCount*FOG_DEFAULT_DANGER;

		// Damage from cities
		for (DangerCityVector::iterator it = m_apCities.begin(); it < m_apCities.end(); ++it)
		{
			CvCity* pCity = GET_PLAYER(it->first).getCity(it->second);
			if (!pCity || pCity->getTeam() == pUnit->getTeam())
				continue;

			const int iDamage = pCity->rangeCombatDamage(pUnit, false, m_pPlot);
			iPlotDamage += iDamage;
			if (Trace) pTrace->AddCity(*pCity, iDamage);
		}

		if (piAirDamage)
			*piAirDamage = iAirDamage;
		return iPlotDamage;
	}

	// Capturing a city with a garrisoned unit destroys the garrisoned unit
	if (pFriendlyCity)
	{
		std::vector<std::pair<const CvUnit*, int> > garrisonHits;
		int iCityDanger = GetCityDanger<Trace>(pFriendlyCity, pUnit, extraUnitDamage, 0, pTrace, plan, &garrisonHits);
		if (iCityDanger + pFriendlyCity->getDamage() < pFriendlyCity->GetMaxHitPoints() + 50) //add a margin for error
		{
			if (pUnit->CanGarrison())
			{
				// Reconstruct the amount of damage the garrison would absorb for the city
				int iUnitShare = (iCityDanger*2*pUnit->GetMaxHitPoints()) / pFriendlyCity->GetMaxHitPoints();
				if (Trace) pTrace->ScaleGarrisonShares(pUnit->GetMaxHitPoints(), pFriendlyCity->GetMaxHitPoints());

				// Missiles hit the garrison directly, so it takes their full damage
				for (size_t i = 0; i < garrisonHits.size(); ++i)
				{
					iUnitShare += garrisonHits[i].second;
					if (Trace) pTrace->AddUnit(*garrisonHits[i].first, garrisonHits[i].second);
				}

				// Damage from features
				return iUnitShare + m_iImprovementDamage;
			}
			else
			{
				if (Trace) pTrace->ScaleGarrisonShares(0, pFriendlyCity->GetMaxHitPoints());
				return 0;
			}
		}
		else
		{
			return MAX_INT;
		}
	}

	// Damage from units
	// EXTREMELY IMPORTANT THAT NO RNG IS USED FOR PREDICTION!
	// Otherwise a tooltip or similar can change the game state
	for (DangerUnitVector::iterator it = m_apUnits.begin(); it < m_apUnits.end(); ++it)
	{
		CvUnit* pAttacker = GetAttacker(it->first, it->second);
		if (!pAttacker || pAttacker->isDelayedDeath() || pAttacker->IsDead())
			continue;

		//there should be only very few of these, if any
		int iExtraAttackerDamage = extraUnitDamage.GetValue(it->second);
		if (iExtraAttackerDamage >= pAttacker->GetCurrHitPoints())
			continue;

		const CvPlot* pOrigin = DangerOrigin(pAttacker, plan);
		if (pOrigin != m_pPlot)
		{
			int iAttackerDamage = 0;
			int iEnemyRange = pAttacker->IsCanAttackRanged() ? pAttacker->GetRange() : 1;
			bool bOutOfRange = plotDistance(*m_pPlot, *pOrigin) > iEnemyRange;

			//if the attacker is not out of range, assume they need to move for the attack, so we don't know their plot
			//todo: consider whether the enemy units would block each other from attacking?
			const CvPlot* pFrom = bOutOfRange ? NULL : pOrigin;
			//an attacker that withdrew can strike back at the tile it left, which the live board still shows as occupied
			int iDamage = pCache && pOrigin == pAttacker->plot()
				? pCache->getAttackDamage(pUnit, pAttacker, m_pPlot, pFrom, iAttackerDamage, iExtraAttackerDamage, iExtraDamage)
				: TacticalAIHelpers::GetSimulatedDamageFromAttackOnUnit(pUnit, pAttacker, m_pPlot, pFrom, iAttackerDamage, false, iExtraAttackerDamage, iExtraDamage, true,
					NULL, NULL, m_pPlot == pAttacker->plot());

			//assume units will do AoE damage on move once per turn
			int iAoEDamage = pAttacker->getAoEDamageOnMove();
			if (iAoEDamage > 0)
			{
				iDamage += iAoEDamage;
			}

			if (!m_pPlot->IsKnownVisibleToTeam(pAttacker->getTeam()))
				iDamage = (iDamage * 80) / 100; //there's a chance they won't spot us

			if (iAttackerDamage >= pAttacker->GetCurrHitPoints() && !pAttacker->isSuicide())
				iDamage /= 2; //suicide attack with non suicide unit is unlikely

			iPlotDamage += iDamage;
			iAirDamage += CvDangerPlots::GetInterceptableDamage(pAttacker, iDamage);
			if (Trace) pTrace->AddUnit(*pAttacker, iDamage);
		}
	}

	// Damage from cities
	for (DangerCityVector::iterator it = m_apCities.begin(); it < m_apCities.end(); ++it)
	{

		CvCity* pCity = GET_PLAYER(it->first).getCity(it->second);
		if (!pCity || pCity->getTeam() == pUnit->getTeam())
			continue;

		//there should be only very few of these, if any
		int iExtraAttackerDamage = extraUnitDamage.GetValue(-it->second);
		if (iExtraAttackerDamage >= pCity->GetMaxHitPoints() - pCity->getDamage())
			continue;

		int iCityDamage = pCity->rangeCombatDamage(pUnit, false, m_pPlot, true);
		//if we cannot see a potential garrison, assume there is one ...
		if (!pCity->isVisible(pUnit->getTeam(), false))
			iCityDamage *= 2;

		iPlotDamage += iCityDamage;
		if (Trace) pTrace->AddCity(*pCity, iCityDamage);
	}

	// Potential damage from enemy units in fog 
	// Note: Visibility might have changed but tracking this is too expensive, this should be good enough
	iPlotDamage += m_iFogCount * FOG_DEFAULT_DANGER;

	// Damage from surrounding improvements (citadel) and the plot itself
	iPlotDamage += m_iImprovementDamage;
	iPlotDamage += m_bFlatPlotDamage ? m_pPlot->getTurnDamage(pUnit->ignoreTerrainDamage(), pUnit->ignoreFeatureDamage(), pUnit->extraTerrainDamage(), pUnit->extraFeatureDamage()) : 0;

	//done
	if (piAirDamage)
		*piAirDamage = iAirDamage;
	return iPlotDamage;
}

// Get the maximum damage city could receive this turn if it were in this plot
int CvDangerPlotContents::GetDanger(const CvCity* pCity, const CvUnit* pPretendGarrison, const SUnitIDValueContainer& extraUnitDamage, int iExtraSelfDamage, const CvTacticalPosition* plan)
{
	return GetCityDanger<false>(pCity, pPretendGarrison, extraUnitDamage, iExtraSelfDamage, NULL, plan);
}

// Vox Deorum: records the attacks that contribute to the native city forecast.
// pGarrisonHits lists the missile hits on the pretend garrison. Missiles hit the best defender and never the city.
template<bool Trace>
int CvDangerPlotContents::GetCityDanger(const CvCity* pCity, const CvUnit* pPretendGarrison,
	const SUnitIDValueContainer& extraUnitDamage, int iExtraSelfDamage, VoxRlStartingDangerTrace* pTrace, const CvTacticalPosition* plan,
	std::vector<std::pair<const CvUnit*, int> >* pGarrisonHits)
{
	if (!m_pPlot || !pCity)
		return 0;

	int iPlotDamage = 0;
	CvPlot* pCityPlot = pCity->plot();

	CvCityGarrisonOverride guard(pCity,pPretendGarrison);

	//if we have a garrison, split the damage
	int iGarrisonMaxHP = pCity->GetGarrisonedUnit() ? pCity->GetGarrisonedUnit()->GetMaxHitPoints() : 0;
	int iGarrisonHPLeft = pCity->GetGarrisonedUnit() ? pCity->GetGarrisonedUnit()->GetCurrHitPoints() : 0;
	int iGarrisonDamage = 0; // called by reference
	std::vector<SPlacedUnit> cityDefenders; // filled by the first missile

	for (DangerUnitVector::iterator it = m_apUnits.begin(); it < m_apUnits.end(); ++it)
	{
		CvUnit* pUnit = GetAttacker(it->first, it->second);
		if (!pUnit || pUnit->isDelayedDeath() || pUnit->IsDead())
		{
			continue;
		}

		//there should be only very few of these, if any
		int iExtraAttackerDamage = extraUnitDamage.GetValue(it->second);
		if (iExtraAttackerDamage >= pUnit->GetCurrHitPoints())
			continue;

		CvPlot* pAttackerPlot = NULL;
		if (pUnit->IsCanAttackRanged())
		{
			if (pUnit->getDomainType() == DOMAIN_AIR)
			{
				CvUnit* pInterceptor = m_pPlot->GetBestInterceptor(pUnit->getOwner(), pUnit);
				int iInterceptDamage = 0;
				if (pInterceptor)
				{
					// Always assume interception is successful
					iInterceptDamage = pInterceptor->GetInterceptionDamage(pUnit, false, m_pPlot);
				}
				// Missiles always attack a unit in the city
				if (pUnit->AI_getUnitAIType() == UNITAI_MISSILE_AIR)
				{
					int iMissileDamage = 0;
					const CvUnit* pHit = CvDangerPlots::ApplyMissileToCity(pCity, pUnit, iInterceptDamage + iExtraAttackerDamage, pPretendGarrison, cityDefenders, iGarrisonHPLeft, iMissileDamage);
					if (pGarrisonHits && pHit && pHit == pPretendGarrison)
						pGarrisonHits->push_back(std::make_pair(pUnit, iMissileDamage));
					continue;
				}
				int iDamage = pUnit->GetAirCombatDamage(NULL, pCity, (iGarrisonHPLeft <= 0 ? 0 : iGarrisonMaxHP), iGarrisonDamage, false, iInterceptDamage + iExtraAttackerDamage, iExtraSelfDamage, m_pPlot,
					NULL, false, iGarrisonHPLeft <= 0);
				iPlotDamage += iDamage;
				if (Trace) pTrace->AddUnit(*pUnit, iDamage);
				iExtraSelfDamage += iDamage;
				iGarrisonHPLeft -= iGarrisonDamage;
			}
			else
			{
				int iDamage = pUnit->GetRangeCombatDamage(NULL, pCity, (iGarrisonHPLeft <= 0 ? 0 : iGarrisonMaxHP), iGarrisonDamage, false, iExtraAttackerDamage, iExtraSelfDamage, m_pPlot, plan ? DangerOrigin(pUnit, plan) : NULL,
					false, false, NULL, iGarrisonHPLeft <= 0);
				iPlotDamage += iDamage;
				if (Trace) pTrace->AddUnit(*pUnit, iDamage);
				iExtraSelfDamage += iDamage;
				iGarrisonHPLeft -= iGarrisonDamage;
			}
		}
		else
		{
			if (pCityPlot->isAdjacent(DangerOrigin(pUnit, plan)))
			{
				pAttackerPlot = DangerOrigin(pUnit, plan);
			}
			int iSelfDamageAttacker = 0;
			// check if the garrison is dead
			int iDamage = pUnit->getMeleeCombatDamageCity(pUnit->GetMaxAttackStrength(pAttackerPlot, pCityPlot, NULL, !pUnit->isNoCapture(), !pUnit->isNoCapture()),
				pCity, iSelfDamageAttacker, (iGarrisonHPLeft <= 0 ? 0 : iGarrisonMaxHP), iGarrisonDamage, false, iExtraAttackerDamage, iExtraSelfDamage);
			iPlotDamage += iDamage;
			if (Trace) pTrace->AddUnit(*pUnit, iDamage);
			iExtraSelfDamage += iDamage;
			iGarrisonHPLeft -= iGarrisonDamage;
		}
	}



	return iPlotDamage;
}

std::vector<CvUnit*> CvDangerPlotContents::GetPossibleAttackers(TeamTypes eTeamForVisibilityCheck) const
{
	//ignore cities
	std::vector<CvUnit*> vResult;
	for (DangerUnitVector::const_iterator it = m_apUnits.begin(); it < m_apUnits.end(); ++it)
	{
		CvUnit* pAttacker = GetAttacker(it->first, it->second);
		if (pAttacker && !pAttacker->isDelayedDeath() && !pAttacker->IsDead())
		{
			if (eTeamForVisibilityCheck == NO_TEAM || pAttacker->plot()->isVisible(eTeamForVisibilityCheck))
				vResult.push_back(pAttacker);
		}
	}

	return vResult;
}
