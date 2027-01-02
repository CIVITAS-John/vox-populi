/*	-------------------------------------------------------------------------------------------------------
	© 1991-2012 Take-Two Interactive Software and its subsidiaries.  Developed by Firaxis Games.  
	Sid Meier's Civilization V, Civ, Civilization, 2K Games, Firaxis Games, Take-Two Interactive Software 
	and their respective logos are all trademarks of Take-Two interactive Software, Inc.  
	All other marks and trademarks are the property of their respective owners.  
	All rights reserved. 
	------------------------------------------------------------------------------------------------------- */
#include "CvGameCoreDLLPCH.h"
#include "CvTacticalAI.h"
#include "VoxTactical/CvTacticalExecutionReport.h" // Vox Deorum: optional replay facts
// Search internals shared with the files in VoxTactical
#include "VoxTactical/CvTacticalSearchShared.h"
// The operational loop, which replaces ProcessDominanceZones when its option is on
#include "VoxTactical/CvTacticalOperationalLoop.h"
#include "CvTacticalAnalysisMap.h"
#include "CvDangerPlots.h"
#include "CvGameCoreUtils.h"
#include "CvAStar.h"
#include "CvEconomicAI.h"
#include "CvEnumSerialization.h"
#include "CvUnitCombat.h"
#include "CvGrandStrategyAI.h"
#include "cvStopWatch.h"
#include "CvMilitaryAI.h"
#include "CvTypes.h"
#include "CvDiplomacyAI.h"
#include "CvBarbarians.h"
#include "CvUnitMovement.h"

#include <iomanip>
#include <sstream>
#include <cmath>
#include "VoxDeorumRL/VoxRlCapture.h"
#ifdef _WIN64
#include "VP64HeadlessHost.h"
#endif
#include "LintFree.h"

//for easier debugging
#ifdef VPDEBUG
#define TACTDEBUG 1
#endif

int gCurrentUnitToTrack = 0;
const unsigned char TACTICAL_COMBAT_MAX_TARGET_DISTANCE = 4; //not larger than 4, not smaller than 3
const int TACTICAL_COMBAT_CITADEL_BONUS = 67; //larger than 60 to override firstline/secondline difference
const short TACTICAL_COMBAT_IMPOSSIBLE_SCORE = (short) -1000;
const int TACTSIM_UNIQUENESS_CHECK_GENERATIONS = 3; //higher means check more siblings for permutations
const int TACTSIM_BREADTH_FIRST_GENERATIONS = 3; //switch to depth-first later
const int TACTSIM_MAX_UNITS = 13; //we have limited storage and time ...
// With the air search, land, sea and air units share one cap. A group of interchangeable aircraft counts once,
// and a search may use more of the position pool.
const int TACTSIM_MAX_UNITS_AIR_SEARCH = 19;
const int TACTSIM_POSITIONS = 6000;
const int TACTSIM_POSITIONS_AIR_SEARCH = 10000;
// Assignment rows for one round of scoring: 2000 for 13 units, scaled to the air search cap of 19
const int TACTSIM_ASSIGNMENTS = 3000;

// Withdraw searches score the plain distance to the enemy in plot points, the same on land and at sea. The index is the
// distance from 0 to 4, and 0 reads as 1. The first line gains most from breaking contact and nothing beyond three plots.
// Every other unit uses the second table, which keeps rising to four plots.
const int TACTICAL_WITHDRAW_ENEMY_DISTANCE_FIRSTLINE[5] = { 0, 0, 80, 120, 120 };
const int TACTICAL_WITHDRAW_ENEMY_DISTANCE_OTHER[5] = { 0, 0, 30, 80, 120 };
// Withdraw searches score a friendly city as the safest place to go
const int TACTICAL_WITHDRAW_ENEMY_DISTANCE_CITY = 120;
// Withdraw searches subtract these plot points for each step from the target beyond the free ones. The first line has the
// weaker pull, which keeps it between the enemy and the retreating units.
const int TACTICAL_WITHDRAW_DESTINATION_FIRSTLINE = 30;
const int TACTICAL_WITHDRAW_DESTINATION_OTHER = 40;
// Steps from the target that cost nothing, which matches how close a march path ends to its goal, and the most steps
// counted. An unreachable or invalid distance counts as the most steps.
const int TACTICAL_WITHDRAW_DESTINATION_FREE_STEPS = 2;
const int TACTICAL_WITHDRAW_DESTINATION_MAX_STEPS = 12;
// A Withdraw attack that neither kills nor captures keeps this fraction of its damage and bonus score
// (3 of 10 points per HP), while damage taken stays in full
const int TACTICAL_WITHDRAW_ATTACK_SCALE = 3;
const int TACTICAL_WITHDRAW_ATTACK_SCALE_BASE = 10;
// A Withdraw heal credit on a plot with danger is divided by this, so the full credit needs a safe plot
const int TACTICAL_WITHDRAW_HEAL_DIVISOR = 2;

// Default flavor adjustment for each search intent, in 0..100 points. Applied last, after the civ, operation and zone
// modifiers, and only when VOX_TACTICAL_FLAVORS is on. One row per SearchIntent in enum order, one column per flavor slot.
const signed char TACTICAL_INTENT_FLAVOR_DEFAULTS[][STacticalFlavors::NUM_SLOTS] =
{
	//                            RISK  OCCUP  ATTRIT  H_CITY  H_GROUND
	/* Unknown               */ {    0,     0,      0,      0,        0 },
	/* CityAssault           */ {  +10,   +20,    -20,    -10,      -10 },
	/* Attrition             */ {  -20,     0,    +20,      0,        0 },
	/* ExploitFlanks         */ {  -10,     0,    +10,      0,        0 },
	/* Steamroll             */ {  +10,    +5,    +15,    -10,      -10 },
	/* SurgicalStrikeSupport */ {    0,   +15,     -5,    -10,      -10 },
	/* Hedgehog              */ {  -10,   -15,    +10,    +20,        0 },
	/* Counterattack         */ {  -10,   -10,    +15,      0,      +20 },
	/* Reinforce             */ {  -20,   -10,      0,    +10,      +20 },
	/* Gather                */ {  -20,   -10,     -5,      0,      +10 },
	/* ClearCamp             */ {    0,     0,    +20,      0,      +10 },
	/* ArmyContact           */ {  -10,   -10,    +15,      0,      +10 },
	/* RangedOpportunity     */ {  -10,   -10,      0,      0,      -10 },
	/* BarbarianAttack       */ {    0,     0,      0,      0,        0 },
	// The operational loop resolves the flavors for these intents itself
	/* BattleFriendly        */ {    0,     0,      0,      0,        0 },
	/* CityAttack            */ {    0,     0,      0,      0,        0 },
	/* CityDefense           */ {    0,     0,      0,      0,        0 },
	/* BattleNeutral         */ {    0,     0,      0,      0,        0 },
	/* BattleEnemy           */ {    0,     0,      0,      0,        0 },
	/* Withdraw              */ {    0,     0,      0,      0,        0 },
};

// Fails to compile when a SearchIntent is added or removed without a matching row
typedef char TacticalIntentFlavorRowsMatchIntents[
	(sizeof(TACTICAL_INTENT_FLAVOR_DEFAULTS) / sizeof(TACTICAL_INTENT_FLAVOR_DEFAULTS[0]) == kSearchIntentCount) ? 1 : -1];

// The most an attack term may change through its flavor (before the x10 score scale), so a
// large hit at a high flavor and strength can't saturate the 16-bit assignment score
const int TACTICAL_FLAVOR_ATTACK_SHIFT_LIMIT = 500;

// Fails to compile when the slot count used by the modifier storage drifts from the slot enum
typedef char TacticalFlavorSlotCountMatches[(NUM_TACTICAL_FLAVOR_SLOTS == STacticalFlavors::NUM_SLOTS) ? 1 : -1];

// The flavor type name behind each slot, in slot order
const char* const TACTICAL_FLAVOR_TYPES[STacticalFlavors::NUM_SLOTS] =
	{ "FLAVOR_RISK", "FLAVOR_OCCUPATION", "FLAVOR_ATTRITION", "FLAVOR_HOLD_CITY", "FLAVOR_HOLD_GROUND" };

//global memory for tactical simulation
// Sized for the air search; a search without it stops at TACTSIM_POSITIONS (see ResetEngagementState)
CvTactPosStorage gTactPosStorage(10000);
CvSupportPosStorage gSupportPosStorage(60);
CvTactAssignmentStorage gAssignmentStorage(TACTSIM_ASSIGNMENTS);
TCachedMovePlots gReachablePlotsLookup;
// Support units' stops for the attack forecast, kept apart from the search units' pruned reach.
TCachedMovePlots gSupportReachLookup;
TCachedRangeAttackPlots gRangeAttackPlotsLookup;
TCachedDistanceToTargetPlots gDistanceToTargetPlots;
CvPlot* gTargetPlot;
vector<int> gLandEnemies, gSeaEnemies, gCities, gNewlyVisiblePlots;
vector<pair<int, int>> gCitadels;
vector<OptionWithScore<STacticalAssignment*>> gPossibleMoves, gPossibleRangedAttacks, gOverAllChoices;
vector<SComboMove> gMovesToAdd;
map<int, int> gBadUnitsCount;
int gTacticalSearchWidth;
SUnitIDValueContainer gEnemyDamageDealt;
TUnitFlagLookup gSafePlotCount;
tr1::unordered_map<int, int> gSafePlotTestBound; //per unit: plots offered to the safe plot count this sim (caps the count)
// Vox Deorum: nonzero while the VDRL policy walk expands commands. It skips two search preferences, the melee city
// "too early" check and the root safe plot count, so legal risky attacks keep their full effects. Ordinary search leaves it off.
int gVoxPolicyExpansion = 0;
// Vox Deorum: discarded command trials need sweep effects but ignore ranking.
int gVoxSkipSweepRankBonus = 0;
int gDefaultUnitLossThreshold;
int gMedianUnitXP;
int gMinHpForTactsim;
// Enemy ID -> city-threat credit for this search. Empty turns the HOLD_CITY attack bonus off.
map<int, SCityThreatCredit> gCityThreatCredits;
PlayerTypes eLastTactSimPlayer = NO_PLAYER;

//just some statistics
unsigned long gMovePlotsCacheHit = 0, gMovePlotsCacheMiss = 0;
unsigned long gAttackPlotsCacheHit = 0, gAttackPlotsCacheMiss = 0;
unsigned long gAttackCacheHit = 0, gAttackCacheMiss = 0;
unsigned long gDangerCacheHit = 0, gDangerCacheMiss = 0;
unsigned long giEquivalentPos = 0, giDifferentPos = 0;
unsigned long giValidEndPos = 0, giInvalidEndPos = 0;
int gCheckedPositions = 0;

void CheckDebugTrigger(int iUnitID)
{
	if (iUnitID == gCurrentUnitToTrack)
	{
		//put a breakpoint here if required
		OutputDebugString("match\n");
	}
}

//=====================================
// CvTacticalTarget
//=====================================

/// This target make sense for this domain of unit/zone?
bool CvTacticalTarget::IsTargetValidInThisDomain(DomainTypes eDomain) const
{
	switch(GetTargetType())
	{
	case AI_TACTICAL_TARGET_NONE:
		return false;

	case AI_TACTICAL_TARGET_DEFENSIVE_BASTION:
	case AI_TACTICAL_TARGET_BARBARIAN_CAMP:
	case AI_TACTICAL_TARGET_IMPROVEMENT:
	case AI_TACTICAL_TARGET_IMPROVEMENT_TO_DEFEND:
	case AI_TACTICAL_TARGET_TRADE_UNIT_LAND:
	case AI_TACTICAL_TARGET_ENEMY_CITADEL:
	case AI_TACTICAL_TARGET_IMPROVEMENT_RESOURCE:
	case AI_TACTICAL_TARGET_GOODY:
		return eDomain == DOMAIN_LAND;

	case AI_TACTICAL_TARGET_BLOCKADE_POINT:
	case AI_TACTICAL_TARGET_TRADE_UNIT_SEA:
		return eDomain == DOMAIN_SEA;

	case AI_TACTICAL_TARGET_ENEMY_CITY:
	case AI_TACTICAL_TARGET_FRIENDLY_CITY:
	case AI_TACTICAL_TARGET_LOW_PRIORITY_CIVILIAN:
	case AI_TACTICAL_TARGET_HIGH_PRIORITY_CIVILIAN:
	case AI_TACTICAL_TARGET_ENEMY_COMBAT_UNIT:
		return true;
	}

	return false;
}

template<typename FocusArea, typename Visitor>
void CvFocusArea::Serialize(FocusArea& focusArea, Visitor& visitor)
{
	visitor(focusArea.m_iX);
	visitor(focusArea.m_iY);
	visitor(focusArea.m_iRadius);
	visitor(focusArea.m_iLastTurn);
}

FDataStream& operator<<(FDataStream& saveTo, const CvFocusArea& readFrom)
{
	CvStreamSaveVisitor serialVisitor(saveTo);
	CvFocusArea::Serialize(readFrom, serialVisitor);
	return saveTo;
}

FDataStream& operator>>(FDataStream& loadFrom, CvFocusArea& writeTo)
{
	CvStreamLoadVisitor serialVisitor(loadFrom);
	CvFocusArea::Serialize(writeTo, serialVisitor);
	return loadFrom;
}

//=====================================
// CvTacticalAI
//=====================================

/// Constructor
CvTacticalAI::CvTacticalAI(void)
{
}

/// Destructor
CvTacticalAI::~CvTacticalAI(void)
{
	Uninit();
}

/// Initialize
void CvTacticalAI::Init(CvPlayer* pPlayer)
{
	// Store off the pointer to the objects we need elsewhere in the game engine
	m_pPlayer = pPlayer;

	m_tacticalMap.Reset(m_pPlayer ? m_pPlayer->GetID() : NO_PLAYER);

	// Initialize AI constants from XML
	m_iRecruitRange = /*8*/ GD_INT_GET(AI_TACTICAL_RECRUIT_RANGE);
	m_iLandBarbarianRange = max(1, GC.getGame().getHandicapInfo().getBarbarianLandTargetRange());
	m_iSeaBarbarianRange = max(1, GC.getGame().getHandicapInfo().getBarbarianSeaTargetRange());
}

/// Deallocate memory created in initialize
void CvTacticalAI::Uninit()
{
}

///
template<typename TacticalAI, typename Visitor>
void CvTacticalAI::Serialize(TacticalAI& tacticalAI, Visitor& visitor)
{
	visitor(tacticalAI.m_focusAreas);
	visitor(tacticalAI.m_tacticalMap);
}

/// Serialization read
void CvTacticalAI::Read(FDataStream& kStream)
{
	CvStreamLoadVisitor serialVisitor(kStream);
	Serialize(*this, serialVisitor);
}

/// Serialization write
void CvTacticalAI::Write(FDataStream& kStream) const
{
	CvStreamSaveVisitor serialVisitor(kStream);
	Serialize(*this, serialVisitor);
}

FDataStream& operator>>(FDataStream& stream, CvTacticalAI& tacticalAI)
{
	tacticalAI.Read(stream);
	return stream;
}
FDataStream& operator<<(FDataStream& stream, const CvTacticalAI& tacticalAI)
{
	tacticalAI.Write(stream);
	return stream;
}

/// Mark all the units that will be under tactical AI control this turn
void CvTacticalAI::RecruitUnits()
{
	int iLoop = 0;
	m_CurrentTurnUnits.clear();
	m_DeferredGarrisons.clear();
	m_UpgradedUnits.clear();

	// Loop through our units
	for(CvUnit* pLoopUnit = m_pPlayer->firstUnit(&iLoop); pLoopUnit; pLoopUnit = m_pPlayer->nextUnit(&iLoop))
	{
		// debugging hook
		if (gCurrentUnitToTrack == pLoopUnit->GetID())
			pLoopUnit->DumpDangerInNeighborhood();

		// we reset this every turn in order to spot units falling through the cracks
		// todo: ideally we have some persistency and prefer to assign the same tasks across turns ...
		pLoopUnit->setTacticalMove(AI_TACTICAL_MOVE_NONE);
		pLoopUnit->setHomelandMove(AI_HOMELAND_MOVE_NONE);

		// Never want immobile/dead units, explorers, ones that have already moved or automated human units
		if(!pLoopUnit->canUseForTacticalAI())
			continue;

		// reset mission AI so we don't see stale information (debugging only)
		pLoopUnit->SetMissionAI(NO_MISSIONAI,NULL,NULL);

		// we want all combat ready air units, except nukes (those go through operational AI)
		if (pLoopUnit->getDomainType() == DOMAIN_AIR)
		{
			//rebasing is done in homeland AI
			if (!ShouldRebase(pLoopUnit))
				m_CurrentTurnUnits.push_back(pLoopUnit->GetID());
		}
		// Now down to land and sea units
		else
		{
			if (pLoopUnit->getArmyID() != -1)
				//army units will be moved as part of the army moves
				pLoopUnit->setTacticalMove(AI_TACTICAL_OPERATION);
			else
				m_CurrentTurnUnits.push_back(pLoopUnit->GetID());
		}
	}

#if defined(MOD_CORE_DEBUGGING)
	if (MOD_CORE_DEBUGGING)
	{
		for(list<int>::const_iterator it = m_CurrentTurnUnits.begin(); it != m_CurrentTurnUnits.end(); ++it)
		{
			CvUnit* pUnit = m_pPlayer->getUnit(*it);
			if (!pUnit)
				continue;
			CvString msg = CvString::format("using %s %d at %d,%d for tactical ai. power is %d\n", pUnit->getName().c_str(), pUnit->GetID(), pUnit->getX(), pUnit->getY(), pUnit->GetPower() );
			LogTacticalMessage( msg );
		}
	}
#endif
}

/// Update the AI for units
void CvTacticalAI::Update()
{
	// Vox Deorum: reconcile military purchases, maintenance, and out-of-band operations before tactical consumers run.
	if (MOD_IPC_CHANNEL && gVoxRlCaptureEnabled)
	{
		VoxRlCapture::GetInstance().SetMilitaryPhase(m_pPlayer->GetID(), VOX_RL_MILITARY_PHASE_TACTICAL_PREPARATION);
		VoxRlCapture::GetInstance().OnPreTacticalReconciliation(m_pPlayer->GetID());
	}
	UpdateVisibility();
	DropOldFocusAreas();
	FindTacticalTargets();

	//do this after updating the target list!
	RecruitUnits();

	// Loop through each dominance zone assigning moves
	ProcessDominanceZones();
}

/// Clear up memory usage
void CvTacticalAI::CleanUp()
{
	m_AllTargets.clear();
	m_ZoneTargets.clear();
	// The operational loop keeps its own copy of the targets, so clear that too.
	m_OperationalTargets.clear();
	// Discard any army work left over from this turn.
	m_PreparedArmies.clear();
}

/// Add a temporary focus of attention around a short-term target
void CvTacticalAI::AddFocusArea(CvPlot* pPlot, int iRadius, int iDuration)
{
	if (!pPlot)
		return;

	CvFocusArea zone;
	zone.m_iX = pPlot->getX();
	zone.m_iY = pPlot->getY();
	zone.m_iRadius = iRadius;
	zone.m_iLastTurn = GC.getGame().getGameTurn() + iDuration;

	m_focusAreas.push_back(zone);
	// Vox Deorum: retain the accepted focus area with its absolute expiry turn.
	if (MOD_IPC_CHANNEL && gVoxRlCaptureEnabled)
		VoxRlCapture::GetInstance().NoteFocusAreaChanged(m_pPlayer->GetID(), VOX_RL_FOCUS_AREA_ADD,
			pPlot->GetPlotIndex(), iRadius, zone.m_iLastTurn);
}

/// Remove a temporary focus of attention we no longer need to track
void CvTacticalAI::DeleteFocusArea(CvPlot* pPlot)
{
	if (!pPlot)
		return;
	std::vector<CvFocusArea> zonesCopy(m_focusAreas);
	m_focusAreas.clear();

	// Copy back to original vector any whose coords don't match
	for(unsigned int iI = 0; iI < zonesCopy.size(); iI++)
		if(zonesCopy[iI].m_iX != pPlot->getX() || zonesCopy[iI].m_iY != pPlot->getY())
			m_focusAreas.push_back(zonesCopy[iI]);

	// Vox Deorum: one center-based removal matches the native deletion semantics.
	if (MOD_IPC_CHANNEL && gVoxRlCaptureEnabled && m_focusAreas.size() != zonesCopy.size())
		VoxRlCapture::GetInstance().NoteFocusAreaChanged(m_pPlayer->GetID(), VOX_RL_FOCUS_AREA_REMOVE,
			pPlot->GetPlotIndex(), 0, -1);
}

/// Remove focus zones that have expired
void CvTacticalAI::DropOldFocusAreas()
{
	std::vector<CvFocusArea> zonesCopy(m_focusAreas);
	m_focusAreas.clear();

	// Copy back to original vector any that haven't expired
	for(unsigned int iI = 0; iI < zonesCopy.size(); iI++)
		if(zonesCopy[iI].m_iLastTurn >= GC.getGame().getGameTurn())
			m_focusAreas.push_back(zonesCopy[iI]);
}

/// Is this a city that an operation just deployed in front of?
bool CvTacticalAI::IsInFocusArea(const CvPlot* pPlot) const
{
	for(unsigned int iI = 0; iI < m_focusAreas.size(); iI++)
		if(plotDistance(pPlot->getX(),pPlot->getY(),m_focusAreas[iI].m_iX,m_focusAreas[iI].m_iY)<=m_focusAreas[iI].m_iRadius)
			return true;

	return false;
}

/// Setup knowledge of other players' seen plots
void CvTacticalAI::UpdateVisibility()
{
	const TeamTypes eTeam = m_pPlayer->getTeam();


	for (int iI = 0; iI < GC.getMap().numPlots(); iI++)
	{
		CvPlot* pLoopPlot = GC.getMap().plotByIndexUnchecked(iI);
		pLoopPlot->ResetKnownVisibility();
	}

	for (int iI = 0; iI < GC.getMap().numPlots(); iI++)
	{
		CvPlot* pLoopPlot = GC.getMap().plotByIndexUnchecked(iI);

		if (!pLoopPlot->isRevealed(eTeam))
			continue;

		UpdateVisibilityFromBorders(pLoopPlot);

		if (!pLoopPlot->isVisible(eTeam))
			continue;

		UpdateVisibilityFromUnits(pLoopPlot);
	}
}

/// Check if there are any units owned by other players in this tile and what they can see
void CvTacticalAI::UpdateVisibilityFromUnits(CvPlot* pPlot)
{
	if (!pPlot)
		return;

	const TeamTypes ePlayerTeam = m_pPlayer->getTeam();

	if (pPlot->getNumUnits() > 0)
	{
		TeamTypes eLoopUnitTeam;

		for (int iI = 0; iI < pPlot->getNumUnits(); iI++)
		{
			CvUnit* pLoopUnit = pPlot->getUnitByIndex(iI);
			if(pLoopUnit == NULL)
			{
				if(GC.getGame().isNetworkMultiPlayer())
				{
					CvString msg; CvString::format(msg, "*** PLOT UNIT DESYNC *** UpdateVisibilityFromUnits: NULL unit at index %d on plot (%d,%d). Plot reports %d units.",
						iI, pPlot->getX(), pPlot->getY(), pPlot->getNumUnits());
					gGlobals.getDLLIFace()->sendChat(msg, CHATTARGET_ALL, NO_PLAYER);
				}
				continue;
			}
			PRECONDITION(pLoopUnit, "UpdateVisibilityFromUnits: Unit not found on plot, desync between plot unit list and actual unit positions");
			eLoopUnitTeam = pLoopUnit->getTeam();

			if (eLoopUnitTeam != ePlayerTeam && !pLoopUnit->isInvisible(ePlayerTeam, false))
			{
				pPlot->ChangeKnownAdjacentSight(eLoopUnitTeam, NO_TEAM, pLoopUnit->visibilityRange(), pLoopUnit->getFacingDirection(true));
			}
		}
	}

	if (pPlot->IsTradeUnitRoute())
	{
		PlotIndexContainer aiTradeUnitsAtPlot = m_pPlayer->GetTrade()->GetOpposingTradeUnitsAtPlot(pPlot, false);
		for (PlotIndexContainer::const_iterator it = aiTradeUnitsAtPlot.begin(); it != aiTradeUnitsAtPlot.end(); ++it)
		{
			PlayerTypes eTradeUnitOwner = GC.getGame().GetGameTrade()->GetOwnerFromID(*it);

			if (eTradeUnitOwner != NO_PLAYER && GET_PLAYER(eTradeUnitOwner).getTeam() != ePlayerTeam)
				pPlot->IncreaseKnownVisibilityCount(GET_PLAYER(eTradeUnitOwner).getTeam(), NO_TEAM);
		}
	}
}

void CvTacticalAI::UpdateVisibilityFromBorders(CvPlot* pPlot)
{
	const TeamTypes ePlayerTeam = m_pPlayer->getTeam();
	const TeamTypes ePlotTeam = pPlot->getTeam();
	const PlayerTypes eMinorCivAlly = ePlotTeam != NO_TEAM ? (GET_TEAM(ePlotTeam).isMinorCiv() ? GET_PLAYER(pPlot->getOwner()).GetMinorCivAI()->GetAlly() : NO_PLAYER) : NO_PLAYER;
	TeamTypes eMinorCivAllyTeam = eMinorCivAlly != NO_PLAYER ? GET_PLAYER(eMinorCivAlly).getTeam() : NO_TEAM;

	if (eMinorCivAllyTeam == ePlayerTeam)
		eMinorCivAllyTeam = NO_TEAM;

	if (ePlotTeam != NO_TEAM && ePlotTeam != ePlayerTeam)
	{
		pPlot->ChangeKnownAdjacentSight(ePlotTeam, eMinorCivAllyTeam, GD_INT_GET(PLOT_VISIBILITY_RANGE), NO_DIRECTION);
	}
}

// PRIVATE METHODS

// Classify a hostile city or combat unit. The opening scan can use what the player remembers. The operational loop sets
// bObservedOnly, which requires sight of the city or the defender.
bool CvTacticalAI::ClassifyEnemyTarget(const CvPlot& kPlot, CvTacticalTarget& target, bool bObservedOnly, bool* pHasDefender) const
{
	const TeamTypes eTeam = m_pPlayer->getTeam();
	if (bObservedOnly && !kPlot.isVisible(eTeam))
		return false;

	if (const CvCity* pCity = kPlot.getPlotCity())
	{
		if (!atWar(eTeam, pCity->getTeam()) || (bObservedOnly && kPlot.getRevealedOwner(eTeam) != pCity->getOwner()))
			return false;
		target.SetTargetType(AI_TACTICAL_TARGET_ENEMY_CITY);
		target.SetAuxIntData(m_pPlayer->isBarbarian() ? 20 : 100);
		return true;
	}

	CvUnit* pUnit = kPlot.getBestDefender(NO_PLAYER, m_pPlayer->GetID(), NULL, true, !bObservedOnly);
	if (!pUnit)
		return false;
	const bool bCanSeeUnit = kPlot.isVisible(eTeam) && !pUnit->isInvisible(eTeam, false);
	if (!bCanSeeUnit && (bObservedOnly || !m_pPlayer->IsVanishedUnit(pUnit->GetIDInfo())))
		return false;
	if (pHasDefender)
		*pHasDefender = true;

	// Minors ignore barbarians until they are close to their borders.
	if (m_pPlayer->isMinorCiv() && pUnit->isBarbarian() && !kPlot.isAdjacentTeam(eTeam))
		return false;

	target.SetTargetType(AI_TACTICAL_TARGET_ENEMY_COMBAT_UNIT);
	target.SetUnitPtr(pUnit);
	target.SetAuxIntData(50);
	return true;
}

/// Make lists of everything we might want to target with the tactical AI this turn
void CvTacticalAI::FindTacticalTargets()
{
	CvPlayerTrade* pPlayerTrade = m_pPlayer->GetTrade();

	bool bNoBarbsAllowedYet = GC.getGame().getGameTurn() < GC.getGame().GetBarbarianReleaseTurn();
	vector<PlayerTypes> vUnfriendlyMajors = m_pPlayer->GetUnfriendlyMajors();

	// Look at every tile on map
	for (int iI = 0; iI < GC.getMap().numPlots(); iI++)
	{
		CvPlot* pLoopPlot = GC.getMap().plotByIndexUnchecked(iI);
		bool bValidPlot = pLoopPlot->isRevealed(m_pPlayer->getTeam());

		// Make sure I am not a barbarian who can not move into owned territory this early in the game
		if (m_pPlayer->isBarbarian() && bNoBarbsAllowedYet && pLoopPlot->isOwned())
			continue;

		if (bValidPlot)
		{
			//camps are typically revealed but not visible; also the camp might since have been cleared but we don't know yet - so check if it is owned now
			bool bSuspectedBarbCamp = pLoopPlot->getRevealedImprovementType(m_pPlayer->getTeam()) == GD_INT_GET(BARBARIAN_CAMP_IMPROVEMENT) && !pLoopPlot->isOwned();

			CvTacticalTarget newTarget;
			newTarget.SetTargetX(pLoopPlot->getX());
			newTarget.SetTargetY(pLoopPlot->getY());
			newTarget.SetDominanceZone(GetTacticalAnalysisMap()->GetDominanceZoneID(iI));

			// Have a ...
			// ... friendly city?
			CvCity* pCity = pLoopPlot->getPlotCity();
			if (pCity != NULL)
			{
				if (m_pPlayer->GetID() == pCity->getOwner())
				{
					CvTacticalDominanceZone* pLandZone = GetTacticalAnalysisMap()->GetZoneByCity(pCity, false);
					CvTacticalDominanceZone* pWaterZone = GetTacticalAnalysisMap()->GetZoneByCity(pCity, true);
					int iBorderScore = (pLandZone ? pLandZone->GetBorderScore(DOMAIN_LAND) : 0) + (pWaterZone ? pWaterZone->GetBorderScore(DOMAIN_SEA) : 0);
					if (iBorderScore > 0)
					{
						newTarget.SetTargetType(AI_TACTICAL_TARGET_FRIENDLY_CITY);
						newTarget.SetAuxIntData(iBorderScore);
						m_AllTargets.push_back(newTarget);
					}
				}

				// ... enemy city
				else if (ClassifyEnemyTarget(*pLoopPlot, newTarget, false))
					m_AllTargets.push_back(newTarget);
			}
			else
			{
				// A defender ignored by a minor still prevents a civilian target.
				bool bHasDefender = false;
				if (ClassifyEnemyTarget(*pLoopPlot, newTarget, false, &bHasDefender))
					m_AllTargets.push_back(newTarget);
				// ... unprotected enemy civilian?
				else if (!bHasDefender && pLoopPlot->isEnemyUnit(m_pPlayer->GetID(),false,true) && !pLoopPlot->isNeutralUnit(m_pPlayer->GetID(),true,true))
				{
					for (int iUnitLoop = 0; iUnitLoop < pLoopPlot->getNumUnits(); iUnitLoop++)
					{
						CvUnit* pUnit = pLoopPlot->getUnitByIndex(iUnitLoop);

						//barbarians do not attack civilians before the first city was founded.
						if (!m_pPlayer->isBarbarian() || GET_PLAYER(pUnit->getOwner()).GetNumCitiesFounded() > 0)
						{
							newTarget.SetUnitPtr(pUnit);
							newTarget.SetTargetType(IsHighPriorityCivilianTarget(&newTarget) ? AI_TACTICAL_TARGET_HIGH_PRIORITY_CIVILIAN : AI_TACTICAL_TARGET_LOW_PRIORITY_CIVILIAN);
							newTarget.SetAuxIntData(25);
							m_AllTargets.push_back(newTarget);
						}
					}
				}

				// ... barbarian camp? doesn't matter if it has a unit inside
				// note that minors ignore barb camps, cannot clear them anyway
				if (bSuspectedBarbCamp && (m_pPlayer->isMajorCiv() || m_pPlayer->isBarbarian()))
				{
					int iBaseScore = pLoopPlot->isVisible(m_pPlayer->getTeam()) ? 100 : 50;
					newTarget.SetTargetType(AI_TACTICAL_TARGET_BARBARIAN_CAMP);
					newTarget.SetAuxIntData(iBaseScore - m_pPlayer->GetCityDistancePathLength(pLoopPlot));
					m_AllTargets.push_back(newTarget);
				}

				// ... unpopped goody hut? (ancient ruins)
				if(!m_pPlayer->isMinorCiv() && pLoopPlot->isRevealedGoody(m_pPlayer->getTeam()))
				{
					int iBaseScore = pLoopPlot->isVisible(m_pPlayer->getTeam()) ? 100 : 50;
					newTarget.SetTargetType(AI_TACTICAL_TARGET_GOODY);
					newTarget.SetAuxIntData(iBaseScore - m_pPlayer->GetCityDistancePathLength(pLoopPlot));
					m_AllTargets.push_back(newTarget);
				}

				// Or citadels (for pillaging!)
				if (atWar(m_pPlayer->getTeam(), pLoopPlot->getTeam()) &&
					pLoopPlot->getRevealedImprovementType(m_pPlayer->getTeam()) != NO_IMPROVEMENT &&
					GC.getImprovementInfo(pLoopPlot->getRevealedImprovementType(m_pPlayer->getTeam()))->GetNearbyEnemyDamage() > /*10 in CP, 5 in VP*/ GD_INT_GET(ENEMY_HEAL_RATE) &&
					!pLoopPlot->IsImprovementPillaged())
				{
					newTarget.SetTargetType(AI_TACTICAL_TARGET_ENEMY_CITADEL);
					newTarget.SetAuxIntData(80);
					m_AllTargets.push_back(newTarget);
				}

				// ... enemy improvement?
				if (atWar(m_pPlayer->getTeam(), pLoopPlot->getTeam()) &&
					pLoopPlot->getRevealedImprovementType(m_pPlayer->getTeam()) != NO_IMPROVEMENT &&
					!pLoopPlot->IsImprovementPillaged())
				{
					ResourceTypes eResource = pLoopPlot->getResourceType(m_pPlayer->getTeam());
					int iExtraScore = 0;
					//does this make a difference in the end?
					if (m_pPlayer->isBarbarian() || m_pPlayer->GetPlayerTraits()->IsWarmonger())
						iExtraScore = 20;

					ResourceUsageTypes eResourceUsage = (eResource != NO_RESOURCE) ? GC.getResourceInfo(eResource)->getResourceUsage() : RESOURCEUSAGE_BONUS;
					if (eResourceUsage == RESOURCEUSAGE_STRATEGIC)
					{
						newTarget.SetTargetType(AI_TACTICAL_TARGET_IMPROVEMENT_RESOURCE);
						newTarget.SetAuxIntData(80+iExtraScore);
					}
					else if (eResourceUsage == RESOURCEUSAGE_LUXURY)
					{
						newTarget.SetTargetType(AI_TACTICAL_TARGET_IMPROVEMENT_RESOURCE);
						newTarget.SetAuxIntData(40+iExtraScore);
					}
					else
					{
						newTarget.SetTargetType(AI_TACTICAL_TARGET_IMPROVEMENT);
						newTarget.SetAuxIntData(5+iExtraScore);
					}

					m_AllTargets.push_back(newTarget);
				}

				// ... enemy trade route? (city connection - not caravan)
				// checking for city connection is not enough, some people (iroquois) don't need roads, so there isn't anything to pillage 
				if (atWar(m_pPlayer->getTeam(), pLoopPlot->getTeam()) &&
					pLoopPlot->getRevealedRouteType(m_pPlayer->getTeam()) != NO_ROUTE && 
					!pLoopPlot->IsRoutePillaged() && pLoopPlot->IsCityConnection() &&
					!GetTacticalAnalysisMap()->IsInEnemyDominatedZone(pLoopPlot))
				{
					newTarget.SetTargetType(AI_TACTICAL_TARGET_IMPROVEMENT);
					newTarget.SetAuxIntData(10);
					m_AllTargets.push_back(newTarget);
				}

				// ... enemy trade unit
				if (pLoopPlot->isVisible(m_pPlayer->getTeam()) && pPlayerTrade->ContainsEnemyTradeUnit(pLoopPlot))
				{
					newTarget.SetTargetType( pLoopPlot->isWater() ? AI_TACTICAL_TARGET_TRADE_UNIT_SEA : AI_TACTICAL_TARGET_TRADE_UNIT_LAND);
					newTarget.SetAuxIntData(35);
					m_AllTargets.push_back(newTarget);
				}

				// ... defensive bastion?
				if (m_pPlayer->GetID() == pLoopPlot->getOwner() && pLoopPlot->getDomain()==DOMAIN_LAND &&
					(pLoopPlot->defenseModifier(m_pPlayer->getTeam(), false, false) >= 30 || pLoopPlot->IsChokePoint()) &&
					(!vUnfriendlyMajors.empty() && pLoopPlot->IsBorderLand(m_pPlayer->GetID(), vUnfriendlyMajors))
					)
				{
					newTarget.SetTargetType(AI_TACTICAL_TARGET_DEFENSIVE_BASTION);
					int iValue = pLoopPlot->defenseModifier(m_pPlayer->getTeam(), false, false);
					if (pLoopPlot->IsChokePoint())
						iValue *= 3;

					newTarget.SetAuxIntData(iValue);
					m_AllTargets.push_back(newTarget);
				}

				// ... friendly strategic resource improvement?
				if (m_pPlayer->GetID() == pLoopPlot->getOwner() &&
					pLoopPlot->getResourceType() != NO_RESOURCE && 
					pLoopPlot->getImprovementType() != NO_IMPROVEMENT && !pLoopPlot->IsImprovementPillaged())
				{
					if (pLoopPlot->getOwningCity() != NULL && !vUnfriendlyMajors.empty() && pLoopPlot->getOwningCity()->isBorderCity(vUnfriendlyMajors))
					{
						CvResourceInfo* pkResourceInfo = GC.getResourceInfo(pLoopPlot->getResourceType());
						if (pkResourceInfo && pkResourceInfo->getResourceUsage() == RESOURCEUSAGE_STRATEGIC)
						{
							newTarget.SetTargetType(AI_TACTICAL_TARGET_IMPROVEMENT_TO_DEFEND);
							newTarget.SetAuxIntData(1);
							m_AllTargets.push_back(newTarget);
						}
					}
				}

				//Enemy water plots?
				if (pLoopPlot->isRevealed(m_pPlayer->getTeam()) && pLoopPlot->isWater() && atWar(m_pPlayer->getTeam(), pLoopPlot->getTeam()))
				{
					CvCity* pOwningCity = pLoopPlot->getOwningCity();
					if (pOwningCity != NULL && pLoopPlot->isValidMovePlot(m_pPlayer->GetID(),true))
					{
						int iDistance = GET_PLAYER(pOwningCity->getOwner()).GetCityDistanceInPlots(pLoopPlot);
						//we want to stay for a while, so stay out of danger as far as possible
						if (iDistance < 4 && m_pPlayer->GetPossibleAttackers(*pLoopPlot,NO_TEAM).empty())
						{
							//try to stay away from land
							int iWeight = pLoopPlot->GetSeaBlockadeScore(m_pPlayer->GetID());

							//prefer close targets
							iWeight = max(1, iWeight - m_pPlayer->GetCityDistancePathLength(pLoopPlot));

							//try to support the troops
							if (pOwningCity->getDamage() > 0 || pOwningCity->isUnderSiege())
								iWeight *= 2;

							if (iWeight > 0)
							{
								newTarget.SetTargetType(AI_TACTICAL_TARGET_BLOCKADE_POINT);
								newTarget.SetAuxIntData(iWeight);
								m_NavalBlockadePoints.push_back(newTarget);
							}
						}
					}
				}
			}
		}
	}

	// POST-PROCESSING ON TARGETS

	// make sure high prio units have the higher scores
	UpdateTargetScores();

	//Let's clean up our naval target list.
	PrioritizeNavalTargetsAndAddToMainList();

	// Keep enemy and camp targets for the operational loop before some are suppressed. Store enemy identities now, since
	// the high priority passes can replace a defender or change city ownership.
	m_OperationalTargets.clear();
	if (MOD_VOX_TACTICAL_OPERATIONAL_LOOP && !m_pPlayer->isBarbarian())
	{
		for (size_t i = 0; i < m_AllTargets.size(); i++)
		{
			const CvTacticalTarget& target = m_AllTargets[i];
			if (target.GetTargetType() == AI_TACTICAL_TARGET_ENEMY_COMBAT_UNIT)
				m_OperationalTargets.push_back(make_pair(target, target.GetUnitPtr()->GetIDInfo()));
			else if (target.GetTargetType() == AI_TACTICAL_TARGET_ENEMY_CITY)
			{
				const CvCity* pCity = GC.getMap().plot(target.GetTargetX(), target.GetTargetY())->getPlotCity();
				m_OperationalTargets.push_back(make_pair(target, IDInfo(pCity->getOwner(), pCity->GetID())));
			}
			else if (target.GetTargetType() == AI_TACTICAL_TARGET_BARBARIAN_CAMP)
				m_OperationalTargets.push_back(make_pair(target, IDInfo()));
		}
	}

	// since the combat simulation considers a whole area, we don't need to attack for individual units
	SortTargetListAndDropUselessTargets();

	if (GC.getLogging() && GC.getAILogging())
		DumpTacticalTargets();
}

/// Don't allow adjacent tiles to both be sentry points
void CvTacticalAI::PrioritizeNavalTargetsAndAddToMainList()
{
	// First, sort the sentry points by priority
	std::stable_sort(m_NavalBlockadePoints.begin(), m_NavalBlockadePoints.end());
	CvTacticalTarget newTarget;
	// Loop through all points in copy
	for (unsigned int iI = 0; iI < m_NavalBlockadePoints.size(); iI++)
	{
		// Is the target of an appropriate type?
		CvPlot* pPlot = GC.getMap().plot(m_NavalBlockadePoints[iI].GetTargetX(), m_NavalBlockadePoints[iI].GetTargetY());
		if (pPlot != NULL)
		{
			//Only keep top 10 targets.
			if (pPlot->getImprovementType() != NO_IMPROVEMENT || iI < 10)
			{
				newTarget.SetTargetType(AI_TACTICAL_TARGET_BLOCKADE_POINT);
				newTarget.SetTargetX(pPlot->getX());
				newTarget.SetTargetY(pPlot->getY());
				newTarget.SetDominanceZone(GetTacticalAnalysisMap()->GetDominanceZoneID(pPlot->GetPlotIndex()));
				newTarget.SetAuxIntData(m_NavalBlockadePoints[iI].GetAuxIntData());
				m_AllTargets.push_back(newTarget);
			}
		}
	}
	m_NavalBlockadePoints.clear();
}

void CvTacticalAI::ProcessDominanceZones()
{
	// With the operational loop on, every civ except the barbarians uses its version of this function
	if (MOD_VOX_TACTICAL_OPERATIONAL_LOOP && !m_pPlayer->isBarbarian())
	{
		CvTacticalOperationalLoop::ProcessDominanceZones(*this);
		return;
	}

	// Barbarian processing is straightforward -- just one big list of priorites and everything is considered at once
	if(m_pPlayer->isBarbarian())
	{
		ExtractTargetsForZone(NULL);
		AssignBarbarianMoves();
	}
	else
	{
		//high prio goes first
		AssignGlobalHighPrioMoves();

		// Vox Deorum: the first zone dispatch flushes high-priority changes and publishes stance labels once.
		if (MOD_IPC_CHANNEL && gVoxRlCaptureEnabled)
		{
			VoxRlCapture::GetInstance().SetMilitaryPhase(m_pPlayer->GetID(), VOX_RL_MILITARY_PHASE_ZONE_WORK);
			VoxRlCapture::GetInstance().OnFirstZoneDispatch(m_pPlayer->GetID());
		}

		//then confront the enemy in each tactical zone
		for(int iI = 0; iI < GetTacticalAnalysisMap()->GetNumZones(); iI++)
		{
			CvTacticalDominanceZone* pZone = GetTacticalAnalysisMap()->GetZoneByIndex(iI);

			PlotEmergencyPurchases(pZone);

			int iTargets = ExtractTargetsForZone(pZone);
			if (iTargets==0)
				continue;

			if (GC.getLogging() && GC.getAILogging())
			{
				CvString strLogString;
				CvCity* pZoneCity = pZone->GetZoneCity();
				strLogString.Format("Zone %d, %s, city of %s, posture %s, %d targets",  
					pZone ? pZone->GetZoneID() : -1, pZone->IsWater() ? "water" : "land",
					pZoneCity ? pZoneCity->getNameNoSpace().c_str() : "none", 
					postureNames[pZone->GetPosture()], iTargets);
				LogTacticalMessage(strLogString);
			}

			switch (pZone->GetPosture())
			{
			case TACTICAL_POSTURE_NONE:
				break; //no posture assigned so do nothing; TODO: Maybe this should be unreachable?
			case TACTICAL_POSTURE_WITHDRAW: //give up
				PlotWithdrawMoves(pZone);
				break;
			case TACTICAL_POSTURE_HEDGEHOG: //defend
				PlotHedgehogMoves(pZone);
				break;
			case TACTICAL_POSTURE_ATTRITION: //low risk attacks on units
				PlotAttritionAttacks(pZone);
				break;
			case TACTICAL_POSTURE_EXPLOIT_FLANKS: //try to kill enemy units
				PlotExploitFlanksMoves(pZone);
				break;
			case TACTICAL_POSTURE_STEAMROLL: //attack everything including cities
				PlotSteamrollMoves(pZone);
				break;
			case TACTICAL_POSTURE_SURGICAL_CITY_STRIKE: //go for the city first
				PlotSurgicalCityStrikeMoves(pZone);
				break;
			case TACTICAL_POSTURE_COUNTERATTACK: //concentrated fire on enemy units
				PlotCounterattackMoves(pZone);
				break;
			}
		}

		//second pass: bring in reinforcements
		// Vox Deorum: label the second zone loop independently from posture work.
		if (MOD_IPC_CHANNEL && gVoxRlCaptureEnabled)
			VoxRlCapture::GetInstance().SetMilitaryPhase(m_pPlayer->GetID(), VOX_RL_MILITARY_PHASE_ZONE_REINFORCEMENT);
		// Garrisons the zone searches did not use hold their city before reinforcements can pull them away
		PlotDeferredGarrisonMoves();
		for (int iI = 0; iI < GetTacticalAnalysisMap()->GetNumZones(); iI++)
			PlotReinforcementMoves(GetTacticalAnalysisMap()->GetZoneByIndex(iI));
		// Vox Deorum: retain completion even when no zone needed reinforcements.
		if (MOD_IPC_CHANNEL && gVoxRlCaptureEnabled)
			VoxRlCapture::GetInstance().OnZoneReinforcementComplete(m_pPlayer->GetID());

		//now mid prio moves like capturing barb camps, pillaging
		// Vox Deorum: retain the global mid-priority boundary for event scheduling.
		if (MOD_IPC_CHANNEL && gVoxRlCaptureEnabled)
			VoxRlCapture::GetInstance().SetMilitaryPhase(m_pPlayer->GetID(), VOX_RL_MILITARY_PHASE_GLOBAL_MID);
		AssignGlobalMidPrioMoves();

		//finally arrange our remaining idle units for defense
		// Vox Deorum: retain the global low-priority boundary for event scheduling.
		if (MOD_IPC_CHANNEL && gVoxRlCaptureEnabled)
			VoxRlCapture::GetInstance().SetMilitaryPhase(m_pPlayer->GetID(), VOX_RL_MILITARY_PHASE_GLOBAL_LOW);
		AssignGlobalLowPrioMoves();
	}

	//failsafe
	// Vox Deorum: identify the final tactical review as its own phase.
	if (MOD_IPC_CHANNEL && gVoxRlCaptureEnabled)
		VoxRlCapture::GetInstance().SetMilitaryPhase(m_pPlayer->GetID(), VOX_RL_MILITARY_PHASE_UNASSIGNED_REVIEW);
	ReviewUnassignedUnits();
}

/// Choose which tactics to run and assign units to it
void CvTacticalAI::AssignGlobalHighPrioMoves()
{
	ExtractTargetsForZone(NULL);

	//make some space near the frontline
	// Vox Deorum: label the global healing pass.
	if (MOD_IPC_CHANNEL && gVoxRlCaptureEnabled)
		VoxRlCapture::GetInstance().SetMilitaryPhase(m_pPlayer->GetID(), VOX_RL_MILITARY_PHASE_HEAL_MOVES);
	PlotHealMoves(true);
	//move armies first
	// Vox Deorum: label operation execution and its per-operation results.
	if (MOD_IPC_CHANNEL && gVoxRlCaptureEnabled)
		VoxRlCapture::GetInstance().SetMilitaryPhase(m_pPlayer->GetID(), VOX_RL_MILITARY_PHASE_OPERATIONAL_ARMY_MOVES);
	PlotOperationalArmyMoves();

	//garrisons sometimes make a sortie so we have to get them back
	// Vox Deorum: label garrison work after operations complete.
	if (MOD_IPC_CHANNEL && gVoxRlCaptureEnabled)
		VoxRlCapture::GetInstance().SetMilitaryPhase(m_pPlayer->GetID(), VOX_RL_MILITARY_PHASE_GARRISON);
	PlotGarrisonMoves(2);
}

/// Choose which tactics to run and assign units to it
void CvTacticalAI::AssignGlobalMidPrioMoves()
{
	ExtractTargetsForZone(NULL);

	//air sweeps / attacks are already done during zone attacks, this is just for the remaining units
	PlotAirPatrolMoves();

	//score some goodies
	PlotGrabGoodyMoves();
	PlotCivilianAttackMoves();

	//make sure our frontline fortresses are occupied
	PlotBastionMoves(2);

	//now all attacks are done, try to move any unprocessed units out of harm's way
	PlotMovesToSafety(true);

	//try again now that other blocking units might have moved
	PlotHealMoves(false);

	//harass the enemy (plundering also happens during combat sim ...)
	PlotPillageMoves(AI_TACTICAL_TARGET_ENEMY_CITADEL, true);
	PlotPlunderTradeUnitMoves(DOMAIN_LAND);
	PlotPlunderTradeUnitMoves(DOMAIN_SEA);
	PlotPillageMoves(AI_TACTICAL_TARGET_IMPROVEMENT_RESOURCE, true);
	PlotPillageMoves(AI_TACTICAL_TARGET_IMPROVEMENT, true);
	PlotPillageMoves(AI_TACTICAL_TARGET_ENEMY_CITADEL, false);
	PlotPillageMoves(AI_TACTICAL_TARGET_IMPROVEMENT_RESOURCE, false);
	PlotPillageMoves(AI_TACTICAL_TARGET_IMPROVEMENT, false);
	PlotBlockadeMoves();
}

/// Choose which tactics to run and assign units to it
void CvTacticalAI::AssignGlobalLowPrioMoves()
{
	ExtractTargetsForZone(NULL);

	//defense preparation for next turn
	PlotGuardImprovementMoves(2);

	//do this last after the units in need have already moved
	PlotNavalEscortMoves();

	//civilians move out of harms way last, when all potential defenders are set in place
	PlotMovesToSafety(false);
}

/// Choose which tactics to run and assign units to it (barbarian version)
void CvTacticalAI::AssignBarbarianMoves()
{
	//even barbarians like their camps
	PlotBarbarianCampDefense();

	//barbarians don't have tactical zones, they just attack everything that moves
	PlotBarbarianAttacks();
	PlotCivilianAttackMoves();

	//barbarians like to plunder as well
	PlotPillageMoves(AI_TACTICAL_TARGET_IMPROVEMENT_RESOURCE, true);
	PlotPillageMoves(AI_TACTICAL_TARGET_IMPROVEMENT, true);
	PlotPlunderTradeUnitMoves(DOMAIN_LAND);
	PlotPlunderTradeUnitMoves(DOMAIN_SEA);

	//normal roaming to find targets
	PlotBarbarianRoaming();

	//safety comes last for the barbarians ...
	PlotMovesToSafety(true /*bCombatUnits*/);
	PlotMovesToSafety(false /*bCombatUnits*/);
}

/// Assign a group of units to take down each city we can capture
void CvTacticalAI::ExecuteCaptureCityMoves()
{
	// See how many moves of this type we can execute
	for (CvTacticalTarget* pTarget = GetFirstZoneTarget(AI_TACTICAL_TARGET_ENEMY_CITY, AL_HIGH); pTarget!=NULL; pTarget = GetNextZoneTarget(AL_HIGH))
	{
		//mark the target whether the attack happened or not - we won't have a better chance this turn
		pTarget->SetLastAggLevel(AL_HIGH);

		// See what units we have who can reach target this turn
		CvPlot* pPlot = GC.getMap().plot(pTarget->GetTargetX(), pTarget->GetTargetY());
		if(pPlot != NULL && pPlot->isCity())
		{
			m_CurrentMoveCities.clear();
			CvCity* pCity = pPlot->getPlotCity();

			//first try the land zone
			CvTacticalDominanceZone* pZone = GetTacticalAnalysisMap()->GetZoneByCity(pCity, false);

			//does it look good there?
			if (!pZone || (pZone->GetOverallDominanceFlag() == TACTICAL_DOMINANCE_ENEMY && !pCity->isInDangerOfFalling()))
			{
				//try again with the water zone
				pZone = GetTacticalAnalysisMap()->GetZoneByCity(pCity, true);

				if (!pZone || (pZone->GetOverallDominanceFlag() == TACTICAL_DOMINANCE_ENEMY && !pCity->isInDangerOfFalling()))
				{
					if (GC.getLogging() && GC.getAILogging())
					{
						CvString strLogString;
						strLogString.Format("Zone %d, City of %s, is in enemy dominated zone - won't try to capture, X: %d, Y: %d, ",
							pZone ? pZone->GetZoneID() : -1, pCity->getNameNoSpace().c_str(), pCity->getX(), pCity->getY());
						LogTacticalMessage(strLogString);
					}

					continue;
				}
			}

			// Always recruit both naval and land based forces if available!
			if(FindUnitsWithinStrikingDistance(pPlot))
			{
				int iRequiredDamage = pCity->GetMaxHitPoints() - pCity->getDamage();
				int iExpectedDamagePerTurn = ComputeTotalExpectedDamage(*pTarget);

				if (iExpectedDamagePerTurn < iRequiredDamage)
				{
					//actual siege will typically be longer because not all units actually attack the city each turn
					int iMaxSiegeTurns = 13; //do we even need a limit here or is this handled through the tactical posture?

					int iCityHealRate = !pCity->IsBlockadedWaterAndLand() ? /*20 in CP, 8 in VP*/ GD_INT_GET(CITY_HIT_POINTS_HEALED_PER_TURN) : 0;

					if (MOD_BALANCE_VP)
						iCityHealRate += pCity->getPopulation();

					//assume the city heals each turn ...
					if ((iExpectedDamagePerTurn - iCityHealRate) * iMaxSiegeTurns < iRequiredDamage)
					{
						if (GC.getLogging() && GC.getAILogging() && pZone)
						{
							CvString strLogString;
							strLogString.Format("Zone %d, too early for attacking %s, required damage %d, expected max damage per turn %d",
								pZone ? pZone->GetZoneID() : -1, pCity->getNameNoSpace().c_str(), iRequiredDamage, iExpectedDamagePerTurn);
							LogTacticalMessage(strLogString);
						}

						continue;
					}
				}

				//see whether we have melee units for capturing
				int iMeleeCount = 0;
				for (unsigned int iI = 0; iI < m_CurrentMoveUnits.size(); iI++)
				{
					CvUnit* pUnit = m_pPlayer->getUnit(m_CurrentMoveUnits[iI].GetID());
					if (!pUnit || !pUnit->canMove())
						continue;

					// Are we a melee unit
					if (!pUnit->IsCanAttackRanged())
						iMeleeCount++;
				}

				if (iMeleeCount == 0 && iRequiredDamage <= 1)
				{
					if (GC.getLogging() && GC.getAILogging())
					{
						CvString strLogString;
						strLogString.Format("Zone %d, no melee units to capture %s", pZone ? pZone->GetZoneID() : -1, pCity->getNameNoSpace().c_str());
						LogTacticalMessage(strLogString);
					}

					continue;
				}

				if (GC.getLogging() && GC.getAILogging())
				{
					CvString strLogString;
					strLogString.Format("Zone %d, attempting capture of %s, required damage %d, expected max damage per turn %d",
						pZone ? pZone->GetZoneID() : -1, pCity->getNameNoSpace().c_str(), iRequiredDamage, iExpectedDamagePerTurn);
					LogTacticalMessage(strLogString);
				}

				//finally do the attack. be a bit more careful if we have few melee units
				// Capturing a city keeps its own aggression level and uses the city assault intent.
				ExecuteAttackWithUnits(pPlot, iMeleeCount>2 ? AL_HIGH : AL_MEDIUM, kSearchIntentCityAssault);

				// Did it work?  If so, don't need a temporary dominance zone if had one here
				if (pPlot->getOwner() == m_pPlayer->GetID())
					DeleteFocusArea(pPlot);

				//do we have embarked units we need to put ashore
				if (FindEmbarkedUnitsAroundTarget(pPlot, 4))
					ExecuteLandingOperation(pPlot);
			}
		}
	}
}

/// Assign a unit to capture an undefended barbarian camp
void CvTacticalAI::PlotGrabGoodyMoves()
{
	ClearCurrentMoveUnits(AI_TACTICAL_GOODY);

	//allow a fairly big range so we can clear islands as well unless we're at war and need the units otherwise
	//note the barbarians are excluded from that check
	int iRange = m_pPlayer->IsAtWarAnyMajor() ? 6 : 11;

	//ruins first
	for (CvTacticalTarget* pTarget = GetFirstZoneTarget(AI_TACTICAL_TARGET_GOODY); pTarget!=NULL; pTarget = GetNextZoneTarget())
	{
		CvPlot* pPlot = GC.getMap().plot(pTarget->GetTargetX(), pTarget->GetTargetY());
		CvUnit* pUnit =	FindUnitForThisMove(AI_TACTICAL_GOODY,pPlot,iRange);
		if (pUnit)
		{
			ExecuteMoveToPlot(pUnit, pPlot, false);

			if (pUnit->canMove())
				//can use this unit for other stuff, reset the tactmove to avoid spamming the log
				pUnit->setTacticalMove(AI_TACTICAL_MOVE_NONE);
			else
				UnitProcessed(pUnit->GetID());

			if(GC.getLogging() && GC.getAILogging())
			{
				CvString strLogString;
				strLogString.Format("Moving %s %d to grab a goody, X: %d, Y: %d", pUnit->getName().c_str(), pUnit->GetID(), pTarget->GetTargetX(), pTarget->GetTargetY());
				LogTacticalMessage(strLogString);
			}
		}
	}

	// The operational loop handles camps; ruins still use this pass.
	if (MOD_VOX_TACTICAL_OPERATIONAL_LOOP && !m_pPlayer->isBarbarian())
		return;

	//then barb camps, occupied or not
	ClearCurrentMoveUnits(AI_TACTICAL_BARBARIAN_CAMP);
	for (CvTacticalTarget* pTarget = GetFirstZoneTarget(AI_TACTICAL_TARGET_BARBARIAN_CAMP); pTarget!=NULL; pTarget = GetNextZoneTarget())
	{
		CvPlot* pPlot = GC.getMap().plot(pTarget->GetTargetX(), pTarget->GetTargetY());
		if (FindUnitsForHarassing(pPlot,iRange,-1,-1,DOMAIN_LAND,false,true,3))
		{
			ExecuteBarbarianCampMove(pPlot);
			if( GC.getLogging() && GC.getAILogging() )
			{
				CvString strLogString;
				strLogString.Format("Trying to remove barbarian camp, X: %d, Y: %d", pPlot->getX(), pPlot->getY());
				LogTacticalMessage(strLogString);
			}
		}
	}
}

void CvTacticalAI::ExecuteBarbarianTheft()
{
	vector<CvUnit*> vUsedUnits;
	for (std::list<int>::const_iterator it = m_CurrentTurnUnits.begin(); it != m_CurrentTurnUnits.end(); ++it)
	{
		CvUnit* pUnit = m_pPlayer->getUnit(*it);
		CvCity* pCity = pUnit->plot()->GetAdjacentCity();
		if (pCity)
		{
			if (CvBarbarians::DoTakeOverCityState(pCity) || CvBarbarians::DoStealFromCity(pUnit, pCity))
				vUsedUnits.push_back(pUnit);
		}
	}
	//have to do this in two steps to keep our iterator happy
	for (size_t i=0; i<vUsedUnits.size(); i++)
	{
		vUsedUnits[i]->finishMoves();
		UnitProcessed(vUsedUnits[i]->GetID());
	}
}

/// Moved endangered units to safe hexes
void CvTacticalAI::PlotMovesToSafety(bool bCombatUnits)
{
	ClearCurrentMoveUnits(AI_TACTICAL_SAFETY);

	// Loop through all recruited units
	for(list<int>::const_iterator it = m_CurrentTurnUnits.begin(); it != m_CurrentTurnUnits.end(); it++)
	{
		CvUnit* pUnit = m_pPlayer->getUnit(*it);
		if(pUnit && pUnit->canUseForTacticalAI())
		{
			// try to flee or hide
			int iDangerLevel = pUnit->GetDanger();
			if(iDangerLevel > 0 || pUnit->plot()->IsKnownVisibleToEnemy(m_pPlayer->GetID()))
			{
				bool bAddUnit = false;
				if(bCombatUnits)
				{
					if (!pUnit->IsCombatUnit() || (pUnit->IsGarrisoned() && pUnit->getDomainType() != DOMAIN_SEA) || pUnit->getArmyID() != -1)
						continue;

					//if danger is high or we took a lot of damage last turn
					//counterintuitively, barbarians always flee, because if we get here it means we did not attack this turn!
					if(iDangerLevel>pUnit->GetMaxHitPoints() || pUnit->isProjectedToDieNextTurn() || pUnit->isBarbarian())
					{
						bAddUnit = true;
					}
				}
				else
				{
					// Civilian (or embarked) units always flee from danger
					if(!pUnit->IsCanDefend())
					{
						bAddUnit = true;
					}
				}

				if (bAddUnit)
				{
					m_CurrentMoveUnits.push_back(CvTacticalUnit(pUnit->GetID()));
					//we will later sort by "attack strength" so fake it
					//ranged/slow units should retreat first, ie have a high strength
					int iFakeStrength = (pUnit->IsCanAttackRanged() ? 30 : 20) - pUnit->baseMoves(false);
					m_CurrentMoveUnits.back().SetAttackStrength(iFakeStrength);
					m_CurrentMoveUnits.back().SetHealthPercent(1,1);
				}
			}
		}
	}

	//melee units should retreat last
	std::stable_sort(m_CurrentMoveUnits.begin(), m_CurrentMoveUnits.end());

	for(unsigned int iI = 0; iI < m_CurrentMoveUnits.size(); iI++)
	{
		CvUnit* pUnit = m_pPlayer->getUnit(m_CurrentMoveUnits[iI].GetID());
		ExecuteMovesToSafestPlot(pUnit);
	}
}

/// Move barbarians across the map
void CvTacticalAI::PlotBarbarianRoaming()
{
	if (!m_pPlayer->isBarbarian())
		return;

	ClearCurrentMoveUnits(AI_TACTICAL_BARBARIAN_ROAM);

	// Loop through all recruited units
	for(list<int>::const_iterator it = m_CurrentTurnUnits.begin(); it != m_CurrentTurnUnits.end(); it++)
	{
		CvUnit* pUnit = m_pPlayer->getUnit(*it);
		if (pUnit && pUnit->canUseForTacticalAI())
			m_CurrentMoveUnits.push_back(CvTacticalUnit(pUnit->GetID()));
	}

	if(m_CurrentMoveUnits.size() > 0)
		ExecuteBarbarianRoaming();
}

//attack military units and civilians without regard for tactical zones
void CvTacticalAI::PlotBarbarianAttacks()
{
	//the Execute* functions are generic, need to set the current tactical move before calling them
	ClearCurrentMoveUnits(AI_TACTICAL_BARBARIAN_HUNT);
	ExecuteBarbarianTheft();
	for (CvTacticalTarget* pTarget = GetFirstZoneTarget(AI_TACTICAL_TARGET_ENEMY_COMBAT_UNIT, AL_BRAVEHEART); pTarget != NULL; pTarget = GetNextZoneTarget(AL_BRAVEHEART))
		ExecuteDestroyEnemyUnits(*pTarget, AL_BRAVEHEART, kSearchIntentBarbarianAttack);
	ExecuteCaptureCityMoves();
}

/// Plunder trade routes
void CvTacticalAI::PlotPlunderTradeUnitMoves(DomainTypes eDomain)
{
	ClearCurrentMoveUnits(AI_TACTICAL_PLUNDER);

	AITacticalTargetType eTargetType = (eDomain == DOMAIN_LAND) ? AI_TACTICAL_TARGET_TRADE_UNIT_LAND : AI_TACTICAL_TARGET_TRADE_UNIT_SEA;

	for (CvTacticalTarget* pTarget = GetFirstZoneTarget(eTargetType); pTarget!=NULL; pTarget = GetNextZoneTarget())
	{
		// See what units we have who can reach target this turn
		CvPlot* pPlot = GC.getMap().plot(pTarget->GetTargetX(), pTarget->GetTargetY());

		if (FindUnitsForHarassing(pPlot,0,GD_INT_GET(MAX_HIT_POINTS)/2,-1,eDomain,true,false,5,true))
		{
			// Queue best one up to capture it
			ExecutePlunderTradeUnit(pPlot);

			if(GC.getLogging() && GC.getAILogging())
			{
				CvString strLogString;
				strLogString.Format("Plundering trade unit, X: %d, Y: %d", pTarget->GetTargetX(), pTarget->GetTargetY());
				LogTacticalMessage(strLogString);
			}
		}
	}
}

/// Process units that we recruited out of operational moves.
void CvTacticalAI::PlotOperationalArmyMoves()
{
	//just so that UnitProcessed() sets the right flags
	ClearCurrentMoveUnits(AI_TACTICAL_OPERATION);

	// With marches on, combat armies are prepared here and moved later by the operational loop.
	m_PreparedArmies.clear();
	const bool bMarchEnabled = CvTacticalOperationalLoop::IsMarchEnabled(*m_pPlayer);

	// move all units in operations
	std::vector<int> opsToKill;
	for (size_t i=0; i<m_pPlayer->getNumAIOperations(); i++)
	{
		CvAIOperation* pOp = m_pPlayer->getAIOperationByIndex(i);
		const int operationId = pOp->GetID();
		const bool alreadyMoved = pOp->GetLastTurnMoved() == GC.getGame().getGameTurn();
		bool progressed = false;
		{
			CvCurrentOperationScope operationScope(m_pPlayer->GetID(), operationId);
			// Vox Deorum: operation execution supplies request parent context and restores any enclosing label.
			VoxRlOperationCaptureScope captureScope(MOD_IPC_CHANNEL && gVoxRlCaptureEnabled,
				m_pPlayer->GetID(), m_pPlayer->GetID(), VOX_RL_OPERATION_CHANGE_EXECUTION, operationId);
			const ArmyType eArmyType = pOp->GetArmyType();
			if (bMarchEnabled && !alreadyMoved && (eArmyType == ARMY_TYPE_LAND || eArmyType == ARMY_TYPE_NAVAL || eArmyType == ARMY_TYPE_COMBINED))
			{
				SOperationalPreparedArmy army;
				if (CvTacticalOperationalLoop::PrepareArmy(*this, *pOp, army))
				{
					m_PreparedArmies.push_back(army);
					continue;
				}
			}
			else
				progressed = pOp->DoTurn();
		}
		ReportOperationResult(*pOp, alreadyMoved, progressed);
		if (!progressed)
			opsToKill.push_back(pOp->GetID());
	}

	//clean up - have to do this in two steps so the iterator does not get invalidated
	for (size_t i=0; i<opsToKill.size(); i++)
		m_pPlayer->getAIOperation(opsToKill[i])->Kill();

	// Vox Deorum: close the operation execution batch, including zero invocations.
	if (MOD_IPC_CHANNEL && gVoxRlCaptureEnabled)
		VoxRlCapture::GetInstance().OnOperationalMovesComplete(m_pPlayer->GetID());
}

// Vox Deorum: flushes an operation's result before cleanup or the next invocation can change its state.
void CvTacticalAI::ReportOperationResult(CvAIOperation& kOperation, bool bAlreadyMoved, bool bProgressed)
{
	if (MOD_IPC_CHANNEL && gVoxRlCaptureEnabled)
	{
		int result = VOX_RL_OPERATION_RESULT_PROGRESSED;
		if (bAlreadyMoved)
			result = VOX_RL_OPERATION_RESULT_ALREADY_MOVED;
		else if (!bProgressed)
			result = kOperation.GetOperationState() == AI_OPERATION_STATE_SUCCESSFUL_FINISH
				? VOX_RL_OPERATION_RESULT_COMPLETED : VOX_RL_OPERATION_RESULT_ABORTED;
		VoxRlCapture::GetInstance().OnOperationInvocationComplete(m_pPlayer->GetID(), kOperation.GetID(), result);
	}
}

/// Assigns units to pillage enemy improvements
void CvTacticalAI::PlotPillageMoves(AITacticalTargetType eTarget, bool bImmediate)
{
	ClearCurrentMoveUnits(AI_TACTICAL_PILLAGE);

	int iBaseDamage = /*25*/ GD_INT_GET(PILLAGE_HEAL_AMOUNT);
	CvString szTargetName = "";
	// This block only names the target for the log. iBaseDamage used to be set to 0 here for citadels and improved
	// resources ("also undamaged units may pillage this"), which made the pillage decision depend on AI logging.
	if(GC.getLogging() && GC.getAILogging())
	{
		if (eTarget == AI_TACTICAL_TARGET_ENEMY_CITADEL)
		{
			szTargetName = "Citadel";
		}
		else if (eTarget == AI_TACTICAL_TARGET_IMPROVEMENT_RESOURCE)
		{
			szTargetName = "Improved Resource";
		}
		else if (eTarget == AI_TACTICAL_TARGET_IMPROVEMENT)
		{
			szTargetName = "Improvement";
		}
	}

	for (CvTacticalTarget* pTarget = GetFirstZoneTarget(eTarget); pTarget != NULL; pTarget = GetNextZoneTarget())
	{
		// See what units we have who can reach target this turn
		CvPlot* pPlot = GC.getMap().plot(pTarget->GetTargetX(), pTarget->GetTargetY());

		int iMinDamage = iBaseDamage;
		CvTacticalDominanceZone* pZone = GetTacticalAnalysisMap()->GetZoneByPlot(pPlot);
		if (pZone)
		{
			//do not move in to pillage when we are fleeing from the zone (but we may pillage while withdrawing)
			if (pZone->GetPosture() == TACTICAL_POSTURE_WITHDRAW)
				continue;

			if (pZone->IsWater())
				iMinDamage = 0;
			else if (pZone->GetOverallDominanceFlag() == TACTICAL_DOMINANCE_ENEMY)
				iMinDamage /= 2;
		}

		// Don't do it if an enemy unit became visible in the meantime
		if (pPlot->getVisibleEnemyDefender(m_pPlayer->GetID()) != NULL)
			continue;

		if (bImmediate)
		{
			// try paratroopers first, not because they are more effective, just because it looks cooler...
			if (eTarget != AI_TACTICAL_TARGET_IMPROVEMENT && FindParatroopersWithinStrikingDistance(pPlot,true))
			{
				// Queue best one up to capture it
				ExecuteParadropPillage(pPlot);

				if (GC.getLogging() && GC.getAILogging())
				{
					CvString strLogString;
					strLogString.Format("Paratrooping in to pillage %s, X: %d, Y: %d", szTargetName.GetCString(), pTarget->GetTargetX(), pTarget->GetTargetY());
					LogTacticalMessage(strLogString);
				}

			}
			else if (FindUnitsForHarassing(pPlot, 0, GD_INT_GET(MAX_HIT_POINTS) / 3, GD_INT_GET(MAX_HIT_POINTS) - iMinDamage, DOMAIN_LAND, true, false, 1))
			{
				if (ExecutePillage(pPlot))
				{
					if (GC.getLogging() && GC.getAILogging())
					{
						CvString strLogString;
						strLogString.Format("Pillaging %s, X: %d, Y: %d", szTargetName.GetCString(), pTarget->GetTargetX(), pTarget->GetTargetY());
						LogTacticalMessage(strLogString);
					}
				}
			}
		}
		else if (FindUnitsForHarassing(pPlot, 2, GD_INT_GET(MAX_HIT_POINTS) / 2, GD_INT_GET(MAX_HIT_POINTS) - iMinDamage, DOMAIN_LAND, false, false, 1))
		{
			//be careful when sending out single units ...
			CvTacticalDominanceZone* pZone = GetTacticalAnalysisMap()->GetZoneByPlot(pPlot);
			if (!pZone || pZone->GetOverallDominanceFlag() == TACTICAL_DOMINANCE_ENEMY)
				continue;

			CvUnit* pUnit = (m_CurrentMoveUnits.size() > 0) ? m_pPlayer->getUnit(m_CurrentMoveUnits.begin()->GetID()) : 0;
			if (pUnit && pUnit->canMoveInto(*pPlot, CvUnit::MOVEFLAG_DESTINATION))
			{
				ExecuteMoveToPlot(pUnit, pPlot, true, CvUnit::MOVEFLAG_NO_EMBARK | CvUnit::MOVEFLAG_AI_ABORT_IN_DANGER);

				if (GC.getLogging() && GC.getAILogging())
				{
					CvString strLogString;
					strLogString.Format("Moving toward %s for pillage, X: %d, Y: %d", szTargetName.GetCString(), pTarget->GetTargetX(), pTarget->GetTargetY());
					LogTacticalMessage(strLogString);
				}

				UnitProcessed(pUnit->GetID());
			}
		}
	}
}

/// Move barbarian ships to disrupt usage of water improvements
void CvTacticalAI::PlotBlockadeMoves()
{
	ClearCurrentMoveUnits(AI_TACTICAL_BLOCKADE);

	for (CvTacticalTarget* pTarget = GetFirstZoneTarget(AI_TACTICAL_TARGET_BLOCKADE_POINT); pTarget!=NULL; pTarget = GetNextZoneTarget())
	{
		// See what units we have who can reach target this turn
		CvPlot* pPlot = GC.getMap().plot(pTarget->GetTargetX(), pTarget->GetTargetY());
		if (FindUnitsForHarassing(pPlot, 4, GD_INT_GET(MAX_HIT_POINTS)/2, -1, DOMAIN_SEA, false, false, 1))
		{
			// Queue best one up to capture it
			ExecuteNavalBlockadeMove(pPlot);

			if(GC.getLogging() && GC.getAILogging())
			{
				CvString strLogString;
				strLogString.Format("Moving into enemy territory for a naval blockade with move to, X: %d, Y: %d", pTarget->GetTargetX(), pTarget->GetTargetY());
				LogTacticalMessage(strLogString);
			}
		}
	}
}

void CvTacticalAI::PlotCivilianAttackMoves()
{
	ClearCurrentMoveUnits(AI_TACTICAL_CAPTURE);
	ExecuteCivilianAttackMoves(AI_TACTICAL_TARGET_HIGH_PRIORITY_CIVILIAN);
	ExecuteCivilianAttackMoves(AI_TACTICAL_TARGET_LOW_PRIORITY_CIVILIAN);
}

/// Assigns units to capture undefended civilians
void CvTacticalAI::ExecuteCivilianAttackMoves(AITacticalTargetType eTargetType)
{
	for (CvTacticalTarget* pTarget = GetFirstZoneTarget(eTargetType); pTarget!=NULL; pTarget = GetNextZoneTarget())
	{
		// See what units we have who can reach target this turn
		CvPlot* pPlot = GC.getMap().plot(pTarget->GetTargetX(), pTarget->GetTargetY());
		if(FindUnitsForHarassing(pPlot,1,GD_INT_GET(MAX_HIT_POINTS)/2,-1,DOMAIN_LAND,false,false,1))
		{
			for (size_t i = 0; i < m_CurrentMoveUnits.size(); i++)
			{
				CvUnit* pUnit = m_pPlayer->getUnit(m_CurrentMoveUnits[i].GetID());
				if (!pUnit || !pUnit->canMoveInto(*pPlot, CvUnit::MOVEFLAG_ATTACK))
					continue;
				//don't allow humans to use civilians as bait to lure units out of camps
				if (pUnit->GetDanger() == 0 || pUnit->plot()->getImprovementType()!=(ImprovementTypes)GD_INT_GET(BARBARIAN_CAMP_IMPROVEMENT))
				{
					pUnit->PushMission(CvTypes::getMISSION_MOVE_TO(), pPlot->getX(), pPlot->getY(), CvUnit::MOVEFLAG_NO_EMBARK);

					// Delete this unit from those we have to move
					if (!pUnit->canMove())
						UnitProcessed(m_CurrentMoveUnits[i].GetID());

					if (GC.getLogging() && GC.getAILogging())
					{
						CvString strLogString;
						switch (eTargetType)
						{
						case AI_TACTICAL_TARGET_HIGH_PRIORITY_CIVILIAN:
							strLogString.Format("Attacking high priority civilian, X: %d, Y: %d", pTarget->GetTargetX(),
								pTarget->GetTargetY());
							break;
						case AI_TACTICAL_TARGET_LOW_PRIORITY_CIVILIAN:
							strLogString.Format("Attacking low priority civilian, X: %d, Y: %d", pTarget->GetTargetX(),
								pTarget->GetTargetY());
							break;
						default:
							UNREACHABLE(); // Unsupported `eTargetType`.
						}
						LogTacticalMessage(strLogString);
					}

					break;
				}
			}
		}
	}
}

/// Assigns units to heal
void CvTacticalAI::PlotHealMoves(bool bFirstPass)
{
	ClearCurrentMoveUnits(AI_TACTICAL_HEAL);

	// Loop through all recruited units
	for(list<int>::const_iterator it = m_CurrentTurnUnits.begin(); it != m_CurrentTurnUnits.end(); it++)
	{
		CvUnit* pUnit = m_pPlayer->getUnit(*it);
		if (!pUnit || !pUnit->canUseForTacticalAI())
			continue;

		if (pUnit->shouldHeal(bFirstPass))
			m_CurrentMoveUnits.push_back(CvTacticalUnit(pUnit->GetID()));
	}

	if(m_CurrentMoveUnits.size() > 0)
		ExecuteHeals(bFirstPass);
}

/// Assigns a barbarian to go protect an undefended camp
void CvTacticalAI::PlotBarbarianCampDefense()
{
	ClearCurrentMoveUnits(AI_TACTICAL_BARBARIAN_CAMP);

	for (CvTacticalTarget* pTarget = GetFirstZoneTarget(AI_TACTICAL_TARGET_BARBARIAN_CAMP); pTarget!=NULL; pTarget = GetNextZoneTarget())
	{
		CvPlot* pPlot = GC.getMap().plot(pTarget->GetTargetX(), pTarget->GetTargetY());

		//for the barbarian player AI_TACTICAL_TARGET_BARBARIAN_CAMP does not automatically mean the camp is empty of _barbarian_ defenders (check is only for enemy units)
		CvUnit* currentDefender = pPlot->getBestDefender(BARBARIAN_PLAYER);
		if (currentDefender)
		{
			if (currentDefender->CanUpgradeRightNow(true) && !currentDefender->IsHurt())
			{
				CvUnit* pNewUnit = currentDefender->DoUpgrade(true);
				if (pNewUnit)
					UnitProcessed(pNewUnit->GetID());
			}
			else if (currentDefender->IsCanAttackRanged())
			{
				//don't leave camp
				TacticalAIHelpers::PerformRangedOpportunityAttack(currentDefender);
				currentDefender->PushMission(CvTypes::getMISSION_SKIP());
			}
			else
			{
				//capture unprotected civilians if we can return to camp in the same turn
				CvPlot** neighbors = GC.getMap().getNeighborsShuffled(pPlot);
				for (int i = 0; i < NUM_DIRECTION_TYPES; i++)
				{
					CvPlot* pNeighbor = neighbors[i];
					if (!pNeighbor)
						continue;

					if (!pNeighbor->isEnemyUnit(m_pPlayer->GetID(), true, true, true, true) &&
						pNeighbor->isEnemyUnit(m_pPlayer->GetID(), false, true, true, true) &&
						currentDefender->TurnsToReachTarget(pPlot,0,1)==0)
					{
						currentDefender->PushMission(CvTypes::getMISSION_MOVE_TO(), pNeighbor->getX(), pNeighbor->getY());
						currentDefender->PushMission(CvTypes::getMISSION_MOVE_TO(), pPlot->getX(), pPlot->getY());
						break;
					}
				}

				//melee may attack but never leave camp (because they won't return then)
				TacticalAIHelpers::PerformOpportunityAttack(currentDefender,false);
				currentDefender->PushMission(CvTypes::getMISSION_SKIP());
			}

			UnitProcessed(currentDefender->GetID());
		}
		else if (FindUnitsForHarassing(pPlot,5,-1,-1,DOMAIN_LAND,false,false,1))
		{
			CvUnit* pUnit = (m_CurrentMoveUnits.size() > 0) ? m_pPlayer->getUnit(m_CurrentMoveUnits.begin()->GetID()) : 0;
			ExecuteMoveToPlot(pUnit,pPlot);
			if (GC.getLogging() && GC.getAILogging())
			{
				CvString strLogString;
				strLogString.Format("Moving to protect camp, X: %d, Y: %d", pTarget->GetTargetX(), pTarget->GetTargetY());
				LogTacticalMessage(strLogString);
			}
		}
	}
}

/// Make a defensive move to garrison a city
void CvTacticalAI::PlotGarrisonMoves(int iNumTurnsAway)
{
	ClearCurrentMoveUnits(AI_TACTICAL_GARRISON);

	for (CvTacticalTarget* pTarget = GetFirstZoneTarget(AI_TACTICAL_TARGET_FRIENDLY_CITY); pTarget!=NULL; pTarget = GetNextZoneTarget())
	{
		CvPlot* pPlot = GC.getMap().plot(pTarget->GetTargetX(), pTarget->GetTargetY());
		CvCity* pCity = pPlot->getPlotCity();
		if(!pCity)
			continue;

		// it's possible that the city did not perform a ranged attack this turn yet although enemies are present
		// this depends on the tactical posture ... so let's try again here as a safety net
		CvUnit* pEnemyPlot = pCity->getBestRangedStrikeTarget();
		if (pEnemyPlot)
			pCity->rangeStrike(pEnemyPlot->getX(), pEnemyPlot->getY());

		// ignore core cities here (handled by homeland ai)
		if (!pCity->isBorderCity() && !pCity->GetCityCitizens()->AnyPlotBlockaded() && !m_pPlayer->GetMilitaryAI()->IsExposedToEnemy(pCity,NO_PLAYER))
			continue;

		for (int iI = 0; iI < pPlot->getNumUnits(); iI++)
		{
			CvUnit* pUnit = pPlot->getUnitByIndex(iI);
			// Naval units in cities shouldn't stay idle
			if (pUnit->getDomainType() == DOMAIN_SEA)
			{
				if (pUnit->getOwner() != m_pPlayer->GetID())
					continue;

				m_CurrentMoveUnits.push_back(CvTacticalUnit(pUnit->GetID()));
			}
		}

		// Garrisons are recruited into m_CurrentTurnUnits like any other unit
		CvUnit* pGarrison = pCity->GetGarrisonedUnit();

		// Allow valid land or naval garrisons, but don't use recon units as garrisons
		if (pGarrison && (!pGarrison->CanGarrison() || pGarrison->getUnitInfo().GetDefaultUnitAIType() == UNITAI_EXPLORE))
			pGarrison = NULL;

		if (pGarrison)
		{
			if (pGarrison->CanUpgradeRightNow(false) && !pGarrison->IsHurt())
			{
				// Don't upgrade if we will go over supply
				if (m_pPlayer->GetNumUnitsToSupply() < m_pPlayer->GetNumUnitsSupplied() || !pGarrison->isNoSupply())
				{
					CvUnit* pNewUnit = pGarrison->DoUpgrade();
					if (pNewUnit)
						UnitProcessed(pNewUnit->GetID());
				}
			}

			//sometimes we have an accidental garrison ...
			if (pGarrison->AI_getUnitAIType() == UNITAI_EXPLORE || pGarrison->isDelayedDeath() || pGarrison->TurnProcessed() || pGarrison->getArmyID()!=-1)
				continue;

			//first check how many enemies are around
			int iEnemyCount = 0;
			for (int i = RING0_PLOTS; i < RING3_PLOTS; i++)
			{
				CvPlot* pNeighbor = iterateRingPlots(pPlot, i);
				if (pNeighbor && pNeighbor->isEnemyUnit(m_pPlayer->GetID(), true, true))
				{
					if (i < RING1_PLOTS)
						iEnemyCount++;
					else
					{
						CvUnit* pEnemy = pNeighbor->getBestDefender(NO_PLAYER, m_pPlayer->GetID(), NULL, true);
						ASSERT(pEnemy, "isEnemyUnit is true, but getBestDefender didn't return a unit");
						if (!pEnemy)
							continue;
						ReachablePlots reachablePlots = pEnemy->GetAllPlotsInReachThisTurn(true, true, true, pEnemy->maxMoves());

						if (reachablePlots.find(pPlot->GetPlotIndex()) != reachablePlots.end())
							iEnemyCount++;
					}
				}
			}

			// A land garrison facing 2 or more enemies, or in a city that falls even with it inside, stays
			// unprocessed, so the zone searches can fit it into the zone's plan; PlotDeferredGarrisonMoves takes the rest
			if (pGarrison->getDomainType() == DOMAIN_LAND && (iEnemyCount >= 2 || TacticalAIHelpers::IsCityFallingWithGarrison(pGarrison)))
			{
				m_DeferredGarrisons[pGarrison->GetID()] = false;

				if (GC.getLogging() && GC.getAILogging())
				{
					CvString strLogString;
					strLogString.Format("Garrison %d in %s left to zone work, %d enemies close", pGarrison->GetID(), pCity->getNameNoSpace().c_str(), iEnemyCount);
					LogTacticalMessage(strLogString);
				}
			}
			else
			{
				//here we have more advanced logic and allow some movement if it's safe (and it's not our last stand)
				TacticalAIHelpers::PerformOpportunityAttack(pGarrison, iEnemyCount < 2 && m_pPlayer->getNumCities() > 1 );

				//do not call finishMoves() else the garrison will not heal!
				pGarrison->PushMission(CvTypes::getMISSION_SKIP());
				pGarrison->SetTurnProcessed(true);
			}

			//don't try to find a better garrison while under siege
			if (pCity->isUnderSiege())
				continue;
		}

		// Vox Deorum: leave potential recruits available for the operational command loop.
		if (MOD_VOX_TACTICAL_OPERATIONAL_LOOP && !m_pPlayer->isBarbarian())
			continue;

		//prefer ranged land units as garrisons ...
		bool bWantGarrison = (pGarrison == NULL || !pGarrison->isNativeDomain(pPlot) || !pGarrison->IsCanAttackRanged() || pGarrison->GetRange() < 2);
		if ( bWantGarrison && pCity->NeedsGarrison() )
		{
			// Grab units that make sense for this move type
			CvUnit* pUnit = FindUnitForThisMove(AI_TACTICAL_GARRISON, pPlot, iNumTurnsAway);
			if (pUnit)
			{
				//move out old garrison if necessary
				if (pGarrison && pUnit->CanSafelyReachInXTurns(pPlot, 0))
				{
					CvPlot* pFreePlot = pCity->GetPlotForNewUnit(pGarrison->getUnitType(), false);
					if (pFreePlot)
					{
						// Vox Deorum: release the old garrison for other assignments only if it left the city.
						ExecuteMoveToPlot(pGarrison, pFreePlot, false);
						if (pGarrison->plot() != pPlot)
							m_DeferredGarrisons.erase(pGarrison->GetID());
					}
				}

				//if the old garrison did not move out this will fail (possibly also for other reasons)
				int iTurnsLeft = ExecuteMoveToPlot(pUnit, pPlot);

				//if everything went according to plan ...
				if (iTurnsLeft != INT_MAX)
				{
					if (GC.getLogging() && GC.getAILogging())
					{
						CvString strLogString;
						strLogString.Format("Unit %d, moving to garrison, X: %d, Y: %d, Priority: %d, Turns Away: %d", 
							pUnit->GetID(), pTarget->GetTargetX(), pTarget->GetTargetY(), pTarget->GetAuxIntData(), iTurnsLeft);
						LogTacticalMessage(strLogString);
					}

					//just in case we're doing this with enemy arounds and have movement left
					TacticalAIHelpers::PerformOpportunityAttack(pUnit);

					//the new garrison came from the tactical AI current turn units, so need to mark it
					UnitProcessed(pUnit->GetID());
				}
			}
		}
	}

	for (size_t iI = 0; iI < m_CurrentMoveUnits.size(); iI++)
	{
		CvUnit* pUnit = m_pPlayer->getUnit(m_CurrentMoveUnits[iI].GetID());
		if (!pUnit)
			continue;

		bool bUpgraded = false;
		if (pUnit->CanUpgradeRightNow(false) && !pUnit->IsHurt())
		{
			// Don't upgrade if we will go over supply
			if (m_pPlayer->GetNumUnitsToSupply() < m_pPlayer->GetNumUnitsSupplied() || !pUnit->isNoSupply())
			{
				CvUnit* pNewUnit = pUnit->DoUpgrade();
				if (pNewUnit)
				{
					bUpgraded = true;
					UnitProcessed(pNewUnit->GetID());
				}
			}
		}

		if (!bUpgraded)
			TacticalAIHelpers::PerformOpportunityAttack(pUnit, true);
	}
}

/// Finishes the land garrisons that PlotGarrisonMoves left to the zone searches and the searches did not finish.
/// A garrison that a finished plan told to hold only skips its turn. One that no plan used, or that a plan left free,
/// still gets the opportunity attack that PlotGarrisonMoves did not make.
void CvTacticalAI::PlotDeferredGarrisonMoves()
{
	ClearCurrentMoveUnits(AI_TACTICAL_GARRISON);

	int iLoop = 0;
	for (CvCity* pCity = m_pPlayer->firstCity(&iLoop); pCity; pCity = m_pPlayer->nextCity(&iLoop))
	{
		CvUnit* pGarrison = pCity->GetGarrisonedUnit();
		if (!pGarrison || pGarrison->getDomainType() != DOMAIN_LAND || !pGarrison->CanGarrison() || pGarrison->getUnitInfo().GetDefaultUnitAIType() == UNITAI_EXPLORE)
			continue;
		if (pGarrison->AI_getUnitAIType() == UNITAI_EXPLORE || pGarrison->isDelayedDeath() || pGarrison->TurnProcessed() || pGarrison->getArmyID() != -1)
			continue;

		// the same cities as in PlotGarrisonMoves: friendly city targets need a border score (see FindTacticalTargets)
		CvTacticalDominanceZone* pLandZone = GetTacticalAnalysisMap()->GetZoneByCity(pCity, false);
		CvTacticalDominanceZone* pWaterZone = GetTacticalAnalysisMap()->GetZoneByCity(pCity, true);
		if ((pLandZone ? pLandZone->GetBorderScore(DOMAIN_LAND) : 0) + (pWaterZone ? pWaterZone->GetBorderScore(DOMAIN_SEA) : 0) <= 0)
			continue;

		// and the same frontline filter, checked last because it is the costly part
		if (!pCity->isBorderCity() && !pCity->GetCityCitizens()->AnyPlotBlockaded() && !m_pPlayer->GetMilitaryAI()->IsExposedToEnemy(pCity,NO_PLAYER))
			continue;

		std::map<int, bool>::const_iterator itDeferred = m_DeferredGarrisons.find(pGarrison->GetID());
		if (itDeferred != m_DeferredGarrisons.end() && !itDeferred->second)
		{
			TacticalAIHelpers::PerformOpportunityAttack(pGarrison, false);
			//a garrison that can move after attacking runs a plan, which may already have finished or upgraded it
			if (pGarrison->isDelayedDeath() || pGarrison->TurnProcessed())
				continue;
		}

		//do not call finishMoves() else the garrison will not heal!
		pGarrison->PushMission(CvTypes::getMISSION_SKIP());
		UnitProcessed(pGarrison->GetID());

		if (GC.getLogging() && GC.getAILogging())
		{
			CvString strLogString;
			strLogString.Format("Garrison %d in %s unused by zone work", pGarrison->GetID(), pCity->getNameNoSpace().c_str());
			LogTacticalMessage(strLogString);
		}
	}
}

/// Establish a defensive bastion adjacent to a city
void CvTacticalAI::PlotBastionMoves(int iNumTurnsAway)
{
	ClearCurrentMoveUnits(AI_TACTICAL_GUARD);

	for (CvTacticalTarget* pTarget = GetFirstZoneTarget(AI_TACTICAL_TARGET_DEFENSIVE_BASTION); pTarget!=NULL; pTarget = GetNextZoneTarget())
	{
		CvPlot* pPlot = GC.getMap().plot(pTarget->GetTargetX(), pTarget->GetTargetY());
		if (!TacticalAIHelpers::IsCloseToContestedBorder(m_pPlayer,pPlot))
			continue;

		// Grab units that make sense for this move type
		CvUnit* pUnit = FindUnitForThisMove(AI_TACTICAL_GUARD, pPlot, iNumTurnsAway);

		//move may fail if the plot is already occupied (can happen if another unit moved there during this turn)
		if (pUnit && ExecuteMoveToPlot(pUnit, pPlot, true, CvUnit::MOVEFLAG_SAFE_EMBARK_ONLY)==0)
		{
			if (pUnit->CanUpgradeRightNow(false) && !pUnit->IsHurt())
			{
				// Don't upgrade if we will go over supply
				if (m_pPlayer->GetNumUnitsToSupply() < m_pPlayer->GetNumUnitsSupplied() || !pUnit->isNoSupply())
				{
					CvUnit* pNewUnit = pUnit->DoUpgrade();
					if (pNewUnit)
						UnitProcessed(pNewUnit->GetID());
				}
			}
			if (GC.getLogging() && GC.getAILogging())
			{
				CvString strLogString;
				strLogString.Format("Bastion, X: %d, Y: %d, Priority: %d, Turns Away: %d", pTarget->GetTargetX(), pTarget->GetTargetY(), pTarget->GetAuxIntData(), iNumTurnsAway);
				LogTacticalMessage(strLogString);
			}
		}
	}
}

/// Make a defensive move to guard an improvement
void CvTacticalAI::PlotGuardImprovementMoves(int iNumTurnsAway)
{
	ClearCurrentMoveUnits(AI_TACTICAL_GUARD);

	for (CvTacticalTarget* pTarget = GetFirstZoneTarget(AI_TACTICAL_TARGET_IMPROVEMENT_TO_DEFEND); pTarget!=NULL; pTarget = GetNextZoneTarget())
	{
		// Grab units that make sense for this move type
		CvPlot* pPlot = GC.getMap().plot(pTarget->GetTargetX(), pTarget->GetTargetY());
		CvUnit* pUnit = FindUnitForThisMove(AI_TACTICAL_GUARD, pPlot, iNumTurnsAway);

		//move may fail if the plot is already occupied (can happen if another unit moved there during this turn)
		if (pUnit && ExecuteMoveToPlot(pUnit, pPlot, true, CvUnit::MOVEFLAG_AI_ABORT_IN_DANGER)==0)
		{
			if (pUnit->CanUpgradeRightNow(false) && !pUnit->IsHurt())
			{
				// Don't upgrade if we will go over supply
				if (m_pPlayer->GetNumUnitsToSupply() < m_pPlayer->GetNumUnitsSupplied() || !pUnit->isNoSupply())
				{
					CvUnit* pNewUnit = pUnit->DoUpgrade();
					if (pNewUnit)
						UnitProcessed(pNewUnit->GetID());
				}
			}
			if(GC.getLogging() && GC.getAILogging())
			{
				CvString strLogString;
				strLogString.Format("Guard Improvement, X: %d, Y: %d, Turns Away: %d", pTarget->GetTargetX(), pTarget->GetTargetY(), iNumTurnsAway);
				LogTacticalMessage(strLogString);
			}
		}
	}
}

/// Set fighters to intercept
void CvTacticalAI::PlotAirPatrolMoves()
{
	ClearCurrentMoveUnits(AI_TACTICAL_AIRPATROL);
	if (MOD_VOX_TACTICAL_AIR_SEARCH)
	{
		vector<int> candidates, selected;
		for (list<int>::const_iterator it = m_CurrentTurnUnits.begin(); it != m_CurrentTurnUnits.end(); ++it)
		{
			CvUnit* unit = m_pPlayer->getUnit(*it);
			if (unit && unit->canUseForTacticalAI() && unit->canAirPatrol(NULL))
				candidates.push_back(*it);
		}
		if (!candidates.empty())
		{
			m_pPlayer->UpdateDangerPlotsIfDirty();
			TacticalAIHelpers::ScoreAirPatrols(m_pPlayer->GetID(), NULL, candidates, selected);
			for (size_t i = 0; i < selected.size(); ++i)
				m_CurrentMoveUnits.push_back(CvTacticalUnit(selected[i]));
			ExecuteAirPatrolMoves();
		}
		return;
	}
	std::vector<CvPlot*> checkedPlotList;

	// Loop through all recruited units
	for(list<int>::const_iterator it = m_CurrentTurnUnits.begin(); it != m_CurrentTurnUnits.end(); it++)
	{
		CvUnit* pUnit = m_pPlayer->getUnit(*it);
		if (pUnit && pUnit->getDomainType()==DOMAIN_AIR && pUnit->canUseForTacticalAI())
		{
			// Am I eligible to intercept? We only commandeered units which won't be rebased
			if(pUnit->canAirPatrol(NULL))
			{
				CvPlot* pUnitPlot = pUnit->plot();
				int iNumNearbyBombers = m_pPlayer->GetMilitaryAI()->GetNumEnemyAirUnitsInRange(pUnitPlot, pUnit->GetRange(), false/*bCountFighters*/, true/*bCountBombers*/);
				int iNumNearbyFighters = m_pPlayer->GetMilitaryAI()->GetNumEnemyAirUnitsInRange(pUnitPlot, pUnit->GetRange(), true/*bCountFighters*/, false/*bCountBombers*/);
				int iNumPlotNumAlreadySet = std::count(checkedPlotList.begin(), checkedPlotList.end(), pUnitPlot);

				// To at least intercept once if only one bomber found.
				if (iNumNearbyBombers == 1)
					iNumNearbyBombers++;

				// TODO: we should not just use any interceptor but the best one (depending on promotions etc)
				int maxInterceptorsWanted = (iNumNearbyBombers / 2) + (iNumNearbyFighters / 4);
				if (iNumPlotNumAlreadySet < maxInterceptorsWanted)
				{
					checkedPlotList.push_back(pUnitPlot);
					m_CurrentMoveUnits.push_back(CvTacticalUnit(pUnit->GetID()));
				}
			}
		}
	}

	if(m_CurrentMoveUnits.size() > 0)
	{
		ExecuteAirPatrolMoves();
	}
}

/// Spend money to buy defenses
void CvTacticalAI::PlotEmergencyPurchases(CvTacticalDominanceZone* pZone)
{
	if(!pZone || pZone->IsWater())
		return;

	CvCity* pCity = pZone->GetZoneCity();
	if (!pCity || pCity->getOwner() != m_pPlayer->GetID())
		return;

	// Don't waste money if there's no hope
	if (pCity->isInDangerOfFalling())
		return;

	// Sometimes buying a unit is useless
	bool bWantUnits = true;
	if (MOD_BALANCE_PURCHASED_UNIT_DAMAGE && pCity->getDamage() * 2 > pCity->GetMaxHitPoints())
		bWantUnits = false;

	// If we need additional units - ignore the supply limit here, we're probably losing units anyway
	if (pZone->GetOverallDominanceFlag()>TACTICAL_DOMINANCE_FRIENDLY || pCity->isUnderSiege())
	{
		if (!MOD_BALANCE_BUILDING_INVESTMENTS)
			m_pPlayer->GetMilitaryAI()->BuyEmergencyBuilding(pCity);

		if (!MOD_BALANCE_UNIT_INVESTMENTS)
		{
			//only buy ranged if there's no garrison
			//otherwise it will be placed outside of the city and most probably die instantly
			if (!pCity->HasGarrison())
				m_pPlayer->GetMilitaryAI()->BuyEmergencyUnit(UNITAI_RANGED, pCity);
			else if (bWantUnits)
			{
				//in water zones buy naval melee
				if (pZone->IsWater() && pCity->isCoastal())
					m_pPlayer->GetMilitaryAI()->BuyEmergencyUnit(UNITAI_ATTACK_SEA, pCity);
				else
					//otherwise buy defensive land units
					if (!MOD_AI_UNIT_PRODUCTION)
						m_pPlayer->GetMilitaryAI()->BuyEmergencyUnit(GC.getGame().randRangeExclusive(0, 5, CvSeeder(pCity->plot()->GetPseudoRandomSeed())) < 2 ? UNITAI_COUNTER : UNITAI_DEFENSE, pCity);
					else //AI Unit Production : Counter is AA only now
						m_pPlayer->GetMilitaryAI()->BuyEmergencyUnit(UNITAI_DEFENSE, pCity);
			}
		}
	}
}

/// Move naval units over top of unprotected embarked units
void CvTacticalAI::PlotNavalEscortMoves()
{
	ClearCurrentMoveUnits(AI_TACTICAL_ESCORT);

	std::vector<CvUnit*> vTargetUnits;
	int iLoop = 0;
	for(CvUnit* pLoopUnit = m_pPlayer->firstUnit(&iLoop); pLoopUnit != NULL; pLoopUnit = m_pPlayer->nextUnit(&iLoop))
	{
		if (pLoopUnit->isEmbarked())
			vTargetUnits.push_back(pLoopUnit);
	}

	// Loop through all recruited units
	for(list<int>::const_iterator it = m_CurrentTurnUnits.begin(); it != m_CurrentTurnUnits.end(); it++)
	{
		CvUnit* pUnit = m_pPlayer->getUnit(*it);
		if (pUnit && pUnit->canUseForTacticalAI() && !pUnit->shouldHeal(false))
		{
			// Am I a naval combat unit?
			if(pUnit->getDomainType() == DOMAIN_SEA && pUnit->IsCanAttack())
			{
				//any embarked unit close by?
				int iMaxDist = (pUnit->getMoves() + GD_INT_GET(MOVE_DENOMINATOR) - 1) / GD_INT_GET(MOVE_DENOMINATOR) + 1;
				for (size_t i=0; i<vTargetUnits.size(); i++)
				{
					if (plotDistance(*pUnit->plot(),*vTargetUnits[i]->plot())<=iMaxDist)
					{
						m_CurrentMoveUnits.push_back(CvTacticalUnit(pUnit->GetID()));
						break;
					}
				}
			}
		}
	}

	if(m_CurrentMoveUnits.size() > 0)
	{
		ExecuteEscortEmbarkedMoves(vTargetUnits);
	}
}

// PLOT MOVES FOR ZONE TACTICAL POSTURES

/// Win an attrition campaign with bombardments
void CvTacticalAI::PlotAttritionAttacks(CvTacticalDominanceZone* pZone)
{
	(void)pZone; //unused but can be inspected
	ClearCurrentMoveUnits(AI_TACTICAL_ATTRITION);

	//todo: the targets are sorted in a very rough "how bad can they hit us" order
	//but we should probably sort them in a "how bad can we hit them" order
	for (CvTacticalTarget* pTarget = GetFirstZoneTarget(AI_TACTICAL_TARGET_ENEMY_COMBAT_UNIT, AL_LOW); pTarget!=NULL; pTarget = GetNextZoneTarget(AL_LOW))
		ExecuteDestroyEnemyUnits(*pTarget, AL_LOW, kSearchIntentAttrition);

	//don't expose our units for city attacks here; if we are likely to succeed we don't call PlotAttritionAttacks
}

/// Defeat enemy units by using our advantage in numbers
void CvTacticalAI::PlotExploitFlanksMoves(CvTacticalDominanceZone* pZone)
{
	(void)pZone; //unused but can be inspected
	ClearCurrentMoveUnits(AI_TACTICAL_FLANKATTACK);

	for (CvTacticalTarget* pTarget = GetFirstZoneTarget(AI_TACTICAL_TARGET_ENEMY_COMBAT_UNIT, AL_MEDIUM); pTarget!=NULL; pTarget = GetNextZoneTarget(AL_MEDIUM))
		ExecuteDestroyEnemyUnits(*pTarget, AL_MEDIUM, kSearchIntentExploitFlanks);

	//just in case there is a city ... it can happen that the city is wide open and the defenders are on another island
	ExecuteCaptureCityMoves();
}

/// We have more overall strength than enemy, defeat his army first
void CvTacticalAI::PlotSteamrollMoves(CvTacticalDominanceZone* pZone)
{
	(void)pZone; //unused but can be inspected
	ClearCurrentMoveUnits(AI_TACTICAL_STEAMROLL);

	// See if there are any kill attacks we can make.
	for (CvTacticalTarget* pTarget = GetFirstZoneTarget(AI_TACTICAL_TARGET_ENEMY_COMBAT_UNIT, AL_HIGH); pTarget != NULL; pTarget = GetNextZoneTarget(AL_HIGH))
		ExecuteDestroyEnemyUnits(*pTarget, AL_HIGH, kSearchIntentSteamroll);

	// Now go after the city
	ExecuteCaptureCityMoves();
}

/// We should be strong enough to take out the city before the enemy can whittle us down with ranged attacks
void CvTacticalAI::PlotSurgicalCityStrikeMoves(CvTacticalDominanceZone* pZone)
{
	(void)pZone; //unused but can be inspected
	ClearCurrentMoveUnits(AI_TACTICAL_SURGICAL_STRIKE);

	// Attack the city first
	ExecuteCaptureCityMoves();

	// Take any other really good attacks we've set up
	for (CvTacticalTarget* pTarget = GetFirstZoneTarget(AI_TACTICAL_TARGET_ENEMY_COMBAT_UNIT, AL_MEDIUM); pTarget != NULL; pTarget = GetNextZoneTarget(AL_MEDIUM))
		ExecuteDestroyEnemyUnits(*pTarget, AL_MEDIUM, kSearchIntentSurgicalStrikeSupport);
}

/// Build a defensive shell around this city
void CvTacticalAI::PlotHedgehogMoves(CvTacticalDominanceZone* pZone)
{
	ClearCurrentMoveUnits(AI_TACTICAL_HEDGEHOG);

	// Be careful with our units, we don't have so many
	for (CvTacticalTarget* pTarget = GetFirstZoneTarget(AI_TACTICAL_TARGET_ENEMY_COMBAT_UNIT, AL_LOW); pTarget != NULL; pTarget = GetNextZoneTarget(AL_LOW))
		ExecuteDestroyEnemyUnits(*pTarget, AL_LOW, kSearchIntentHedgehog);

	// exception : early reinforcement before attacks in other zones are considered
	PlotReinforcementMoves(pZone);
}

/// Try to push back the invader
void CvTacticalAI::PlotCounterattackMoves(CvTacticalDominanceZone* pZone)
{
	(void)pZone; //unused but can be inspected
	ClearCurrentMoveUnits(AI_TACTICAL_COUNTERATTACK);

	// Attack priority unit targets
	for (CvTacticalTarget* pTarget = GetFirstZoneTarget(AI_TACTICAL_TARGET_ENEMY_COMBAT_UNIT, AL_MEDIUM); pTarget != NULL; pTarget = GetNextZoneTarget(AL_MEDIUM))
		ExecuteDestroyEnemyUnits(*pTarget, AL_MEDIUM, kSearchIntentCounterattack);

}

/// Withdraw out of current dominance zone
void CvTacticalAI::PlotWithdrawMoves(CvTacticalDominanceZone* pZone)
{
	if (!pZone)
		return;

	ClearCurrentMoveUnits(AI_TACTICAL_WITHDRAW);

	// Loop through all recruited units
	for(list<int>::const_iterator it = m_CurrentTurnUnits.begin(); it != m_CurrentTurnUnits.end(); it++)
	{
		CvUnit* pUnit = m_pPlayer->getUnit(*it);
		if (pUnit && pUnit->canUseForTacticalAI())
		{
			// Recent, healthy deployments need to attack!
			if (pUnit->IsRecentlyDeployedFromOperation() && (pUnit->GetCurrHitPoints() > pUnit->GetMaxHitPoints()/2))
				continue;

			// Am I in the current dominance zone?
			// Units in other dominance zones need to fend for themselves, depending on their own posture
			CvTacticalDominanceZone* pUnitZone = GetTacticalAnalysisMap()->GetZoneByPlot(pUnit->plot());
			if (pUnitZone != pZone)
				continue;

			// A garrison the garrison pass left to zone work keeps holding its city, unless the city falls anyway
			if (TacticalAIHelpers::IsHeldGarrison(pUnit) && !TacticalAIHelpers::IsCityFallingWithGarrison(pUnit))
				continue;

			// However, zones might overlap borders, so double check that we don't give up our border forts
			if (pZone->GetTerritoryType() != TACTICAL_TERRITORY_FRIENDLY)
			{
				if (TacticalAIHelpers::IsPlayerCitadel(pUnit->plot(), pUnit->getOwner()) && pUnit->getDomainType() == DOMAIN_LAND)
					continue;

				if (pUnit->plot()->IsFriendlyTerritory(pUnit->getOwner()) && !pUnit->plot()->IsAdjacentOwnedByEnemy(pUnit->getTeam()))
					continue;
			}

			m_CurrentMoveUnits.push_back(CvTacticalUnit(pUnit->GetID()));
			//we will later sort by "attack strength" so fake it
			//ranged/slow units should retreat first, ie have a high strength
			int iFakeStrength = (pUnit->IsCanAttackRanged() ? 30 : 20) - pUnit->baseMoves(false);
			m_CurrentMoveUnits.back().SetAttackStrength(iFakeStrength);
			m_CurrentMoveUnits.back().SetHealthPercent(1, 1);
		}
	}

	if(m_CurrentMoveUnits.size() > 0)
	{
		//melee units should retreat last
		std::stable_sort(m_CurrentMoveUnits.begin(), m_CurrentMoveUnits.end());
		ExecuteWithdrawMoves();
	}
}

/// Close units in on primary target of this dominance zone
void CvTacticalAI::PlotReinforcementMoves(CvTacticalDominanceZone* pTargetZone)
{
	ClearCurrentMoveUnits(AI_TACTICAL_REINFORCE);

	//sometimes there is nothing to do ...
	if (!pTargetZone || pTargetZone->GetPosture() == TACTICAL_POSTURE_WITHDRAW)
		return;

	//don't try to reinforce wilderness zones
	CvCity* pZoneCity = pTargetZone->GetZoneCity();
	if (!pZoneCity)
		return;
	
	//don't try to reinforce neutral zones if there are no enemies
	if (pZoneCity->getTeam() != m_pPlayer->getTeam() && pTargetZone->GetTotalEnemyUnitCount()==0)
		return;

	//sometimes we do not need further reinforcement - should we check whether we still need siege units specifically?
	bool bNeedMeleeOnly = false;
	eTacticalDominanceFlags eRangedDominance = pTargetZone->IsWater() ? pTargetZone->GetNavalRangedDominanceFlag(100) : pTargetZone->GetRangedDominanceFlag(100);
	if (pTargetZone->GetOverallDominanceFlag() == TACTICAL_DOMINANCE_FRIENDLY && eRangedDominance == TACTICAL_DOMINANCE_FRIENDLY)
	{
		if (pZoneCity->getTeam() == m_pPlayer->getTeam())
		{
			// Our own cities need no capturer, so any friendly strength there is enough, as in Vox Populi.
			if ((pTargetZone->IsWater() ? pTargetZone->GetFriendlyNavalStrength() : pTargetZone->GetFriendlyMeleeStrength()) > 0)
				return;
		}
		else
		{
			// Vox Deorum: the zone strength figures also count ranged units, so look for a unit in the zone that can attack by moving
			DomainTypes eZoneDomain = pTargetZone->IsWater() ? DOMAIN_SEA : DOMAIN_LAND;
			int iUnitLoop = 0;
			for (CvUnit* pUnit = m_pPlayer->firstUnit(&iUnitLoop); pUnit != NULL; pUnit = m_pPlayer->nextUnit(&iUnitLoop))
			{
				if (pUnit->isDelayedDeath() || !pUnit->plot())
					continue;
				if (pUnit->getDomainType() == eZoneDomain && pUnit->IsCanAttackWithMove() &&
					GetTacticalAnalysisMap()->GetZoneByPlot(pUnit->plot()) == pTargetZone)
					return;
			}
		}
		bNeedMeleeOnly = true; //get in melee units to capture a city!
	}

	//sometimes it's pointless, too far out
	if (!pTargetZone->HasNeighborZone(m_pPlayer->GetID()) && pTargetZone->GetOverallDominanceFlag() == TACTICAL_DOMINANCE_ENEMY)
		return;

	// we want units which are somewhat close (so we don't deplete other combat zones) 
	// do not set a player - that way we can traverse unrevealed plots and foreign territory
	SPathFinderUserData data(NO_PLAYER, PT_ARMY_MIXED, NO_PLAYER, GetRecruitRange());
	CvPlot* pTargetPlot = pZoneCity->plot();

	ReachablePlots relevantPlots = GC.GetStepFinder().GetPlotsInReach(pTargetPlot, data);

	int iMoveUnitsAlreadyInZone = 0;
	for (ReachablePlots::const_iterator it = relevantPlots.begin(); it != relevantPlots.end(); ++it)
	{
		CvPlot* pPlot = GC.getMap().plotByIndexUnchecked( it->iPlotIndex );
		for (int i = 0; i < pPlot->getNumUnits(); i++)
		{
			CvUnit* pUnit = pPlot->getUnitByIndex(i);
			if (pUnit->getOwner()==m_pPlayer->GetID() && pUnit->canUseForTacticalAI())
			{
				CvTacticalDominanceZone* pUnitZone = GetTacticalAnalysisMap()->GetZoneByPlot(pUnit->plot());
				if (pUnitZone && pUnitZone != pTargetZone)
				{
					//a garrison left to its own zone's searches is not available elsewhere
					if (m_DeferredGarrisons.find(pUnit->GetID()) != m_DeferredGarrisons.end())
						continue;

					//we should not pull units from zones which need them
					if (pUnitZone->GetOverallDominanceFlag() != TACTICAL_DOMINANCE_FRIENDLY && pUnitZone->GetPosture() != TACTICAL_POSTURE_WITHDRAW)
						if (!pPlot->isCity() || pPlot->getPlotCity()->isInDangerOfFalling() || pUnit->getDomainType() == DOMAIN_SEA)
							if (!pUnit->isEmbarked()) //cannot fight if embarked, so we can take it!
								continue;
				}

				// Skip ranged if we only need melee
				if (bNeedMeleeOnly && pUnit->IsCanAttackRanged())
					continue;

				// Carriers have special moves
				if (pUnit->AI_getUnitAIType() == UNITAI_CARRIER_SEA)
					continue;

				// Do not move siege units into enemy dominated zones ... wait until we have some cover!
				if (pUnit->AI_getUnitAIType() == UNITAI_CITY_BOMBARD && pTargetZone->GetOverallDominanceFlag() == TACTICAL_DOMINANCE_ENEMY)
					continue;

				//don't send generals / admirals across the map in an uncontrolled and potentially unescorted manner
				//it's enough if we recruit them for armies or combat sim
				if (pUnit->IsGreatGeneral() || pUnit->IsGreatAdmiral() || (pUnit->IsSapper() && pUnit->IsCivilianUnit()))
					continue;

				//conversely, don't leave generals out in the cold
				if (pUnit->IsCoveringFriendlyCivilian())
				{
					//a bit weird to just push a mission and not make an explicit plot/execute pair for this but should be ok
					pUnit->PushMission(CvTypes::getMISSION_SKIP());
					UnitProcessed(pUnit->GetID());
					continue;
				}

				// Proper domain of unit?
				// Note that coastal cities have two zones, so we will call this method twice
				if ((pTargetZone->IsWater() && pUnit->getDomainType() == DOMAIN_SEA) ||
					(!pTargetZone->IsWater() && pUnit->getDomainType() == DOMAIN_LAND))
				{
					// don't use near-dead units to attack ... misuse the flag here to be more careful when attacking
					if (pUnit->shouldHeal(pTargetZone->GetTerritoryType() == TACTICAL_TERRITORY_FRIENDLY))
						continue;

					//don't run away if there's other work to do (will eventually be handled by ExecuteAttackWithUnits)
					bool bHaveFarTarget = false;
					vector<pair<CvPlot*,bool>> altTargets = TacticalAIHelpers::GetTargetsInRange(pUnit, false, false);
					for (size_t j = 0; j < altTargets.size(); j++)
						bHaveFarTarget |= (plotDistance(*altTargets[j].first, *pTargetPlot) > TACTICAL_COMBAT_MAX_TARGET_DISTANCE);

					if (bHaveFarTarget)
						continue;

					CvTacticalUnit unit(pUnit->GetID());
					unit.SetMovesToTarget(it->iPathLength);
					m_CurrentMoveUnits.push_back(unit);

					if (m_pPlayer->GetTacticalAI()->GetTacticalAnalysisMap()->GetZoneByPlot(pUnit->plot()) == pTargetZone)
						iMoveUnitsAlreadyInZone++;
				}
			}
		}
	}

	//if we only have a single unit to work with in total, this is a case for pillage moves or the like
	if (pTargetZone->GetTotalFriendlyUnitCount() + m_CurrentMoveUnits.size() - iMoveUnitsAlreadyInZone < 2)
		return;

	if (m_CurrentMoveUnits.size() > 0)
	{
		vector<CvUnit*> vUnits;
		for (size_t i = 0; i < m_CurrentMoveUnits.size(); i++)
		{
			CvUnit* pUnit = m_pPlayer->getUnit( m_CurrentMoveUnits[i].GetID() );
			if (pUnit->canUseNow())
				vUnits.push_back(pUnit);
		}

		PositionUnitsAroundTarget(vUnits, pTargetPlot, kSearchIntentReinforce);
	}
}

/// Log that we couldn't find assignments for some units
void CvTacticalAI::ReviewUnassignedUnits()
{
	// Loop through all remaining units.
	// Do not call UnitProcessed() from here as it may invalidate our iterator
	for(list<int>::const_iterator it = m_CurrentTurnUnits.begin(); it != m_CurrentTurnUnits.end(); it++)
	{
		CvUnit* pUnit = m_pPlayer->getUnit(*it);
		if (pUnit && pUnit->canUseForTacticalAI())
		{
			//don't overwrite army moves ... everything else is fair game
			if (pUnit->getArmyID()==-1)
				pUnit->setTacticalMove(AI_TACTICAL_UNASSIGNED);

			//there shouldn't be any danger but just in case
			CvPlot* pSafePlot = pUnit->GetDanger() > pUnit->ActualHealRate(pUnit->plot()) ? TacticalAIHelpers::FindSafestPlotInReach(pUnit, true).first : NULL;
			if (pSafePlot)
			{
				pUnit->PushMission(CvTypes::getMISSION_MOVE_TO(), pSafePlot->getX(), pSafePlot->getY());

				if (pUnit->CanUpgradeRightNow(false) && !pUnit->IsHurt())
				{
					// Don't upgrade if we will go over supply
					if (m_pPlayer->GetNumUnitsToSupply() < m_pPlayer->GetNumUnitsSupplied() || !pUnit->isNoSupply())
					{
						CvUnit* pNewUnit = pUnit->DoUpgrade();
						if (pNewUnit)
						{
							pNewUnit->SetTurnProcessed(true);
							continue;
						}
					}
				}

				if (!pUnit->canMove())
					pUnit->SetTurnProcessed(true);
			}

			//do not skip the turn, finish moves, set the turn processed flag for units which we didn't move
			//homeland AI will take care of them!
		}
	}

	//fallback - if a city can bombard a unit but the corresponding target was suppressed, we do the attack here
	int iLoop = 0;
	for (CvCity* pLoopCity = m_pPlayer->firstCity(&iLoop); pLoopCity != NULL; pLoopCity = m_pPlayer->nextCity(&iLoop))
	{
		CvUnit* pTarget = pLoopCity->getBestRangedStrikeTarget();
		if (pTarget)
			pLoopCity->doTask(TASK_RANGED_ATTACK, pTarget->getX(), pTarget->getY(), false);
	}
}

// OPERATIONAL AI SUPPORT FUNCTIONS

CvUnit* SwitchEscort(CvUnit* pCivilian, CvPlot* pNewEscortPlot, CvUnit* pEscort, CvArmyAI* pThisArmy)
{
	CvUnit* pPlotDefender = pNewEscortPlot->getBestDefender(pCivilian->getOwner());

	//Don't take a garrison its city needs, unless the city falls anyway
	if (TacticalAIHelpers::IsHeldGarrison(pPlotDefender) && !TacticalAIHelpers::IsCityFallingWithGarrison(pPlotDefender))
		return NULL;

	//Maybe we just make this guy our new escort, eh?
	if(pPlotDefender && pPlotDefender->getArmyID() == -1 && pPlotDefender->getDomainType() == pCivilian->getDomainType() && pPlotDefender->AI_getUnitAIType() != UNITAI_CITY_BOMBARD)
	{
		int iSlot = pThisArmy->RemoveUnit(pEscort->GetID(),true);
		if (iSlot>=0)
		{
			pThisArmy->AddUnit(pPlotDefender->GetID(), iSlot, pThisArmy->GetSlotInfo(iSlot).m_requiredSlot);
			if (GC.getLogging() && GC.getAILogging())
			{
				CvString strLogString;
				strLogString.Format("SingleHexOperationMoves: Switched escort to get things going.");
				GET_PLAYER(pCivilian->getOwner()).GetTacticalAI()->LogTacticalMessage(strLogString);
			}

			return pPlotDefender;
		}
		else
			CUSTOMLOG("SwitchEscort: Failed to remove unit from army!");
	}

	return NULL;
}

/// Move a single stack (civilian plus escort) to its destination
void CvTacticalAI::PlotArmyMovesEscort(CvArmyAI* pThisArmy)
{
	if (!pThisArmy)
		return;

	CvAIOperation* pOperation = GET_PLAYER(pThisArmy->GetOwner()).getAIOperation(pThisArmy->GetOperationID());
	if (!pOperation)
		return;

	//the unit to be escorted is always the first one
	CvUnit* pCivilian = pThisArmy->GetFirstUnit();
	//the second unit would be the first escort
	CvUnit* pEscort = pThisArmy->GetNextUnit(pCivilian);
	//additional escorts
	std::vector<CvUnit*> vExtraEscorts;
	CvUnit* pExtraEscort = pThisArmy->GetNextUnit(pEscort);
	while (pExtraEscort)
	{
		vExtraEscorts.push_back(pExtraEscort);
		pExtraEscort = pThisArmy->GetNextUnit(pExtraEscort); 
	}

	// No civilian? that's a problem
	if(!pCivilian || !pCivilian->IsCivilianUnit())
	{
		return;
	}

	// ESCORT AND CIVILIAN MEETING UP
	if(pThisArmy->GetArmyAIState() == ARMYAISTATE_WAITING_FOR_UNITS_TO_REINFORCE || 
		pThisArmy->GetArmyAIState() == ARMYAISTATE_WAITING_FOR_UNITS_TO_CATCH_UP)
	{
		// Check to make sure escort can get to civilian
		if(pOperation->GetMusterPlot() != NULL)
		{
			//check if the civilian is in danger
			if ( pCivilian->GetDanger() > 0 )
			{
				//try to move to safety
				CvPlot* pBetterPlot = TacticalAIHelpers::FindSafestPlotInReach(pCivilian,true).first;
				if (pBetterPlot)
				{
					ExecuteMoveToPlot(pCivilian,pBetterPlot);
					return;
				}
			}

			//civilian and escort have not yet met up
			if(pEscort)
			{
				//civilian is already there
				if(pCivilian->plot() == pOperation->GetMusterPlot())
				{
					//another military unit is blocking our escort ... find another muster plot
					if(pCivilian->plot()->GetNumCombatUnits() > 0)
					{
						CvUnit* pNewEscort = SwitchEscort(pCivilian,pCivilian->plot(),pEscort,pThisArmy);
						if (pNewEscort)
							pOperation->CheckTransitionToNextStage();
						else //did not switch
						{
							//Let's have them move forward, see if that clears things up.
							ExecuteMoveToPlot(pCivilian, pOperation->GetTargetPlot(),true,CvUnit::MOVEFLAG_APPROX_TARGET_RING1|CvUnit::MOVEFLAG_AI_ABORT_IN_DANGER);
							ExecuteMoveToPlot(pEscort, pOperation->GetTargetPlot(),true,CvUnit::MOVEFLAG_APPROX_TARGET_RING1);

							//try again next turn
							pOperation->SetMusterPlot(pCivilian->plot());

							if(GC.getLogging() && GC.getAILogging())
							{
								CvString strLogString;
								strLogString.Format("SingleHexOperationMoves: Forced movement to get things going.");
								LogTacticalMessage(strLogString);
							}
						}
					}
					else
					{
						//move escort towards civilian
						if (ExecuteMoveToPlot(pEscort, pCivilian->plot())>0)
						{
							//d'oh. escort cannot reach us
							CvUnit* pNewEscort = SwitchEscort(pCivilian,pCivilian->plot(),pEscort,pThisArmy);

							if (pEscort==pNewEscort)
								pOperation->SetToAbort(AI_ABORT_LOST_PATH);

							return;	
						}

						UnitProcessed(pCivilian->GetID());
					}
				}
				else
				{
					//both must move
					CvPlot* pMuster = pOperation->GetMusterPlot();
					ExecuteMoveToPlot(pCivilian, pMuster);
					ExecuteMoveToPlot(pEscort, pOperation->GetMusterPlot(),true,pEscort->canMoveInto(*pMuster)?0:CvUnit::MOVEFLAG_APPROX_TARGET_RING1);
				}

				if(pOperation->GetOperationState()!=AI_OPERATION_STATE_ABORTED && GC.getLogging() && GC.getAILogging())
				{
					CvString strTemp;
					CvString strLogString;
					strTemp = GC.getUnitInfo(pEscort->getUnitType())->GetDescription();
					strLogString.Format("Moving escorting %s to civilian for operation, Civilian X: %d, Civilian Y: %d, X: %d, Y: %d", strTemp.GetCString(), pCivilian->plot()->getX(), pCivilian->plot()->getY(), pEscort->getX(), pEscort->getY());
					LogTacticalMessage(strLogString);
				}
			}
			else
			{
				//no escort
				if (pCivilian->plot() == pOperation->GetMusterPlot())
					pOperation->CheckTransitionToNextStage();
				else if (pCivilian->GetDanger(pOperation->GetMusterPlot())<INT_MAX)
					//continue moving. if this should fail, we just freeze and wait for better times
					ExecuteMoveToPlot(pCivilian,pOperation->GetMusterPlot());
			}
		}
	}

	// MOVING TO TARGET ... or really close
	if(pThisArmy->GetArmyAIState() == ARMYAISTATE_MOVING_TO_DESTINATION ||
		pThisArmy->GetArmyAIState() == ARMYAISTATE_AT_DESTINATION)
	{
		if (pOperation->CheckTransitionToNextStage() && pOperation->GetOperationState() == AI_OPERATION_STATE_SUCCESSFUL_FINISH)
			return;

		int iMoveFlags = CvUnit::MOVEFLAG_NO_ENEMY_TERRITORY;
		//if necessary and possible, avoid plots where our escort cannot follow
		if (pEscort)
		{
			if (!pOperation->GetTargetPlot()->isNeutralUnit(pEscort->getOwner(), true, true))
				iMoveFlags |= CvUnit::MOVEFLAG_DONT_STACK_WITH_NEUTRAL;
		}
		else
		{
			iMoveFlags |= CvUnit::MOVEFLAG_AI_ABORT_IN_DANGER;
		}
	
		// the escort leads the way
		bool bPathFound = false;
		bool bContinueOperation = true;
		CvString strLogString;
		if(pEscort)
		{
			//the target plot may be a city, so we need to check if the escort can actually go there
			//but the civilian uses the same flags so dump the escort when we're already there
			CvPlot* pTargetPlot = pOperation->GetTargetPlot();
			if (!pEscort->canMoveInto(*pTargetPlot) && !pEscort->plot()->isAdjacent(pTargetPlot))
				iMoveFlags |= CvUnit::MOVEFLAG_APPROX_TARGET_RING1;

			bool bHavePathEscort = pEscort->GeneratePath(pOperation->GetTargetPlot(), iMoveFlags);
			if(bHavePathEscort)
			{
				CvPlot* pCommonPlot = pEscort->GetPathEndFirstTurnPlot();
				//need to check if civilian can enter because of unrevealed tiles in path
				if(pCommonPlot != NULL && pCivilian->canMoveInto(*pCommonPlot,CvUnit::MOVEFLAG_DESTINATION))
				{
					int iTurns = INT_MAX;
					bool bHavePathCivilian = pCivilian->GeneratePath(pCommonPlot, iMoveFlags, 5, &iTurns);
					if (bHavePathCivilian)
					{
						bPathFound = true;

						if (iTurns > 0)
							//escort seems to be faster than the civilian, slow down
							pCommonPlot = pCivilian->GetPathEndFirstTurnPlot();

						//we know they can stack
						ExecuteMoveToPlot(pEscort, pCommonPlot);
						ExecuteMoveToPlot(pCivilian, pCommonPlot);

						if (GC.getLogging() && GC.getAILogging())
						{
							strLogString.Format("%s now at (%d,%d). Moving towards (%d,%d) with escort %s. escort leading.",
								pCivilian->getName().c_str(), pCivilian->getX(), pCivilian->getY(),
								pOperation->GetTargetPlot()->getX(), pOperation->GetTargetPlot()->getY(), pEscort->getName().c_str());
						}
					}
				}
			}
			else
			{
				//civilian leads the way since escort seems to be blocked
				//but maybe we can at least find a way for this turn
				bool bHavePathCivilian = pCivilian->GeneratePath(pOperation->GetTargetPlot(), iMoveFlags);
				if(bHavePathCivilian)
				{
					CvPlot* pCommonPlot = pCivilian->GetPathEndFirstTurnPlot();
					if(pCommonPlot != NULL)
					{
						int iTurns = INT_MAX;
						if (!pEscort->canMoveInto(*pCommonPlot))
							iMoveFlags |= CvUnit::MOVEFLAG_APPROX_TARGET_RING1;

						bool bHavePathEscort = pEscort->GeneratePath(pCommonPlot, iMoveFlags, 5, &iTurns);
						if (bHavePathEscort)
						{
							bPathFound = true;

							if (iTurns > 0)
								//civilian seems to be faster than the escort, slow down
								pCommonPlot = pEscort->GetPathEndFirstTurnPlot();

							//we know they can stack
							ExecuteMoveToPlot(pEscort, pCommonPlot);
							ExecuteMoveToPlot(pCivilian, pCommonPlot);
						}
						else
						{
							//our escort can't move into the next path plot. maybe it's blocked by a friendly unit?
							CvUnit* pNewEscort = SwitchEscort(pCivilian,pCommonPlot,pEscort,pThisArmy);
							if (pNewEscort)
							{
								ExecuteMoveToPlot(pCivilian, pCommonPlot);
								pNewEscort->PushMission(CvTypes::getMISSION_SKIP());
								UnitProcessed(pNewEscort->GetID());
							}
						}
					}
				}
			}
			
			if(!bPathFound)
			{
				//we have a problem, apparently civilian and escort must split up
				//use a special flag here to make sure we're not stuck in a dead end with limited sight (can happen with embarked units)
				if (ExecuteMoveToPlot(pCivilian, pOperation->GetTargetPlot(), false, (iMoveFlags | CvUnit::MOVEFLAG_CONTINUE_TO_CLOSEST_PLOT))==INT_MAX)
				{
					pOperation->SetToAbort(AI_ABORT_LOST_PATH);
					strLogString.Format("%s stuck at (%d,%d), cannot find safe path to target. aborting.", 
						pCivilian->getName().c_str(), pCivilian->getX(), pCivilian->getY() );
					bContinueOperation = false;
				}
				//try to stay close
				else if (ExecuteMoveToPlot(pEscort, pCivilian->plot(), false)==INT_MAX)
				{
					MoveToEmptySpaceNearTarget(pEscort, pCivilian->plot(), pCivilian->plot()->getDomain(), 12);
					strLogString.Format("%s at (%d,%d) separated from escort %s at (%d,%d)",
						pCivilian->getName().c_str(), pCivilian->getX(), pCivilian->getY(),
						pEscort->getName().c_str(), pEscort->getX(), pEscort->getY());
				}
				else
				{
					strLogString.Format("%s at (%d,%d) had an issue moving to its target but it was resolved",
						pCivilian->getName().c_str(), pCivilian->getX(), pCivilian->getY());
				}
			}
		}
		else //no escort
		{
			bool bHavePathCivilian = pCivilian->GeneratePath(pOperation->GetTargetPlot(), iMoveFlags);
			if(bHavePathCivilian)
			{
				CvPlot* pTurnTarget = pCivilian->GetPathEndFirstTurnPlot();
				if(pTurnTarget != NULL)
				{
					if (pCivilian->GetDanger(pTurnTarget) == INT_MAX)
					{
						CvPlot* pAlternativeTarget = TacticalAIHelpers::FindSafestPlotInReach(pCivilian, true, true).first;
						if (pAlternativeTarget)
							pTurnTarget = pAlternativeTarget;
					}
					else
					{
						//maybe we can find ourselves an escort! But leave a garrison its city needs, unless the city falls anyway
						CvUnit* pDefender = pTurnTarget->getBestDefender(m_pPlayer->GetID());
						if (pDefender && pDefender->getArmyID() == -1 && pDefender->getDomainType() == pCivilian->getDomainType() &&
							(!TacticalAIHelpers::IsHeldGarrison(pDefender) || TacticalAIHelpers::IsCityFallingWithGarrison(pDefender)))
						{
							pThisArmy->AddUnit(pDefender->GetID(), 1, pThisArmy->GetSlotInfo(1).m_requiredSlot);
							if (GC.getLogging() && GC.getAILogging())
							{
								CvString strLogString;
								strLogString.Format("SingleHexOperationMoves: Grabbed an escort along the way.");
							}
							pDefender->SetTurnProcessed(true);
						}
					}

					ExecuteMoveToPlot(pCivilian, pTurnTarget);
					if(GC.getLogging() && GC.getAILogging())
					{
						strLogString.Format("%s now at (%d,%d). Moving normally towards (%d,%d) without escort.",  pCivilian->getName().c_str(), pCivilian->getX(), pCivilian->getY(), pOperation->GetTargetPlot()->getX(), pOperation->GetTargetPlot()->getY() );
					}
				}
			}
			else
			{
				if (MoveToEmptySpaceNearTarget(pCivilian, pOperation->GetTargetPlot(), DOMAIN_LAND, INT_MAX, true))
				{
					if(GC.getLogging() && GC.getAILogging())
						strLogString.Format("%s now at (%d,%d). Moving to empty space near target (%d,%d) without escort.",  pCivilian->getName().c_str(), pCivilian->getX(), pCivilian->getY(), pOperation->GetTargetPlot()->getX(), pOperation->GetTargetPlot()->getY() );
				}
				else
				{
					pOperation->SetToAbort(AI_ABORT_LOST_PATH);
					if(GC.getLogging() && GC.getAILogging())
						strLogString.Format("%s at (%d,%d). Aborted operation. No path to target for civilian.",  pCivilian->getName().c_str(), pCivilian->getX(), pCivilian->getY() );
				}
			}
		}

		// now we're done, if the operation was cancelled, let the units be handled by Homeland AI
		if (bContinueOperation)
		{
			UnitProcessed(pCivilian->GetID());
			if (pEscort)
				UnitProcessed(pEscort->GetID());
		}

		// logging
		if(GC.getLogging() && GC.getAILogging())
		{
			LogTacticalMessage(strLogString);
		}
	}

	//move any additional escorts near the civilian
	for (size_t i=0; i<vExtraEscorts.size(); i++)
	{
		CvUnit* pUnit = vExtraEscorts[i];
		MoveToEmptySpaceNearTarget( pUnit, pCivilian->plot(), NO_DOMAIN, 23 );
		if(GC.getLogging() && GC.getAILogging())
		{
			CvString strTemp;
			CvString strLogString;
			strTemp = GC.getUnitInfo(pUnit->getUnitType())->GetDescription();
			strLogString.Format("Moving additional escorting %s to civilian for operation, Civilian X: %d, Civilian Y: %d, X: %d, Y: %d", strTemp.GetCString(), pCivilian->plot()->getX(), pCivilian->plot()->getY(), pUnit->getX(), pUnit->getY());
			LogTacticalMessage(strLogString);
		}
		UnitProcessed(pUnit->GetID());
	}
}

/// Move a large army to its destination against an enemy target
void CvTacticalAI::PlotArmyMovesCombat(CvArmyAI* pThisArmy)
{
	if (!pThisArmy)
		return;

	CvAIOperation* pOperation = GET_PLAYER(pThisArmy->GetOwner()).getAIOperation(pThisArmy->GetOperationID());
	if (!pOperation || pOperation->GetMusterPlot() == NULL)
		return;

	//where do we want to go
	CvPlot* pThisTurnTarget = pOperation->ComputeTargetPlotForThisTurn(pThisArmy);
	if (pThisTurnTarget == NULL)
	{
		pOperation->SetToAbort(AI_ABORT_LOST_PATH);
		return;
	}

	//this may force detours, but whatever
	if (CheckForEnemiesNearArmy(pThisArmy))
	{
		//try to keep our units together, do not move on while there are enemies around, it's too dangerous
		pThisTurnTarget = pThisArmy->GetCenterOfMass(true);
		pOperation->LogOperationSpecialMessage("Contact with enemy!");
	}

	// RECRUITING
	if(pThisArmy->GetArmyAIState() == ARMYAISTATE_WAITING_FOR_UNITS_TO_REINFORCE || 
		pThisArmy->GetArmyAIState() == ARMYAISTATE_WAITING_FOR_UNITS_TO_CATCH_UP)
	{
		// This is where we try to gather. Don't use the center of mass here, it may drift anywhere 
		ExecuteGatherMoves(pThisArmy,pThisTurnTarget);
	}

	// MOVING TO TARGET
	else if(pThisArmy->GetArmyAIState() == ARMYAISTATE_MOVING_TO_DESTINATION)
	{
		// Use the same unsafe route check when the operational loop holds the army.
		if (pOperation->IsWaypointTooDangerous(pThisTurnTarget))
			pOperation->SetToAbort(AI_ABORT_TOO_DANGEROUS);

		//try to arrange the units somewhat closer to the target
		ExecuteGatherMoves(pThisArmy,pThisTurnTarget);
	}
}

//workaround to make units from disbanded armies accessible to tactical AI in the same turn
void CvTacticalAI::AddCurrentTurnUnit(CvUnit * pUnit)
{
	if (pUnit && pUnit->canMove())
		m_CurrentTurnUnits.push_back( pUnit->GetID() );
}

//make sure our units come in a defined order (important for reproducability, don't want to sort pointers!)
struct PrSortByUnitId
{
	bool operator()(const CvUnit* lhs, const CvUnit* rhs) const { return lhs->GetID() < rhs->GetID(); }
};

/// Queues up attacks on enemy units on or adjacent to army's desired center
bool CvTacticalAI::CheckForEnemiesNearArmy(CvArmyAI* pArmy)
{
	if (!pArmy)
		return false;

	set<CvUnit*, PrSortByUnitId> ourUnitsInitial;
	CvUnit* pUnit = pArmy->GetFirstUnit();
	while (pUnit)
	{
		if (!pUnit->canUseNow() || pUnit->GetCurrHitPoints()<pUnit->GetMaxHitPoints() / 2)
		{
			pUnit = pArmy->GetNextUnit(pUnit);
			continue;
		}

		//can we attack somebody?
		vector<pair<CvPlot*, bool>> targets = TacticalAIHelpers::GetTargetsInRange(pUnit);
		//who can attack us?
		vector<CvUnit*> vEnemyAttackers = m_pPlayer->GetPossibleAttackers(*pUnit->plot(), m_pPlayer->getTeam());

		if (targets.empty() && vEnemyAttackers.empty() && !pUnit->IsCivilianUnit())
		{
			pUnit = pArmy->GetNextUnit(pUnit);
			continue;
		}

		//this unit can be attacked, remember it
		ourUnitsInitial.insert(pUnit);

		for (size_t i = 0; i < vEnemyAttackers.size(); i++)
		{
			//now here's the trick, also include our non-army units which happen to be around
			vector<CvUnit*> vOurAttackersAndAllies = GET_PLAYER(vEnemyAttackers[i]->getOwner()).GetPossibleAttackers(*vEnemyAttackers[i]->plot(), vEnemyAttackers[i]->getTeam());
			for (size_t j = 0; j < vOurAttackersAndAllies.size(); j++)
				if (vOurAttackersAndAllies[j]->getOwner()==m_pPlayer->GetID())
					ourUnitsInitial.insert(vOurAttackersAndAllies[j]);
		}

		pUnit = pArmy->GetNextUnit(pUnit);
	}

	if (ourUnitsInitial.empty())
		return false;

	// Unwrap the contact group around its first unit before averaging.
	const int iReferenceX = (*ourUnitsInitial.begin())->getX();
	const int iReferenceY = (*ourUnitsInitial.begin())->getY();
	int x = 0;
	int y = 0;
	set<CvPlot*, PrSortByPlotIndex> allEnemyPlots;
	for (set<CvUnit*, PrSortByUnitId>::const_iterator it = ourUnitsInitial.begin(); it != ourUnitsInitial.end(); ++it)
	{
		x += dxWrap((*it)->getX() - iReferenceX);
		y += dyWrap((*it)->getY() - iReferenceY);

		vector<CvUnit*> vEnemyAttackers = m_pPlayer->GetPossibleAttackers(*(*it)->plot(), m_pPlayer->getTeam());
		for (size_t i = 0; i < vEnemyAttackers.size(); i++)
			allEnemyPlots.insert(vEnemyAttackers[i]->plot());
	}
	// Round before wrapping the center back onto the map, including negative coordinates.
	const double unitCount = static_cast<double>(ourUnitsInitial.size());
	x = static_cast<int>(std::floor(iReferenceX + x / unitCount + 0.5));
	y = static_cast<int>(std::floor(iReferenceY + y / unitCount + 0.5));

	//now find the closest enemy plot to our center of mass
	CvPlot* pCoM = GC.getMap().plot(x, y);
	CvPlot* pClosestEnemyPlot = NULL;
	int iMinDist = INT_MAX;
	for (set<CvPlot*, PrSortByPlotIndex>::const_iterator it = allEnemyPlots.begin(); it != allEnemyPlots.end(); ++it)
	{
		int iDist = plotDistance(*pCoM, *(*it));
		if (iDist < iMinDist)
		{
			pClosestEnemyPlot = *it;
			iMinDist = iDist;
		}
	}

	if (pClosestEnemyPlot == NULL)
		return false;

	//ignore units which are VERY far out; combat sim will ignore the "worst" units if necessary
	vector<CvUnit*> ourUnitsFinal;
	for (set<CvUnit*, PrSortByUnitId>::const_iterator it = ourUnitsInitial.begin(); it != ourUnitsInitial.end(); ++it)
	{
		if (plotDistance(*pCoM, *(*it)->plot()) < 7)
			ourUnitsFinal.push_back(*it);
	}

	if (GC.getLogging() && GC.getAILogging())
	{
		CvString strMsg;
		strMsg.Format("Performing opportunity attack with army %d and friends", pArmy->GetID());
		LogTacticalMessage(strMsg);
	}

	//we probably didn't see all enemy units, so doublecheck ... don't get drawn into the wrong fight
	CvCity* pClosestCity = GC.getGame().GetClosestCityByPlots(pClosestEnemyPlot, NO_PLAYER);
	CvTacticalDominanceZone* pZone = m_pPlayer->GetTacticalAI()->GetTacticalAnalysisMap()->GetZoneByCity(pClosestCity,pArmy->GetType()!=ARMY_TYPE_LAND);
	if (pZone && pZone->GetZoneCity() && pZone->GetTerritoryType()==TACTICAL_TERRITORY_ENEMY && pZone->GetOverallDominanceFlag() == TACTICAL_DOMINANCE_ENEMY)
		return false;

	return TacticalAIHelpers::FindAndExecuteBestUnitAssignments(m_pPlayer->GetID(), ourUnitsFinal, pClosestEnemyPlot, AL_MEDIUM, kSearchIntentArmyContact);
}

void CvTacticalAI::ExecuteGatherMoves(CvArmyAI * pArmy, CvPlot * pTurnTarget)
{
	if (!pArmy || !pTurnTarget)
		return;

	vector<CvUnit*> vUnits;
	CvUnit* pUnit = pArmy->GetFirstUnit();
	while (pUnit)
	{
		if (pUnit->canUseNow()) //ignore units used during CheckForEnemiesNearArmy
			vUnits.push_back(pUnit);

		pUnit = pArmy->GetNextUnit(pUnit);
	}

	if (GC.getLogging() && GC.getAILogging())
	{
		CvString strMsg;
		strMsg.Format("Gathering army %d", pArmy->GetID());
		for (size_t i = 0; i < pArmy->GetNumFormationEntries(); i++)
		{
			CvArmyFormationSlot* slot = pArmy->GetSlotStatus(i);
			strMsg += CvString::format("; unit %d", slot->GetUnitID());
		}
		LogTacticalMessage(strMsg);
	}

	//we used to pass the army's target plot as a fallback target
	//but for sneak attacks the target plot may be unreachable
	//so we just go step by step
	// Vox Deorum: distinguish native Gather moves from operational Army March moves.
#if defined(MOD_IPC_CHANNEL)
	VoxRlBorderTraceCommandScope borderCommand(gVoxRlBorderTraceEnabled && MOD_IPC_CHANNEL,
		m_pPlayer->GetID(), "nativeGather");
#endif
	PositionUnitsAroundTarget(vUnits, pTurnTarget, kSearchIntentGather);
}

// ROUTINES TO PROCESS AND SORT TARGETS

void CvTacticalAI::DumpTacticalTargets()
{
	for (CvTacticalTarget* pTarget = GetFirstZoneTarget(AI_TACTICAL_TARGET_ENEMY_COMBAT_UNIT); pTarget!=NULL; pTarget = GetNextZoneTarget())
	{
		CvUnit* pUnit = pTarget->GetUnitPtr();
		CvString strMsg;
		strMsg.Format("Enemy %s, id %d at (%d,%d), score %d, damage %d", 
			pUnit->getName().c_str(), pUnit->GetID(), pTarget->GetTargetX(), pTarget->GetTargetY(),
			pTarget->GetAuxIntData(), pUnit->getDamage());
		LogTacticalMessage(strMsg);
	}
}

// adjust the score so that we can sort the targets
// keep in mind that the tactical combat sim will also take into account other enemies around the target
// and try to do as much damage as possible. so we only need a rough scoring here.
void CvTacticalAI::UpdateTargetScores()
{
	for(vector<CvTacticalTarget>::iterator it = m_AllTargets.begin(); it != m_AllTargets.end(); ++it)
	{
		CvPlot* pPlot = GC.getMap().plot(it->GetTargetX(), it->GetTargetY());
		if(it->GetTargetType() == AI_TACTICAL_TARGET_ENEMY_COMBAT_UNIT)
		{
			//try to attack target close to our units first
			vector<CvUnit*> myUnits = pPlot->GetAdjacentFriendlyCombatUnits(m_pPlayer->getTeam(), 3, pPlot->getDomain());
			it->SetAuxIntData(it->GetAuxIntData() + myUnits.size());

			//try to attack targets close to our cities first
			int iDist = m_pPlayer->GetCityDistanceInPlots(pPlot);
			if (iDist != INT_MAX)
			{
				int iDistScore = max(0, 5 - iDist);
				it->SetAuxIntData(it->GetAuxIntData() + iDistScore);
			}
		}
	}
}

void CvTacticalAI::SortTargetListAndDropUselessTargets()
{
	// Important: Sort all targets by aux data (if used for that target type)
	std::stable_sort(m_AllTargets.begin(), m_AllTargets.end());

	vector<CvTacticalTarget> reducedTargetList;

	//now in the sorted list we can suppress adjacent non-maximum targets
	int iSuppressionRange = 2;
	for (vector<CvTacticalTarget>::const_iterator it = m_AllTargets.begin(); it != m_AllTargets.end(); ++it)
	{
		bool bBetterTargetAdjacent = false;

		//do this only for enemy units in the same domain
		if (it->GetTargetType() == AI_TACTICAL_TARGET_ENEMY_COMBAT_UNIT )
		{
			for (vector<CvTacticalTarget>::const_iterator it2 = reducedTargetList.begin(); it2 != reducedTargetList.end(); ++it2)
			{
				//land zones have id > 0, water zones id < 0. opposite signs means domain mismatch
				//check signs without multiplication to avoid overflow with large zone IDs
				int iZone1 = it->GetDominanceZone();
				int iZone2 = it2->GetDominanceZone();
				if ((iZone1 > 0 && iZone2 < 0) || (iZone1 < 0 && iZone2 > 0))
					continue;

				//if close to one of our cities, make sure we're not dropping it
				CvPlot* pPlot = GC.getMap().plot(it->GetTargetX(), it->GetTargetY());
				if (m_pPlayer->GetCityDistanceInPlots(pPlot) < 4)
					continue;

				if (it2->GetTargetType() == AI_TACTICAL_TARGET_ENEMY_COMBAT_UNIT)
				{
					if (it2->GetAuxIntData() >= it->GetAuxIntData() && plotDistance(it2->GetTargetX(), it2->GetTargetY(), it->GetTargetX(), it->GetTargetY()) <= iSuppressionRange)
					{
						bBetterTargetAdjacent = true;
						break;
					}
				}
			}
		}

		if (!bBetterTargetAdjacent)
			reducedTargetList.push_back(*it);
	}

	m_AllTargets = reducedTargetList;
}

void CvTacticalAI::ClearCurrentMoveUnits(AITacticalMove eNewMove)
{
	m_CurrentAirSweepUnits.clear();
	m_CurrentAirPatrolUnits.clear();
	m_CurrentMoveCities.clear();
	m_CurrentMoveUnits.clear();
	m_CurrentMoveUnits.setCurrentTacticalMove(eNewMove);
}

/// Sift through the target list and find just those that apply to the dominance zone we are currently looking at
int CvTacticalAI::ExtractTargetsForZone(CvTacticalDominanceZone* pZone /* Pass in NULL for all zones */)
{
	int iMaxRadius = GetTacticalAnalysisMap()->GetMaxZoneRadius();

	m_ZoneTargets.clear();
	for(vector<CvTacticalTarget>::iterator it = m_AllTargets.begin(); it != m_AllTargets.end(); ++it)
	{
		//domain check
		if (pZone)
		{
			DomainTypes eDomain = pZone->IsWater() ? DOMAIN_SEA : DOMAIN_LAND;
			if (!it->IsTargetValidInThisDomain(eDomain))
				continue;
		}

		//zone match
		if(pZone == NULL || it->GetDominanceZone() == pZone->GetZoneID())
		{
			m_ZoneTargets.push_back(&(*it));
			continue;
		}

		//zone boundaries are arbitrary sometimes so include neighboring tiles as well for smaller zones
		if (pZone && plotDistance(pZone->GetCenterX(), pZone->GetCenterY(), it->GetTargetX(), it->GetTargetY()) <= iMaxRadius)
		{
			m_ZoneTargets.push_back(&(*it));
		}
	}

	return (int)m_ZoneTargets.size();
}

/// Find the first target of a requested type in current dominance zone (call after ExtractTargetsForZone())
CvTacticalTarget* CvTacticalAI::GetFirstZoneTarget(AITacticalTargetType eType, eAggressionLevel threshold)
{
	m_eCurrentTargetType = eType;
	m_iCurrentTargetIndex = 0;

	while(m_iCurrentTargetIndex < (int)m_ZoneTargets.size())
	{
		//doesn't make sense to attack multiple times without raising the agg level
		if (m_ZoneTargets[m_iCurrentTargetIndex]->GetLastAggLevel() < threshold)
		{
			if (m_eCurrentTargetType == AI_TACTICAL_TARGET_NONE || m_ZoneTargets[m_iCurrentTargetIndex]->GetTargetType() == m_eCurrentTargetType)
			{
				return m_ZoneTargets[m_iCurrentTargetIndex];
			}
		}
		m_iCurrentTargetIndex++;
	}

	return NULL;
}

/// Find the next target of a requested type in current dominance zone (call after GetFirstZoneTarget())
CvTacticalTarget* CvTacticalAI::GetNextZoneTarget(eAggressionLevel threshold)
{
	m_iCurrentTargetIndex++;

	while(m_iCurrentTargetIndex < (int)m_ZoneTargets.size())
	{
		//doesn't make sense to attack multiple times without raising the agg level
		if (m_ZoneTargets[m_iCurrentTargetIndex]->GetLastAggLevel() < threshold)
		{
			if (m_eCurrentTargetType == AI_TACTICAL_TARGET_NONE || m_ZoneTargets[m_iCurrentTargetIndex]->GetTargetType() == m_eCurrentTargetType)
			{
				return m_ZoneTargets[m_iCurrentTargetIndex];
			}
		}
		m_iCurrentTargetIndex++;
	}

	return NULL;
}

// ROUTINES TO EXECUTE A MISSION

/// Capture the gold from a barbarian camp
void CvTacticalAI::ExecuteBarbarianCampMove(CvPlot* pTargetPlot)
{
	//ignore visibility here so the AI doesn't go naively after revealed but invisible camps
	//and then a unit is stuck there without being able to attack
	if (pTargetPlot->isEnemyUnit(m_pPlayer->GetID(), true, false))
	{
		int nGoodAttackers = 0;
		vector<CvUnit*> vUnits;
		for (size_t i = 0; i < m_CurrentMoveUnits.size(); i++)
		{
			CvUnit* pUnit = m_pPlayer->getUnit(m_CurrentMoveUnits[i].GetID());
			if (!pUnit)
				continue;

			//need at least one good attacker
			if (TacticalAIHelpers::IsAttackNetPositive(pUnit, pTargetPlot, 0))
				nGoodAttackers++;

			vUnits.push_back(pUnit);

			//don't use too many units
			if (nGoodAttackers > 2)
				break;
		}

		//just get into position, we will attack next turn when in place
		if (nGoodAttackers>1)
			PositionUnitsAroundTarget(vUnits, pTargetPlot, kSearchIntentClearCamp);
	}
	else
	{
		for (size_t i = 0; i < m_CurrentMoveUnits.size(); i++)
		{
			CvUnit* pUnit = m_pPlayer->getUnit(m_CurrentMoveUnits[i].GetID());
			if (!pUnit)
				continue;

			//try to get into position
			//some of the camps the player has revealed may since have been cleared ... but we need to check
			//if the camp has been cleared there might be a neutral unit in the plot and our pathfinding could fail without the approximate flag!
			ExecuteMoveToPlot(pUnit, pTargetPlot, false, CvUnit::MOVEFLAG_APPROX_TARGET_RING1|CvUnit::MOVEFLAG_AI_ABORT_IN_DANGER);

			if (pUnit->canMove())
			{
				//capture the camp if it still exists - if there is an enemy then we'll attack later
				if (pTargetPlot->GetNumCombatUnits()==0)
					ExecuteMoveToPlot(pUnit, pTargetPlot, false);

				//can use this unit for other moves, reset the tactmove to avoid spamming the log
				pUnit->setTacticalMove(AI_TACTICAL_MOVE_NONE);
			}
			else
				UnitProcessed(pUnit->GetID());

			if (pUnit->plot() == pTargetPlot)
				break;
		}
	}
}

/// Pillage an undefended improvement
bool CvTacticalAI::ExecutePillage(CvPlot* pTargetPlot)
{
	for (size_t i = 0; i < m_CurrentMoveUnits.size(); i++)
	{
		CvUnit* pUnit = m_pPlayer->getUnit(m_CurrentMoveUnits[i].GetID());
		if (pUnit && pUnit->canMoveInto(*pTargetPlot, CvUnit::MOVEFLAG_DESTINATION))
		{
			if (pUnit->shouldPillage(pTargetPlot))
			{
				ExecuteMoveToPlot(pUnit, pTargetPlot, false, CvUnit::MOVEFLAG_ABORT_IF_NEW_ENEMY_REVEALED);

				//now that the neighbor plots are revealed, maybe it's better to retreat?
				CvPlot* pSafePlot = NULL;
				if (TacticalAIHelpers::GetOtherPlayerImprovementDamage(pUnit->plot(), m_pPlayer->GetID(), true) == 0)
				{
					if (!pUnit->shouldPillage(pUnit->plot()))
						pSafePlot = TacticalAIHelpers::FindSafestPlotInReach(pUnit, true).first;
				}

				if (pSafePlot)
				{
					//better go somewhere else
					pUnit->PushMission(CvTypes::getMISSION_MOVE_TO(), pSafePlot->getX(), pSafePlot->getY());
					if (!pUnit->canMove())
						UnitProcessed(pUnit->GetID());
					//no use trying this target again
					return false;
				}
				else
				{
					//proceed
					pUnit->PushMission(CvTypes::getMISSION_PILLAGE());
					if (!pUnit->canMove())
						UnitProcessed(pUnit->GetID());
					//done
					return true;
				}
			}
		}
	}

	return false;
}

/// Pillage an undefended improvement
void CvTacticalAI::ExecutePlunderTradeUnit(CvPlot* pTargetPlot)
{
	// Move first one to target
	CvUnit* pUnit = m_pPlayer->getUnit(m_CurrentMoveUnits[0].GetID());
	if(pUnit)
	{
		if(pUnit->canMoveInto(*pTargetPlot, CvUnit::MOVEFLAG_DESTINATION ))
		{
			pUnit->PushMission(CvTypes::getMISSION_MOVE_TO(), pTargetPlot->getX(), pTargetPlot->getY());
			if (pUnit->at(pTargetPlot->getX(), pTargetPlot->getY()))
			{
				pUnit->PushMission(CvTypes::getMISSION_PLUNDER_TRADE_ROUTE());
				//only end the turn if we can't move anymore
				if (!pUnit->canMove())
					UnitProcessed(pUnit->GetID());
			}
		}
		else if (MoveToEmptySpaceNearTarget(pUnit, pTargetPlot, NO_DOMAIN, 23))
		{
			TacticalAIHelpers::PerformRangedOpportunityAttack(pUnit);
			//don't run away
			UnitProcessed(pUnit->GetID());
		}

	}
}

/// Paradrop in to pillage an undefended improvement
void CvTacticalAI::ExecuteParadropPillage(CvPlot* pTargetPlot)
{
	// Move first one to target
	CvUnit* pUnit = m_pPlayer->getUnit(m_CurrentMoveUnits[0].GetID());
	if(pUnit)
	{
		pUnit->PushMission(CvTypes::getMISSION_PARADROP(), pTargetPlot->getX(), pTargetPlot->getY());
		pUnit->PushMission(CvTypes::getMISSION_PILLAGE());

		// Delete this unit from those we have to move
		if (!pUnit->canMove())
			UnitProcessed(pUnit->GetID());
	}
}

void CvTacticalAI::ExecuteAirAttack(CvPlot* pTargetPlot)
{
	if (!pTargetPlot)
		return;

	// Do air attacks, ignore all other units
	for(unsigned int iI = 0; iI < m_CurrentMoveUnits.size(); iI++)
	{
		CvUnit* pUnit = m_pPlayer->getUnit(m_CurrentMoveUnits[iI].GetID());

		if (pUnit && pUnit->getDomainType()==DOMAIN_AIR) //this includes planes and missiles. no nukes.
		{
			int iCount = 0; //failsafe
			while (pUnit->canMove() && pUnit->GetCurrHitPoints() > 30 && iCount < pUnit->getNumAttacks())
			{
				CvPlot* pBestTarget = FindAirTargetNearTarget(pUnit, pTargetPlot);
				if (pBestTarget != NULL)
				{
					//it's a ranged attack but it uses the move mission ... air units are strange
					pUnit->PushMission(CvTypes::getMISSION_MOVE_TO(), pBestTarget->getX(), pBestTarget->getY());

					if (GC.getLogging() && GC.getAILogging())
					{
						CvString strMsg;
						strMsg.Format("%s ATTACK: %s %d attacks target X: %d, Y: %d", pUnit->isSuicide() ? "MISSILE":"AIR" , pUnit->getName().c_str(), pUnit->GetID(), pBestTarget->getX(), pBestTarget->getY());
						LogTacticalMessage(strMsg);
					}
				}
				iCount++;
			}

			if (pUnit->getNumAttacks() - pUnit->getNumAttacksMadeThisTurn() == 0)
				UnitProcessed(m_CurrentMoveUnits[iI].GetID());
		}
	}
}

// Weight an air strike and its retaliation by the chance that a visible interceptor aborts it.
static void AdjustAirAttackDamageForInterception(const CvUnit* pAttacker, const CvPlot* pTargetPlot, int& iDamage, int& iAttackerDamage, int& iGarrisonDamage, int iExtraSelfDamage = 0)
{
	// The chance is shared with the tactical simulation (GetAirStrikeChanceInPosition)
	CvUnit* pInterceptor = pTargetPlot->GetBestInterceptor(pAttacker->getOwner(), pAttacker, false, true);
	int iStrikeChance = TacticalAIHelpers::GetAirStrikeChance(pAttacker, pInterceptor, pTargetPlot, 0, iExtraSelfDamage, iAttackerDamage);
	iDamage = (iDamage * iStrikeChance) / 10000;
	iGarrisonDamage = (iGarrisonDamage * iStrikeChance) / 10000;
}

/// Queues up attacks on enemy units on or adjacent to army's desired center
CvPlot* CvTacticalAI::FindAirTargetNearTarget(CvUnit* pUnit, CvPlot* pApproximateTargetPlot)
{
	int iRange = pUnit->GetRange();
	int iBestValue = -INT_MAX;
	CvPlot* pBestPlot = NULL;

	// Loop through all appropriate targets to see if any is of concern
	for (unsigned int iI = 0; iI < m_AllTargets.size(); iI++)
	{
		// Is the target of an appropriate type?
		if (m_AllTargets[iI].GetTargetType() == AI_TACTICAL_TARGET_ENEMY_COMBAT_UNIT ||
			m_AllTargets[iI].GetTargetType() == AI_TACTICAL_TARGET_ENEMY_CITY)
		{
			//make sure it is close to our actual target plot
			if (pApproximateTargetPlot)
			{
				int iTargetDistance = plotDistance(m_AllTargets[iI].GetTargetX(), m_AllTargets[iI].GetTargetY(), pApproximateTargetPlot->getX(), pApproximateTargetPlot->getY());
				if (iTargetDistance > 3)
					continue;
			}

			int iDistance = plotDistance(m_AllTargets[iI].GetTargetX(), m_AllTargets[iI].GetTargetY(), pUnit->getX(), pUnit->getY());
			if (iDistance <= iRange)
			{
				CvPlot* pTestPlot = GC.getMap().plot(m_AllTargets[iI].GetTargetX(), m_AllTargets[iI].GetTargetY());
				if (pTestPlot == NULL)
					continue;

				//don't beat a dead horse
				CvCity *pCity = pTestPlot->getPlotCity();
				if (pCity && pCity->getDamage() > pCity->GetMaxHitPoints() - 10)
					continue;

				CvUnit* pDefender = pUnit->rangeStrikeTarget(*pTestPlot, true);
				if (!pDefender && !pCity)
					continue;

				int iValue = 0;
				int iDamageReceived = 0;
				int iUnusedReferenceVariable = 0;
				if (pUnit->AI_getUnitAIType() == UNITAI_MISSILE_AIR)
				{
					if (pDefender)
					{
						//ignore the city when attacking!
						iValue += pUnit->GetAirCombatDamage(pDefender, NULL, 0, iUnusedReferenceVariable, false);
						//bonus for a kill
						if (pDefender->GetCurrHitPoints() <= iValue)
							iValue += 21;
						//bonus for hitting units in cities, can only do that with missiles
						if (pDefender->plot()->isCity())
							iValue += 6;
					}
					else
					{
						// air missiles don't do damage to ungarrisoned cities
						continue;
					}
				}
				else
				{
					int iDamage = pUnit->GetAirCombatDamage(pDefender, pCity, 0, iUnusedReferenceVariable, false);
					// if the original target is a unit and we're considering attacking a city, evaluate only the damage done to the garrison
					if (pApproximateTargetPlot && !pApproximateTargetPlot->isCity() && pCity)
					{
						// Garrison absorbs part of the damage
						iDamage = (pDefender && MOD_CORE_GARRISON_DAMAGE_ABSORPTION) ? (iDamage * 2 * pDefender->GetMaxHitPoints()) / (pCity->GetMaxHitPoints() + 2 * pDefender->GetMaxHitPoints()) : 0;
					}

					iValue += iDamage;

					if (pCity != NULL)
					{
						iDamageReceived = pCity->GetAirStrikeDefenseDamage(pUnit, false);
					}
					else
						iDamageReceived = pDefender->GetAirStrikeDefenseDamage(pUnit, false);
				}

				// Weight strike bonuses too; they are only earned when the attack gets through.
				AdjustAirAttackDamageForInterception(pUnit, pTestPlot, iValue, iDamageReceived, iUnusedReferenceVariable);
				// Use distance as a tiebreaker and ignore the loss of expendable missiles.
				if (pUnit->AI_getUnitAIType() != UNITAI_MISSILE_AIR)
					iValue -= iDamageReceived + iDistance * 3;

				if (iValue > iBestValue)
				{
					iBestValue = iValue;
					pBestPlot = pTestPlot;
				}
			}			
		}
	}

	return pBestPlot;
}

void CvTacticalAI::ExecuteAirSweep(CvPlot* pTargetPlot)
{
	//maybe there are no interceptors and we just had the fighter for air recon ...
	if (!pTargetPlot || pTargetPlot->GetInterceptorCount(m_pPlayer->GetID(), NULL, false, true) == 0)
		return;

	// Start by sending possible air sweeps
	for (unsigned int iI = 0; iI < m_CurrentAirSweepUnits.size(); iI++)
	{
		CvUnit* pUnit = m_pPlayer->getUnit(m_CurrentAirSweepUnits[iI].GetID());

		if (pUnit && pUnit->canMove())
		{
			if (pUnit->canAirSweep())
			{
				pUnit->PushMission(CvTypes::getMISSION_AIR_SWEEP(), pTargetPlot->getX(), pTargetPlot->getY());
				if (pUnit->isOutOfAttacks())
					UnitProcessed(m_CurrentAirSweepUnits[iI].GetID());
			}

			if (GC.getLogging() && GC.getAILogging())
			{
				CvString strMsg;
				strMsg.Format("Starting air sweep with %s %d before attack on X: %d, Y: %d", pUnit->getName().c_str(), pUnit->GetID(), pTargetPlot->getX(), pTargetPlot->getY());
				LogTacticalMessage(strMsg);
			}
		}
	}
}

//an executed move can delete one of our units at once: an enemy that falls back after our attack onto a lone civilian
//of ours enters its plot, and CvUnit::setXY kills the civilian with kill(false). so keep IDs, not pointers, across
//executed moves, and look the units up again afterwards
vector<int> GetUnitIDs(const vector<CvUnit*>& vUnits)
{
	vector<int> vIDs;
	for (vector<CvUnit*>::const_iterator it = vUnits.begin(); it != vUnits.end(); ++it)
		if (*it)
			vIDs.push_back((*it)->GetID());
	return vIDs;
}

// Rebuild the list in order, omitting units that have been deleted.
void GetUnitsByID(PlayerTypes ePlayer, const vector<int>& vIDs, vector<CvUnit*>& vUnits)
{
	vUnits.clear();
	for (vector<int>::const_iterator it = vIDs.begin(); it != vIDs.end(); ++it)
	{
		CvUnit* pUnit = GET_PLAYER(ePlayer).getUnit(*it);
		if (pUnit)
			vUnits.push_back(pUnit);
	}
}

// Tries to reveal the target within the command's movement limits.
bool CvTacticalAI::ExecuteSpotterMove(const vector<CvUnit*>& vUnits, CvPlot* pTargetPlot, STacticalMovementGate* pGate)
{
	if (pTargetPlot->isVisible(m_pPlayer->getTeam()))
		return true; //nothing to do

	//else find a suitable unit
	vector<CvUnit*> vCandidates;
	for (size_t i = 0; i < vUnits.size(); i++)
	{
		CvUnit* pUnit = vUnits[i];
		if (!pUnit)
			continue;

		// we want fast units or tanks
		// (unitai defense includes ranged units ... don't use it here)
		switch (pUnit->AI_getUnitAIType())
		{
		case UNITAI_FAST_ATTACK:
		case UNITAI_SKIRMISHER:
		case UNITAI_ATTACK_SEA:
		case UNITAI_SUBMARINE:
		case UNITAI_ATTACK:
		case UNITAI_COUNTER:
			vCandidates.push_back(pUnit);
			break;
		default:
			break; // Not a candidate.
		}
	}

	vector<OptionWithScore<pair<CvUnit*, CvPlot*>>> vOptions;

	for (size_t i = 0; i < vCandidates.size(); i++)
	{
		CvUnit* pUnit = vCandidates[i];
		// A spotter must follow the army's sea route limits, if any.
		int iFlags = CvUnit::MOVEFLAG_NO_EMBARK | (pGate ? pGate->MoveFlags(*pUnit) : 0);

		//move into ring 2 unless we are already there and still can't see the target
		iFlags |= plotDistance(*pTargetPlot, *pUnit->plot()) > 2 ? CvUnit::MOVEFLAG_APPROX_TARGET_RING2 : CvUnit::MOVEFLAG_APPROX_TARGET_RING1;

		if (pUnit->GeneratePath(pTargetPlot, iFlags, 2))
		{
			//try to see if we have a plot we can reach this turn and see the target
			const CvPathNodeArray& path = pUnit->GetLastPath();
			for (size_t i = 0; i < path.size(); i++)
			{
				if (path[i].m_iMoves==0) //want some movement left to retreat if required
					break;

				CvPlot* pPathPlot = GC.getMap().plotUnchecked(path[i].m_iX, path[i].m_iY);
				if ((!pGate || pGate->Allows(*pUnit, *pPathPlot)) &&
					pPathPlot->canSeePlot(pTargetPlot, pUnit->getTeam(), pUnit->visibilityRange(), NO_DIRECTION))
				{
					//or should we use danger as the sorting criterion?
					vOptions.push_back(OptionWithScore<pair<CvUnit*, CvPlot*>>(make_pair(pUnit,pPathPlot),path[i].m_iMoves));
				}
			}
		}
	}

	if (!vOptions.empty())
	{
		std::stable_sort(vOptions.begin(), vOptions.end());
		ExecuteMoveToPlot(vOptions.front().option.first, vOptions.front().option.second, false, CvUnit::MOVEFLAG_NO_EMBARK, pGate);
		return true;
	}

	//last resort. use an air sweep to an adjacent plot for recon
	// This stays with the air search too, because without it the attack is abandoned. The fighter that sweeps
	// is then out of attacks and does not join the search.
	CvPlot** aPlotsToCheck = GC.getMap().getNeighborsUnchecked(pTargetPlot);
	for (unsigned int iI = 0; iI < m_CurrentAirSweepUnits.size(); iI++)
	{
		CvUnit* pUnit = m_pPlayer->getUnit(m_CurrentAirSweepUnits[iI].GetID());
		for (int iDir = 0; iDir < NUM_DIRECTION_TYPES; iDir++)
		{
			CvPlot* pAdjacentPlot = aPlotsToCheck[iDir];
			if (pAdjacentPlot != NULL && pAdjacentPlot->isVisible(m_pPlayer->getTeam()))
			{
				if (pUnit && pUnit->canAirSweepAt(pAdjacentPlot->getX(), pAdjacentPlot->getY()))
				{
					pUnit->PushMission(CvTypes::getMISSION_AIR_SWEEP(), pAdjacentPlot->getX(), pAdjacentPlot->getY());
					CUSTOMLOG("using air sweep for recon!")
					if (pUnit->isOutOfAttacks())
						UnitProcessed(m_CurrentAirSweepUnits[iI].GetID());
					return true;
				}
			}
		}
	}

	return false;
}

bool CvTacticalAI::ExecuteAttackWithCities(CvUnit* pDefender)
{
	// Start by applying damage from city bombards
	for (unsigned int iI = 0; iI < m_CurrentMoveCities.size(); iI++)
	{
		CvCity* pCity = m_pPlayer->getCity(m_CurrentMoveCities[iI].GetID());
		if (!pCity)
			continue;

		if (pCity->canRangeStrikeAt(pDefender->getX(), pDefender->getY()) && !pCity->isMadeAttack())
		{
			pCity->doTask(TASK_RANGED_ATTACK, pDefender->getX(), pDefender->getY(), false);
			if (pDefender->GetCurrHitPoints() < 1)
				return true;
		}
	}

	//not killed
	return false;
}

//evaluate many possible unit assignments around the target plot and choose the best one
//will not necessarily attack only the target plot when other targets are present!
// Carries the caller's search intent into every retry.
bool CvTacticalAI::ExecuteAttackWithUnits(CvPlot* pTargetPlot, eAggressionLevel eAggLvl, SearchIntent eSearchIntent)
{
	vector<CvUnit*> vUnits;
	for (size_t i=0; i<m_CurrentMoveUnits.size(); i++)
		if (m_CurrentMoveUnits[i].GetAttackStrength()>=0) //sometimes we mark units as unnecessary
			vUnits.push_back( m_pPlayer->getUnit( m_CurrentMoveUnits[i].GetID() ) );

	const vector<int> vUnitIDs = GetUnitIDs(vUnits);

	//try to improve visibility
	if (!ExecuteSpotterMove(vUnits,pTargetPlot))
		return false;

	if (MOD_VOX_TACTICAL_AIR_SEARCH)
	{
		GetUnitsByID(m_pPlayer->GetID(), vUnitIDs, vUnits);

		// Aircraft and missiles are planned together with the ground and naval units, so the greedy air passes
		// and the early return are skipped. Fighters recruited for sweeps join the search, and so do the ships
		// carrying aircraft, because a carrier may move before it launches.
		for (size_t i = 0; i < m_CurrentAirSweepUnits.size(); i++)
		{
			CvUnit* pSweeper = m_pPlayer->getUnit(m_CurrentAirSweepUnits[i].GetID());
			if (pSweeper && std::find(vUnits.begin(), vUnits.end(), pSweeper) == vUnits.end())
				vUnits.push_back(pSweeper);
		}
		AppendAirPatrolUnits(vUnits);
		size_t nUnitsBeforeCarriers = vUnits.size();
		for (size_t i = 0; i < nUnitsBeforeCarriers; i++)
		{
			// carriers belong to operations and are never tactical units on their own, so only the unit's state is checked
			CvUnit* pShip = (vUnits[i] && vUnits[i]->getDomainType() == DOMAIN_AIR) ? vUnits[i]->getTransportUnit() : NULL;
			if (pShip && pShip->canUseNow() && std::find(vUnits.begin(), vUnits.end(), pShip) == vUnits.end())
				vUnits.push_back(pShip);
		}
	}
	else
	{
		//first handle air units (including missiles)
		ExecuteAirSweep(pTargetPlot);
		ExecuteAirAttack(pTargetPlot);

		//did the air attack already kill the enemy?
		if (pTargetPlot->getBestDefender(NO_PLAYER, m_pPlayer->GetID(), NULL, true, true) == NULL && !pTargetPlot->isCity())
			return true;

		GetUnitsByID(m_pPlayer->GetID(), vUnitIDs, vUnits);
	}

#if defined(MOD_CORE_DEBUGGING)
	if (MOD_CORE_DEBUGGING)
		LogTacticalMessage(CvString::format("trying attack on %d:%d, agg level %d", pTargetPlot->getX(), pTargetPlot->getY(), eAggLvl));
#endif

	return TacticalAIHelpers::FindAndExecuteBestUnitAssignments(m_pPlayer->GetID(), vUnits, pTargetPlot, eAggLvl, eSearchIntent);
}

//target can be friendly, neutral or hostile
// Passes the caller's search intent (reinforcement, gathering or a camp) to the search.
bool CvTacticalAI::PositionUnitsAroundTarget(const vector<CvUnit*>& vUnitsIn, CvPlot* pTarget, SearchIntent eSearchIntent)
{
	const vector<int> vUnitIDs = GetUnitIDs(vUnitsIn);

	//try to improve visibility. however, if the target is too far away this may fail ... in that case we chance it
	ExecuteSpotterMove(vUnitsIn, pTarget);

	vector<CvUnit*> vUnits;
	GetUnitsByID(m_pPlayer->GetID(), vUnitIDs, vUnits);

	if (MOD_CORE_DEBUGGING)
		LogTacticalMessage(CvString::format("seeking defensive positioning around %d:%d", pTarget->getX(), pTarget->getY()));

	//first round: in case there are enemies around, do a combat simulation
	vector<CvUnit*> vSimUnits = vUnits; //make a copy we can modify!
	bool bTactSimSuccess = TacticalAIHelpers::FindAndExecuteBestUnitAssignments(m_pPlayer->GetID(), vSimUnits, pTarget, AL_LOW, eSearchIntent);
	GetUnitsByID(m_pPlayer->GetID(), vUnitIDs, vUnits);

	//sometimes tactsim cannot use all units, eg if they are too far out
	vector<CvUnit*> farout;
	bool bHaveNavalEscort = false;

	// Only the radius check below uses this post-simulation map.
	if (bTactSimSuccess)
		TacticalAIHelpers::UpdatePlotDistanceToTarget(m_pPlayer->GetID(), pTarget, TACTICAL_COMBAT_MAX_TARGET_DISTANCE);

	for (vector<CvUnit*>::const_iterator it = vUnits.begin(); it != vUnits.end(); ++it)
	{
		CvUnit* pUnit = *it;

		//also include units we already moved ...
		if (pUnit->IsCombatUnit() && pUnit->getDomainType() == DOMAIN_SEA)
			bHaveNavalEscort = true;

		if (pUnit->TurnProcessed())
			continue;

		//already in place, and PlotDeferredGarrisonMoves still has to finish it
		if (pUnit->IsGarrisoned() && m_DeferredGarrisons.find(pUnit->GetID()) != m_DeferredGarrisons.end())
			continue;
		
		if (bTactSimSuccess && TacticalAIHelpers::GetPlotDistanceToTarget(pUnit->plot()->GetPlotIndex(), pUnit->getDomainType()) <= TACTICAL_COMBAT_MAX_TARGET_DISTANCE)
			continue; //do not end the turn ... we may want to shuffle them around later

		farout.push_back(pUnit);
	}
	gDistanceToTargetPlots.clear();

	//we want to move the civilians last so they have a better chance of getting cover
	struct PrSortCombatFirst
	{
		bool operator()(const CvUnit* lhs, const CvUnit* rhs) const 
			{ return (lhs->IsCivilianUnit() ? 2 : lhs->AI_getUnitAIType()==UNITAI_CITY_BOMBARD ? 1 : 0) < (rhs->IsCivilianUnit() ? 2 : rhs->AI_getUnitAIType() == UNITAI_CITY_BOMBARD ? 1 : 0); }
	};
	std::stable_sort(farout.begin(), farout.end(), PrSortCombatFirst());
	const vector<int> vFaroutIDs = GetUnitIDs(farout);

	//second round: move in as long as there is no danger and we're still far away
	for (vector<int>::const_iterator it = vFaroutIDs.begin(); it != vFaroutIDs.end(); ++it)
	{
		//lots of flags ...
		CvUnit* pUnit = m_pPlayer->getUnit(*it);
		if (!pUnit)
			continue;
		int	iFlags = CvUnit::MOVEFLAG_NO_STOPNODES | CvUnit::MOVEFLAG_APPROX_TARGET_RING2;
		if (pUnit->isNativeDomain(pTarget)) //don't embark if we don't have to
			iFlags |= CvUnit::MOVEFLAG_APPROX_TARGET_NATIVE_DOMAIN;
		if (pUnit->IsCivilianUnit())
			iFlags |= (CvUnit::MOVEFLAG_DONT_STACK_WITH_NEUTRAL | CvUnit::MOVEFLAG_AI_ABORT_IN_DANGER);
		if (!bHaveNavalEscort && pUnit->getDomainType()==DOMAIN_LAND)
			iFlags |= CvUnit::MOVEFLAG_NO_EMBARK;

		//since we know the unit was far out originally, this is guaranteed to be actual movement
		if (!pUnit->GeneratePath(pTarget, iFlags, GetRecruitRange()))
			continue;

		//we are not here to fight or flee, let other moves take over
		int iDanger = pUnit->GetDanger(pUnit->GetPathEndFirstTurnPlot());
		int iDangerLimit = (pUnit->IsCanAttack() && pUnit->AI_getUnitAIType()!=UNITAI_CITY_BOMBARD) ? pUnit->GetCurrHitPoints() / 2 : 0;
		//generals and siege should not even be in fog danger
		if (iDanger > iDangerLimit)
			continue;

		//embark only when it's safe
		CvTacticalDominanceZone* pZone = GetTacticalAnalysisMap()->GetZoneByPlot(pUnit->GetPathEndFirstTurnPlot());
		if (pZone && pZone->GetOverallDominanceFlag() != TACTICAL_DOMINANCE_FRIENDLY && !pUnit->isEmbarked())
			iFlags |= CvUnit::MOVEFLAG_NO_EMBARK;

		ExecuteMoveToPlot(pUnit, pTarget, true, iFlags);
	}

	//third round: if the unit is in an army (no tactical moves) and did not move yet, move it to safety now
	GetUnitsByID(m_pPlayer->GetID(), vUnitIDs, vUnits);
	for (vector<CvUnit*>::const_iterator it = vUnits.begin(); it != vUnits.end(); ++it)
	{
		CvUnit* pUnit = *it;
		//don't move in further if we're already close
		if (pUnit->TurnProcessed() || pUnit->getArmyID() == -1)
			continue;

		//only flee if we're in danger, and not too far ideally
		if (pUnit->GetDanger() > pUnit->ActualHealRate(pUnit->plot()) || (!pUnit->IsCombatUnit() && pUnit->plot()->getNumDefenders(pUnit->getOwner()) == 0))
		{
			//units are not typically hurt but this is convenient function to move out of danger
			//MoveToSafestPlot() may cause units to run too far
			CvPlot* pPlot = TacticalAIHelpers::FindClosestSafePlotForHealing(pUnit).first;
			//second chance for emergencies
			if (!pPlot)
				pPlot = TacticalAIHelpers::FindSafestPlotInReach(pUnit, true).first;
			if (pPlot)
				pUnit->PushMission(CvTypes::getMISSION_MOVE_TO(), pPlot->getX(), pPlot->getY(), 0, false, false, MISSIONAI_TACTMOVE);
		}

		if (pUnit->canMove())
			pUnit->PushMission(CvTypes::getMISSION_SKIP());
		pUnit->SetTurnProcessed(true);
	}

	return bTactSimSuccess;
}

void CvTacticalAI::ExecuteLandingOperation(CvPlot* pTargetPlot)
{
	if (!pTargetPlot)
		return;

	struct SAssignment
	{
		SAssignment( CvUnit* unit, CvPlot* plot, int score, bool isAttack ) : pUnit(unit), pPlot(plot), iScore(score), bAttack(isAttack) {}
		CvUnit* pUnit;
		CvPlot* pPlot;
		int iScore;
		bool bAttack;
		bool operator<(const SAssignment& rhs) const { return iScore>rhs.iScore; }
	};

	struct PrPlotMatch
	{
		PrPlotMatch(CvPlot* refPlot) : pRefPlot(refPlot) {}
		CvPlot* pRefPlot;
		bool operator()(const SAssignment& other) { return pRefPlot==other.pPlot; } 
	};

	struct PrUnitMatch
	{
		PrUnitMatch(CvUnit* refUnit) : pRefUnit(refUnit) {}
		CvUnit* pRefUnit;
		bool operator()(const SAssignment& other) { return pRefUnit==other.pUnit; } 
	};

	vector<SAssignment> choices;
	for (size_t i=0; i<m_CurrentMoveUnits.size(); i++)
	{
		CvUnit* pUnit = m_pPlayer->getUnit(m_CurrentMoveUnits[i].GetID());
		if (!pUnit)
			continue;

		//first check our immediate neighborhood (ie the tiles we can reach within one turn)
		ReachablePlots eligiblePlots = pUnit->GetAllPlotsInReachThisTurn(true, true, false);
		for (ReachablePlots::const_iterator tile=eligiblePlots.begin(); tile!=eligiblePlots.end(); ++tile)
		{
			CvPlot* pEvalPlot = GC.getMap().plotByIndexUnchecked(tile->iPlotIndex);
			ASSERT(pEvalPlot != NULL, "plotByIndexUnchecked returned null - invalid plot index");
			if (!pEvalPlot->isCoastalLand())
				continue;
			
			int iBonus = plotDistance(*pEvalPlot,*pTargetPlot) * (-10);
			if (pUnit->IsCanAttackRanged())
			{
				if (pEvalPlot->getArea()!=pTargetPlot->getArea() && plotDistance(*pEvalPlot,*pTargetPlot)>pUnit->GetRange())
					continue;

				if (pEvalPlot->isHills())
					iBonus += 20;
			}
			else
			{
				if (pEvalPlot->getArea()!=pTargetPlot->getArea())
					continue;
			}

			bool bAttack = pEvalPlot->isEnemyCity(*pUnit);
			CvUnit* pDefender = pEvalPlot->getBestDefender(NO_PLAYER);
			if (pDefender)
			{
				if ( m_pPlayer->IsAtWarWith(pDefender->getOwner()) )
					bAttack = true;
				else
					continue; //must be a neutral unit or one of ours
			}

			if (bAttack && pUnit->IsCanAttackWithMove())
			{
				//check if attack makes sense
				if (TacticalAIHelpers::IsAttackNetPositive(pUnit,pEvalPlot,0))
				{
					choices.push_back( SAssignment(pUnit,pEvalPlot,pUnit->GetMaxHitPoints()+1,true) );
				}
			}
			else if (!bAttack)
			{
				//check danger
				int iScore = pUnit->GetMaxHitPoints() - pUnit->GetDanger(pEvalPlot) + iBonus;
				if (iScore>0)
					choices.push_back( SAssignment(pUnit,pEvalPlot,iScore,false) );
			}
		}
	}

	//prefer non-isolated plots
	for (vector<SAssignment>::iterator it=choices.begin(); it!=choices.end(); ++it)
	{
		for (vector<SAssignment>::iterator it2=choices.begin(); it2!=choices.end(); ++it2)
		{
			if (it2!=it && it2->pPlot->isAdjacent(it->pPlot))
				it2->iScore += 10;
		}

		if (it->pPlot->IsFriendlyUnitAdjacent(m_pPlayer->getTeam(),true))
			it->iScore += 10;
	}

	//ok let's go
	std::stable_sort(choices.begin(),choices.end());
	while (!choices.empty())
	{
		SAssignment next = choices.front();

		vector<SAssignment>::iterator last;
		last = remove_if( choices.begin(), choices.end(), PrPlotMatch(next.pPlot) ); choices.erase(last,choices.end());
		last = remove_if( choices.begin(), choices.end(), PrUnitMatch(next.pUnit) ); choices.erase(last,choices.end());

		next.pUnit->PushMission( CvTypes::getMISSION_MOVE_TO(), next.pPlot->getX(), next.pPlot->getY() );
		if (!next.pUnit->canMove()) //not all units end their turn after disembark - they can still be used for other moves!
			UnitProcessed(next.pUnit->GetID());
	}

	//note that it's possible some units were not moved because of conflicts
}


/// Moves units to the hex with the lowest danger
void CvTacticalAI::ExecuteMovesToSafestPlot(CvUnit* pUnit)
{
	if (!pUnit)
		return;

	CvPlot* pUnitPlot = pUnit->plot();

	//so easy
	pair<CvPlot*, int> pBestPlotMove = TacticalAIHelpers::FindSafestPlotInReach(pUnit, true, true);
	if (pBestPlotMove.first)
	{
		//check if we need to bump somebody else
		CvUnit* pBumpUnit = pUnit->GetPotentialUnitToPushOut(*pBestPlotMove.first);
		if (pBumpUnit)
		{
			if (pUnit->PushBlockingUnitOutOfPlot(*pBestPlotMove.first))
			{
				UnitProcessed(pUnit->GetID());
				return;
			}
		}

		int iMovesRemaining = pBestPlotMove.second;

		//pillage before retreat, if we have movement points to spare
		int iPillageCost = pUnit->hasFreePillageMove() ? 0 : pUnit->HasHalfPillageMove() ? (GD_INT_GET(MOVE_DENOMINATOR) / 2) : GD_INT_GET(MOVE_DENOMINATOR);
		if (iMovesRemaining > iPillageCost && pUnit->shouldPillage(pUnitPlot))
		{
			pUnit->PushMission(CvTypes::getMISSION_PILLAGE());
			iMovesRemaining -= iPillageCost;
		}

		//typical citadel case
		if (pUnitPlot == pBestPlotMove.first)
		{
			if (pUnit->GetCurrHitPoints() > pUnit->GetMaxHitPoints() * 3 / 5)
				TacticalAIHelpers::PerformRangedOpportunityAttack(pUnit);

			//make sure the unit stays put!
			pUnit->PushMission(CvTypes::getMISSION_SKIP());
		}
		else
		{
			//try to do some damage if we have movement points to spare
			if ((iMovesRemaining > GD_INT_GET(MOVE_DENOMINATOR) || pUnit->IsFreeAttackMoves()) && pUnit->canRangeStrike() && pUnit->canMoveAfterAttacking())
				TacticalAIHelpers::PerformRangedOpportunityAttack(pUnit, false, iMovesRemaining);

			// Move to the lowest danger value found
			pUnit->PushMission(CvTypes::getMISSION_MOVE_TO(), pBestPlotMove.first->getX(), pBestPlotMove.first->getY(), 0, false, false, MISSIONAI_TACTMOVE);

			//pillage after retreat, if we have movement points to spare
			if (pUnit->shouldPillage(pUnitPlot, false, true) && (pUnit->getMoves() > GD_INT_GET(MOVE_DENOMINATOR) || pUnit->IsFreeAttackMoves() || !pUnit->canRangeStrike()))
				pUnit->PushMission(CvTypes::getMISSION_PILLAGE());

			//see if we can do damage after retreating
			if (pUnit->canMove() && pUnit->canRangeStrike())
				TacticalAIHelpers::PerformRangedOpportunityAttack(pUnit);
		}

		UnitProcessed(pUnit->GetID());
	}
	else if (pUnit->GetDanger() < min(pUnit->GetCurrHitPoints() + pUnit->ActualHealRate(pUnitPlot), pUnit->GetMaxHitPoints()))
	{
		//do nothing and hope for the best
		pUnit->PushMission(CvTypes::getMISSION_SKIP());
		UnitProcessed(pUnit->GetID());
	}
	else //no good plot found
	{
		if(GC.getLogging() && GC.getAILogging())
		{
			CvString strLogString;
			CvString strTemp;
			strTemp = GC.getUnitInfo(pUnit->getUnitType())->GetDescription();
			strLogString.Format("Failed to find destination moving %s to safety from, X: %d, Y: %d", strTemp.GetCString(), pUnit->getX(), pUnit->getY());
			LogTacticalMessage(strLogString);
		}

		//try to go home
		if(pUnitPlot->getOwner() != pUnit->getOwner())
		{
			CvCity* pClosestCity = m_pPlayer->GetClosestCityByPathLength(pUnitPlot);
			if (m_pPlayer->isMinorCiv())
				pClosestCity = m_pPlayer->getCapitalCity();

			CvPlot* pMovePlot = pClosestCity ? pClosestCity->plot() : NULL;
			if(pMovePlot != NULL)
				MoveToEmptySpaceNearTarget(pUnit,pMovePlot,DOMAIN_LAND,42,true);
			else
				pUnit->PushMission(CvTypes::getMISSION_SKIP());

			UnitProcessed(pUnit->GetID());
		}
	}
}

/// Heal chosen units
void CvTacticalAI::ExecuteHeals(bool bFirstPass)
{
	for(unsigned int iI = 0; iI < m_CurrentMoveUnits.size(); iI++)
	{
		CvUnit* pUnit = m_pPlayer->getUnit(m_CurrentMoveUnits[iI].GetID());
		if (!pUnit)
			continue;

		pair<CvPlot*, int> pBetterPlotMove = make_pair(static_cast<CvPlot*>(NULL), 0);

		//need to split from army?
		if (pUnit->getArmyID() != -1)
		{
			CvArmyAI* pArmy = m_pPlayer->getArmyAI(pUnit->getArmyID());
			if (pArmy)
			{
				//Don't do this for civilan operations!
				CvAIOperation* AIOperation = m_pPlayer->getAIOperation(pArmy->GetOperationID());
				if (AIOperation && AIOperation->IsCivilianOperation())
					continue;

				if (pArmy->GetArmyAIState() != ARMYAISTATE_WAITING_FOR_UNITS_TO_REINFORCE)
					pArmy->RemoveUnit(pUnit->GetID(), false);
			}
		}

		//find a suitable spot for healing
		if (pUnit->getDomainType() == DOMAIN_LAND)
		{
			if (pUnit->GetDamageAoEFortified() > 0 && pUnit->canFortify(pUnit->plot()) &&
				pUnit->GetDanger() < pUnit->GetCurrHitPoints() + pUnit->ActualHealRate(pUnit->plot()) &&
				pUnit->plot()->GetNumEnemyUnitsAdjacent(pUnit->getTeam(), pUnit->getDomainType()) > 1)
			{
				//units with area damage if fortified should fortify as much as possible if near enemies
				pUnit->PushMission(CvTypes::getMISSION_FORTIFY());
				UnitProcessed(pUnit->GetID());
				continue;
			}

			//try opportunistic attacks if there is only one nearby unit
			if (pUnit->GetDanger() > 0 && !pUnit->isEmbarked())
			{
				std::vector<CvUnit*> vAttackers = m_pPlayer->GetPossibleAttackers(*pUnit->plot(),m_pPlayer->getTeam());
				if (vAttackers.size() == 1 && TacticalAIHelpers::KillLoneEnemyIfPossible(pUnit, vAttackers[0]))
				{
					if (GC.getLogging() && GC.getAILogging())
					{
						CvString strLogString;
						strLogString.Format("Healing unit %s (%d) counterattacked pursuer at X: %d, Y: %d",
							pUnit->getName().GetCString(), pUnit->GetID(), vAttackers[0]->getX(), vAttackers[0]->getY());
						LogTacticalMessage(strLogString);
					}
				}
			}

			pBetterPlotMove = TacticalAIHelpers::FindClosestSafePlotForHealing(pUnit, true, true);
		}
		else if (pUnit->getDomainType()==DOMAIN_SEA)
		{
			if (pUnit->GetDanger()>0 || pUnit->ActualHealRate(pUnit->plot()) == 0)
			{
				std::vector<CvUnit*> vAttackers = m_pPlayer->GetPossibleAttackers(*pUnit->plot(),m_pPlayer->getTeam());
				//try to turn the tables on him
				if (vAttackers.size() == 1 && TacticalAIHelpers::KillLoneEnemyIfPossible(pUnit, vAttackers[0]))
				{
					if (GC.getLogging() && GC.getAILogging())
					{
						CvString strLogString;
						strLogString.Format("Healing unit %s (%d) counterattacked pursuer at X: %d, Y: %d",
							pUnit->getName().GetCString(), pUnit->GetID(), vAttackers[0]->getX(), vAttackers[0]->getY());
						LogTacticalMessage(strLogString);
					}
				}
				else
				{
					//why not pillage some tiles?
					if (pUnit->shouldPillage(pUnit->plot()))
					{
						pUnit->PushMission(CvTypes::getMISSION_PILLAGE());
						if (GC.getLogging() && GC.getAILogging())
						{
							CvString strMsg;
							strMsg.Format("Heal: pillage with %s before move, X: %d, Y: %d", pUnit->getName().GetCString(), pUnit->getX(), pUnit->getY());
							LogTacticalMessage(strMsg);
						}
					}
				}

				pBetterPlotMove = TacticalAIHelpers::FindClosestSafePlotForHealing(pUnit, true, true);
			}
		}

		//now finally do something
		if (pBetterPlotMove.first)
		{
			if (pBetterPlotMove.first != pUnit->plot())
			{
				//ranged attack before fleeing for fast units
				if (pUnit->canMoveAfterAttacking() && (pBetterPlotMove.second > GD_INT_GET(MOVE_DENOMINATOR) || pUnit->IsFreeAttackMoves()) && pUnit->canRangeStrike())
					TacticalAIHelpers::PerformRangedOpportunityAttack(pUnit, false, pBetterPlotMove.second);

				CvUnit* pPushUnit = pUnit->GetPotentialUnitToPushOut(*pBetterPlotMove.first);
				if (pPushUnit)
					pUnit->PushBlockingUnitOutOfPlot(*pBetterPlotMove.first);
				else //plot should be free
					ExecuteMoveToPlot(pUnit, pBetterPlotMove.first);
			}
			else
				//this is required to flush the previous mission!
				pUnit->PushMission(CvTypes::getMISSION_SKIP());

			UnitProcessed(pUnit->GetID());
		}
		//no safe plot to heal ...
		else if (!bFirstPass && pUnit->getDomainType() != DOMAIN_AIR &&
			(pUnit->GetDanger() > /*10*/ GD_INT_GET(NEUTRAL_HEAL_RATE) || pUnit->GetDanger() >= TacticalAIHelpers::GetHitPointsBeforeEnemyTurn(pUnit, pUnit->plot())))
		{
			//why not pillage more tiles?
			if (pUnit->shouldPillage(pUnit->plot()))
			{
				pUnit->PushMission(CvTypes::getMISSION_PILLAGE());
			
				if (GC.getLogging() && GC.getAILogging())
				{
					CvString strMsg;
					strMsg.Format("Heal: pillage with %s after move, X: %d, Y: %d", pUnit->getName().GetCString(), pUnit->getX(), pUnit->getY());
					LogTacticalMessage(strMsg);
				}
			}

			//at least try to flee if we're not needed
			if (!pUnit->IsCoveringFriendlyCivilian())
			{
				pBetterPlotMove = TacticalAIHelpers::FindSafestPlotInReach(pUnit, true);
				if (pBetterPlotMove.first && pBetterPlotMove.first != pUnit->plot())
					ExecuteMoveToPlot(pUnit, pBetterPlotMove.first);
			}

			if (!pUnit->canMove())
				UnitProcessed(pUnit->GetID());
		}
	}
}

/// Move barbarian to faraway targets 
void CvTacticalAI::ExecuteBarbarianRoaming()
{
	for(unsigned int iI = 0; iI < m_CurrentMoveUnits.size(); iI++)
	{
		CvUnit* pUnit = m_pPlayer->getUnit(m_CurrentMoveUnits[iI].GetID());
		if(pUnit && pUnit->isBarbarian()) //combat and captured civilians both
		{
			// LAND MOVES
			if(pUnit->getDomainType() == DOMAIN_LAND)
			{
				CvPlot* pPlot = pUnit->plot();
				if(pPlot && (pPlot->getImprovementType() == GD_INT_GET(BARBARIAN_CAMP_IMPROVEMENT) || pPlot->isCity()))
				{
					pUnit->PushMission(CvTypes::getMISSION_SKIP());
					UnitProcessed(pUnit->GetID());
					//do it this way to avoid a warning
					pUnit->setTacticalMove(AI_TACTICAL_MOVE_NONE);
					pUnit->setTacticalMove(AI_TACTICAL_BARBARIAN_CAMP);
					continue;
				}

				//where to?
				CvPlot* pBestPlot = FindBestBarbarianLandTarget(pUnit);
				if(!pBestPlot)
					continue;
					
				//civilian to capture?
				bool bTargetIsCombat = pBestPlot->isEnemyUnit(BARBARIAN_PLAYER, true, true);
				bool bTargetIsCivilian = pBestPlot->isEnemyUnit(BARBARIAN_PLAYER, false, true);
				bool bTargetIsImprovement = pBestPlot->getImprovementType() != NO_IMPROVEMENT && !pBestPlot->IsImprovementPillaged();

				//just move in if we can
				if ((bTargetIsCivilian || bTargetIsImprovement) && !bTargetIsCombat)
				{
					pUnit->PushMission(CvTypes::getMISSION_MOVE_TO(), pBestPlot->getX(), pBestPlot->getY());
					if (pUnit->canMove() && pUnit->at(pBestPlot->getX(), pBestPlot->getY()))
						pUnit->PushMission(CvTypes::getMISSION_PILLAGE());
				}
				//move towards the target but don't hang around there
				//in fact, since we apparently did not attack this turn, we should continue roaming
				else if (bTargetIsCombat && plotDistance(*pBestPlot, *pUnit->plot()) > 1)
				{
					MoveToEmptySpaceNearTarget(pUnit, pBestPlot, DOMAIN_LAND, 12);
				}

				//hit and run, if you can
				if (!pUnit->canMove())
					UnitProcessed(m_CurrentMoveUnits[iI].GetID());
			}
			// NAVAL MOVES
			else
			{
				CvPlot* pBestPlot = FindBestBarbarianSeaTarget(pUnit);
				if(!pBestPlot)
					continue;

				//no naval pillaging, it's just too annoying
				//same logic as above, if we're already at the target we don't end the turn but move to safety
				bool bTargetIsCombat = pBestPlot->isEnemyUnit(BARBARIAN_PLAYER, true, true);
				if (!bTargetIsCombat || plotDistance(*pBestPlot, *pUnit->plot()) > 1)
				{
					if (MoveToEmptySpaceNearTarget(pUnit, pBestPlot, DOMAIN_SEA, 12))
					{
						TacticalAIHelpers::PerformOpportunityAttack(pUnit, true);
						UnitProcessed(m_CurrentMoveUnits[iI].GetID());
					}
				}
			}
		}
	}
}

// Validate the whole route and retain only the first turn for a later contact check.
bool STacticalMovementGate::CommitTacticalPath(const CvUnit& unit)
{
	vector<int>* pRoute = RouteForContactCheck();
	if (pRoute)
		pRoute->clear();
	const CvPathNodeArray& path = unit.GetLastPath();
	for (size_t i = 0; i < path.size(); i++)
	{
		const CvPlot& plot = *path.GetPlotByIndex(static_cast<int>(i));
		if (!Allows(unit, plot, false))
		{
			if (pRoute)
				pRoute->clear();
			return false;
		}
		if (pRoute && path[i].m_iTurns == 0)
			pRoute->push_back(plot.GetPlotIndex());
	}
	return true;
}

/// Move unit to a specific tile, return turns remaining
// bWithdraw lets army units use the FindSafestPlotInReach fallback.
int CvTacticalAI::ExecuteMoveToPlot(CvUnit* pUnit, CvPlot* pTarget, bool bSetProcessed, int iFlags,
	STacticalMovementGate* pGate, bool bWithdraw)
{
	int iResult = INT_MAX; //impossible

	// Validate the order before any mission can move this unit.
	if (!pUnit || !pTarget || (pGate && !pGate->Allows(*pUnit, *pTarget)))
		return iResult;

	// Apply the unit's own corridor limits to the path, including intermediate tiles.
	if (pGate)
		iFlags |= pGate->MoveFlags(*pUnit);

	//for inspection in GUI
	pUnit->SetMissionAI(MISSIONAI_TACTMOVE, pTarget, NULL);

	// Unit already at target plot?
	if(pTarget == pUnit->plot() && pUnit->canEndTurnAtPlot(pTarget))
	{
		iResult = 0;

		TacticalAIHelpers::PerformRangedOpportunityAttack(pUnit);
		pUnit->PushMission(CvTypes::getMISSION_SKIP());
	}
	else if (pUnit->canMoveInto(*pTarget, CvUnit::MOVEFLAG_DESTINATION) || (iFlags&CvUnit::MOVEFLAG_APPROX_TARGET_RING1) || (iFlags&CvUnit::MOVEFLAG_APPROX_TARGET_RING2))
	{
		int iTurns = INT_MAX;
		if (pUnit->GeneratePath(pTarget,iFlags,INT_MAX,&iTurns))
		{
			if (pGate && (pUnit->GetPathEndFirstTurnPlot() != pTarget || !pGate->CommitTacticalPath(*pUnit)))
				return iResult;
			//pillage if it makes sense and we have movement points to spare
			int iPillageCost = pUnit->hasFreePillageMove() ? 0 : pUnit->HasHalfPillageMove() ? (GD_INT_GET(MOVE_DENOMINATOR) / 2) : GD_INT_GET(MOVE_DENOMINATOR);
			if (pUnit->shouldPillage(pUnit->plot(), true, true) && pUnit->GetMovementPointsAtCachedTarget() >= iPillageCost)
			{
				pUnit->PushMission(CvTypes::getMISSION_PILLAGE());
				
				if (GC.getLogging() && GC.getAILogging())
				{
					CvString strMsg;
					strMsg.Format("Move To Plot: pillage with %s, X: %d, Y: %d", pUnit->getName().GetCString(), pUnit->getX(), pUnit->getY());
					LogTacticalMessage(strMsg);
				}
			}

			pUnit->PushMission(CvTypes::getMISSION_MOVE_TO(), pTarget->getX(), pTarget->getY(), iFlags, false, false, MISSIONAI_TACTMOVE, pTarget);
			iResult = iTurns - 1;
			// Stop here if the gate wants control back, before an opportunity attack or more movement.
			if (pGate && pGate->AfterAction())
			{
				if (pUnit->plot() != pTarget)
					pUnit->ClearMissionQueue();
				else if (bSetProcessed)
					UnitProcessed(pUnit->GetID());
				return iResult;
			}

			bool bAlreadyThere = false;
			if (iFlags&CvUnit::MOVEFLAG_APPROX_TARGET_RING2)
				bAlreadyThere = (plotDistance(*pUnit->plot(),*pTarget)<3);
			else if  (iFlags&CvUnit::MOVEFLAG_APPROX_TARGET_RING1)
				bAlreadyThere = (plotDistance(*pUnit->plot(),*pTarget)<2);
			else
				bAlreadyThere = pUnit->at(pTarget->getX(), pTarget->getY());

			//typically because of MOVEFLAG_ABORT_IN_DANGER and newly revealed enemies ...
			// Withdraw uses the same safety fallback for army and independent units.
			if (!pGate && bSetProcessed && !bAlreadyThere && pUnit->canMove() && (bWithdraw || pUnit->getArmyID()==-1))
			{
				//try to go to a better place if we're sure the unit will not be moved again this turn
				pTarget = TacticalAIHelpers::FindSafestPlotInReach(pUnit, true).first;
				if (pTarget)
					pUnit->PushMission(CvTypes::getMISSION_MOVE_TO(), pTarget->getX(), pTarget->getY(), 0 /*no approximate flags*/, false, false, MISSIONAI_TACTMOVE, pTarget);
			}
		}
		//maybe units are blocking our way? 
		else if (!pGate && pUnit->GeneratePath(pTarget,iFlags|CvUnit::MOVEFLAG_IGNORE_STACKING_SELF,INT_MAX,&iTurns))
		{
			//already close? try to push the other unit out
			if (iTurns == 0)
			{
				CvUnit* pPushUnit = pUnit->GetPotentialUnitToPushOut(*pTarget);
				if (pPushUnit && pUnit->PushBlockingUnitOutOfPlot(*pTarget))
					iResult = 0;
			}
			else
			{
				//try to find a good plot in the direction of the target and hope the block clears
				CvPlot* pWorkaround = pUnit->GetLastValidDestinationPlotInCachedPath();
				if (pWorkaround)
				{
					pUnit->PushMission(CvTypes::getMISSION_MOVE_TO(), pTarget->getX(), pTarget->getY(), iFlags, false, false, MISSIONAI_TACTMOVE, pTarget);
					if (bSetProcessed || !pUnit->canMove())
						UnitProcessed(pUnit->GetID());
					iResult = iTurns-1;
				}
			}
		}

		if(iResult==0 && pUnit->canMove())
			TacticalAIHelpers::PerformRangedOpportunityAttack(pUnit);
	}

	if (bSetProcessed)
		UnitProcessed(pUnit->GetID());

	return iResult;
}


/// Move unit to protect a specific tile
void CvTacticalAI::ExecuteNavalBlockadeMove(CvPlot* pTarget)
{
	if (!pTarget)
		return;

	for (unsigned int iI = 0; iI < m_CurrentMoveUnits.size(); iI++)
	{
		CvUnit* pUnit = m_pPlayer->getUnit(m_CurrentMoveUnits[iI].GetID());
		if (pUnit && pUnit->canUseForTacticalAI())
		{
			//see if we can harrass the enemy first
			if (pUnit->shouldPillage(pUnit->plot()))
				pUnit->PushMission(CvTypes::getMISSION_PILLAGE());

			//safety check
			if (pUnit->GetDanger(pTarget) <= pUnit->GetCurrHitPoints())
			{
				//make sure we have a valid path
				if (!pUnit->GeneratePath(pTarget))
					continue;

				if (pUnit->GetDanger(pUnit->GetPathEndFirstTurnPlot()) <= pUnit->GetCurrHitPoints())
				{
					if (GC.getLogging() && GC.getAILogging())
					{
						CvString strMsg;
						strMsg.Format("Naval blockade at %d:%d with %s at %d:%d", pTarget->getX(), pTarget->getY(), pUnit->getName().GetCString(), pUnit->getX(), pUnit->getY());
						LogTacticalMessage(strMsg);
					}

					pUnit->PushMission(CvTypes::getMISSION_MOVE_TO(), pTarget->getX(), pTarget->getY(), CvUnit::MOVEFLAG_APPROX_TARGET_RING1);

					//see if we can harrass the enemy now
					TacticalAIHelpers::PerformOpportunityAttack(pUnit, true);
					if (pUnit->shouldPillage(pUnit->plot(), false, true))
						pUnit->PushMission(CvTypes::getMISSION_PILLAGE());

					UnitProcessed(pUnit->GetID());

					//one is enough?
					break;
				}
			}
		}
	}
}

/// Set up fighters to intercept enemy air units
void CvTacticalAI::ExecuteAirPatrolMoves()
{
	for(unsigned int iI = 0; iI < m_CurrentMoveUnits.size(); iI++)
	{
		CvUnit* pUnit = m_pPlayer->getUnit(m_CurrentMoveUnits[iI].GetID());
		if(pUnit)
		{
			if(pUnit->canAirPatrol(NULL))
			{
				if(GC.getLogging() && GC.getAILogging())
				{
					CvString strLogString;
					strLogString.Format("Starting air patrol at, X: %d, Y: %d with %s %d", pUnit->getX(), pUnit->getY(), pUnit->getName().c_str(), pUnit->GetID());
					LogTacticalMessage(strLogString);
				}

				pUnit->PushMission(CvTypes::getMISSION_AIRPATROL());
				UnitProcessed(m_CurrentMoveUnits[iI].GetID());
			}
		}
	}
}


/// Bombard enemy units from plots they can't reach (return true if some attack made)
// Keeps the caller's search intent if the target goes to the tactical search.
bool CvTacticalAI::ExecuteDestroyEnemyUnits(CvTacticalTarget& kTarget, eAggressionLevel aggLvl, SearchIntent eSearchIntent)
{
	//mark the target no matter if the attack succeeds
	kTarget.SetLastAggLevel(aggLvl);

	CvPlot* pTargetPlot = GC.getMap().plot(kTarget.GetTargetX(), kTarget.GetTargetY());
	//target may be invisible because we remember it from the previous turn ...
	CvUnit* pDefender = pTargetPlot->getBestDefender(NO_PLAYER, m_pPlayer->GetID(), NULL, true, true);
	if (pDefender && !pDefender->isDelayedDeath())
	{
		// Might be able to hit/kill with a city
		bool bCityCanAttack = FindCitiesWithinStrikingDistance(pTargetPlot);
		if (bCityCanAttack && ExecuteAttackWithCities(pDefender))
			return true;

		// Now the real deal
		if (FindUnitsWithinStrikingDistance(pTargetPlot) && ComputeTotalExpectedDamage(kTarget) > 0)
			return ExecuteAttackWithUnits(pTargetPlot, aggLvl, eSearchIntent);
	}

	return false;
}

/// Move units out of current dominance zone
void CvTacticalAI::ExecuteWithdrawMoves()
{
	for(unsigned int iI = 0; iI < m_CurrentMoveUnits.size(); iI++)
	{
		CvUnit* pUnit = m_pPlayer->getUnit(m_CurrentMoveUnits[iI].GetID());
		if(!pUnit)
			continue;
		
		// Allow withdraw to neighboring tactical zone which seems safe
		CvTacticalDominanceZone* pZone = GetTacticalAnalysisMap()->GetZoneByPlot(pUnit->plot());
		if (!pZone)
			continue;

		//todo: if we withdraw one unit, make sure we withdraw any neighboring units as well .. don't want to leave anyone behind!
		int iBestScore = 0;
		CvPlot* pTargetPlot = NULL;
		for (std::vector<int>::const_iterator it = pZone->GetNeighboringZones().begin(); it != pZone->GetNeighboringZones().end(); ++it)
		{
			CvTacticalDominanceZone* pNextZone = GetTacticalAnalysisMap()->GetZoneByID(*it);
			if (pNextZone && pNextZone->GetZoneCity() && pNextZone->IsWater() == (pUnit->getDomainType() == DOMAIN_SEA))
			{
				CvPlot* pTestPlot = pNextZone->GetZoneCity()->plot();
				int iScore = pNextZone->getHospitalityScore();
				int iTurns = pUnit->TurnsToReachTarget(pTestPlot, CvUnit::MOVEFLAG_AI_ABORT_IN_DANGER, 12);
				if (iTurns == INT_MAX)
					continue;

				iScore = (iScore * 100) / (iTurns + 1);
				if (iScore > iBestScore)
				{
					pTargetPlot = GC.getMap().plot(pNextZone->GetCenterX(), pNextZone->GetCenterY());
					iBestScore = iScore;
				}
			}
		}

		if (!pTargetPlot)
		{
			//Just go towards nearest city and try to avoid expensive distance map updates for minor players ...
			CvCity* pNearestCity = m_pPlayer->isMinorCiv() ? m_pPlayer->getCapitalCity() : m_pPlayer->GetClosestCityByPathLength(pUnit->plot());

			//Note this might for naval units since pathlength is cross-domain, might give impossible target!
			//But considering we have another fallback below this should be ok
			if (pNearestCity)
				pTargetPlot = pNearestCity->plot();
		}

		if (pTargetPlot && MoveToEmptySpaceNearTarget(pUnit, pTargetPlot, pUnit->getDomainType(), 12, true))
		{
			TacticalAIHelpers::PerformRangedOpportunityAttack(pUnit, false);
			UnitProcessed(m_CurrentMoveUnits[iI].GetID());

			if(GC.getLogging() && GC.getAILogging())
			{
				CvString strLogString;
				strLogString.Format("%s %d withdrew from (%d,%d) towards (%d,%d)", 
					pUnit->getName().GetCString(),pUnit->GetID(),pUnit->getX(),pUnit->getY(),pTargetPlot->getX(),pTargetPlot->getY());
				LogTacticalMessage(strLogString);
			}
		}
		else
		{
			if (pUnit->shouldPillage(pUnit->plot(), true))
				pUnit->PushMission(CvTypes::getMISSION_PILLAGE());

			//now move all units which didn't find a path to a city
			ExecuteMovesToSafestPlot(pUnit);
		}
	}

}

/// Move naval units on top of embarked units in danger
void CvTacticalAI::ExecuteEscortEmbarkedMoves(const std::vector<CvUnit*>& vTargets)
{
	for(unsigned int iI = 0; iI < m_CurrentMoveUnits.size(); iI++)
	{
		CvUnit* pUnit = m_pPlayer->getUnit(m_CurrentMoveUnits[iI].GetID());
		if(pUnit)
		{
			CvUnit* pBestTarget = NULL;
			int iHighestDanger = -1;
			int iBestMoveFlag = 0;

			// Loop through all my embarked units that are: alone and within range
			for (size_t i=0; i<vTargets.size(); ++i)
			{
				CvUnit* pTarget = vTargets[i];
				int iMoveFlag = pUnit->CanStackUnitAtPlot(pTarget->plot()) ? CvUnit::MOVEFLAG_IGNORE_DANGER : CvUnit::MOVEFLAG_APPROX_TARGET_RING1;
				
				// Can this unit get to the embarked unit in two moves?
				int iTurns = pUnit->TurnsToReachTarget(pTarget->plot(),iMoveFlag,1);
				if (iTurns <= 1)
				{
					//note: civilian in danger have INT_MAX
					int iDanger = pTarget->GetDanger();
					if (iDanger > iHighestDanger)
					{
						iHighestDanger = iDanger;
						pBestTarget = pTarget;
						iBestMoveFlag = iMoveFlag;
					}
				}
			}

			if (pBestTarget)
			{
				ExecuteMoveToPlot(pUnit, pBestTarget->plot(), true, iBestMoveFlag);

				//If we can shoot while doing this, do it!
				if (TacticalAIHelpers::PerformRangedOpportunityAttack(pUnit))
				{
					if(GC.getLogging() && GC.getAILogging())
					{
						CvString strLogString;
						strLogString.Format("%s escort opportunity range attack, Current X: %d, Current Y: %d", pUnit->getName().GetCString(), pUnit->getX(), pUnit->getY());
						LogTacticalMessage(strLogString);
					}
				}

				if(GC.getLogging() && GC.getAILogging())
				{
					CvString strLogString;
					strLogString.Format("%s escorted embarked unit at, Current X: %d, Current Y: %d", pUnit->getName().GetCString(), pUnit->getX(), pUnit->getY());
					LogTacticalMessage(strLogString);
				}
			}
		}
	}
}


//AMS: Fills m_CurrentAirSweepUnits with all units able to sweep at target plot.
void CvTacticalAI::FindAirUnitsToAirSweep(CvPlot* pTarget)
{
	// Always use one if available in case we need it for recon
	int interceptionsOnPlot = max(1, pTarget->GetInterceptorCount(m_pPlayer->GetID(), NULL, false, true));
	// With air search every fighter that can sweep is recruited; the search and its cap choose among them
	if (MOD_VOX_TACTICAL_AIR_SEARCH)
		interceptionsOnPlot = INT_MAX;

	// Loop through all units available to tactical AI this turn
	m_CurrentAirSweepUnits.clear();
	for (list<int>::const_iterator it = m_CurrentTurnUnits.begin(); it != m_CurrentTurnUnits.end() && interceptionsOnPlot > 0; ++it)
	{
		CvUnit* pLoopUnit = m_pPlayer->getUnit(*it);
		if (pLoopUnit && pLoopUnit->canUseForTacticalAI())
		{
			// Is an air unit.
			if (pLoopUnit->getDomainType() == DOMAIN_AIR && pLoopUnit->canMove())
			{
				// Is able to sweep at target
				// A carried fighter also qualifies when its carrier could sail into range first
				bool bCanSweep = pLoopUnit->canAirSweepAt(pTarget->getX(), pTarget->getY());
				if (!bCanSweep && MOD_VOX_TACTICAL_AIR_SEARCH)
					bCanSweep = TacticalAIHelpers::GetFirstAirLaunchPlot(pLoopUnit, pTarget, false, true) != NULL;
				if (bCanSweep)
				{
					int iAttackStrength = pLoopUnit->GetMaxRangedCombatStrength(pTarget->GetBestInterceptor(pLoopUnit->getOwner(),pLoopUnit,false,true),NULL,true,NULL,pTarget);
					// Mod to air sweep strength
					iAttackStrength *= (100 + pLoopUnit->GetAirSweepCombatModifier());
					iAttackStrength /= 100;
					CvTacticalUnit unit(pLoopUnit->GetID());
					unit.SetAttackStrength(iAttackStrength);
					unit.SetHealthPercent(pLoopUnit->GetCurrHitPoints(), pLoopUnit->GetMaxHitPoints());
					m_CurrentAirSweepUnits.push_back(unit);

					interceptionsOnPlot--;
				}
			}
		}
	}

	std::stable_sort(m_CurrentAirSweepUnits.begin(), m_CurrentAirSweepUnits.end());
}

CvUnit* CvTacticalAI::FindUnitForThisMove(AITacticalMove eMove, CvPlot* pTarget, int iNumTurnsAway /* = -1 if any distance okay */)
{
	m_CurrentMoveUnits.clear();
	std::vector<OptionWithScore<CvUnit*>> possibleUnits;

	// Loop through all units available to tactical AI this turn
	for(list<int>::const_iterator it = m_CurrentTurnUnits.begin(); it != m_CurrentTurnUnits.end(); it++)
	{
		CvUnit* pLoopUnit = m_pPlayer->getUnit(*it);
		if(pLoopUnit && pLoopUnit->getDomainType() != DOMAIN_AIR && pLoopUnit->IsCombatUnit() && !pLoopUnit->TurnProcessed())
		{
			// Some units may not be able to claim goody huts
			// Economic AI still places a high value on goody huts for AI explorers, so they'll still be prioritized; see EconomicAIHelpers::ScoreExplorePlot()
			if (eMove == AI_TACTICAL_GOODY && pTarget->isRevealedGoody(m_pPlayer->getTeam()) && !pLoopUnit->CanClaimGoody())
				continue;

			if(!pLoopUnit->canMove() || !pLoopUnit->IsCanAttack() || !pLoopUnit->canMoveInto(*pTarget,CvUnit::MOVEFLAG_DESTINATION))
				continue;

			if(pLoopUnit->AI_getUnitAIType() == UNITAI_EXPLORE || pLoopUnit->AI_getUnitAIType() == UNITAI_EXPLORE_SEA || pLoopUnit->getArmyID() != -1)
				continue;

			if (pLoopUnit->IsCoveringFriendlyCivilian())
				continue;

			//performance optimization ... careful because zero is a valid turn value
			if(iNumTurnsAway>1 && plotDistance(*pLoopUnit->plot(),*pTarget)>5*iNumTurnsAway)
				continue;

			int iExtraScore = 0;
			if(eMove == AI_TACTICAL_GARRISON)
			{
				// Do not pull units out of important citadels
				CvPlot* pUnitPlot = pLoopUnit->plot();
				if (TacticalAIHelpers::IsPlayerCitadel(pUnitPlot, m_pPlayer->GetID()) && pUnitPlot->IsBorderLand(m_pPlayer->GetID()) && pLoopUnit->getDomainType() == DOMAIN_LAND)
					continue;

				// Nor pull garrisons out of cities that need them, or that were left to their own zone's searches
				if (TacticalAIHelpers::IsHeldGarrison(pLoopUnit) || m_DeferredGarrisons.find(pLoopUnit->GetID()) != m_DeferredGarrisons.end())
					continue;

				CvCity* pTargetCity = pTarget->getPlotCity();
				if (!pTargetCity)
					continue;

				// Want to put ranged units in cities to give them a ranged attack (but siege units should be used for offense)
				switch (pLoopUnit->AI_getUnitAIType())
				{
				case UNITAI_RANGED:
					if (pLoopUnit->GetRange() > 1)
						iExtraScore += 30 + pTargetCity->getGarrisonRangedAttackModifier();
					break;
				case UNITAI_DEFENSE_AIR:
				case UNITAI_DEFENSE:
					iExtraScore += 20;
					break;
				default:
					//nothing
					break;
				}

				// Don't use recon units as garrisons
				if (pLoopUnit->getUnitInfo().GetDefaultUnitAIType() == UNITAI_EXPLORE)
					iExtraScore -= 50;

				// Score candidate by effective city-strength contribution relative to city strength without garrison.
				iExtraScore += TacticalAIHelpers::GetGarrisonStrengthScore(pLoopUnit, pTargetCity);

				// Naval garrisons cannot attack, so they're much worse
				if (pLoopUnit->getDomainType() == DOMAIN_SEA && MOD_CORE_NO_NAVAL_RANGED_ATTACKS_FROM_CITIES && !pLoopUnit->isNativeDomain(pTarget))
					iExtraScore -= 50;

				// Don't put units with a defense boosted from promotions in cities, these boosts are ignored
				iExtraScore -= pLoopUnit->getDefenseModifier();
			}
			else if (eMove == AI_TACTICAL_GUARD)
			{
				// Heal first, guards might be attacked
				if (pLoopUnit->shouldHeal(false))
					continue;

				// Don't embark!
				if (pLoopUnit->getDomainType() != pTarget->getDomain())
					continue;

				// No siege units as plot defenders
				if (pLoopUnit->AI_getUnitAIType()==UNITAI_CITY_BOMBARD)
					continue;

				// Ranged units are ok only in citadels
				if (!TacticalAIHelpers::IsPlayerCitadel(pTarget, m_pPlayer->GetID()) && pLoopUnit->getDomainType() == DOMAIN_LAND)
				{
					if (pLoopUnit->IsCanAttackRanged())
						continue;
					if (pLoopUnit->getExtraVisibilityRange() > 0)
						iExtraScore += 23;
				}

				//these can do in a pinch
				if (pLoopUnit->noDefensiveBonus() || !pLoopUnit->canFortify(pTarget))
					iExtraScore -= 21;

				// Units with defensive promotions are especially valuable
				if(pLoopUnit->getDefenseModifier() > 0 || pLoopUnit->getExtraRangedDefenseModifier() > 0)
					iExtraScore += 31;
			}
			else if(eMove == AI_TACTICAL_GOODY)
			{
				// Fast movers are top priority
				if (pLoopUnit->getUnitInfo().GetUnitAIType(UNITAI_FAST_ATTACK) || pLoopUnit->getUnitInfo().GetUnitAIType(UNITAI_SKIRMISHER))
					iExtraScore += 31;
			}

			//otherwise collect and sort
			int iTurns = pLoopUnit->TurnsToReachTarget(pTarget, CvUnit::MOVEFLAG_SAFE_EMBARK_ONLY, (iNumTurnsAway == -1 ? MAX_INT : iNumTurnsAway));
			if(iTurns != MAX_INT)
			{
				//tricky to make a good score avoiding ties ...
				int iScore = 1000 + iExtraScore - 20 * iTurns - plotDistance(*pTarget,*pLoopUnit->plot());
				possibleUnits.push_back( OptionWithScore<CvUnit*>(pLoopUnit, iScore));
			}
		}
	}

	if (possibleUnits.empty())
		return NULL;
	else
	{
		std::stable_sort(possibleUnits.begin(), possibleUnits.end());
		CheckDebugTrigger(possibleUnits.front().option->GetID());
		return possibleUnits.front().option;
	}
}

// Keeps the roster order and appends each extra unit once.
static const list<int>& MergeRecruitRoster(const list<int>& roster, const vector<int>* pExtraUnits, list<int>& merged)
{
	if (!pExtraUnits || pExtraUnits->empty())
		return roster;
	merged = roster;
	for (size_t i = 0; i < pExtraUnits->size(); i++)
		if (std::find(merged.begin(), merged.end(), (*pExtraUnits)[i]) == merged.end())
			merged.push_back((*pExtraUnits)[i]);
	return merged;
}

// When extra units are given, excludes army units that are not among them.
static bool IsExcludedArmyUnit(const CvUnit& unit, const vector<int>* pExtraUnits)
{
	return pExtraUnits && unit.getArmyID() != -1 &&
		std::find(pExtraUnits->begin(), pExtraUnits->end(), unit.GetID()) == pExtraUnits->end();
}

// Find friendly targets under air threat in this engagement once for all potential patrols.
static void FindPatrolTargets(CvPlayer& player, const CvPlot* objective, vector<const CvPlot*>& targets)
{
	player.UpdateDangerPlotsIfDirty();
	if (player.GetDangerPlots()->GetKnownAircraft().empty())
		return;
	for (int i = 0; i < RING_PLOTS[TACTICAL_COMBAT_MAX_TARGET_DISTANCE]; ++i)
	{
		const CvPlot* plot = iterateRingPlots(objective, i);
		if (!plot)
			continue;
		bool friendly = plot->isCity() && plot->getOwner() == player.GetID();
		for (int j = 0; !friendly && j < plot->getNumUnits(); ++j)
		{
			const CvUnit* unit = plot->getUnitByIndex(j);
			friendly = unit && unit->getOwner() == player.GetID() && unit->getDomainType() != DOMAIN_AIR && !unit->isCargo();
		}
		if (!friendly)
			continue;
		const vector<CvUnit*> attackers = player.GetPossibleAttackers(*plot, NO_TEAM);
		for (size_t j = 0; j < attackers.size(); ++j)
			if (attackers[j]->getDomainType() == DOMAIN_AIR)
			{
				targets.push_back(plot);
				break;
			}
	}
}

// Add defenders only after committing to an attack and choosing its potential spotters.
void CvTacticalAI::AppendAirPatrolUnits(vector<CvUnit*>& units) const
{
	for (size_t i = 0; i < m_CurrentAirPatrolUnits.size(); ++i)
	{
		CvUnit* fighter = m_pPlayer->getUnit(m_CurrentAirPatrolUnits[i].GetID());
		if (fighter && std::find(units.begin(), units.end(), fighter) == units.end())
			units.push_back(fighter);
	}
}

/// Fills m_CurrentMoveUnits with all units within X turns of a target (returns TRUE if 1 or more found)
bool CvTacticalAI::FindUnitsWithinStrikingDistance(CvPlot* pTarget, const vector<int>* pExtraUnits)
{
	m_CurrentMoveUnits.clear();
	m_CurrentAirPatrolUnits.clear();
	vector<const CvPlot*> patrolTargets;
	bool checkedPatrolTargets = false;
	// The air caches, carrier reach among them, are rebuilt for every recruitment, as earlier combat may have
	// opened or closed routes and moved interceptors
	TacticalAIHelpers::ResetAirSearchCaches();

	bool rtnValue = false;
	bool bIsCityTarget = pTarget->isCity();
	bool bAirUnitsAdded = false;
	CvUnit* pDefender = pTarget->getBestDefender(NO_PLAYER, m_pPlayer->GetID(), NULL, false, true);

	//todo: check if defender can be damaged at all or if an attacker would die?
	list<int> recruits;
	const list<int>& roster = MergeRecruitRoster(m_CurrentTurnUnits, pExtraUnits, recruits);
	for (list<int>::const_iterator it = roster.begin(); it != roster.end(); ++it)
	{
		CvUnit* pLoopUnit = m_pPlayer->getUnit(*it);
		if (!pLoopUnit || !pLoopUnit->canUseForTacticalAI() ||
			IsExcludedArmyUnit(*pLoopUnit, pExtraUnits))
			continue;

		// Don't pull barbarian units out of camps to attack.
		if(pLoopUnit->isBarbarian() && (pLoopUnit->plot()->getImprovementType() == GD_INT_GET(BARBARIAN_CAMP_IMPROVEMENT)))
			continue;

		if (MOD_VOX_TACTICAL_AIR_SEARCH && pLoopUnit->canAirPatrol(NULL))
		{
			if (!checkedPatrolTargets)
			{
				FindPatrolTargets(*m_pPlayer, pTarget, patrolTargets);
				checkedPatrolTargets = true;
			}
			for (size_t i = 0; i < patrolTargets.size(); ++i)
				if (plotDistance(*pLoopUnit->plot(), *patrolTargets[i]) <= pLoopUnit->GetAirInterceptRange())
				{
					m_CurrentAirPatrolUnits.push_back(CvTacticalUnit(pLoopUnit->GetID()));
					break;
				}
		}

		// Some units can't enter cities
		if (pLoopUnit->isNoCapture() && bIsCityTarget)
			continue;

		// Don't bother with pathfinding if we're very far away
		// Aircraft are checked against their air range from every plot they can launch from below
		if (!(MOD_VOX_TACTICAL_AIR_SEARCH && pLoopUnit->getDomainType() == DOMAIN_AIR) &&
			plotDistance(*pLoopUnit->plot(), *pTarget) > pLoopUnit->baseMoves(false) * 4 && !pLoopUnit->getUnitInfo().IsCanChangePort())
			continue;

		// With air search on, fighters count as strike recruits and the search chooses between strike and sweep.
		// With it off, keep fighters for interceptions and sweeps.
		if (!MOD_VOX_TACTICAL_AIR_SEARCH &&
			pLoopUnit->getUnitInfo().GetDefaultUnitAIType() == UNITAI_DEFENSE_AIR)
			continue;

		if (pLoopUnit->IsCoveringFriendlyCivilian())
			continue;

		// Garrisons are recruited too, but the garrison pass processes them unless the city is under real threat
		//note that units in cities and citadels are recruited, but the combat sim knows about their importance

		bool bCanReach = false;
		// For an aircraft out of range from where it stands, the first plot its carrying ship could launch it from
		const CvPlot* pDamageSourcePlot = NULL;
		if ( pLoopUnit->IsCanAttackRanged() )
		{
			//can attack without moving ... for aircraft and other long-range units
			if (pLoopUnit->canRangeStrikeAt(pTarget->getX(), pTarget->getY()))
				bCanReach = true;
			else if (MOD_VOX_TACTICAL_AIR_SEARCH && pLoopUnit->getDomainType() == DOMAIN_AIR)
			{
				// An aircraft in range from its base, or from any plot its carrying ship can reach this turn
				pDamageSourcePlot = TacticalAIHelpers::GetFirstAirLaunchPlot(pLoopUnit, pTarget, true, false);
				bCanReach = pDamageSourcePlot != NULL;
			}
			else if (pLoopUnit->canMove() && pLoopUnit->getDomainType()!=DOMAIN_AIR)
			{
				//note that we also take units which can reach an attack plot but can only attack next turn. that's ok.
				ReachablePlots reachablePlots = TacticalAIHelpers::GetAllPlotsInReachThisTurn(pLoopUnit, pLoopUnit->plot(),
					CvUnit::MOVEFLAG_IGNORE_STACKING_SELF | CvUnit::MOVEFLAG_NO_EMBARK, 0);

				//start from the outside
				for (int i=pLoopUnit->GetRange(); i>0 && !bCanReach; i--)
				{
					std::vector<CvPlot*> vPlots = TacticalAIHelpers::GetPlotsForRangedAttack(pTarget,pLoopUnit,i,false);

					for (std::vector<CvPlot*>::const_iterator it=vPlots.begin(); it!=vPlots.end() && !bCanReach; ++it)
						bCanReach = (reachablePlots.find( (*it)->GetPlotIndex() ) != reachablePlots.end());
				}
			}
		}
		else if (pLoopUnit->IsCombatUnit()) //melee. enough if we can get adjacent to the target
		{
			int iFlags = CvUnit::MOVEFLAG_APPROX_TARGET_RING1 | CvUnit::MOVEFLAG_IGNORE_STACKING_SELF;
			bCanReach = (pLoopUnit->TurnsToReachTarget(pTarget, iFlags, 0) <= 0);
		}
		else //civilian unit, general or similar, needs to be able to support the attack
		{
			int iFlags = CvUnit::MOVEFLAG_APPROX_TARGET_RING2 | CvUnit::MOVEFLAG_IGNORE_DANGER;
			bCanReach = (pLoopUnit->TurnsToReachTarget(pTarget, iFlags, 0) <= 0);
		}

		//include units which are very close even if they cannot do anything right now
		//but the combat sim should have control over them to move them out of the way
		if (!bCanReach && plotDistance(*pLoopUnit->plot(),*pTarget)>2)
			continue;

		if(pLoopUnit->IsCanAttackRanged())
		{
			// Will we do a significant amount of damage
			int iTargetHitpoints = pDefender ? pDefender->GetCurrHitPoints() : 0;
			// An aircraft that needs its carrier to move is judged from the plot found above
			if(IsExpectedToDamageWithRangedAttack(pLoopUnit, pTarget, MIN(iTargetHitpoints/20, 3), pDamageSourcePlot))
			{
				//first-line ranged and air
				CvTacticalUnit unit(pLoopUnit->GetID());
				if (bIsCityTarget)
					unit.SetAttackStrength(pLoopUnit->GetMaxRangedCombatStrength(NULL, pTarget->getPlotCity(), true, NULL, NULL, true, true));
				else
					unit.SetAttackStrength(pLoopUnit->GetMaxRangedCombatStrength(pDefender, NULL, true, NULL, NULL, true, true));

				unit.SetHealthPercent(pLoopUnit->GetCurrHitPoints(), pLoopUnit->GetMaxHitPoints());
				m_CurrentMoveUnits.push_back(unit);
				rtnValue = true;

				if (pLoopUnit->getDomainType()==DOMAIN_AIR)
					bAirUnitsAdded = true;
			}
		}
		else if (pLoopUnit->IsCombatUnit())  //melee
		{
			int iAttackStrength = pLoopUnit->GetMaxAttackStrength(NULL, pTarget, bIsCityTarget ? NULL : pDefender, true, true);

			CvTacticalUnit unit(pLoopUnit->GetID());
			unit.SetAttackStrength(iAttackStrength);
			unit.SetHealthPercent(pLoopUnit->GetCurrHitPoints(), pLoopUnit->GetMaxHitPoints());
			m_CurrentMoveUnits.push_back(unit);
			rtnValue = true;
		}
		else //civilian
		{
			CvTacticalUnit unit(pLoopUnit->GetID());
			unit.SetAttackStrength(0);
			unit.SetHealthPercent(pLoopUnit->GetCurrHitPoints(), pLoopUnit->GetMaxHitPoints());
			m_CurrentMoveUnits.push_back(unit);
			rtnValue = true;
		}
	}

	// As we have air units on the attack targets we should also check possible air sweeps
	// With the air search, fighters strike and sweep in the search on their own, so they are recruited even
	// when no bomber or missile is. Whether to attack still depends on the other recruits, as before.
	if (bAirUnitsAdded || MOD_VOX_TACTICAL_AIR_SEARCH)
		FindAirUnitsToAirSweep(pTarget);
	else
		m_CurrentAirSweepUnits.clear();

	// Now sort them in the order we'd like them to attack
	std::stable_sort(m_CurrentMoveUnits.begin(), m_CurrentMoveUnits.end());

	return rtnValue;
}

/// Fills m_CurrentMoveCities with all cities within bombard range of a target (returns TRUE if 1 or more found)
bool CvTacticalAI::FindCitiesWithinStrikingDistance(CvPlot* pTargetPlot)
{
	m_CurrentMoveCities.clear();

	// Loop through all of our cities
	int iLoop = 0;
	for(CvCity* pLoopCity = m_pPlayer->firstCity(&iLoop); pLoopCity != NULL; pLoopCity = m_pPlayer->nextCity(&iLoop))
	{
		int iAttackStrength = 0;
		if (pLoopCity->canRangeStrikeAt(pTargetPlot->getX(), pTargetPlot->getY()) && !pLoopCity->isMadeAttack())
			iAttackStrength += pLoopCity->getStrengthValue(true);

		if (iAttackStrength>0)
		{
			CvTacticalCity city;
			city.SetID(pLoopCity->GetID());
			city.SetExpectedTargetDamage(iAttackStrength);
			m_CurrentMoveCities.push_back(city);
		}
	}

	// Now sort them in the order we'd like them to attack
	std::stable_sort(m_CurrentMoveCities.begin(), m_CurrentMoveCities.end());
	return !m_CurrentMoveCities.empty();
}


// Finds embarked combat units near the target that could land there. With extra units given, other army units are left out.
bool CvTacticalAI::FindEmbarkedUnitsAroundTarget(CvPlot* pTarget, int iMaxDistance, const vector<int>* pExtraUnits)
{
	m_CurrentMoveUnits.clear();

	if (!pTarget)
		return false;

	list<int> recruits;
	const list<int>& roster = MergeRecruitRoster(m_CurrentTurnUnits, pExtraUnits, recruits);
	for (list<int>::const_iterator it = roster.begin(); it != roster.end(); ++it)
	{
		CvUnit* pLoopUnit = m_pPlayer->getUnit(*it);
		if (pExtraUnits && (!pLoopUnit || !pLoopUnit->plot() || !pLoopUnit->canUseNow() ||
			IsExcludedArmyUnit(*pLoopUnit, pExtraUnits)))
			continue;
		if(pLoopUnit && pLoopUnit->canUseForTacticalAI() && pLoopUnit->IsCombatUnit() && pLoopUnit->isEmbarked() && plotDistance(*pLoopUnit->plot(),*pTarget)<=iMaxDistance )
		{
			CvTacticalUnit unit(pLoopUnit->GetID());
			unit.SetAttackStrength(pLoopUnit->GetBaseCombatStrength());
			unit.SetHealthPercent(pLoopUnit->GetCurrHitPoints(), pLoopUnit->GetMaxHitPoints());
			m_CurrentMoveUnits.push_back(unit);
		}
	}

	// Now sort them in the order we'd like them to attack
	std::stable_sort(m_CurrentMoveUnits.begin(), m_CurrentMoveUnits.end());

	return m_CurrentMoveUnits.size()>0;
}


/// Fills m_CurrentMoveUnits with all paratrooper units (available to jump) to the target (returns TRUE if 1 or more found)
bool CvTacticalAI::FindParatroopersWithinStrikingDistance(CvPlot* pTarget, bool bCheckDanger)
{
	m_CurrentMoveUnits.clear();

	// Loop through all units available to tactical AI this turn
	for(list<int>::const_iterator it = m_CurrentTurnUnits.begin(); it != m_CurrentTurnUnits.end(); it++)
	{
		CvUnit* pLoopUnit = m_pPlayer->getUnit(*it);
		if(pLoopUnit && pLoopUnit->canUseForTacticalAI() && 
			pLoopUnit->canParadropAt(pLoopUnit->plot(), pTarget->getX(), pTarget->getY()) &&
			(!bCheckDanger || pLoopUnit->GetDanger(pTarget) < pLoopUnit->GetCurrHitPoints()))
		{
			CvTacticalUnit unit(pLoopUnit->GetID());
			unit.SetAttackStrength(pLoopUnit->GetBaseCombatStrength());
			unit.SetHealthPercent(pLoopUnit->GetCurrHitPoints(), pLoopUnit->GetMaxHitPoints());
			m_CurrentMoveUnits.push_back(unit);
		}
	}

	// Now sort them in the order we'd like them to attack
	std::stable_sort(m_CurrentMoveUnits.begin(), m_CurrentMoveUnits.end());

	return m_CurrentMoveUnits.size()>0;
}

// True if the unit can only reach a distant target by following revealed land.
static bool NeedsLandPath(const CvUnit* pUnit, int iFlags)
{
	if (pUnit->getDomainType() != DOMAIN_LAND)
		return false;
	if (pUnit->canMoveAllTerrain() || pUnit->IsEmbarkDeepWater() || pUnit->isConvertUnit() || pUnit->isCargo() || pUnit->getUnitInfo().IsCanChangePort())
		return false;
	if (pUnit->isHuman(ISHUMAN_AI_UNITS) || pUnit->AI_getUnitAIType() == UNITAI_EXPLORE)
		return false;
	if (iFlags & CvUnit::MOVEFLAG_PRETEND_ALL_REVEALED)
		return false;
	if (!(iFlags & CvUnit::MOVEFLAG_NO_EMBARK) && pUnit->CanEverEmbark())
		return false;
	if (!pUnit->plot()->isRevealed(pUnit->getTeam()) || pUnit->plot()->needsEmbarkation(NULL))
		return false;
	return true;
}

// Transfers can cross disconnected areas, including transfers allowed by Lua.
static bool CanTransferBetweenAreas(TeamTypes eTeam)
{
	if (MOD_EVENTS_AIRLIFT || MOD_EVENTS_SEALIFT || MOD_EVENTS_CITY_AIRLIFT || MOD_EVENTS_CITY_SEALIFT)
		return true;
	for (int iI = 0; iI < GC.getNumImprovementInfos(); iI++)
	{
		CvImprovementEntry* pkEntry = GC.getImprovementInfo((ImprovementTypes)iI);
		if (pkEntry && pkEntry->IsAllowsAirliftFrom())
			return true;
	}
	for (int iP = 0; iP < MAX_PLAYERS; iP++)
	{
		CvPlayer& kLoopPlayer = GET_PLAYER((PlayerTypes)iP);
		if (!kLoopPlayer.isAlive() || kLoopPlayer.getTeam() != eTeam)
			continue;
		int iLoop = 0;
		for (CvCity* pCity = kLoopPlayer.firstCity(&iLoop); pCity != NULL; pCity = kLoopPlayer.nextCity(&iLoop))
			if (pCity->CanAirlift() || pCity->CanSealift())
				return true;
	}
	return false;
}

// Grow one reverse search as far as each candidate needs. Only a disconnected
// candidate requires visiting the entire reachable area. Seed the ring for approximate paths.
static bool HasHarassApproach(const CvPlot* target, TeamTypes team, int start, vector<char>& seen, vector<int>& queue, size_t& next)
{
	CvMap& world = GC.getMap();
	if (seen.empty())
	{
		seen.assign(world.numPlots(), 0);
		seen[target->GetPlotIndex()] = 1;
		queue.push_back(target->GetPlotIndex());
	}
	while (!seen[start] && next < queue.size())
	{
		const bool seedRing = next == 0;
		CvPlot** neighbors = world.getNeighborsUnchecked(queue[next++]);
		for (int dir = 0; dir < NUM_DIRECTION_TYPES; ++dir)
		{
			CvPlot* plot = neighbors[dir];
			if (!plot || seen[plot->GetPlotIndex()])
				continue;
			if (!seedRing && (!plot->isRevealed(team) || plot->needsEmbarkation(NULL)))
				continue;
			seen[plot->GetPlotIndex()] = 1;
			queue.push_back(plot->GetPlotIndex());
		}
	}
	return seen[start] != 0;
}

// Candidate for a harassment move. Its cost is measured in turns; lower is better.
struct SHarassCandidate
{
	int iUnitID;
	int iPlunderBonus;
	double fDangerCost;
	double fCost;
	int iRealTurns;
};

// Orders candidates by cost, then by ID for a stable result.
struct SHarassCostOrder
{
	bool operator()(const SHarassCandidate& a, const SHarassCandidate& b) const
	{
		if (a.fCost != b.fCost)
			return a.fCost < b.fCost;
		return a.iUnitID < b.iUnitID;
	}
};

//find units for pillaging, plundering, blockading, etc
bool CvTacticalAI::FindUnitsForHarassing(CvPlot* pTarget, int iNumTurnsAway, int iMinHitpoints, int iMaxHitpoints, DomainTypes eDomain, bool bMustHaveMovesLeft, bool bAllowEmbarkation, int iMaxNumUnits, bool bPlunderTradeRoute, const set<int>* pAllowedUnitIDs)
{
	// Cheap checks come first. Candidates are then sorted by an estimated cost that needs no pathfinding,
	// pathed in that order until twice the requested count can arrive in time, and kept by their real cost.
	// Cost = turns + 0.5 * min(1, danger / hit points) - plunder bonus. The estimate counts turns as steps at full
	// speed plus the part of this turn the unit has already spent.
	m_CurrentMoveUnits.clear();
	//need to convert turns to max path length here, zero turns away is also valid!
	SPathFinderUserData data(m_pPlayer->GetID(), PT_ARMY_MIXED, NO_PLAYER, (iNumTurnsAway+1)*(eDomain==DOMAIN_LAND ? 3 : 5));
	ReachablePlots relevantPlots = GC.GetStepFinder().GetPlotsInReach(pTarget, data);

	vector<SHarassCandidate> candidates;
	for (ReachablePlots::const_iterator it = relevantPlots.begin(); it != relevantPlots.end(); ++it)
	{
		CvPlot* pPlot = GC.getMap().plotByIndexUnchecked(it->iPlotIndex);
		CvUnit* pLoopUnit = pPlot->getBestDefender(m_pPlayer->GetID());
		if (!pLoopUnit)
			continue;

		if (pAllowedUnitIDs != NULL && pAllowedUnitIDs->find(pLoopUnit->GetID()) == pAllowedUnitIDs->end())
			continue;

		if (pLoopUnit->isDelayedDeath() || !pLoopUnit->canMove() || pLoopUnit->TurnProcessed())
			continue;

		if (pLoopUnit->isBarbarian() && pLoopUnit->plot()->getImprovementType() == GD_INT_GET(BARBARIAN_CAMP_IMPROVEMENT))
			continue;

		if (eDomain != NO_DOMAIN && pLoopUnit->getDomainType() != eDomain)
			continue;

		// plundering a trade route on the current plot doesn't cost us anything, so we do it whenever possible and the following exclusions do not apply
		int iHitPoints = pLoopUnit->GetCurrHitPoints();
		int iDanger;
		if (!bPlunderTradeRoute || pLoopUnit->plot() != pTarget)
		{
			if (!pLoopUnit->canUseForTacticalAI())
				continue;

			//these units are too fragile for the moves we have in mind
			if (pLoopUnit->AI_getUnitAIType() == UNITAI_CITY_BOMBARD || pLoopUnit->AI_getUnitAIType() == UNITAI_CARRIER_SEA)
				continue;

			if (pLoopUnit->IsCoveringFriendlyCivilian())
				continue;

			if (iMinHitpoints > 0 && iHitPoints < iMinHitpoints)
				continue;

			if (iMaxHitpoints > 0 && iHitPoints > iMaxHitpoints)
				continue;

			iDanger = pLoopUnit->GetDanger(pTarget);
			if (iDanger > iHitPoints)
				continue;

			//don't use garrisons if there is an enemy around. the garrison may still attack when we do garrison moves!
			if (pLoopUnit->IsGarrisoned() && pLoopUnit->GetGarrisonedCity()->NeedsGarrison() && pLoopUnit->getDomainType() != DOMAIN_SEA)
				continue;
		}
		else
			iDanger = pLoopUnit->GetDanger(pTarget);

		int iPlunderBonus = 0;
		if (bPlunderTradeRoute)
		{
			if (pLoopUnit->isHighSeaRaiderUnit())
			{
				iPlunderBonus += 500;
			}
			for (int iI = 0; iI < NUM_YIELD_TYPES; iI++)
			{
				iPlunderBonus += pLoopUnit->getYieldFromTRPlunder((YieldTypes)iI);
			}
		}

		int iMaxMoves = max(1, pLoopUnit->maxMoves());
		SHarassCandidate candidate;
		candidate.iUnitID = pLoopUnit->GetID();
		candidate.iPlunderBonus = iPlunderBonus;
		candidate.fDangerCost = 0.5 * min(1.0, double(iDanger) / max(1, iHitPoints));
		candidate.fCost = double(it->iPathLength * GD_INT_GET(MOVE_DENOMINATOR) + iMaxMoves - pLoopUnit->getMoves()) / iMaxMoves
			+ candidate.fDangerCost - iPlunderBonus;
		candidate.iRealTurns = MAX_INT;
		candidates.push_back(candidate);
	}

	// The estimate decides which units are worth a real path search.
	std::sort(candidates.begin(), candidates.end(), SHarassCostOrder());

	// Build at most one reachability mask for this target.
	vector<char> reachable;
	vector<int> frontier;
	size_t next = 0;
	bool checkLand = true;
	vector<SHarassCandidate> accepted;
	bool bEnemyAtTarget = pTarget->isEnemyUnit(m_pPlayer->GetID(), true, true);
	for (size_t i = 0; i < candidates.size() && (int)accepted.size() < 2 * iMaxNumUnits; i++)
	{
		CvUnit* pLoopUnit = m_pPlayer->getUnit(candidates[i].iUnitID);
		if (!pLoopUnit)
			continue;

		//this should be a low-risk thing so don't get our units killed
		int iFlags = CvUnit::MOVEFLAG_AI_ABORT_IN_DANGER;
		if (bAllowEmbarkation)
			iFlags |= CvUnit::MOVEFLAG_NO_EMBARK;
		if (bEnemyAtTarget && !pLoopUnit->IsCanAttackWithMove())
			iFlags |= CvUnit::MOVEFLAG_APPROX_TARGET_RING1 | CvUnit::MOVEFLAG_APPROX_TARGET_NATIVE_DOMAIN;
		if (bMustHaveMovesLeft)
			iFlags |= CvUnit::MOVEFLAG_TURN_END_IS_NEXT_TURN;

		if (checkLand && NeedsLandPath(pLoopUnit, iFlags) &&
			pLoopUnit->GetTurnsToReachTargetEstimate(pTarget, iFlags, iNumTurnsAway) < 0)
		{
			if (reachable.empty())
				checkLand = !CanTransferBetweenAreas(m_pPlayer->getTeam());
			if (checkLand && !HasHarassApproach(pTarget, m_pPlayer->getTeam(), pLoopUnit->plot()->GetPlotIndex(), reachable, frontier, next))
			{
#if defined(VPDEBUG)
				ASSERT(pLoopUnit->TurnsToReachTarget(pTarget, iFlags, iNumTurnsAway) > iNumTurnsAway,
					"Skipped a reachable harassment target");
#endif
				continue;
			}
		}

		int iTurnsCalculated = pLoopUnit->TurnsToReachTarget(pTarget, iFlags, iNumTurnsAway);
		if (iTurnsCalculated <= iNumTurnsAway)
		{
			candidates[i].iRealTurns = iTurnsCalculated;
			candidates[i].fCost = iTurnsCalculated + candidates[i].fDangerCost - candidates[i].iPlunderBonus;
			accepted.push_back(candidates[i]);
		}
	}

	// Keep the best of the units that can really get there in time.
	std::sort(accepted.begin(), accepted.end(), SHarassCostOrder());
	for (size_t i = 0; i < accepted.size() && i < (size_t)iMaxNumUnits; i++)
	{
		CvTacticalUnit unit(accepted[i].iUnitID);
		unit.SetAttackStrength(1 + iNumTurnsAway - accepted[i].iRealTurns + accepted[i].iPlunderBonus);
		unit.SetHealthPercent(1, 1);
		unit.SetMovesToTarget(accepted[i].iRealTurns);
		m_CurrentMoveUnits.push_back(unit);
	}

	return m_CurrentMoveUnits.size()>0;
}

// search radius for units depending on map size and game turn
int CvTacticalAI::GetRecruitRange() const
{
	int iResult = m_iRecruitRange;
	//add some for duration
	iResult += (4*GC.getGame().getGameTurn()) / max(400, GC.getGame().getMaxTurns());
	//add some for map size
	if (GC.getMap().getWorldSize() == WORLDSIZE_LARGE)
		iResult += 1;
	if (GC.getMap().getWorldSize() == WORLDSIZE_HUGE)
		iResult += 2;

	return iResult;
}

/// Estimates the damage we can apply to a target
// piGarrisonDamage sums the garrison damage of the counted attacks in its own total, which unlike
// iTotalGarrisonDamage is kept when a garrison dies.
int CvTacticalAI::ComputeTotalExpectedDamage(const CvTacticalTarget& kTarget, int* piGarrisonDamage)
{
	CvPlot* pTargetPlot = GC.getMap().plot(kTarget.GetTargetX(), kTarget.GetTargetY());

	if (piGarrisonDamage)
		*piGarrisonDamage = 0;
	int rtnValue = 0;
	int iMeleeCount = 0;
	int iTotalGarrisonDamage = 0;

	CvUnit* pCurrentGarrison = kTarget.GetTargetType() == AI_TACTICAL_TARGET_ENEMY_CITY ? pTargetPlot->getPlotCity()->GetGarrisonedUnit() : NULL;
	// A garrison that just died stays listed until cleanup
	if (pCurrentGarrison && (pCurrentGarrison->isDelayedDeath() || pCurrentGarrison->IsDead()))
		pCurrentGarrison = NULL;
	int iCurrentGarrisonHealth = pCurrentGarrison ? pCurrentGarrison->GetCurrHitPoints() : 0;
	PlayerTypes eOwner = pTargetPlot->getOwner();

	// Loop through all units who can reach the target
	for(unsigned int iI = 0; iI < m_CurrentMoveUnits.size(); iI++)
	{
		CvUnit* pAttacker = m_pPlayer->getUnit(m_CurrentMoveUnits[iI].GetID());

		// An aircraft close to the target is recruited even if it may not strike it, such as a submarine under ice. It may strike something
		// else nearby, but adds no damage here
		if (pAttacker->getDomainType() == DOMAIN_AIR && !TacticalAIHelpers::CanAircraftStrikeThisTurn(pAttacker, pTargetPlot))
			continue;

		// Is target a unit?
		switch(kTarget.GetTargetType())
		{
		case AI_TACTICAL_TARGET_ENEMY_COMBAT_UNIT:
		{
			CvUnit* pDefender = pTargetPlot->getVisibleEnemyDefender(m_pPlayer->GetID());
			if (pDefender)
			{
				int iSelfDamage = 0;
				//attacker plot will likely change but this is just an estimation anyway
				int iDamage = TacticalAIHelpers::GetSimulatedDamageFromAttackOnUnit(pDefender, pAttacker, pTargetPlot, pAttacker->plot(), iSelfDamage, true);
				if (iDamage > iSelfDamage/5 && pAttacker->GetCurrHitPoints() > iSelfDamage/2) //exclude only the most extreme suicides, we will sort out the details during combat sim
				{
					m_CurrentMoveUnits[iI].SetExpectedTargetDamage(iDamage);
					m_CurrentMoveUnits[iI].SetExpectedSelfDamage(iSelfDamage);

					//if we have a lot of melee units, don't assume they all can be executed at once
					if (!pAttacker->IsCanAttackRanged() && !pAttacker->canMoveAfterAttacking())
					{
						if (iMeleeCount<3)
							rtnValue += iDamage;
						iMeleeCount++;
					}
					else
						rtnValue += iDamage;
				}
			}
		}
		break;

		case AI_TACTICAL_TARGET_ENEMY_CITY:
		{
			CvCity* pCity = pTargetPlot->getPlotCity();
			if(pCity != NULL)
			{
				int iSelfDamage = 0;
				int iGarrisonDamage = 0;
				bool bNeedsRecalculation = pCurrentGarrison != pCity->GetGarrisonedUnit();
				//attacker plot will likely change but this is just an estimation anyway
				int iDamage = TacticalAIHelpers::GetSimulatedDamageFromAttackOnCity(pCity, pAttacker, pAttacker->plot(), iSelfDamage, iGarrisonDamage, true, 0, rtnValue, iTotalGarrisonDamage, false, true, pCurrentGarrison);
				iTotalGarrisonDamage += iGarrisonDamage;

				if (pCurrentGarrison)
				{
					iCurrentGarrisonHealth -= iGarrisonDamage;
					if (iCurrentGarrisonHealth <= 0)
					{
						pCurrentGarrison = pTargetPlot->getBestDefender(eOwner, m_pPlayer->GetID(), NULL, true, true, false, false, pCurrentGarrison);
						iCurrentGarrisonHealth = pCurrentGarrison ? pCurrentGarrison->GetCurrHitPoints() : 0;
						iTotalGarrisonDamage = 0;
					}
				}
				if (iDamage + iGarrisonDamage > iSelfDamage || ((iDamage + iGarrisonDamage) * 2 > iSelfDamage && pAttacker->GetCurrHitPoints() - iSelfDamage > pAttacker->GetMaxHitPoints() / 2)) //exclude suicidal melee attacks
				{
					// Count the garrison damage before the recalculation below overwrites it
					if (piGarrisonDamage)
						*piGarrisonDamage += iGarrisonDamage;

					// If we did the previous calculation with the wrong garrisoned unit, we need to recompute the value assuming a garrison is present to ensure fair sorting
					// TODO we should probably sort m_CurrentMoveUnits so the ranged units and strongest units are processed first, weak units can then be used to finish off the city or attack when the garrison is dead
					int iNormalizedDamage = bNeedsRecalculation ? TacticalAIHelpers::GetSimulatedDamageFromAttackOnCity(pCity, pAttacker, pAttacker->plot(), iSelfDamage, iGarrisonDamage, true) : iDamage;

					m_CurrentMoveUnits[iI].SetExpectedTargetDamage(iNormalizedDamage);
					m_CurrentMoveUnits[iI].SetExpectedSelfDamage(iSelfDamage);
					rtnValue += iDamage;
				}
			}
		}
		break;
		default:
		UNREACHABLE(); // Other target types cannot be damaged.
		}
	}

	//sort by expected damage to target!
	std::stable_sort(m_CurrentMoveUnits.begin(), m_CurrentMoveUnits.end(), TacticalAIHelpers::SortByExpectedTargetDamageDescending);

	return rtnValue;
}


bool CvTacticalAI::IsExpectedToDamageWithRangedAttack(CvUnit* pAttacker, CvPlot* pTargetPlot, int iMinDamage, const CvPlot* pSourcePlot)
{
	int iExpectedDamage = 0;

	int iGarrisonDamage = 0;
	if(pTargetPlot->isCity())
	{
		CvCity* pCity = pTargetPlot->getPlotCity();
		int iGarrisonMaxHP = 0;
		if (pCity->HasGarrison() && !pCity->GetGarrisonedUnit()->isDelayedDeath())
		{
			iGarrisonMaxHP = pCity->GetGarrisonedUnit()->GetMaxHitPoints();
		}
		iExpectedDamage = pAttacker->GetRangeCombatDamage(NULL, pCity, iGarrisonMaxHP, iGarrisonDamage, /*bIncludeRand*/ false, 0, 0, NULL, pSourcePlot, true, true,
			NULL, iGarrisonMaxHP == 0);
	}
	else
	{
		CvUnit* pDefender = pTargetPlot->getBestDefender(NO_PLAYER, m_pPlayer->GetID());
		if(pDefender)
		{
			iExpectedDamage = pAttacker->GetRangeCombatDamage(pDefender, NULL, 0, iGarrisonDamage, false, 0, 0, NULL, pSourcePlot, true, true);
		}
	}

	return iExpectedDamage >= iMinDamage;
}

/// Move up close to our target avoiding our own units if possible
bool CvTacticalAI::MoveToEmptySpaceNearTarget(CvUnit* pUnit, CvPlot* pTarget, DomainTypes eDomain, int iMaxTurns, bool bMustBeSafePath)
{
	if (!pUnit || !pTarget || pUnit->atPlot(*pTarget))
		return false;

	int iFlags = 0;
	//can we move there directly? if not try to move to an adjacent plot
	if (!pUnit->canMoveInto(*pTarget, CvUnit::MOVEFLAG_DESTINATION))
		iFlags |= CvUnit::MOVEFLAG_APPROX_TARGET_RING1;
	if (eDomain==pTarget->getDomain())
		iFlags |= CvUnit::MOVEFLAG_APPROX_TARGET_NATIVE_DOMAIN;
	if (bMustBeSafePath)
		iFlags |= CvUnit::MOVEFLAG_AI_ABORT_IN_DANGER;

	int iTurns = pUnit->TurnsToReachTarget(pTarget,iFlags,iMaxTurns);

	//if not possible, try again with more leeway
	if (iTurns==INT_MAX)
	{
		if (iFlags & CvUnit::MOVEFLAG_APPROX_TARGET_RING1)
		{
			iFlags &= ~CvUnit::MOVEFLAG_APPROX_TARGET_RING1;
			iFlags |= CvUnit::MOVEFLAG_APPROX_TARGET_RING2;
		}
		else
			iFlags |= CvUnit::MOVEFLAG_APPROX_TARGET_RING1;

		iTurns = pUnit->TurnsToReachTarget(pTarget,iFlags,iMaxTurns);
	}

	if (iTurns <= iMaxTurns)
	{
		//for inspection in GUI
		pUnit->SetMissionAI(MISSIONAI_TACTMOVE,pTarget,NULL);

		//may not actually move if there is no safe path
		pUnit->PushMission(CvTypes::getMISSION_MOVE_TO(), pTarget->getX(), pTarget->getY(), iFlags);

		//don't call finish moves, otherwise we won't heal!
		return true;
	}

	return false;
}

/// Find a multi-turn target for a land barbarian to wander towards
CvPlot* CvTacticalAI::FindBestBarbarianLandTarget(CvUnit* pUnit)
{
	CvPlot* pBestMovePlot = NULL;
	int iMaxTurns = m_iLandBarbarianRange;
	
	// combat units look at all offensive targets within x turns
	if (pUnit->IsCanDefend())
	{
		pBestMovePlot = FindNearbyTarget(pUnit, iMaxTurns, true);

		// alternatively explore
		if (pBestMovePlot == NULL)
			pBestMovePlot = FindBarbarianExploreTarget(pUnit);
	}

	// by default go back to camp or so
	if (pBestMovePlot == NULL)
	{
		if (!pUnit->IsCanDefend())
			iMaxTurns = 23;

		pBestMovePlot = FindNearbyTarget(pUnit, iMaxTurns, false);
	}

	return pBestMovePlot;
}

/// Find a multi-turn target for a sea barbarian to wander towards
CvPlot* CvTacticalAI::FindBestBarbarianSeaTarget(CvUnit* pUnit)
{
	CvPlot* pBestMovePlot = NULL;
	int iBestValue = MAX_INT;

	SPathFinderUserData data(pUnit, 0, m_iSeaBarbarianRange);
	ReachablePlots movePlots = GC.GetPathFinder().GetPlotsInReach(pUnit->plot(), data);

	// Loop through all unit targets to find the closest
	for (CvTacticalTarget* pTarget = GetFirstZoneTarget(AI_TACTICAL_TARGET_ENEMY_COMBAT_UNIT); pTarget != NULL; pTarget = GetNextZoneTarget())
	{
		CvPlot* pPlot = GC.getMap().plot(pTarget->GetTargetX(), pTarget->GetTargetY());

		ReachablePlots::const_iterator itPlot = movePlots.find(pPlot->GetPlotIndex());
		if (itPlot != movePlots.end() && itPlot->iPathLength < iBestValue)
		{
			iBestValue = itPlot->iPathLength;
			pBestMovePlot = pPlot;
		}
	}

	// No units to pick on, so sail to a tile adjacent to the second closest barbarian camp
	if(pBestMovePlot == NULL)
	{
		CvPlot* pNearestCamp = NULL;
		int iBestCampDistance = MAX_INT;

		// Start by finding the very nearest camp
		for (CvTacticalTarget* pTarget = GetFirstZoneTarget(AI_TACTICAL_TARGET_BARBARIAN_CAMP); pTarget!=NULL; pTarget = GetNextZoneTarget())
		{
			CvPlot* pCamp = GC.getMap().plot(pTarget->GetTargetX(), pTarget->GetTargetY());
			if (pCamp->isAdjacentToShallowWater())
			{
				int iDistance = plotDistance(pUnit->getX(), pUnit->getY(), pTarget->GetTargetX(), pTarget->GetTargetY());
				if (iDistance < iBestCampDistance)
				{
					pNearestCamp = GC.getMap().plot(pTarget->GetTargetX(), pTarget->GetTargetY());
					iBestCampDistance = iDistance;
				}
			}
		}

		// Try to sail to the second closest camp - this should result in patrolling behavior
		for (CvTacticalTarget* pTarget = GetFirstZoneTarget(AI_TACTICAL_TARGET_BARBARIAN_CAMP); pTarget!=NULL; pTarget = GetNextZoneTarget())
		{
			CvPlot* pCamp = GC.getMap().plot(pTarget->GetTargetX(), pTarget->GetTargetY());
			if(pCamp != pNearestCamp && pCamp->isAdjacentToShallowWater())
			{
				for (ReachablePlots::const_iterator it = movePlots.begin(); it != movePlots.end(); ++it)
				{
					CvPlot* pTestPlot = GC.getMap().plotByIndexUnchecked(it->iPlotIndex);
					if (pTestPlot->isAdjacent(pCamp))
					{
						int iValue = it->iPathLength;
						if (iValue < iBestValue)
						{
							iBestValue = iValue;
							pBestMovePlot = pTestPlot;
						}
					}
				}
			}
		}
	}

	// No obvious target ... next try
	if (pBestMovePlot == NULL)
		pBestMovePlot = FindBarbarianExploreTarget(pUnit);

	return pBestMovePlot;
}

/// Scan nearby tiles for the best choice, borrowing code from the explore AI
CvPlot* CvTacticalAI::FindBarbarianExploreTarget(CvUnit* pUnit)
{
	CvPlot* pBestMovePlot = 0;
	int iBestValue = 0;

	ReachablePlots reachablePlots = pUnit->GetAllPlotsInReachThisTurn(true, true, false);
	for (ReachablePlots::const_iterator it = reachablePlots.begin(); it != reachablePlots.end(); ++it)
	{
		CvPlot* pConsiderPlot = GC.getMap().plotByIndexUnchecked(it->iPlotIndex);

		if (pUnit->atPlot(*pConsiderPlot))
			continue;

		//ignore cities
		if (!pConsiderPlot->isRevealed(pUnit->getTeam()) || pConsiderPlot->isCity())
			continue;

		//even barbarians consider danger sometimes
		if (pUnit->GetDanger(pConsiderPlot) > pUnit->GetCurrHitPoints())
			continue;

		int iValue = 0;
		for (int i = 0; i < RING1_PLOTS; i++)
		{
			CvPlot* pNeighbor = iterateRingPlots(pConsiderPlot, i);
			if (!pNeighbor)
				continue;

			if (!pNeighbor->isRevealed(pUnit->getTeam()))
				iValue += 3;
			else if (!pNeighbor->isVisible(pUnit->getTeam()) && pNeighbor->isOwned())
				iValue += 2;
		}

		// disembark if possible
		if (pUnit->isEmbarked() && pUnit->isNativeDomain(pConsiderPlot))
			iValue += 100;

		if (iValue > iBestValue)
		{
			pBestMovePlot = pConsiderPlot;
			iBestValue = iValue;
		}
	}

	return pBestMovePlot;
}

/// Do we want to move this air unit to a new base?
bool CvTacticalAI::ShouldRebase(CvUnit* pUnit) const
{
	if (!pUnit || pUnit->getDomainType()!=DOMAIN_AIR)
		return false;

	CvPlot* pUnitPlot = pUnit->plot();
	if (!pUnitPlot)
		return false;

	// Is this unit in a base in danger?
	if (pUnitPlot->isCity())
	{
		if (pUnitPlot->getPlotCity()->isInDangerOfFalling(true))
			return true;

		if (pUnit->shouldHeal(true) && m_pPlayer->GetPlotDanger(pUnitPlot->getPlotCity())>0)
			return true;
	}
	else
	{
		CvUnit *pCarrier = pUnit->getTransportUnit();
		if (pCarrier && pCarrier->isProjectedToDieNextTurn())
			return true;

		if (pUnit->shouldHeal(true) && pCarrier && pCarrier->GetDanger(pUnitPlot)>0)
			return true;
	}

	bool bIsNeeded = false;
	if (!m_pPlayer->GetPlayersAtWarWith().empty())
	{
		switch (pUnit->getUnitInfo().GetDefaultUnitAIType())
		{
		case UNITAI_DEFENSE_AIR:
			// Is this a fighter that doesn't have any useful missions nearby
			{
				int iNumNearbyEnemyAirUnits = m_pPlayer->GetMilitaryAI()->GetNumEnemyAirUnitsInRange(pUnitPlot, pUnit->GetRange(), true /*bCountFighters*/, true /*bCountBombers*/);
				if (iNumNearbyEnemyAirUnits > 0  || m_pPlayer->GetMilitaryAI()->GetBestAirSweepTarget(pUnit))
				{
					bIsNeeded = true;
				}
			}
			break;
		case UNITAI_ATTACK_AIR:
		case UNITAI_ICBM:
		case UNITAI_MISSILE_AIR:
			//Is this a bomber or a missile that lacks useful target?
			{
				//check for targets in tactical map
				for(unsigned int iI = 0; iI < m_AllTargets.size(); iI++)
				{
					// If it's a nuke, we only want city targets
					if (pUnit->canNuke())
					{
						if (m_AllTargets[iI].GetTargetType() != AI_TACTICAL_TARGET_ENEMY_CITY)
							continue;
						//if the city is already weak, no point in nuking it
						CvPlot* pTargetPlot = GC.getMap().plot(m_AllTargets[iI].GetTargetX(), m_AllTargets[iI].GetTargetY());
						if (pTargetPlot->getPlotCity()->isInDangerOfFalling())
							continue;
					}

					// Is the target of an appropriate type?
					if(m_AllTargets[iI].GetTargetType() == AI_TACTICAL_TARGET_ENEMY_COMBAT_UNIT)
					{
						// Is this target near enough?
						if(plotDistance(pUnit->getX(), pUnit->getY(), m_AllTargets[iI].GetTargetX(), m_AllTargets[iI].GetTargetY()) <= pUnit->GetRange())
						{
							bIsNeeded = true;
							break;
						}
					}
				}
			}
			break;
		default:
			UNREACHABLE(); // Unit type cannot rebase.
		}

	}

	return !bIsNeeded;
}

// Find a faraway target for a unit to wander towards
// Can be either a specific type or any offensive type
// Returns the closest matching target that is reachable for the unit
CvPlot* CvTacticalAI::FindNearbyTarget(CvUnit* pUnit, int iMaxTurns, bool bOffensive)
{
	if (pUnit == NULL)
		return NULL;

	vector<OptionWithScore<CvPlot*>> candidates;

	// Loop through all appropriate targets to find the closest
	for(unsigned int iI = 0; iI < m_AllTargets.size(); iI++)
	{
		CvTacticalTarget target = m_AllTargets[iI];

		// Is the target of an appropriate type?
		bool bTypeMatch = false;
		if(bOffensive)
		{
			if (target.GetTargetType() == AI_TACTICAL_TARGET_ENEMY_COMBAT_UNIT ||
				target.GetTargetType() == AI_TACTICAL_TARGET_ENEMY_CITY)
			{
				bTypeMatch = !TacticalAIHelpers::IsSuicideMeleeAttack(pUnit, GC.getMap().plotUnchecked(target.GetTargetX(), target.GetTargetY()));
			}

			if (target.GetTargetType() == AI_TACTICAL_TARGET_IMPROVEMENT ||
				target.GetTargetType() == AI_TACTICAL_TARGET_IMPROVEMENT_RESOURCE ||
				(target.GetTargetType() == AI_TACTICAL_TARGET_TRADE_UNIT_LAND && pUnit->getDomainType()==DOMAIN_LAND) ||
				(target.GetTargetType() == AI_TACTICAL_TARGET_TRADE_UNIT_SEA && pUnit->getDomainType()==DOMAIN_SEA) ||
 				target.GetTargetType() == AI_TACTICAL_TARGET_HIGH_PRIORITY_CIVILIAN ||
				target.GetTargetType() == AI_TACTICAL_TARGET_LOW_PRIORITY_CIVILIAN )
			{
				bTypeMatch = true;
			}
		}
		else //defensive targets
		{
			if (target.GetTargetType() == AI_TACTICAL_TARGET_FRIENDLY_CITY ||
				(pUnit->isBarbarian() && target.GetTargetType() == AI_TACTICAL_TARGET_BARBARIAN_CAMP))
			{
				bTypeMatch = true;
			}
		}

		// Is this unit near enough?
		if (bTypeMatch)
		{
			CvPlot* pPlot = GC.getMap().plot(target.GetTargetX(), target.GetTargetY());
			if (!pPlot)
				continue;

			if (plotDistance(target.GetTargetX(), target.GetTargetY(),pUnit->getX(),pUnit->getY()) > iMaxTurns*3)
				continue;

			//can't do anything if we would need to embark
			if (pPlot->needsEmbarkation(pUnit))
				continue;

			//Ranged naval unit? Let's get a water plot (naval melee can enter cities, don't care for others)
			if (!pPlot->isWater() && pUnit->IsCanAttackRanged() && pUnit->getDomainType() == DOMAIN_SEA)
			{
				pPlot = MilitaryAIHelpers::GetCoastalWaterNearPlot(pPlot);
				if (!pPlot)
					continue;
			}
	
			//shortcut, may happen often (do this after the domain checks so don't accidentally get stuck in the wrong domain)
			if (pUnit->plot() == pPlot)
				return pPlot;

			candidates.push_back(OptionWithScore<CvPlot*>(pPlot, plotDistance(*pPlot, *pUnit->plot())));
		}
	}

	//second round. default sort order is descending
	std::stable_sort(candidates.begin(), candidates.end());
	std::reverse(candidates.begin(), candidates.end());

	for (size_t i=0; i<candidates.size(); i++)
	{
		CvPlot* pPlot = candidates[i].option;
		if ( pUnit->TurnsToReachTarget(pPlot,CvUnit::MOVEFLAG_APPROX_TARGET_RING1|CvUnit::MOVEFLAG_IGNORE_STACKING_SELF|CvUnit::MOVEFLAG_AI_ABORT_IN_DANGER,iMaxTurns) < INT_MAX )
			return pPlot;
	}

	return NULL;
}

/// Records that a finished plan told a garrison to hold. Units that PlotGarrisonMoves did not defer are ignored.
void CvTacticalAI::MarkDeferredGarrisonHeld(int iID)
{
	std::map<int, bool>::iterator it = m_DeferredGarrisons.find(iID);
	if (it != m_DeferredGarrisons.end())
		it->second = true;
}

/// Remove a unit that we've allocated from list of units to move this turn
void CvTacticalAI::UnitProcessed(int iID)
{
	m_CurrentTurnUnits.remove(iID);

	CvUnit* pUnit = m_pPlayer->getUnit(iID);
	if (!pUnit)
		return;

	if (iID==gCurrentUnitToTrack)
	{
		CvPlayer& owner = GET_PLAYER(pUnit->getOwner());
		OutputDebugString( CvString::format("turn %03d: used %s %s %d for tactical move %s. hitpoints %d, pos (%d,%d), danger %d\n", 
			GC.getGame().getGameTurn(), owner.getCivilizationAdjective(), pUnit->getName().c_str(), gCurrentUnitToTrack,
			tacticalMoveNames[m_CurrentMoveUnits.getCurrentTacticalMove()], 
			pUnit->GetCurrHitPoints(), pUnit->getX(), pUnit->getY(), pUnit->GetDanger() ) );
	}

	pUnit->setTacticalMove(m_CurrentMoveUnits.getCurrentTacticalMove());
	pUnit->SetTurnProcessed(true);

	//try and upgrade units even if tactical AI is using them
	if (pUnit->CanUpgradeRightNow(false) && !pUnit->IsHurt())
	{
		// Don't upgrade if we will go over supply
		if (m_pPlayer->GetNumUnitsToSupply() < m_pPlayer->GetNumUnitsSupplied() || !pUnit->isNoSupply())
		{
			CvUnit* pNewUnit = pUnit->DoUpgrade();
			if (pNewUnit)
			{
				pNewUnit->SetTurnProcessed(true);
				m_UpgradedUnits[iID] = pNewUnit->GetID();
			}
		}
	}
}

// Vox Deorum: follows a unit through the upgrades UnitProcessed made this turn, since each one gives it a new ID
int CvTacticalAI::GetUpgradedUnitID(int iID) const
{
	for (std::map<int, int>::const_iterator it = m_UpgradedUnits.find(iID); it != m_UpgradedUnits.end(); it = m_UpgradedUnits.find(iID))
		iID = it->second;
	return iID;
}

/// Is this civilian target of high priority?
bool CvTacticalAI::IsHighPriorityCivilianTarget(CvTacticalTarget* pTarget)
{
	//barbarians don't care
	if (m_pPlayer->isBarbarian())
		return true;

	CvUnit* pUnit = pTarget->GetUnitPtr();
	if (pUnit && pUnit->IsCivilianUnit())
	{
		if (pUnit->IsCombatSupportUnit())
			return true;

		if (pUnit->AI_getUnitAIType() == UNITAI_SETTLE)
			return true;
	}

	return false;
}

FILogFile* CvTacticalAI::GetLogFile()
{
	return LOGFILEMGR.GetLog(GetLogFileName(m_pPlayer->getCivilizationShortDescription()), FILogFile::kDontTimeStamp | FILogFile::kDontFlushOnWrite);
}

/// Log current status of the operation
void CvTacticalAI::LogTacticalMessage(const CvString& strMsg)
{
	if(GC.getLogging() && GC.getAILogging())
	{
		CvString strOutBuf;
		CvString strBaseString;

		CvString strPlayerName(m_pPlayer->getCivilizationShortDescription());
		strPlayerName.Replace(' ', '_'); //no spaces!

		// Get the leading info for this line
		strBaseString.Format("%03d, ", GC.getGame().getElapsedGameTurns());
		strBaseString += strPlayerName + ", ";

		strOutBuf = strBaseString + strMsg;

		FILogFile* pLog = GetLogFile();
		if (pLog)
			pLog->Msg(strOutBuf);
	}
}

/// Build log filename
CvString CvTacticalAI::GetLogFileName(const CvString& playerName) const
{
	CvString strLogName;

	// Open the log file
	if(GC.getPlayerAndCityAILogSplit())
	{
		strLogName = "PlayerTacticalAILog_" + playerName + ".csv";
	}
	else
	{
		strLogName = "PlayerTacticalAILog.csv";
	}

	return strLogName;
}

// HELPER FUNCTIONS
bool TacticalAIHelpers::SortByExpectedTargetDamageDescending(const CvTacticalUnit& obj1, const CvTacticalUnit& obj2)
{
	return obj1.GetExpectedTargetDamage()*2-obj1.GetExpectedSelfDamage() > obj2.GetExpectedTargetDamage()*2-obj2.GetExpectedSelfDamage();
}

ReachablePlots TacticalAIHelpers::GetAllPlotsInReachThisTurn(const CvUnit* pUnit, const CvPlot* pStartPlot, int iFlags, int iMinMovesLeft, int iStartMoves, const PlotIndexContainer& plotsToIgnoreForZOC, bool bCreateIndex,
	const PlannedEnemyContainer* pPlannedEnemies)
{
	if (!pStartPlot)
		return ReachablePlots();

	//moved enemies need the selective rules too
	if (!plotsToIgnoreForZOC.empty() || (pPlannedEnemies && !pPlannedEnemies->empty()))
		iFlags |= CvUnit::MOVEFLAG_SELECTIVE_ZOC;

	SPathFinderUserData data(pUnit, iFlags, 1);
	data.iMinMovesLeft = iMinMovesLeft;
	if (iStartMoves>-1) //overwrite this only if we have a sane value
		data.iStartMoves = iStartMoves;
	data.plotsToIgnoreForZOC = plotsToIgnoreForZOC;
	if (pPlannedEnemies)
		data.plannedEnemies = *pPlannedEnemies;

	return GC.GetPathFinder().GetPlotsInReach(pStartPlot->getX(), pStartPlot->getY(), data, bCreateIndex);
}

vector<int> TacticalAIHelpers::GetPlotsUnderRangedAttackFrom(const CvUnit* pUnit, const CvPlot* pBasePlot, bool bOnlyWithEnemy, bool bIgnoreVisibility)
{
	vector<int> resultSet;

	if (!pUnit || !pBasePlot)
		return resultSet;

	int iRange = min(5,max(1,pUnit->GetRange()));
	for(int i=1; i<RING_PLOTS[iRange]; i++)
	{
		CvPlot* pLoopPlot = iterateRingPlots(pBasePlot,i);
		if (!pLoopPlot)
			continue;

		if (!bOnlyWithEnemy || pLoopPlot->isEnemyCity(*pUnit) || pLoopPlot->isEnemyUnit(pUnit->getOwner(),true,!bIgnoreVisibility))
			if (pUnit->canEverRangeStrikeAt(pLoopPlot->getX(), pLoopPlot->getY(), pBasePlot, bIgnoreVisibility))
				resultSet.push_back(pLoopPlot->GetPlotIndex());
	}

	return resultSet;
}

vector<int> TacticalAIHelpers::GetPlotsUnderRangedAttackFrom(const CvUnit* pUnit, ReachablePlots& basePlots, bool bOnlyWithEnemy, bool bIgnoreVisibility)
{
	vector<int> resultSet;

	if (!pUnit || !pUnit->IsCanAttackRanged() || basePlots.empty())
		return resultSet;

	// Ascending and unique, like the std::set this replaced, without one tree node per
	// attackable plot. The bitmap answers the "already attackable" test.
	vector<bool> attackable(GC.getMap().numPlots(), false);

	int iRange = min(5,max(1,pUnit->GetRange()));
	for (ReachablePlots::const_iterator base=basePlots.begin(); base!=basePlots.end(); ++base)
	{
		CvPlot* pBasePlot = GC.getMap().plotByIndexUnchecked( base->iPlotIndex );

		int iPlotMoves = base->iMovesLeft;
		if (iPlotMoves<=0)
			continue;

		//can't shoot if embarked
		if (!pUnit->isNativeDomain(pBasePlot))
			continue;

		//we have enough moves for an attack ...
		for(int i=1; i<RING_PLOTS[iRange]; i++)
		{
			CvPlot* pLoopPlot = iterateRingPlots(pBasePlot,i);

			//if the plot is already know to be attackable, don't check again
			//the reverse is not true: from another base plot the attack might work!
			if (!pLoopPlot || attackable[pLoopPlot->GetPlotIndex()])
				continue;

			if (!bOnlyWithEnemy || pLoopPlot->isEnemyCity(*pUnit) || pLoopPlot->isEnemyUnit(pUnit->getOwner(),true,!bIgnoreVisibility))
				if (pUnit->canEverRangeStrikeAt(pLoopPlot->getX(), pLoopPlot->getY(), pBasePlot, bIgnoreVisibility))
				{
					attackable[pLoopPlot->GetPlotIndex()] = true;
					resultSet.push_back(pLoopPlot->GetPlotIndex());
				}
		}
	}

	std::sort(resultSet.begin(), resultSet.end());
	return resultSet;
}

void TacticalAIHelpers::UpdatePlotDistanceToTarget(PlayerTypes ePlayer, CvPlot* pTargetPlot, int iMaxSteps)
{
	// Store only the two path lengths used by move scoring. Unvisited plots stay unreachable.
	gDistanceToTargetPlots.assign(GC.getMap().numPlots(), make_pair(INT_MAX, INT_MAX));

	SPathFinderUserData data(ePlayer, PT_LAND_UNIT_SIMPLE);
	if (!GET_PLAYER(ePlayer).CanEmbark())
		data.iFlags |= CvUnit::MOVEFLAG_NO_EMBARK;

	FillSimplePlotDistances(pTargetPlot, data, iMaxSteps, gDistanceToTargetPlots);

	data.ePath = PT_NAVAL_UNIT_SIMPLE;
	if (!GET_TEAM(GET_PLAYER(ePlayer).getTeam()).CanBuildOceanCrossingUnit())
		data.iFlags |= CvUnit::MOVEFLAG_NO_OCEAN;

	FillSimplePlotDistances(pTargetPlot, data, iMaxSteps, gDistanceToTargetPlots);
	gTargetPlot = pTargetPlot;
}

int TacticalAIHelpers::GetPlotDistanceToTarget(int iPlotIndex, DomainTypes eDomain)
{
	// With the air search, aircraft ignore terrain and the plain plot distance applies
	if (gDistanceToTargetPlots.empty() || (MOD_VOX_TACTICAL_AIR_SEARCH && eDomain == DOMAIN_AIR))
		return plotDistance(gTargetPlot->GetPlotIndex(), iPlotIndex);

	if ((size_t)iPlotIndex >= gDistanceToTargetPlots.size())
		return INT_MAX;

	if (eDomain == DOMAIN_LAND || eDomain == DOMAIN_HOVER)
		return gDistanceToTargetPlots[iPlotIndex].first;
	if (eDomain == DOMAIN_SEA)
		return gDistanceToTargetPlots[iPlotIndex].second;
	return INT_MAX;
}

bool TacticalAIHelpers::IsAttackNetPositive(CvUnit* pUnit, const CvPlot* pTargetPlot, int iSelfDamage)
{
	if (!pUnit || !pTargetPlot)
		return false;

	//target can be city or a unit
	CvCity* pTargetCity = pTargetPlot->getPlotCity();
	//no visibility check, when we call this we already know there is an enemy unit ...
	CvUnit* pTargetUnit = pTargetPlot->getBestDefender( NO_PLAYER, pUnit->getOwner(), pUnit, false, true);

	int iDamageDealt = 0;
	int iGarrisonDamage = 0;
	int iDamageReceived = 1;
	if (pTargetCity)
	{
		//+2 to make sure it's positive if city has zero hitpoints left
		iDamageDealt = GetSimulatedDamageFromAttackOnCity(pTargetCity, pUnit, pUnit->plot(), iDamageReceived, iGarrisonDamage, false, iSelfDamage) + 2;
		return (iDamageDealt + iGarrisonDamage > iDamageReceived || iDamageDealt == pTargetCity->GetMaxHitPoints()-pTargetCity->getDamage());
	}
	else if (pTargetUnit)
	{
		iDamageDealt = GetSimulatedDamageFromAttackOnUnit(pTargetUnit, pUnit, pTargetUnit->plot(), pUnit->plot(), iDamageReceived, false, iSelfDamage);
		return (iDamageDealt > iDamageReceived || iDamageDealt == pTargetUnit->GetCurrHitPoints());
	}

	return false;
}

//see if there is a possible target around the unit
bool TacticalAIHelpers::PerformOpportunityAttack(CvUnit* pUnit, bool bAllowMovement)
{
	if (!pUnit || !pUnit->IsCanAttack() || !pUnit->canMove() || pUnit->isDelayedDeath())
		return false;

	//for ranged we have a readymade method
	if (pUnit->IsCanAttackRanged())
		return TacticalAIHelpers::PerformRangedOpportunityAttack(pUnit, bAllowMovement);

	//where can we go
	CvPlot* pOrigin = pUnit->plot();
	vector<CvPlot*> testPlots;
	if (bAllowMovement)
	{
		ReachablePlots reachablePlots = pUnit->GetAllPlotsInReachThisTurn(true, true, false);
		for (ReachablePlots::const_iterator it = reachablePlots.begin(); it != reachablePlots.end(); ++it)
		{
			CvPlot *pTestPlot = GC.getMap().plotByIndexUnchecked(it->iPlotIndex);
			testPlots.push_back(pTestPlot);
		}
	}
	else
	{
		//simply check all adjacent plots. if the unit is a garrison or the attack is not a kill, it will not advance after attacking
		for (int i = RING0_PLOTS; i < RING1_PLOTS; i++)
		{
			CvPlot* pTestPlot = iterateRingPlots(pOrigin, i);
			if (pTestPlot && pUnit->canMoveInto(*pTestPlot,CvUnit::MOVEFLAG_ATTACK))
				testPlots.push_back(pTestPlot);
		}
	}

	//what can we do?
	vector<SPlotWithScore> meleeTargets;
	int iScoreThreshold = 0;
	for (size_t i = 0; i < testPlots.size(); i++)
	{
		CvPlot* pTestPlot = testPlots[i];
		if (!pTestPlot || pTestPlot->isCity())
			continue;

		//attack an enemy?
		if (pTestPlot->isEnemyUnit(pUnit->getOwner(), true, true) && !pUnit->isOutOfAttacks())
		{
			CvUnit* pEnemy = pTestPlot->getBestDefender(NO_PLAYER, pUnit->getOwner(), pUnit, true);
			ASSERT(pEnemy, "isEnemyUnit is true, but getBestDefender didn't return a unit");
			if (!pEnemy)
				continue;
			int iDamageReceived = 0;
			int iDamageDealt = TacticalAIHelpers::GetSimulatedDamageFromAttackOnUnit(pEnemy, pUnit, pTestPlot, pOrigin, iDamageReceived);

			//no suicide
			if (iDamageReceived >= pUnit->GetCurrHitPoints())
				continue;

			//there might be stacking issues so do another pathfinder check
			if (pUnit->TurnsToReachTarget(pTestPlot, CvUnit::MOVEFLAG_ATTACK | CvUnit::MOVEFLAG_NO_EMBARK, 1) > 0)
				continue;

			if (iDamageDealt >= pEnemy->GetCurrHitPoints())
			{
				if (iDamageReceived < pUnit->GetCurrHitPoints())
					iDamageDealt += 30; //bonus for a kill, but no suicide

				int iHealFromKill = pUnit->getHPHealedIfDefeatEnemy();
				if (iHealFromKill > pUnit->getDamage() + iDamageReceived)
					iHealFromKill = pUnit->getDamage() + iDamageReceived;
				iDamageReceived -= iHealFromKill;

				if (!bAllowMovement && !pUnit->plot()->isFortification(pUnit->getTeam()))
					continue;
			}

			//we have just a single attacker, avoid enemy clusters
			if (iDamageReceived * 4 >= (pUnit->GetMaxHitPoints() - (pUnit->getDamage() + iDamageReceived)) * 3 && pTestPlot->GetNumEnemyUnitsAdjacent(pUnit->getTeam(), NO_DOMAIN) > 0)
				continue;

			//if the attacker is (almost) unhurt, we can be a bit more aggressive and assume we'll heal up next turn
			int iHealRate = pUnit->ActualHealRate(pUnit->plot());
			if (pUnit->getDamage() < iHealRate / 2 && iDamageReceived < pUnit->GetMaxHitPoints() / 2)
			{
				if (iHealRate > pUnit->getDamage() + iDamageReceived)
					iHealRate = pUnit->getDamage() + iDamageReceived;
				iDamageReceived -= iHealRate;
			}

			if (iDamageReceived <= 0)
			{
				iDamageDealt += iDamageReceived + 1;
				iDamageReceived = 0;
			}

			int iScore = (1000 * iDamageDealt) / (iDamageReceived + 10);
			meleeTargets.push_back(SPlotWithScore(pTestPlot, iScore));

			//increase the threshold for each new enemy we find
			iScoreThreshold += 1000;
		}
		//maybe capture a civilian?
		else if (pTestPlot->isEnemyUnit(pUnit->getOwner(), false, true))
		{
			bool bIsSafe = pUnit->GetDanger(pTestPlot) == 0 && pUnit->GetDanger() == 0;
			bool bCanReturn = pUnit->TurnsToReachTarget(pTestPlot, CvUnit::MOVEFLAG_ATTACK, 1) == 0;
			if (bIsSafe || bCanReturn)
				meleeTargets.push_back(SPlotWithScore(pTestPlot, 10 - plotDistance(*pTestPlot, *pUnit->plot())));
		}
	}

	//nothing to do?
	if (meleeTargets.empty())
		return false;

	std::stable_sort(meleeTargets.begin(), meleeTargets.end());

	//we will never do attacks with negative scores!
	if (meleeTargets.back().score < iScoreThreshold)
		return false;

	if (GC.getLogging() && GC.getAILogging())
	{
		CvString strMsg;
		strMsg.Format("Performing melee opportunity attack on (%d:%d) with %s at (%d:%d)",
			meleeTargets.back().pPlot->getX(), meleeTargets.back().pPlot->getY(), pUnit->getName().GetCString(), pUnit->getX(), pUnit->getY());
		GET_PLAYER(pUnit->getOwner()).GetTacticalAI()->LogTacticalMessage(strMsg);
	}

	pUnit->PushMission(CvTypes::getMISSION_MOVE_TO(), meleeTargets.back().pPlot->getX(), meleeTargets.back().pPlot->getY());
	if (pUnit->canMove() && !pUnit->atPlot(*pOrigin)) //try to move back to the original plot (if we advanced)
		pUnit->PushMission(CvTypes::getMISSION_MOVE_TO(), pOrigin->getX(), pOrigin->getY());

	return true;
}

//see if we can hit anything from our current plot - with or without moving
bool TacticalAIHelpers::PerformRangedOpportunityAttack(CvUnit* pUnit, bool bAllowMovement, int bSaveMovement)
{
	if (!pUnit || !pUnit->IsCanAttackRanged() || !pUnit->canMove() || pUnit->isDelayedDeath())
		return false;

	CvPlot* pBasePlot = pUnit->plot();
	bool bIsAirUnit = pUnit->getDomainType() == DOMAIN_AIR;
	if (bIsAirUnit || (pUnit->IsGarrisoned() && pUnit->getDomainType() == DOMAIN_LAND && pUnit->plot()->getPlotCity()->NeedsGarrison()))
		bAllowMovement = false;

	// With the air search, aircraft always take the stationary branch. Only an aircraft that can move after attacking would
	// reach the one-unit search, which only looks about 4 tiles around the unit, short of air range. No stock aircraft can.
	if ((bAllowMovement || pUnit->canMoveAfterAttacking()) && !(MOD_VOX_TACTICAL_AIR_SEARCH && bIsAirUnit))
	{
		//no loop needed, there is only one unit anyway
		set<int> dummy;
		gTargetPlot = pUnit->plot();
		vector<STacticalAssignment> vAssignments;
		STacticalFlavors flavors = TacticalAIHelpers::ResolveSearchFlavors(pUnit->getOwner(), pUnit->plot(), kSearchIntentRangedOpportunity);
#if defined(MOD_IPC_CHANNEL)
		// Vox Deorum: the capture adapter runs the same single-unit search
		// with its exact caller flags and movement restrictions.
		if (MOD_IPC_CHANNEL && gVoxRlCaptureEnabled)
		{
			vAssignments = VoxRlCapture::GetInstance().SearchAssignments(VOX_RL_CALLER_OPPORTUNITY, kSearchIntentRangedOpportunity,
				pUnit->getOwner(), vector<CvUnit*>(1, pUnit), pUnit->plot(), static_cast<int>(AL_LOW),
				dummy, false, !bAllowMovement, bSaveMovement, flavors);
		}
		else
#endif
		{
			vAssignments = TacticalAIHelpers::FindBestUnitAssignments(vector<CvUnit*>(1, pUnit), pUnit->plot(), AL_LOW, dummy, false, !bAllowMovement, bSaveMovement, flavors);
		}
		if (vAssignments.empty())
			return false;

		if (GC.getLogging() && GC.getAILogging())
		{
			CvString strMsg;
			strMsg.Format("Performing ranged opportunity attack with %s at (%d:%d)", pUnit->getName().GetCString(), pUnit->getX(), pUnit->getY());
			GET_PLAYER(pUnit->getOwner()).GetTacticalAI()->LogTacticalMessage(strMsg);
		}

		return TacticalAIHelpers::ExecuteUnitAssignments(pUnit->getOwner(), vAssignments);
	}
	else
	{
		int iMaxDamage = 0;
		CvPlot* pBestTarget = NULL;

		int iRange = max(1,min(5,pUnit->GetRange()));
		for (int i=RING0_PLOTS; i<RING_PLOTS[iRange]; i++)
		{
			CvPlot* pLoopPlot = iterateRingPlots(pBasePlot, i);
			if (!pLoopPlot || pLoopPlot->isCity())
				continue;

			if (!pUnit->canRangeStrikeAt(pLoopPlot->getX(), pLoopPlot->getY()))
				continue;

			//don't blindly attack the first one we find, check how much damage we can do
			CvUnit* pOtherUnit = pLoopPlot->getBestDefender(NO_PLAYER, pUnit->getOwner(), pUnit, true /*testWar*/);
			if (pOtherUnit && !pOtherUnit->isDelayedDeath())
			{
				int  iUnusedReferenceVariable = 0;
				int iDamage = bIsAirUnit ? pUnit->GetAirCombatDamage(pOtherUnit, NULL, 0, iUnusedReferenceVariable, false) :
											pUnit->GetRangeCombatDamage(pOtherUnit, NULL, 0, iUnusedReferenceVariable, false) +  pUnit->GetRangeCombatSplashDamage(pOtherUnit->plot()) + (pUnit->hasMoved() ? 0 : pUnit->GetTileDamageIfNotMoved());

				//kill bonus
				if (iDamage >= pOtherUnit->GetCurrHitPoints())
					iDamage += 30;

				if (iDamage > iMaxDamage)
				{
					pBestTarget = pLoopPlot;
					iMaxDamage = iDamage;
				}
			}
		}

		if (!pBestTarget)
			return false;

		if (GC.getLogging() && GC.getAILogging())
		{
			CvString strMsg;
			strMsg.Format("Performing stationary ranged opportunity attack with %s at (%d:%d) on (%d:%d)",
				pUnit->getName().GetCString(), pUnit->getX(), pUnit->getY(), pBestTarget->getX(), pBestTarget->getY());
			GET_PLAYER(pUnit->getOwner()).GetTacticalAI()->LogTacticalMessage(strMsg);
		}

		pUnit->PushMission(bIsAirUnit ? CvTypes::getMISSION_MOVE_TO() : CvTypes::getMISSION_RANGE_ATTACK(), pBestTarget->getX(), pBestTarget->getY());
		return true;
	}
}

//how many hit points will the unit have when the enemy strikes, if it ends its turn in the given plot?
//units heal at the end of their own turn. if they move they lose the normal healing and keep only flat bonuses (e.g. March)
int TacticalAIHelpers::GetHitPointsBeforeEnemyTurn(const CvUnit* pUnit, const CvPlot* pPlot)
{
	int iHeal = 0;
	bool bMoves = pUnit->hasMoved() || pPlot != pUnit->plot();
	if (pUnit->isBarbarian())
	{
		//barbarians have their own rule, see CvUnit::doHeal
		if (!bMoves && pUnit->IsCombatUnit() && pUnit->getDomainType() == DOMAIN_LAND && pUnit->isNativeDomain(pPlot) && (pPlot->isBarbarian() || !pPlot->isOwned()))
			iHeal = pUnit->getExtraNeutralHeal() + /*0 in CP, 10 in VP*/ GD_INT_GET(BALANCE_BARBARIAN_HEAL_RATE);
	}
	else
	{
		iHeal = pUnit->ActualHealRate(pPlot, false);
		if (bMoves && !pUnit->isAlwaysHeal() && pUnit->canHeal(pPlot))
			iHeal -= max(pUnit->healRate(pPlot), 0);
	}

	return min(pUnit->GetCurrHitPoints() + iHeal, pUnit->GetMaxHitPoints());
}

//where should an endangered unit go this turn? returns the plot and the moves left there, or NULL if there is no eligible plot.
//cities and citadels come first, then plots covered by a friendly unit, then plots without danger where we don't need to embark, then whatever costs least
pair<CvPlot*, int> TacticalAIHelpers::FindSafestPlotInReach(const CvUnit* pUnit, bool bAllowEmbark, bool bConsiderPush)
{
	//use rebase moves for aircraft!
	if (!pUnit || pUnit->getDomainType() == DOMAIN_AIR)
		return make_pair(static_cast<CvPlot*>(NULL), 0);

	vector<OptionWithScore<pair<CvPlot*, int>>> aCityList;
	vector<OptionWithScore<pair<CvPlot*, int>>> aZeroDangerList;
	vector<OptionWithScore<pair<CvPlot*, int>>> aCoverList;
	vector<OptionWithScore<pair<CvPlot*, int>>> aDangerList;

	//special behavior for cities and citadels - don't run even if there is a "safe" plot somewhere else
	CvPlot* pCurrentPlot = pUnit->plot();
	// A city that takes lethal damage and can be captured, even with this unit inside, is no shelter
	bool bIsInCityOrCitadelNow = (pCurrentPlot->isFriendlyCity(*pUnit) && !pCurrentPlot->getPlotCity()->isInDangerOfFalling() &&
									!(pUnit->GetDanger(pCurrentPlot) == INT_MAX && CanEnemyCaptureCity(pUnit->getOwner(), pCurrentPlot, SUnitIDValueContainer()))) ||
								(pUnit->IsCombatUnit() && TacticalAIHelpers::IsPlayerCitadel(pCurrentPlot, pUnit->getOwner()) && pUnit->getDomainType() == DOMAIN_LAND);
	if (bIsInCityOrCitadelNow && !pUnit->isProjectedToDieNextTurn() && pUnit->canEndTurnAtPlot(pCurrentPlot))
		if (pUnit->AI_getUnitAIType()!=UNITAI_CITY_BOMBARD || pUnit->GetDanger(pCurrentPlot)<pUnit->GetCurrHitPoints())
			return make_pair(pCurrentPlot, pUnit->getMoves());

	//for current plot
	int iCurrentHealRate = pUnit->ActualHealRate(pUnit->plot());
	int iCurrentDanger = pUnit->GetDanger();

	//don't run if we are needed
	if (pUnit->IsCoveringFriendlyCivilian() && pUnit->GetDanger(pCurrentPlot)<pUnit->GetCurrHitPoints()*2)
		return make_pair(pCurrentPlot, pUnit->getMoves());

	//ordinary land units cannot attack or capture on water, so embarking is a way out if they are the only threat.
	//ranged units can still shoot, which is bad for an embarked combat unit but better than being captured for a civilian.
	//water does not protect us from ships or aircraft.
	vector<CvUnit*> vThreats = GET_PLAYER(pUnit->getOwner()).GetPossibleAttackers(*pCurrentPlot, NO_TEAM);
	if (pUnit->IsCivilianUnit())
	{
		//a ranged unit may be able to capture us without being able to shoot at us
		const vector<CvUnit*> vCapturers = GET_PLAYER(pUnit->getOwner()).GetDangerPlots()->GetPossibleCapturers(*pCurrentPlot);
		vThreats.insert(vThreats.end(), vCapturers.begin(), vCapturers.end());
	}
	//the fog danger of a land plot comes from the surroundings of enemies, cities or camps known on land, so assume that whatever hides there is a land unit
	bool bLandFog = pUnit->IsCivilianUnit() && pCurrentPlot->getDomain() == DOMAIN_LAND &&
		GET_PLAYER(pUnit->getOwner()).GetDangerPlots()->GetFogCount(*pCurrentPlot) > 0;
	bool bWaterIsRefuge = !vThreats.empty() || bLandFog;
	for (size_t i = 0; i < vThreats.size(); ++i)
		if (vThreats[i]->getDomainType() != DOMAIN_LAND || (vThreats[i]->IsCanAttackRanged() && !pUnit->IsCivilianUnit()))
			bWaterIsRefuge = false;

	//embarkation allowed for now, we sort it out below
	ReachablePlots eligiblePlots = pUnit->GetAllPlotsInReachThisTurn(); 
	for (ReachablePlots::const_iterator it = eligiblePlots.begin(); it != eligiblePlots.end(); ++it)
	{
		CvPlot* pPlot = GC.getMap().plotByIndexUnchecked(it->iPlotIndex);

		// don't attack though
		if (pPlot->getNumVisibleEnemyDefenders(pUnit) > 0 || pPlot->isEnemyCity(*pUnit))
			continue;

		int iFlags = CvUnit::MOVEFLAG_DESTINATION;
		// allow capturing civilians!
		if (pPlot->isVisibleEnemyUnit(pUnit))
			iFlags |= CvUnit::MOVEFLAG_ATTACK;

		//if we cannot move in because one of our own units is blocking us
		if (!pUnit->canMoveInto(*pPlot, iFlags) && pUnit->canMoveInto(*pPlot, iFlags | CvUnit::MOVEFLAG_IGNORE_STACKING_SELF))
		{
			if (!bConsiderPush || !pUnit->CanPushOutUnitHere(*pPlot))
				continue;
		}

		//in order of preference:
		//   a city or citadel
		//   a plot covered by a friendly unit (for civilians and embarked units)
		//   a plot without danger where we don't need to embark, close to our cities
		//   the plot with the lowest score, based on danger

		// plot danger is a bit unreliable, so we need extra checks
		CvPlayer& kPlayer = GET_PLAYER(pUnit->getOwner());
		int iDanger = pUnit->GetDanger(pPlot);
		int iCityDistance = kPlayer.GetCityDistancePathLength(pPlot);
		if (iCityDistance == INT_MAX)
			iCityDistance = 0; // No cities (e.g. barbarians) - distance irrelevant, use 0 to avoid overflow

		bool bIsZeroDanger = (iDanger <= 0);
		bool bIsInTerritory = (pPlot->getTeam() == kPlayer.getTeam());
		// citadels have low danger but not zero. so we need to make sure we're not abandoning them too easily
		// A city that takes lethal damage and can be captured, even with this unit inside, is no shelter
		bool bIsInCityOrCitadel = (pPlot->isFriendlyCity(*pUnit) && !pPlot->getPlotCity()->isInDangerOfFalling() &&
			!(iDanger == INT_MAX && CanEnemyCaptureCity(pUnit->getOwner(), pPlot, SUnitIDValueContainer()))) ||
			(pUnit->IsCombatUnit() && TacticalAIHelpers::IsPlayerCitadel(pPlot, pUnit->getOwner()) && pUnit->getDomainType() == DOMAIN_LAND);

		//civilians and embarked units want cover
		bool bIsInCover = false;
		if (pUnit->IsCivilianUnit() || !pUnit->isNativeDomain(pPlot))
		{
			CvUnit* pDefender = pPlot->getBestDefender(pUnit->getOwner());
			if (pDefender && pDefender != pUnit && !pDefender->isProjectedToDieNextTurn() && pDefender->GetDanger()<pDefender->GetCurrHitPoints())
			{
				bIsInCover = true;
				//otherwise we will get only INT_MAX for civilians
				iDanger = pDefender->GetDanger(pPlot);
			}
		}

		bool bWrongDomain = pPlot->needsEmbarkation(pUnit);
		bool bWouldEmbark = bWrongDomain && !pUnit->isEmbarked();
		if (bWouldEmbark && !bAllowEmbark)
			continue;

		//avoid overflow further down and useful handling for civilians
		if (iDanger == INT_MAX)
			iDanger = 10000;

		//map 144 to 144, everything above is not so important
		int iScore = (iDanger > 144) ? 12 * sqrti(iDanger) : iDanger;

		if (pPlot != pUnit->plot() && !pUnit->hasMoved())
		{
			//we can't heal after moving and lose fortification bonus, so the current plot gets a bonus (respectively all others a penalty)
			if (pUnit->canFortify(pUnit->plot()))
				iScore += 3;

			// We can outheal the danger, should stay and heal
			if (iCurrentHealRate > 0 && pUnit->getDamage() >= iCurrentHealRate && iCurrentHealRate > iCurrentDanger && !pUnit->isAlwaysHeal())
				iScore += max(0, iCurrentHealRate * 2);
		}

		//safer at home ... but not if we need to embark b/c we can't fight back then
		if (!bIsInTerritory || bWouldEmbark)
			iScore += 12;

		//try to hide - if there are few enemy units, this might be a tiebreaker
		if (pPlot->IsKnownVisibleToEnemy(pUnit->getOwner()))
			iScore += iScore / 4;

		//avoid enemy territory
		if (pPlot->IsAdjacentOwnedByEnemy(pUnit->getTeam()))
			iScore += iScore / 20;

		//avoid enemy units (for civilians danger may be infinite in a lot lof places)
		if (pPlot->IsEnemyUnitAdjacent(pUnit->getTeam()) || pPlot->IsEnemyCityAdjacent(pUnit->getTeam(), NULL))
			iScore += iScore / 10;

		//naval units should avoid enemy coast, never know what's hiding there
		if (pUnit->getDomainType() == DOMAIN_SEA)
			iScore += pPlot->countMatchingAdjacentPlots(DOMAIN_LAND, NO_PLAYER, pUnit->getOwner(), NO_PLAYER) * 7;

		if (!bIsInCityOrCitadel)
		{
			//try to go where our friends are
			int iFriendlyUnitsAdjacent = pPlot->GetNumFriendlyUnitsAdjacent(pUnit->getTeam(), NO_DOMAIN, true, pUnit);
			//don't go where our foes are
			int iEnemyUnitsAdjacent = pPlot->GetNumEnemyUnitsAdjacent(pUnit->getTeam(), pUnit->getDomainType());
			iScore += (iEnemyUnitsAdjacent - iFriendlyUnitsAdjacent) * 13;

			//use city distance as tiebreaker
			if (pUnit->getDomainType() != DOMAIN_SEA)
				iScore = iScore * 10 + iCityDistance;
			else
				// Naval units should try to go home to heal, even if it's considered dangerous
				iScore = iScore * 3 + iCityDistance;
		}

		//discourage water tiles for land units: we cannot fight back there and may run into ships we don't see.
		//no penalty if we know of no danger there and the current threats are of the kind we can escape by embarking
		if (bWrongDomain && !(bIsZeroDanger && bWaterIsRefuge))
			iScore += 250;

		if(bIsInCityOrCitadel)
		{
			aCityList.push_back( OptionWithScore<pair<CvPlot*, int>>(make_pair(pPlot, it->iMovesLeft),iScore) );
		}
		else if(bIsInCover) //mostly relevant for civilians
		{
			aCoverList.push_back( OptionWithScore<pair<CvPlot*, int>>(make_pair(pPlot, it->iMovesLeft),iScore) );
		}
		else if(bIsZeroDanger && !bWouldEmbark)
		{
			//if danger is zero, only the distance to our closest city matters. closer is better, and so is our own territory
			//idea: could also look at number of plots reachable from pPlot to avoid dead ends
			aZeroDangerList.push_back( OptionWithScore<pair<CvPlot*, int>>(make_pair(pPlot, it->iMovesLeft), bIsInTerritory ? iCityDistance : iCityDistance*2) );
		}
		else
		{
			//embarking competes with dangerous land here, even if we know of no danger on the water.
			//a plot where we would likely die is the last resort.
			//ships keep their preference for going home
			if (pUnit->getDomainType() == DOMAIN_LAND && iDanger >= GetHitPointsBeforeEnemyTurn(pUnit, pPlot))
				iScore += 2000;

			aDangerList.push_back( OptionWithScore<pair<CvPlot*, int>>(make_pair(pPlot, it->iMovesLeft),iScore) );
		}
	}

	//low scores are good. the sort puts the highest score first, so the best plot is at the back
	std::stable_sort(aCityList.begin(), aCityList.end());
	std::stable_sort(aCoverList.begin(), aCoverList.end());
	std::stable_sort(aZeroDangerList.begin(), aZeroDangerList.end());
	std::stable_sort(aDangerList.begin(), aDangerList.end());

	// Now that we've gathered up our lists of destinations, pick the most promising one
	if (!aCityList.empty())
		return aCityList.back().option;
	else if (!aCoverList.empty())
	{
		pair<CvPlot*, int> pPlotMove = aCoverList.back().option;
		CvUnit* pDefender = pPlotMove.first->getBestDefender(pUnit->getOwner());
		if (pDefender && pDefender != pUnit)
		{
			//taking cover only works if the defender will not move away!
			//since we move civilians only after the combat units have moved it should be safe to pin the defender here (AI players only!)
			if (!pDefender->TurnProcessed() && !pDefender->isHuman(ISHUMAN_AI_UNITS))
			{
				TacticalAIHelpers::PerformRangedOpportunityAttack(pDefender, false);
				pDefender->PushMission(CvTypes::getMISSION_SKIP());
				pDefender->SetTurnProcessed(true);
			}
		}
		return pPlotMove;
	}
	else if (!aZeroDangerList.empty())
		return aZeroDangerList.back().option;
	else if (!aDangerList.empty())
		return aDangerList.back().option;

	return make_pair(static_cast<CvPlot*>(NULL), 0);
}

/// Whether a known enemy that can attack the city on this plot next turn could also take it: a melee unit that
/// captures, and that the given damage does not kill. Ranged and air units can only bring the city down to zero.
bool TacticalAIHelpers::CanEnemyCaptureCity(PlayerTypes ePlayer, const CvPlot* pCityPlot, const SUnitIDValueContainer& unitDamageDealt, const CvTacticalPosition* plan)
{
	// A melee unit that withdrew may have gained or lost reach to the city.
	if (plan)
	{
		const PlannedEnemyContainer& moved = plan->getPlannedEnemies();
		for (size_t i = 0; i < moved.size(); ++i)
		{
			const CvUnit* unit = moved[i].pUnit;
			if (unit->IsCanAttackRanged() || unit->isNoCapture())
				continue;
			const vector<int>& attack = gTactPosStorage.getDangerCache().getCoverage(moved[i]).attack;
			if (std::find(attack.begin(), attack.end(), pCityPlot->GetPlotIndex()) != attack.end())
				return true;
		}
	}
	vector<CvUnit*> vAttackers = GET_PLAYER(ePlayer).GetPossibleAttackers(*pCityPlot, NO_TEAM);
	for (size_t i = 0; i < vAttackers.size(); i++)
	{
		CvUnit* pAttacker = vAttackers[i];
		if (plan && plan->hasEscape() && plan->hasMovedDefender(pAttacker))
			continue;
		if (pAttacker->IsCombatUnit() && !pAttacker->IsCanAttackRanged() && !pAttacker->isNoCapture() &&
			unitDamageDealt.GetValue(pAttacker->GetID()) < pAttacker->GetCurrHitPoints())
			return true;
	}
	return false;
}

/// Whether a land unit in its owner's city stands in a city that falls even with it inside
bool TacticalAIHelpers::IsCityFallingWithGarrison(const CvUnit* pUnit)
{
	if (!pUnit || pUnit->getDomainType() != DOMAIN_LAND || !pUnit->plot()->isCity() || pUnit->plot()->getOwner() != pUnit->getOwner())
		return false;

	//in a friendly city the danger is the unit's share of the city's damage, or INT_MAX when the city takes lethal damage anyway;
	//it only falls if an enemy can also capture it
	return pUnit->GetDanger() == INT_MAX && CanEnemyCaptureCity(pUnit->getOwner(), pUnit->plot(), SUnitIDValueContainer());
}

/// Whether a land unit is the garrison of one of its owner's cities that needs a garrison
bool TacticalAIHelpers::IsHeldGarrison(const CvUnit* pUnit)
{
	if (!pUnit || pUnit->getDomainType() != DOMAIN_LAND)
		return false;

	CvCity* pCity = pUnit->plot()->getPlotCity();
	return pCity && pCity->getOwner() == pUnit->getOwner() && pCity->GetGarrisonedUnit() == pUnit && pCity->NeedsGarrison();
}

/// What a unit adds to a city's strength as its garrison, relative to the city's strength without a garrison
int TacticalAIHelpers::GetGarrisonStrengthScore(const CvUnit* pUnit, const CvCity* pCity)
{
	int iCityStrengthNoGarrison = pCity->getStrengthValue();

	CvUnit* pCurrentGarrison = pCity->GetGarrisonedUnit();
	if (pCurrentGarrison)
		iCityStrengthNoGarrison -= (max(pCurrentGarrison->GetBaseCombatStrength(), pCurrentGarrison->GetBaseRangedCombatStrength()) * 10000) /
			max(1, pCurrentGarrison->getDomainType() == DOMAIN_LAND ? GD_INT_GET(CITY_STRENGTH_LAND_UNIT_DIVISOR) : GD_INT_GET(CITY_STRENGTH_NAVAL_UNIT_DIVISOR));

	iCityStrengthNoGarrison = max(1, iCityStrengthNoGarrison);

	const int iCandidateRawStrength = max(pUnit->GetBaseCombatStrength(), pUnit->GetBaseRangedCombatStrength());
	const int iCandidateDivisor = (pUnit->getDomainType() == DOMAIN_LAND) ? GD_INT_GET(CITY_STRENGTH_LAND_UNIT_DIVISOR) : GD_INT_GET(CITY_STRENGTH_NAVAL_UNIT_DIVISOR);
	const int iCandidateContributionTimes100 = (iCandidateRawStrength * 10000) / max(1, iCandidateDivisor);

	return (120 * iCandidateContributionTimes100) / iCityStrengthNoGarrison;
}

void CTacticalUnitArray::push_back(const CvTacticalUnit& unit)
{
	CheckDebugTrigger(unit.GetID());
	m_vec.push_back(unit);
}

bool TacticalAIHelpers::IsGoodPlotForStaging(CvPlayer* pPlayer, CvPlot* pCandidate, DomainTypes eDomain)
{
	if (!pPlayer || !pCandidate)
		return false;

	if (pCandidate->getBestDefender(pPlayer->GetID())!=NULL)
		return false;

	if (eDomain != NO_DOMAIN && pCandidate->getDomain() != eDomain)
		return false;

	int iCityDistance = pPlayer->GetCityDistancePathLength(pCandidate);
	if (iCityDistance>5)
		return false;

	if (pCandidate->getRouteType()!=NO_ROUTE)
		return false;

	int iFriendlyCombatUnitsAdjacent = 0;
	int iPassableNeighbors = 0;
	for (int iI = 0; iI < NUM_DIRECTION_TYPES; iI++)
	{
		CvPlot* pNeighbor = plotDirection(pCandidate->getX(), pCandidate->getY(), ((DirectionTypes)iI));
		if (!pNeighbor)
			continue;

		//don't want to provoke other players, stay away from their units
		if (pNeighbor->isNeutralUnit(pPlayer->GetID(),true,true,true) || pNeighbor->isEnemyUnit(pPlayer->GetID(),true,true,true))
			return false;

		//stay away from their borders as well
		if (pNeighbor->isOwned() && pNeighbor->getTeam() != pPlayer->getTeam())
			if (GET_PLAYER(pNeighbor->getOwner()).isMajorCiv())
				return false;

		if (pNeighbor->getBestDefender(pPlayer->GetID()) != NULL)
			iFriendlyCombatUnitsAdjacent++;

		if (eDomain == NO_DOMAIN || eDomain == pNeighbor->getDomain())
			if (!pNeighbor->isImpassable(pPlayer->getTeam()))
				iPassableNeighbors++;
	}

	//don't build a wall of units
	if (iFriendlyCombatUnitsAdjacent>3)
		return false;

	//don't move into dead ends
	if (iPassableNeighbors<3)
		return false;

	//we don't know the unit, so use a rough estimation ...
	if (pPlayer->GetPlotDanger(*pCandidate, false) > /*10*/ GD_INT_GET(NEUTRAL_HEAL_RATE))
		return false;

	return true;
}

bool TacticalAIHelpers::IsCloseToContestedBorder(CvPlayer* pPlayer, CvPlot* pPlot)
{
	bool bResult = false;

	for (int i = RING1_PLOTS; i < RING2_PLOTS; i++)
	{
		CvPlot* pTestPlot = iterateRingPlots(pPlot, i);
		if (pTestPlot && pPlayer->IsAtWarWith(pTestPlot->getOwner()) && pTestPlot->getDomain() == DOMAIN_LAND)
		{
			CvTacticalDominanceZone* pZone = pPlayer->GetTacticalAI()->GetTacticalAnalysisMap()->GetZoneByPlot(pTestPlot);
			if (pZone && pZone->GetOverallDominanceFlag() == TACTICAL_DOMINANCE_FRIENDLY)
				continue;

			bResult = true;
			break;
		}
	}

	return bResult;
}

//where should a wounded unit go to heal this turn? returns the plot and the moves left there, or NULL if no plot in reach is good enough.
//except for a city we are already in, the plot must heal more than its danger and we must survive there. more healing and less danger count most, then the distance to us and to our cities.
//bConservative ignores the healing from pillaging. bConsiderPush includes plots held by our own units, the caller must push them out
pair<CvPlot*, int> TacticalAIHelpers::FindClosestSafePlotForHealing(CvUnit* pUnit, bool bConservative, bool bConsiderPush)
{
	if (!pUnit || pUnit->IsCannotHeal(true))
		return make_pair(static_cast<CvPlot*>(NULL), 0);

	//first see if the current plot is good
	int iCurrentHealRate = pUnit->ActualHealRate(pUnit->plot());
	if (pUnit->GetDanger() == 0 && iCurrentHealRate > 5 && !pUnit->isAlwaysHeal())
		return make_pair(pUnit->plot(), pUnit->getMoves());

	//check if we can outheal the damage
	if (iCurrentHealRate > 5 && iCurrentHealRate > pUnit->GetDanger() && !pUnit->isAlwaysHeal())
		return make_pair(pUnit->plot(), pUnit->getMoves());

	//doesn't get much safer than in a city
	//also garrisons should not run away!
	if (pUnit->plot()->isCity() && pUnit->getDomainType() == DOMAIN_LAND)
		return make_pair(pUnit->plot(), pUnit->getMoves());

	std::vector<OptionWithScore<pair<CvPlot*, int>>> vCandidates;
	ReachablePlots eligiblePlots = pUnit->GetAllPlotsInReachThisTurn(); //embarkation allowed for now, we sort it out below
	for (ReachablePlots::const_iterator it = eligiblePlots.begin(); it != eligiblePlots.end(); ++it)
	{
		CvPlot* pPlot = GC.getMap().plotByIndexUnchecked(it->iPlotIndex);

		if (pPlot->isEnemyUnit(pUnit->getOwner(), true, true))
			continue;

		//sometimes we want to ignore pillage health, it's a one-time effect and may lead into dead ends
		//the caller pillages only after moving. danger and movement at our current plot don't matter for that
		bool bPillage = !bConservative && it->iMovesLeft > 0 && pPlot != pUnit->plot() && pUnit->shouldPillage(pPlot, true, true);
		//don't check movement, don't need to heal right now
		if (pUnit->getDomainType() == DOMAIN_LAND)
		{
			if (pUnit->ActualHealRate(pPlot, false) == 0)
				continue;

			//don't mess with (ranged) garrisons if enemies are around
			CvCity* pCity = pPlot->getPlotCity();
			if (pCity && pCity->HasGarrison() && pCity->isUnderSiege() && pCity->GetGarrisonedUnit()->IsCanAttackRanged() && pCity->GetGarrisonedUnit()->getDomainType() == DOMAIN_LAND)
				continue;
		}
		else
		{
			//naval units usually must pillage to heal ...
			if (!bPillage && pUnit->ActualHealRate(pPlot, false) == 0)
				continue;
		}

		//can we stay there?
		if (!pUnit->canMoveInto(*pPlot, CvUnit::MOVEFLAG_DESTINATION))
		{
			if (pUnit->canMoveInto(*pPlot, CvUnit::MOVEFLAG_DESTINATION | CvUnit::MOVEFLAG_IGNORE_STACKING_SELF))
			{
				//todo: we should maybe choose the target plot based on whether we can make a good swap?
				if (!bConsiderPush || !pUnit->CanPushOutUnitHere(*pPlot))
					continue;
			}
			else
				continue;
		}

		int iDanger = min(pUnit->GetDanger(pPlot),10000); //handle INT_MAX for civilians
		int iHealRate = pUnit->ActualHealRate(pPlot, false);

		//a slow unit won't pillage in a plot where even that healing can't save it, see CvUnit::shouldPillage
		if (bPillage && !pUnit->hasFreePillageMove() && iDanger > pUnit->GetCurrHitPoints() + pUnit->getPillageHealAmount(pPlot))
			bPillage = false;

		//don't go where we would die before the healing helps. pillaging heals at once
		int iHitPoints = GetHitPointsBeforeEnemyTurn(pUnit, pPlot);
		if (bPillage)
			iHitPoints = min(iHitPoints + pUnit->getPillageHealAmount(pPlot), pUnit->GetMaxHitPoints());
		if (iDanger >= iHitPoints)
			continue;

		// a heal now is about as good as two heals next turn, but only if the plot is safe enough without this bonus
		int iHealNowBonus = (pPlot == pUnit->plot() && !pUnit->hasMoved() && !pUnit->isAlwaysHeal()) ? iHealRate : 0;

		if (bPillage)
		{
			int iPillageHeal = pUnit->getPillageHealAmount(pPlot, true);
			if (pUnit->hasFreePillageMove())
				iHealRate += iPillageHeal;
			else
				iHealRate = max(iHealRate, iPillageHeal);
		}

		//make up a score function
		//don't try to go to heal in a plot where we will slowly die
		int iScore = iHealRate - iDanger;
		//is this safe enough?
		if (iScore > 0)
		{
			//tiebreaker: prefer plots close to us and close to our cities. scale up so that healing and danger matter more
			int iCityDist = GET_PLAYER(pUnit->getOwner()).GetCityDistancePathLength(pPlot);
			if (iCityDist == INT_MAX)
				iCityDist = 0; // No cities (e.g. city-state lost capital) - distance irrelevant, use 0 to avoid overflow
			iScore = (iScore + iHealNowBonus) * 10 - plotDistance(pPlot->getX(), pPlot->getY(), pUnit->getX(), pUnit->getY()) * 2 - iCityDist;
			vCandidates.push_back(OptionWithScore<pair<CvPlot*, int>>(make_pair(pPlot, it->iMovesLeft), iScore));
		}
	}

	if (!vCandidates.empty())
	{
		std::stable_sort(vCandidates.begin(), vCandidates.end());
		//high scores are good and come first
		return vCandidates.front().option;
	}

	return make_pair(static_cast<CvPlot*>(NULL), 0);
}

std::vector<CvPlot*> TacticalAIHelpers::GetPlotsForRangedAttack(const CvPlot* pTarget, const CvUnit* pUnit, int iRange, bool bCheckOccupied)
{
	std::vector<CvPlot*> vPlots;

	if (!pTarget || !pUnit)
		return vPlots;

	// Aircraft and special promotions make us ignore LOS
	bool bIgnoreLOS = pUnit->IsRangeAttackIgnoreLOS() || pUnit->getDomainType()==DOMAIN_AIR;
	// Can only bombard in domain? (used for Subs' torpedo attack)
	bool bOnlyInDomain = pUnit->getUnitInfo().IsRangeAttackOnlyInDomain();

	const vector<CvPlot*>& vCandidates = GC.getMap().GetPlotsAtRangeX(pTarget, iRange, false, !bIgnoreLOS);

	//filter and take only the half closer to origin
	CvPlot* pRefPlot = pUnit->plot();
	if(pRefPlot == NULL)
		return vPlots;

	int iRefDist = plotDistance(*pRefPlot,*pTarget);
	std::vector<SPlotWithScore> vIntermediate;
	for (size_t i=0; i<vCandidates.size(); i++)
	{
		if(vCandidates[i] == NULL)
			continue;

		int iDistance = plotDistance(*pRefPlot,*(vCandidates[i]));
		if (iDistance>iRefDist && iRefDist>iRange)
			continue;

		if (!vCandidates[i]->isRevealed(pUnit->getTeam()))
			continue;

		//this concerns not only embarked units but also ships in harbor!
		if (!pUnit->isNativeDomain(vCandidates[i]))
			continue;

		if (bCheckOccupied && vCandidates[i]!=pRefPlot && vCandidates[i]->getBestDefender(NO_PLAYER))
			continue;

		if (bOnlyInDomain)
		{
			//subs can only attack within their (water) area or adjacent cities (VP only)
			if (pRefPlot->getLandmass() != vCandidates[i]->getLandmass())
			{
				if (!MOD_BALANCE_VP)
					continue;

				if (!vCandidates[i]->isCity())
					continue;

				if (!vCandidates[i]->getPlotCity()->HasAccessToLandmassOrOcean(pRefPlot->getLandmass()))
					continue;
			}
		}

		vIntermediate.push_back( SPlotWithScore(vCandidates[i],iDistance) );
	}

	//sort by increasing distance
	std::stable_sort(vIntermediate.begin(), vIntermediate.end());

	for (size_t i=0; i<vIntermediate.size(); i++)
		vPlots.push_back(vIntermediate[i].pPlot);

	return vPlots;
}

// Missiles strike a unit directly even when the tile contains a city.
static bool TargetsUnitInCity(const CvUnit& attacker)
{
	return attacker.getDomainType() == DOMAIN_AIR && attacker.AI_getUnitAIType() == UNITAI_MISSILE_AIR;
}

// A planned kill or retreat may have changed the defender since the live board was read.
TacticalAIHelpers::PlannedAttackTarget TacticalAIHelpers::GetPlannedAttackTarget(const CvUnit& attacker, const CvTacticalPlot& target)
{
	if (!target.isEnemyCity())
		return target.getEnemyUnit() ? TARGET_FIELD_UNIT : TARGET_NONE;
	if (!TargetsUnitInCity(attacker))
		return TARGET_CITY;
	return target.getEnemyUnit() ? TARGET_UNIT_IN_CITY : TARGET_NONE;
}

//helper function for city threat calculation
int TacticalAIHelpers::GetSimulatedDamageFromAttackOnCity(const CvCity* pCity, const CvUnit* pAttacker, const CvPlot* pAttackerPlot, int& iAttackerDamage,
	int& iGarrisonDamage, bool bIgnoreUnitAdjacencyBoni, int iExtraSelfDamage, int iExtraCityDamage, int iExtraGarrisonDamage, bool bQuickAndDirty, bool bOverrideGarrison, const CvUnit* pGarrisonOverride,
	const SCombatNeighborhood* pNeighborhood)
{
	if (!pAttacker || !pCity || pAttacker->isDelayedDeath() || pAttacker->IsDead())
		return 0;

	// Missiles hit a unit even on a city plot and never damage the city, so report the hit as garrison damage.
	if (TargetsUnitInCity(*pAttacker))
	{
		const CvUnit* pTarget = bOverrideGarrison ? pGarrisonOverride : pAttacker->rangeStrikeTarget(*pCity->plot(), true);
		iAttackerDamage = 0;
		iGarrisonDamage = GetSimulatedDamageFromAttackOnUnit(pTarget, pAttacker, pCity->plot(), pAttackerPlot, iAttackerDamage,
			bIgnoreUnitAdjacencyBoni, iExtraSelfDamage, iExtraGarrisonDamage, bQuickAndDirty);
		return 0;
	}
		
	int iDamage = 0;
	const CvUnit* pGarrison = bOverrideGarrison ? pGarrisonOverride : pCity->GetGarrisonedUnit();
	int iGarrisonMaxHP = (pGarrison != NULL && !pGarrison->isDelayedDeath() && pGarrison->GetMaxHitPoints() > pGarrison->getDamage() + iExtraGarrisonDamage) ? pGarrison->GetMaxHitPoints() : 0;
	if (pAttacker->IsCanAttackRanged())
	{
		if (pAttacker->getDomainType() == DOMAIN_AIR)
		{
			// Strike from the given plot, which is the launch plot after a simulated carrier move
			iDamage = pAttacker->GetAirCombatDamage(NULL, pCity, iGarrisonMaxHP, iGarrisonDamage, false, iExtraSelfDamage, iExtraCityDamage, pCity->plot(), pAttackerPlot,
				false, iGarrisonMaxHP == 0, pGarrisonOverride);
			iAttackerDamage = pCity->GetAirStrikeDefenseDamage(pAttacker, false);
			if (!bQuickAndDirty)
				AdjustAirAttackDamageForInterception(pAttacker, pCity->plot(), iDamage, iAttackerDamage, iGarrisonDamage, iExtraSelfDamage);
		}
		else
		{
			iDamage = pAttacker->GetRangeCombatDamage(NULL, pCity, iGarrisonMaxHP, iGarrisonDamage, false, iExtraSelfDamage, iExtraCityDamage, NULL, pAttackerPlot, bIgnoreUnitAdjacencyBoni, bQuickAndDirty, pNeighborhood,
				iGarrisonMaxHP == 0, pGarrisonOverride);
			iAttackerDamage = 0;
		}
	}
	else
	{
		//just assume the unit can attack from its current location - modifiers might be different, but thats acceptable
		iDamage = pAttacker->getMeleeCombatDamageCity(
			pAttacker->GetMaxAttackStrength(pAttackerPlot, pCity->plot(), NULL, bIgnoreUnitAdjacencyBoni, bQuickAndDirty, 0, 0, pNeighborhood),
			pCity, //not affected by assumed extra damage
			iAttackerDamage, iGarrisonMaxHP, iGarrisonDamage, false, iExtraSelfDamage, iExtraCityDamage, pGarrisonOverride);
	}

	return iDamage;
}

//helper function for unit threat calculation
int TacticalAIHelpers::GetSimulatedDamageFromAttackOnUnit(const CvUnit* pDefender, const CvUnit* pAttacker, 
				const CvPlot* pDefenderPlot, const CvPlot* pAttackerPlot, int& iAttackerDamage, 
				bool bIgnoreUnitAdjacencyBoni, int iExtraSelfDamage, int iExtraDefenderDamage, bool bQuickAndDirty, const SCombatNeighborhood* pNeighborhood,
				int* piSupport, bool bVacatedTarget, int* piTileDamage)
{
	if (piSupport)
		*piSupport = -1;
	// Report separately the damage that applies to the whole target tile.
	if (piTileDamage)
		*piTileDamage = 0;
	if (!pAttacker || !pDefender || pDefender->isDelayedDeath() || pDefender->IsDead() || pAttacker->isDelayedDeath() || pAttacker->IsDead())
		return 0;
		
	int iDamage = 0;
	int iTileDamage = 0;
	int iUnusedReferenceVariable = 0;
	if (pAttacker->IsCanAttackRanged())
	{
		if (pAttacker->getDomainType() == DOMAIN_AIR)
		{
			iDamage = pAttacker->GetAirCombatDamage(pDefender, NULL, 0, iUnusedReferenceVariable, false, iExtraSelfDamage, iExtraDefenderDamage, pDefenderPlot, pAttackerPlot);
			iAttackerDamage = pDefender->GetAirStrikeDefenseDamage(pAttacker, false, pDefenderPlot);
			// Quick mode skips interception only. Air search accounts for it separately.
			if (!bQuickAndDirty)
				AdjustAirAttackDamageForInterception(pAttacker, pDefenderPlot, iDamage, iAttackerDamage, iUnusedReferenceVariable, iExtraSelfDamage);
		}
		else
		{
			// Naval units can't fire from cities
			const CvPlot* pFromPlot = pAttackerPlot ? pAttackerPlot : pAttacker->plot();
			if (pAttacker->getDomainType() == DOMAIN_SEA && pFromPlot->isCity())
				return 0;

			iDamage += pAttacker->GetRangeCombatDamage(pDefender, NULL, 0, iUnusedReferenceVariable, false, iExtraSelfDamage, iExtraDefenderDamage,
							pDefenderPlot, pAttackerPlot, bIgnoreUnitAdjacencyBoni, bQuickAndDirty, pNeighborhood);
			iTileDamage = (pAttacker->hasMoved() || pAttacker->plot() != pAttackerPlot) ? 0 : pAttacker->GetTileDamageIfNotMoved();
			iAttackerDamage = 0;
		}
	}
	else
	{
		//for melee attack check whether the attacker can actually go where the defender is
		//the defender might only be there hypothetically - so an empty plot is a valid target 
		if (!bVacatedTarget && pDefenderPlot && !pAttacker->canMoveOrAttackInto(*pDefenderPlot))
			return 0;

		if (pAttacker->isRangedSupportFire())
			iDamage += pAttacker->GetRangeCombatDamage(pDefender, NULL, 0, iUnusedReferenceVariable, false, iExtraSelfDamage, iExtraDefenderDamage,
							pDefenderPlot, pAttackerPlot, bIgnoreUnitAdjacencyBoni, bQuickAndDirty, pNeighborhood);

		if (piSupport)
			*piSupport = pDefender->IsCanDefend() ? iDamage : 0;

		// no melee attack if the RangedSupportFire has killed the defender
		if (pDefender->GetCurrHitPoints() > iDamage + iExtraDefenderDamage)
		{
			int iAttackerStrength = pAttacker->GetMaxAttackStrength(pAttackerPlot, pDefenderPlot, pDefender, bIgnoreUnitAdjacencyBoni, bQuickAndDirty, iExtraSelfDamage, iExtraDefenderDamage + iDamage, pNeighborhood);
			// With a neighborhood record, the defense reads its neighbor terms from it; without one, it uses the live board.
			int iDefenderStrength = pDefender->GetMaxDefenseStrength(pDefenderPlot, pAttacker, pAttackerPlot, false, bQuickAndDirty, iExtraDefenderDamage + iDamage, pNeighborhood);

			//just assume the unit can attack from its current location - modifiers might be different, but thats acceptable
			iDamage += pAttacker->getMeleeCombatDamage(
				iAttackerStrength,
				iDefenderStrength,
				iAttackerDamage,
				false, pDefender,
				iExtraSelfDamage,
				iExtraDefenderDamage + iDamage);

			iTileDamage = (pAttacker->hasMoved() || pAttacker->plot() != pAttackerPlot) ? 0 : pAttacker->GetTileDamageIfNotMoved();
		}
	}

	if (piTileDamage)
		*piTileDamage = iTileDamage;
	return iDamage + iTileDamage;
}

// The cap on search participants. With the air search land, sea and air participants share one cap,
// where each group of interchangeable aircraft counts once.
int TacticalAIHelpers::GetTactSimMaxUnits()
{
	return MOD_VOX_TACTICAL_AIR_SEARCH ? TACTSIM_MAX_UNITS_AIR_SEARCH : TACTSIM_MAX_UNITS;
}

// A defender that is certain to withdraw from a melee attack takes only the ranged support damage and deals no retaliation.
// The helpers below forecast that from what our side knows: hidden units and random tie breaks never decide a prediction.

// removes support casualties before testing the stack that can retreat together
static void SupportCasualties(vector<SPlacedUnit>& units, const CvUnit* attacker, const CvUnit* defender,
	int damage, bool splash, const CvTacticalPosition* position, SUnitIDValueContainer& hits, SUnitIDValueContainer& hp)
{
	if (damage <= 0)
		return;
	for (size_t i = units.size(); i-- > 0;)
	{
		const CvUnit* unit = units[i].pUnit;
		if (unit == defender || !unit->isEnemy(attacker->getTeam()) || unit->isTrade() ||
			(splash && units[i].pPlot->isFortification(unit->getTeam())))
			continue;
		const int left = unit->GetCurrHitPoints() - (position ? position->GetUnitDamage(unit->GetID()) : 0);
		hits.SetValue(unit->GetID(), damage);
		hp.SetValue(unit->GetID(), left);
		if (damage >= left)
			units.erase(units.begin() + i);
	}
}

// check the rules once per search, never the hidden locations of concealment providers
static int gCanConcealNearby = -1;
static bool CanConcealNearby()
{
	if (!MOD_API_AREA_EFFECT_PROMOTIONS)
		return false;
	if (gCanConcealNearby < 0)
	{
		gCanConcealNearby = 0;
		for (int i = 0; i < GC.getNumPromotionInfos(); ++i)
		{
			const CvPromotionEntry* info = GC.getPromotionInfo((PromotionTypes)i);
			if (info && info->IsGiveInvisibility())
			{
				gCanConcealNearby = 1;
				break;
			}
		}
	}
	return gCanConcealNearby != 0;
}

// whether our side would see any unit standing on this plot
static bool SeesEveryUnit(const CvPlot* pPlot, TeamTypes eTeam)
{
	if (!pPlot->isVisible(eTeam) || (CanConcealNearby() && !pPlot->isInvisibleVisibleUnit(eTeam)))
		return false;
	// submarines can hide on visible water
	if (pPlot->isWater())
		for (int i = 0; i < NUM_INVISIBLE_TYPES; ++i)
			if (!pPlot->isInvisibleVisible(eTeam, (InvisibleTypes)i))
				return false;
	return true;
}

// whether the retreat forecast may use this unit: our own, or visible and detected
static bool IsKnownUnit(const SPlacedUnit& placed, TeamTypes eTeam)
{
	return placed.pUnit->getTeam() == eTeam || (placed.pPlot->isVisible(eTeam) && !placed.pUnit->isInvisible(eTeam, false));
}

// drops the units our side does not know, so a forecast never depends on a hidden blocker
static void KeepKnownUnits(vector<SPlacedUnit>& units, TeamTypes eTeam)
{
	for (size_t i = units.size(); i > 0; --i)
		if (!IsKnownUnit(units[i - 1], eTeam))
			units.erase(units.begin() + (i - 1));
}

// -1 when the unit is alive in the plan, 0 when an uncertain strike may have killed it, 1 when it is dead.
// The hits are the support shot's, which the position has not recorded yet.
static int GetPlannedDeath(const CvUnit* pUnit, const CvTacticalPosition& position, const SUnitIDValueContainer& hits, TeamTypes eOurTeam)
{
	// Damage records hold enemies, and IDs repeat between players
	if (pUnit->getTeam() == eOurTeam)
		return -1;
	const int iLeft = pUnit->GetCurrHitPoints() - position.GetUnitDamage(pUnit->GetID()) - hits.GetValue(pUnit->GetID());
	if (iLeft <= 0)
		return 1;
	return iLeft <= position.GetUncertainUnitDamage(pUnit->GetID()) ? 0 : -1;
}

// The known living units the plan leaves on a plot. The certain list omits those an uncertain strike may have killed.
// Shared with the air search (CvTacticalSearchShared.h)
void GetKnownUnitsAt(const CvCombatPlacement& placement, const CvPlot* pPlot, const CvTacticalPosition& position,
	const SUnitIDValueContainer& hits, TeamTypes eOurTeam, vector<SPlacedUnit>& known, vector<SPlacedUnit>* pCertainUnits)
{
	vector<SPlacedUnit> units;
	placement.getUnitsAt(pPlot, units);
	known.clear();
	if (pCertainUnits)
		pCertainUnits->clear();
	for (size_t i = 0; i < units.size(); ++i)
	{
		if (!IsKnownUnit(units[i], eOurTeam))
			continue;
		const int iDeath = GetPlannedDeath(units[i].pUnit, position, hits, eOurTeam);
		if (iDeath == 1)
			continue;
		known.push_back(units[i]);
		if (pCertainUnits && iDeath < 0)
			pCertainUnits->push_back(units[i]);
	}
}

// whether the defender's side is sure to see a plot, from what we know of its territory and units
static bool DefenderSideSees(const CvPlot* pPlot, const CvUnit* pDefender, const CvPlot* pDefenderPlot, const CvCombatPlacement& placement,
	const CvTacticalPosition& position, const SUnitIDValueContainer& hits, TeamTypes eOurTeam)
{
	const TeamTypes eTeam = pDefender->getTeam();
	if (pDefenderPlot->canSeePlot(pPlot, eTeam, pDefender->visibilityRange(), NO_DIRECTION))
		return true;

	vector<SPlacedUnit> known, certainUnits;
	for (int i = -1; i < NUM_DIRECTION_TYPES; ++i)
	{
		const CvPlot* pNear = i < 0 ? pPlot : plotDirection(pPlot->getX(), pPlot->getY(), (DirectionTypes)i);
		if (!pNear)
			continue;
		// A team sees its own territory and the plots next to it
		if (pNear->getRevealedTeam(eOurTeam) == eTeam)
			return true;
		GetKnownUnitsAt(placement, pNear, position, hits, eOurTeam, known, &certainUnits);
		for (size_t j = 0; j < certainUnits.size(); ++j)
			if (certainUnits[j].pUnit != pDefender && certainUnits[j].pUnit->getTeam() == eTeam)
				return true;
	}
	return false;
}

// the most units any plot could hold under the rules, without reading live occupants, improvements or cities
static int MaxRetreatPlotUnits()
{
	static int iMax = -1;
	if (iMax < 0)
	{
		int iAdditional = 0;
		for (int i = 0; i < GC.getNumImprovementInfos(); ++i)
		{
			const CvImprovementEntry* pInfo = GC.getImprovementInfo((ImprovementTypes)i);
			if (pInfo)
				iAdditional = max(iAdditional, pInfo->GetAdditionalUnits());
		}
		int iStacking = 0;
		for (int i = 0; i < GC.getNumUnitInfos(); ++i)
		{
			const CvUnitEntry* pInfo = GC.getUnitInfo((UnitTypes)i);
			if (pInfo)
				iStacking = max(iStacking, pInfo->GetNumberStackingUnits());
		}
		iMax = max(GD_INT_GET(PLOT_UNIT_LIMIT), GD_INT_GET(CITY_UNIT_LIMIT)) + iAdditional + iStacking;
	}
	return iMax;
}

// the bounds on CvPlot::GetNumEnemyUnitsAdjacent for one retreat plot as the game would count it. The lower bound holds
// known units the defender's side is sure to see; the upper adds those it might see and what could stand unseen.
static void CountRetreatEnemies(const CvPlot* pExit, const CvUnit* pDefender, const CvPlot* pDefenderPlot,
	const CvCombatPlacement& placement, const CvTacticalPosition& position, const SUnitIDValueContainer& hits, TeamTypes eOurTeam,
	int& iLower, int& iUpper)
{
	iLower = 0;
	iUpper = 0;
	const CvTeam& kTeam = GET_TEAM(pDefender->getTeam());
	const DomainTypes eDomain = pDefender->getDomainType();
	vector<SPlacedUnit> known, certainUnits;
	for (int i = 0; i < NUM_DIRECTION_TYPES; ++i)
	{
		const CvPlot* pPlot = plotDirection(pExit->getX(), pExit->getY(), (DirectionTypes)i);
		if (!pPlot)
			continue;

		GetKnownUnitsAt(placement, pPlot, position, hits, eOurTeam, known, &certainUnits);
		bool bSeen = false, bAskedSight = false;
		for (size_t j = 0; j < known.size(); ++j)
		{
			const CvUnit* pUnit = known[j].pUnit;
			if (!CvPlot::CountsAsAdjacentEnemy(pUnit, kTeam, eDomain, known[j].bEmbarked))
				continue;
			++iUpper;
			bool bCertain = false;
			for (size_t k = 0; !bCertain && k < certainUnits.size(); ++k)
				bCertain = certainUnits[k].pUnit == pUnit;
			if (!bCertain)
				continue;
			if (!bAskedSight)
			{
				bSeen = DefenderSideSees(pPlot, pDefender, pDefenderPlot, placement, position, hits, eOurTeam);
				bAskedSight = true;
			}
			if (bSeen)
				++iLower;
		}

		// unseen units of the defender's domain could stand on any plot that could hold them;
		// hovering units also count as adjacent enemies across water
		const bool bCouldHold = !pPlot->isRevealed(eOurTeam) || eDomain != DOMAIN_LAND || !pPlot->isWater() || MOD_API_HOVERING_UNITS;
		if (bCouldHold && !SeesEveryUnit(pPlot, eOurTeam))
			iUpper += MaxRetreatPlotUnits();
	}
}

// whether the defender could enter a revealed plot under fog, using only known terrain, its revealed improvement and the unit's rules
static bool CouldEnterFoggedPlot(const CvUnit* pDefender, const CvPlot* pDest, TeamTypes eObserver)
{
	if (pDefender->isCargo() && pDefender->getDomainType() != DOMAIN_AIR)
		return false;

	switch (pDefender->getDomainType())
	{
	case NO_DOMAIN:
		return true;
	case DOMAIN_LAND:
		if (!pDest->isWater())
			return true;
		{
			const ImprovementTypes eImprovement = pDest->getRevealedImprovementType(eObserver);
			const CvImprovementEntry* pInfo = eImprovement != NO_IMPROVEMENT ? GC.getImprovementInfo(eImprovement) : NULL;
			if (pInfo != NULL && pInfo->IsAllowsWalkWater())
				return true;
		}
		if (pDest->isIce())
			return true;
		if (pDefender->IsEmbarkDeepWater() && pDest->isShallowWater())
			return true;
		if (pDefender->isNoAttackInOcean() && pDest->isDeepWater())
			return false;
		return pDefender->canMoveAllTerrain();
	case DOMAIN_AIR:
		return true;
	case DOMAIN_SEA:
		if (pDest->isWater())
			return true;
		// a hidden city or improvement may allow it, so only a revealed improvement can rule the plot out
		if (!MOD_CORE_NO_NAVAL_RANGED_ATTACKS_FROM_CITIES)
			return true;
		if (!MOD_CORE_NO_NAVAL_RANGED_ATTACKS_FROM_CANALS)
		{
			const ImprovementTypes eImprovement = pDest->getRevealedImprovementType(eObserver);
			return eImprovement != NO_IMPROVEMENT && GC.getImprovementInfo(eImprovement)->IsMakesPassable();
		}
		return false;
	case DOMAIN_HOVER:
		return true;
	case DOMAIN_IMMOBILE:
		return false;
	}
	return true;
}

// the one plot a certain withdrawal must end on, judged from what our side knows, or NULL. The game takes the only legal
// plot, or the one with the fewest of the defender's enemies next to it. Its later tie breaks are never predicted.
static const CvPlot* PredictRetreatPlot(const CvUnit* pDefender, const CvPlot* pFrom, const CvPlot* pTarget,
	const CvCombatPlacement& placement, SNeighborhoodCache& cache, const CvTacticalPosition& position,
	const SUnitIDValueContainer& hits, TeamTypes eOurTeam)
{
	const CvPlot* apExit[3];
	bool abVisiblyLegal[3];
	int iExits = 0;
	const int direction = directionXY(pFrom, pTarget);
	vector<SPlacedUnit> known, certainUnits;
	for (int i = 0; i < NUM_DIRECTION_TYPES; ++i)
	{
		const bool away = i == direction || (i + 1) % NUM_DIRECTION_TYPES == direction || (direction + 1) % NUM_DIRECTION_TYPES == i;
		const CvPlot* pDest = away ? plotDirection(pTarget->getX(), pTarget->getY(), (DirectionTypes)i) : NULL;
		if (!pDest)
			continue;

		bool bVisiblyLegal = false;
		if (!pDest->isVisible(eOurTeam))
		{
			// only known terrain, improvement and city facts can rule out a plot under fog
			if (pDest->isRevealed(eOurTeam) && (!CouldEnterFoggedPlot(pDefender, pDest, eOurTeam) || pDest->isImpassable(pDefender->getTeam())))
				continue;
		}
		else
		{
			if (!pDefender->isNativeDomain(pDest))
				continue;
			GetKnownUnitsAt(placement, pDest, position, hits, eOurTeam, known, &certainUnits);
			if (!SeesEveryUnit(pDest, eOurTeam))
			{
				// Something may stand here unseen, but a known enemy of the defender already rules the plot out
				bool bBlocked = false;
				for (size_t j = 0; !bBlocked && j < certainUnits.size(); ++j)
					bBlocked = CvPlot::IsEnemyUnitFor(certainUnits[j].pUnit, pDefender->getTeam(), true);
				if (bBlocked)
					continue;
			}
			else if (!cache.blocksRetreat(pDefender, pDest, known, CvUnit::MOVEFLAG_DESTINATION | CvUnit::MOVEFLAG_NO_EMBARK))
				bVisiblyLegal = true;
			// Blocked only by a unit that may be dead leaves the plot possible
			else if (certainUnits.size() == known.size() ||
				cache.blocksRetreat(pDefender, pDest, certainUnits, CvUnit::MOVEFLAG_DESTINATION | CvUnit::MOVEFLAG_NO_EMBARK))
				continue;
		}

		apExit[iExits] = pDest;
		abVisiblyLegal[iExits] = bVisiblyLegal;
		++iExits;
	}

	// a sole exit needs no count
	if (iExits == 1)
		return abVisiblyLegal[0] ? apExit[0] : NULL;

	int aiLower[3], aiUpper[3];
	for (int i = 0; i < iExits; ++i)
		CountRetreatEnemies(apExit[i], pDefender, pTarget, placement, position, hits, eOurTeam, aiLower[i], aiUpper[i]);
	for (int i = 0; i < iExits; ++i)
	{
		bool bFewest = abVisiblyLegal[i];
		for (int j = 0; bFewest && j < iExits; ++j)
			bFewest = j == i || aiUpper[i] < aiLower[j];
		if (bFewest)
			return apExit[i];
	}
	return NULL;
}

// check the promotion restrictions used by DoLocationPromotions without granting anything
static bool GainsLocationPromotion(const CvUnit* unit, int id)
{
	if (id == NO_PROMOTION || unit->getNegatorPromotion() == id || unit->isHasPromotion((PromotionTypes)id))
		return false;
	const CvPromotionEntry* info = GC.getPromotionInfo((PromotionTypes)id);
	return info && (!info->IsBarbarianOnly() || unit->isBarbarian()) &&
		(!info->IsCityStateOnly() || GET_PLAYER(unit->getOwner()).isMinorCiv()) &&
		unit->getUnitInfo().GetUnitCombatType() != NO_UNITCOMBAT &&
		::IsPromotionValidForUnitCombatType((PromotionTypes)id, unit->getUnitType());
}

// a temporary grant may also expire when leaving the original plot
static bool LosesLocationPromotion(const CvUnit* unit, int id)
{
	return id != NO_PROMOTION && unit->isHasPromotion((PromotionTypes)id) && GC.getPromotionInfo((PromotionTypes)id)->IsLostOnMove();
}

// whether moving between these plots changes promotions on arrival or departure
static bool ChangesLocationPromotions(const CvUnit* unit, const CvPlot* from, const CvPlot* to, TeamTypes observer)
{
	const ImprovementTypes oldImprovement = from->getImprovementType();
	const ImprovementTypes improvement = to->getImprovementType();
	if (improvement != NO_IMPROVEMENT)
	{
		const CvImprovementEntry* info = GC.getImprovementInfo(improvement);
		if ((!info->IsOwnerOnly() || to->getOwner() == unit->getOwner()) && GainsLocationPromotion(unit, info->GetUnitFreePromotion()))
			return true;
	}
	if (oldImprovement != NO_IMPROVEMENT && oldImprovement != improvement &&
		LosesLocationPromotion(unit, GC.getImprovementInfo(oldImprovement)->GetUnitFreePromotion()))
		return true;
	if (from->getFeatureType() != NO_FEATURE && from->getFeatureType() != to->getFeatureType() &&
		LosesLocationPromotion(unit, GC.getFeatureInfo(from->getFeatureType())->getLocationUnitFreePromotion()))
		return true;
	if (from->getTerrainType() != to->getTerrainType() &&
		LosesLocationPromotion(unit, GC.getTerrainInfo(from->getTerrainType())->getLocationUnitFreePromotion()))
		return true;

	for (int i = -1; i < NUM_DIRECTION_TYPES; ++i)
	{
		const CvPlot* plot = i < 0 ? to : plotDirection(to->getX(), to->getY(), (DirectionTypes)i);
		if (!plot)
			continue;
		if (!plot->isRevealed(observer))
			return true;
		if (plot->getFeatureType() != NO_FEATURE)
		{
			CvFeatureInfo* feature = GC.getFeatureInfo(plot->getFeatureType());
			if (GainsLocationPromotion(unit, i < 0 ? feature->getLocationUnitFreePromotion() : feature->getAdjacentUnitFreePromotion()))
				return true;
		}
		TerrainTypes terrain[] = { plot->getTerrainType(), plot->isHills() ? TERRAIN_HILL : (plot->isMountain() ? TERRAIN_MOUNTAIN : NO_TERRAIN) };
		for (int j = 0; j < 2; ++j)
		{
			if (terrain[j] == NO_TERRAIN || (plot->isWater() && plot->isLake()))
				continue;
			CvTerrainInfo* info = GC.getTerrainInfo(terrain[j]);
			if (GainsLocationPromotion(unit, i < 0 ? info->getLocationUnitFreePromotion() : info->getAdjacentUnitFreePromotion()))
				return true;
		}
	}
	return false;
}

// whether a plan can move a unit between these plots without a change it does not model
static bool IsPlainMove(const CvUnit* pUnit, const CvPlot* pFrom, const CvPlot* pTo, TeamTypes observer)
{
	if (pUnit->hasCargo() || pUnit->IsGarrisoned() || ChangesLocationPromotions(pUnit, pFrom, pTo, observer))
		return false;
	if (pFrom->needsEmbarkation(pUnit) != pTo->needsEmbarkation(pUnit) || pTo->isCity() || pTo->isGoody(pUnit->getTeam()))
		return false;
	if (!pUnit->isBarbarian() && pTo->getImprovementType() == GD_INT_GET(BARBARIAN_CAMP_IMPROVEMENT))
		return false;
	// damage, concealment, conversion and promotions that follow the move
	if (pUnit->getAoEDamageOnMove() != 0 || pUnit->isGiveInvisibility() || pUnit->isConvertUnit() ||
		pUnit->getUnitInfo().GetFriendlyLandsPromotion() != NO_PROMOTION)
		return false;
	if (pUnit->getPillageBonusStrengthPercent() != 0 && pFrom->IsImprovementPillaged() != pTo->IsImprovementPillaged())
		return false;
	// the Warsaw Pact trait gives its enemies a promotion by territory
	if (pFrom->getOwner() != pTo->getOwner())
	{
		const std::vector<PlayerTypes>& enemies = GET_PLAYER(pUnit->getOwner()).GetPlayersAtWarWith();
		for (size_t i = 0; i < enemies.size(); ++i)
		{
			const CvPlayerTraits* pTraits = GET_PLAYER(enemies[i]).GetPlayerTraits();
			if (pTraits->IsWarsawPact() && pTraits->GetEnemyWarSawPactPromotion() != NO_PROMOTION)
				return false;
		}
	}
	return true;
}

// whether the plan can show this defender on another plot. Units it supports or covers from where it stands are read
// from their live plots, as is what it carries.
static bool IsMovableDefender(const CvUnit* pDefender)
{
	if (pDefender->hasCargo() || pDefender->getInvisibleType() != NO_INVISIBLE || pDefender->fortifyModifier() != 0)
		return false;

	const CvPlayer& kOwner = GET_PLAYER(pDefender->getOwner());
	const std::vector<SAreaEffectUnitInfo>& providers = kOwner.GetAreaEffectUnits();
	for (size_t i = 0; i < providers.size(); ++i)
		if (providers[i].iUnitID == pDefender->GetID())
			return false;
	const std::vector< std::pair<int, int> >& promoters = kOwner.GetAreaEffectPromotionUnits();
	for (size_t i = 0; i < promoters.size(); ++i)
		if (promoters[i].first == pDefender->GetID())
			return false;
	return true;
}

// the retreat plot the plan can follow this withdrawal to, or -1 to restart. Every legal exit is ranked before asking
// whether the plan can show the winner.
static int GetPredictedEscapePlot(const CvUnit* pAttacker, const CvPlot* pFrom, const CvUnit* pDefender, const CvPlot* pTarget,
	const CvCombatPlacement& placement, SNeighborhoodCache& cache, const CvTacticalPosition& position,
	const SUnitIDValueContainer& hits, const STacticalAssignment& row)
{
	// a possible capture leaves the board open
	if (!position.predictsEscapes() || row.escape == STacticalAssignment::EITHER)
		return -1;

	const TeamTypes eOurTeam = pAttacker->getTeam();
	const CvPlot* pDest = PredictRetreatPlot(pDefender, pFrom, pTarget, placement, cache, position, hits, eOurTeam);
	if (!pDest || !position.getTactPlot(pDest->GetPlotIndex()))
		return -1;

	// anything staying with the defender or waiting at its destination would be checked again by the game
	vector<SPlacedUnit> known;
	GetKnownUnitsAt(placement, pTarget, position, hits, eOurTeam, known);
	for (size_t i = 0; i < known.size(); ++i)
		if (known[i].pUnit != pDefender)
			return -1;
	GetKnownUnitsAt(placement, pDest, position, hits, eOurTeam, known);
	if (!known.empty())
		return -1;

	if (!IsMovableDefender(pDefender) || !IsPlainMove(pDefender, pTarget, pDest, eOurTeam))
		return -1;
	if (row.escape == STacticalAssignment::ADVANCE && !IsPlainMove(pAttacker, pFrom, pTarget, eOurTeam))
		return -1;
	return pDest->GetPlotIndex();
}

// Returns true when the defender is certain to withdraw, and then replaces the exchange with the support-only outcome.
// Retreat directions count toward the chance separately from legal destinations; the map edge counts only for the chance.
// Blockers are the units our side knows, and only a plot we see can establish a legal destination. No capture is rolled.
static bool ForecastWithdrawal(const CvUnit* attacker, const CvPlot* from, const CvUnit* defender, const CvPlot* target,
	const CvTacticalPosition* position, int shot, int& hit, STacticalAssignment& row, SUnitIDValueContainer& hp)
{
	if (shot < 0 || (defender->isEmbarked() && defender->getDomainType() == DOMAIN_LAND))
		return false;
	// a predicted escape has used up this turn's withdrawal
	if (MOD_BALANCE_VP && position && position->hasEscape() && position->hasMovedDefender(defender))
		return false;

	SNeighborhoodCache cache;
	CvCombatPlacement placement;
	if (position)
		placement.bind(*position, cache);
	placement.setAttacker(attacker, from);
	vector<SPlacedUnit> stack, units;
	placement.getUnitsAt(target, stack);
	KeepKnownUnits(stack, attacker->getTeam());
	const bool moved = attacker->hasMoved() || from != attacker->plot() ||
		(position && shot > 0 && position->getLatestMoveAssignment(attacker->GetID()));
	const int left = defender->GetCurrHitPoints() - (position ? position->GetUnitDamage(defender->GetID()) : 0);
	// native combat limits the shot to the HP the defender has left before it deals tile and splash damage
	const int landed = max(0, min(shot, left));
	const int tile = moved ? 0 : min(landed, attacker->GetTileDamageIfNotMoved());
	const int splash = min(landed, attacker->getSplashDamage());
	SUnitIDValueContainer hits, remaining;
	SupportCasualties(stack, attacker, defender, tile, false, position, hits, remaining);

	int open = 0;
	bool legal = false;
	const int direction = directionXY(from, target);
	for (int i = 0; i < NUM_DIRECTION_TYPES; ++i)
	{
		const bool away = i == direction || (i + 1) % NUM_DIRECTION_TYPES == direction || (direction + 1) % NUM_DIRECTION_TYPES == i;
		if (!away && !splash)
			continue;
		const CvPlot* dest = plotDirection(target->getX(), target->getY(), (DirectionTypes)i);
		if (!dest)
		{
			if (away)
				++open;
			continue;
		}
		placement.getUnitsAt(dest, units);
		KeepKnownUnits(units, attacker->getTeam());
		if (splash && attacker->canEverRangeStrikeAt(dest->getX(), dest->getY(), from, false))
			SupportCasualties(units, attacker, defender, splash, true, position, hits, remaining);
		if (!away)
			continue;
		// an unrevealed plot's terrain and cities are unknown, so it cannot raise the chance
		if (!dest->isVisible(attacker->getTeam()) ||
			cache.blocksRetreat(defender, dest, units, CvUnit::MOVEFLAG_DESTINATION | CvUnit::MOVEFLAG_NO_EMBARK))
			continue;
		++open;
		if (!defender->isNativeDomain(dest))
			continue;
		bool together = true;
		if (MOD_CORE_CIVILIANS_RETREAT_WITH_MILITARY)
			for (size_t j = 0; j < stack.size() && together; ++j)
			{
				const CvUnit* escort = stack[j].pUnit;
				if (escort != defender)
					together = !cache.blocksRetreat(escort, dest, units, CvUnit::MOVEFLAG_DESTINATION) &&
						!(stack[j].bEmbarked ? escort->isNativeDomain(dest) : cache.blocksRetreat(escort, dest, units, CvUnit::MOVEFLAG_NO_EMBARK));
			}
		legal |= together;
	}
	if (!legal)
		return false;
	const int chance = defender->GetWithdrawChanceForExits(open, attacker->baseMoves(from->needsEmbarkation(attacker)));
	const int support = shot + tile;
	STacticalAssignment::Escape escape = STacticalAssignment::ADVANCE;
	if (hit - shot >= left - support && attacker->IsCaptureDefeatedEnemy() &&
		attacker->getDomainType() == defender->getDomainType() && !defender->GetCannotBeCaptured())
		escape = STacticalAssignment::EITHER;
	if (from->isFortification(attacker->getTeam()))
		escape = STacticalAssignment::STAY;
	for (size_t i = 0; i < stack.size(); ++i)
		if (stack[i].pUnit != defender && stack[i].pUnit->IsCanDefend())
			escape = STacticalAssignment::STAY;
	// Vox Deorum: observations weigh an uncertain retreat by its chance; the plan only follows a certain one
	if (chance > 0 && support < left)
	{
		row.iWithdrawChance = (short)min(chance, 100);
		row.iWithdrawSupport = (short)support;
		// GetCaptureChance takes non-const units but changes neither
		row.iWithdrawAdvance = escape == STacticalAssignment::STAY ? 0 : escape == STacticalAssignment::ADVANCE ? 100 :
			(short)(100 - range(const_cast<CvUnit*>(attacker)->GetCaptureChance(const_cast<CvUnit*>(defender)), 0, 100));
	}
	if (chance <= 90)
		return false;

	if (support < left)
	{
		row.escapeOwner = defender->getOwner();
		row.escapeID = defender->GetID();
		row.escape = escape;
		if (position)
			row.iEscapePlotIndex = (short)GetPredictedEscapePlot(attacker, from, defender, target, placement, cache, *position, hits, row);
	}
	hit = support;
	row.unitDamage.swap(hits);
	hp.swap(remaining);
	hp.SetValue(defender->GetID(), left);
	return true;
}

// A distant melee attacker strikes from the plot its path reaches just before the target.
const CvPlot* TacticalAIHelpers::GetAttackOriginPlot(const CvUnit* pAttacker, const CvPlot* pTarget)
{
	const CvPlot* pFrom = pAttacker->plot();
	if (plotDistance(pFrom->getX(), pFrom->getY(), pTarget->getX(), pTarget->getY()) <= 1)
		return pFrom;

	SPathFinderUserData data(pAttacker, 0, 1);
	SPath path = GC.GetPathFinder().GetPath(pFrom, pTarget, data);
	return path.length() < 2 ? NULL : path.get(path.length() - 2);
}

// The withdrawal forecast for callers that only score damage, without a search position.
bool TacticalAIHelpers::ForecastLiveWithdrawal(const CvUnit* pAttacker, const CvPlot* pFrom, const CvUnit* pDefender, int iSupportShotDamage, int& iTotalDamage)
{
	STacticalAssignment row;
	SUnitIDValueContainer hp;
	return ForecastWithdrawal(pAttacker, pFrom, pDefender, pDefender->plot(), NULL, iSupportShotDamage, iTotalDamage, row, hp);
}

// Only commit a wounded pursuer when the attack can finish the enemy.
bool TacticalAIHelpers::KillLoneEnemyIfPossible(CvUnit* pOurUnit, CvUnit* pEnemyUnit)
{
	if (!pOurUnit || !pEnemyUnit || pEnemyUnit->isDelayedDeath())
		return false;

	//aircraft are different
	if (pOurUnit->getDomainType()==DOMAIN_AIR || pEnemyUnit->getDomainType()==DOMAIN_AIR)
		return false;

	//see how the attack would go
	int iDamageDealt = 0;
	int iDamageReceived = 0;
	const CvPlot* from = pOurUnit->plot();
	const bool withdrawal = !pOurUnit->IsCanAttackRanged() && pEnemyUnit->getExtraWithdrawal() > 0;
	if (withdrawal)
	{
		from = TacticalAIHelpers::GetAttackOriginPlot(pOurUnit, pEnemyUnit->plot());
		if (!from)
			return false;
	}
	int shot = -1;
	iDamageDealt = TacticalAIHelpers::GetSimulatedDamageFromAttackOnUnit(pEnemyUnit, pOurUnit, pEnemyUnit->plot(), from,
		iDamageReceived, false, 0, 0, false, NULL, &shot);
	if (withdrawal && TacticalAIHelpers::ForecastLiveWithdrawal(pOurUnit, from, pEnemyUnit, shot, iDamageDealt))
		iDamageReceived = 0;

	//is it worth it? (take into account some randomness ...)
	if ( iDamageDealt-3 > pEnemyUnit->GetCurrHitPoints() && pOurUnit->GetCurrHitPoints()-iDamageReceived > 23 )
	{
		if (pOurUnit->IsCanAttackRanged())
		{
			//can we attack directly
			if (pOurUnit->canRangeStrikeAt(pEnemyUnit->getX(),pEnemyUnit->getY()))
			{
				pOurUnit->PushMission(CvTypes::getMISSION_RANGE_ATTACK(),pEnemyUnit->getX(),pEnemyUnit->getY());
				return true;
			}
			else if (pOurUnit->canRangeStrike())
			{
				//need to move and shoot
				bool bIgnoreLOS = pOurUnit->IsRangeAttackIgnoreLOS();
				const vector<CvPlot*>& vAttackPlots = GC.getMap().GetPlotsAtRangeX(pEnemyUnit->plot(), pOurUnit->GetRange(), false, !bIgnoreLOS);
				for (std::vector<CvPlot*>::const_iterator it = vAttackPlots.begin(); it != vAttackPlots.end(); ++it)
				{
					if (pOurUnit->TurnsToReachTarget(*it, CvUnit::MOVEFLAG_TURN_END_IS_NEXT_TURN, 1) == 0 && pOurUnit->canEverRangeStrikeAt(pEnemyUnit->getX(), pEnemyUnit->getY(), *it, false))
					{
						// PushMission might invalidate the iterator because of the shared buffer used in GetPlotsAtRangeX
						CvPlot* pPlot = *it;
						pOurUnit->PushMission(CvTypes::getMISSION_MOVE_TO(), pPlot->getX(), pPlot->getY(), CvUnit::MOVEFLAG_IGNORE_DANGER);
						//sometimes the unit takes an unexpected path
						if (pOurUnit->atPlot(*pPlot))
							pOurUnit->PushMission(CvTypes::getMISSION_RANGE_ATTACK(), pEnemyUnit->getX(), pEnemyUnit->getY());
						else
							OutputDebugString("pathfinding issue ...\n");
						return true;
					}
				}
			}
		}
		else //melee
		{
			if (pOurUnit->TurnsToReachTarget(pEnemyUnit->plot(),0,1)==0)
			{
				pOurUnit->PushMission(CvTypes::getMISSION_MOVE_TO(),pEnemyUnit->getX(),pEnemyUnit->getY());
				return true;
			}
		}
	}

	return false;
}

bool TacticalAIHelpers::IsSuicideMeleeAttack(const CvUnit * pAttacker, CvPlot * pTarget)
{
	//todo: add special code for air attacks!
	if (!pAttacker || !pTarget || pAttacker->IsCanAttackRanged() || pAttacker->getDomainType()==DOMAIN_AIR)
		return false;

	int iDamageReceived = 0;
	int iGarrisonDamage = 0;

	//if we're not adjacent we don't know the plot the attacker will use in the end
	CvPlot* pAttackerPlot = NULL;
	if (pAttacker->plot()->isAdjacent(pTarget))
		pAttackerPlot = pAttacker->plot();

	//unit attack or city attack?
	if (pTarget->isCity())
	{
		TacticalAIHelpers::GetSimulatedDamageFromAttackOnCity(pTarget->getPlotCity(), pAttacker, pAttackerPlot, iDamageReceived, iGarrisonDamage);
	}
	else
	{
		CvUnit* pDefender = pTarget->getBestDefender(NO_PLAYER, pAttacker->getOwner(), pAttacker);
		if (pDefender)
			TacticalAIHelpers::GetSimulatedDamageFromAttackOnUnit(pDefender, pAttacker, pTarget, pAttackerPlot, iDamageReceived);
		else
			return false;
	}

	//add some margin for randomness
	return (iDamageReceived+3 >= pAttacker->GetCurrHitPoints());
}

bool TacticalAIHelpers::CanKillTarget(const CvUnit* pAttacker, CvPlot* pTarget)
{
	if (!pAttacker || !pTarget)
		return false;

	CvCity* pTargetCity = pTarget->getPlotCity();
	if (pTargetCity)
	{
		if (!pAttacker->isEnemy(pTargetCity->getTeam()))
			return false;

		//shortcut
		if (pTargetCity->isInDangerOfFalling(true))
			return true;

		//see how an attack would go just in case
		int iDamageDealt = 0;
		int iDamageReceived = 0;
		int iGarrisonDamage = 0;
		iDamageDealt = TacticalAIHelpers::GetSimulatedDamageFromAttackOnCity(pTargetCity, pAttacker, pAttacker->plot(), iDamageReceived, iGarrisonDamage, true, 0, 0, 0, true);

		int iNumMelee = pTarget->GetNumFriendlyUnitsAdjacent(pAttacker->getTeam(), NO_DOMAIN, false, pAttacker);
		if (iNumMelee > 0)
		{
			// assume each melee unit does 1/4 of our damage
			iDamageDealt += iNumMelee * iDamageDealt / 4;
		}

		//ranged units can't capture themselves so we check for an adjacent melee unit
		if (pAttacker->IsCanAttackRanged())
		{
			if (iNumMelee == 0)
				return false;
		}
		else
		{
			//some melee units cannot capture either
			if (pAttacker->isNoCapture() && iNumMelee == 0)
				return false;
		}

		return iDamageDealt + pTargetCity->getDamage() >= pTargetCity->GetMaxHitPoints();
	}

	CvUnit* pDefender = pTarget->getVisibleEnemyDefender(pAttacker->getOwner());
	if (pDefender)
	{
		//see how the attack would go
		int iDamageDealt = 0;
		int iDamageReceived = 0;
		iDamageDealt = TacticalAIHelpers::GetSimulatedDamageFromAttackOnUnit(pDefender, pAttacker, pDefender->plot(), pAttacker->plot(), iDamageReceived, true, 0, 0, true);
		//no suicide attacks ...
		return iDamageDealt >= pDefender->GetCurrHitPoints() && (iDamageReceived == 0 || iDamageReceived < pAttacker->GetCurrHitPoints()-3);
	}

	return false;
}

vector<pair<CvPlot*, bool>> TacticalAIHelpers::GetTargetsInRange(const CvUnit * pUnit, bool bMustBeAbleToKill, bool bIncludeCivilians)
{
	vector<pair<CvPlot*, bool>> result;
	if (!pUnit)
		return result;

	ReachablePlots reachablePlots = pUnit->GetAllPlotsInReachThisTurn(true, true, false);
	for (ReachablePlots::const_iterator it = reachablePlots.begin(); it != reachablePlots.end(); ++it)
	{
		CvPlot* pPlot = GC.getMap().plotByIndexUnchecked(it->iPlotIndex);

		//only melee attacks here - ranged attacks are checked below
		bool bMilitaryTarget = (pPlot->isEnemyCity(*pUnit) && !pUnit->isNoCapture()) || pPlot->isEnemyUnit(pUnit->getOwner(), true, true);
		if (bMilitaryTarget && !pUnit->IsCanAttackRanged())
		{
			bool bCanKill = CanKillTarget(pUnit,pPlot);
			if (bMustBeAbleToKill && !bCanKill)
				continue;

			result.push_back( make_pair(pPlot,bCanKill) );
		}
		else if (bIncludeCivilians && pPlot->isEnemyUnit(pUnit->getOwner(), false, true))
			//we know the civilian is unescorted!
			result.push_back(make_pair(pPlot, true));
		else if (pPlot->getImprovementType() == GD_INT_GET(BARBARIAN_CAMP_IMPROVEMENT))
			//unoccupied barb camp?
			result.push_back(make_pair(pPlot, true));
	}

	if (pUnit->IsCanAttackRanged())
	{
		//for ranged every tile we can enter with movement left is a base for attack
		const vector<int> attackableTiles = TacticalAIHelpers::GetPlotsUnderRangedAttackFrom(pUnit,reachablePlots,true,false);
		for (vector<int>::const_iterator attackTile=attackableTiles.begin(); attackTile!=attackableTiles.end(); ++attackTile)
		{
			CvPlot* pAttackTile = GC.getMap().plotByIndexUnchecked(*attackTile);
			bool bCanKill = CanKillTarget(pUnit,pAttackTile);

			if (bMustBeAbleToKill && !bCanKill)
				continue;

			result.push_back(make_pair(pAttackTile, bCanKill));
		}
	}

	return result;
}

pair<int, int> TacticalAIHelpers::EstimateLocalUnitPower(const ReachablePlots& plotsToCheck, TeamTypes eTeamA, TeamTypes eTeamB, bool bMustBeVisibleToBoth)
{
	if (plotsToCheck.empty())
		return make_pair(0, 0);

	int iTeamAPower = 0;
	int iTeamBPower = 0;

	for (ReachablePlots::const_iterator it = plotsToCheck.begin(); it != plotsToCheck.end(); ++it)
	{
		CvPlot* pLoopPlot = GC.getMap().plotByIndexUnchecked(it->iPlotIndex);
		ASSERT(pLoopPlot != NULL, "plotByIndexUnchecked returned null - invalid plot index");

		if (bMustBeVisibleToBoth && !(pLoopPlot->isVisible(eTeamA) && pLoopPlot->isVisible(eTeamB)))
			continue;

		// If there are Units here, loop through them
		if (pLoopPlot->getNumUnits() > 0)
		{
			IDInfo* pUnitNode = pLoopPlot->headUnitNode();
			while (pUnitNode != NULL)
			{
				CvUnit* pLoopUnit = ::GetPlayerUnit(*pUnitNode);
				pUnitNode = pLoopPlot->nextUnitNode(pUnitNode);

				// Is a combat unit
				if (pLoopUnit && (pLoopUnit->IsCombatUnit() || pLoopUnit->getDomainType() == DOMAIN_AIR))
				{
					int iScale = pLoopUnit->isNativeDomain(pLoopPlot) ? 1 : 2;

					if (pLoopUnit->getTeam() == eTeamA)
						iTeamAPower += pLoopUnit->GetPower() / iScale;
					if (pLoopUnit->getTeam() == eTeamB)
						iTeamBPower += pLoopUnit->GetPower() / iScale;
				}
			}
		}
	}

	return pair<int, int>(iTeamAPower,iTeamBPower);
}

//could we see additional plot when the unit moves to the test plot?
int TacticalAIHelpers::CountAdditionallyVisiblePlots(CvUnit * pUnit, CvPlot * pTestPlot)
{
	if (!pUnit || !pTestPlot)
		return 0;

	int iCount = 0;
	for (int iRange = 2; iRange <= pUnit->visibilityRange(); iRange++)
	{
		const vector<CvPlot*>& vPlots = GC.getMap().GetPlotsAtRangeX(pTestPlot, iRange, true, true);
		for (size_t i = 0; i < vPlots.size(); i++)
			if (vPlots[i] && !vPlots[i]->isVisible(pUnit->getTeam())) //we already know that would have line of sight
				iCount++;
	}
	
	return iCount;
}

//convenience
bool isCombatUnit(eUnitMovementStrategy eMoveType) { return eMoveType == MS_FIRSTLINE || eMoveType == MS_SECONDLINE || eMoveType == MS_THIRDLINE; }
bool isEmbarkedUnit(eUnitMovementStrategy eMoveType) { return eMoveType == MS_EMBARKED; }
bool isSupportUnit(eUnitMovementStrategy eMoveType) { return eMoveType == MS_SUPPORT; }

//Unbelievable bad logic but taken like this from CvUnitCombat
bool AttackEndsTurn(const CvUnit* pUnit, int iNumAttacksLeft)
{
	return !pUnit->canMoveAfterAttacking() && !pUnit->isRangedSupportFire() && iNumAttacksLeft<2;
}

// Vox Deorum: not static, so the VDRL policy readers can call it through CvTacticalSearchShared.h
int NumAttacksForUnit(int iMovesLeft, int iMaxAttacks, bool bFreeAttackMoves)
{
	return bFreeAttackMoves ? max(0, iMaxAttacks) : max(0, min( (iMovesLeft+GD_INT_GET(MOVE_DENOMINATOR)-1)/GD_INT_GET(MOVE_DENOMINATOR), iMaxAttacks ));
}

CvTacticalPlot::eTactPlotDomain DomainForUnit(const CvUnit* pUnit)
{
	if (!pUnit)
		return CvTacticalPlot::TD_BOTH;

	switch (pUnit->getDomainType())
	{
	case DOMAIN_LAND:
		return CvTacticalPlot::TD_LAND;
	case DOMAIN_SEA:
		return CvTacticalPlot::TD_SEA;
	default:
		return CvTacticalPlot::TD_BOTH;
	}
}

size_t CDangerCache::Probe(const DefendKey& key) const
{
	DefendKeyHash hash;
	size_t iMask = slots.size() - 1;
	size_t i = hash(key) & iMask;

	//a stale slot is empty in the current generation, so the probe stops there
	while (slots[i].iGeneration == iGeneration && !(slots[i].key == key))
		i = (i + 1) & iMask;

	return i;
}

void CDangerCache::Resize(size_t iNewSize)
{
	std::vector<Slot> oldSlots(iNewSize);
	oldSlots.swap(slots);

	for (size_t i = 0; i < oldSlots.size(); ++i)
	{
		if (oldSlots[i].iGeneration == iGeneration)
			slots[Probe(oldSlots[i].key)] = oldSlots[i];
	}
}

void CDangerCache::clear()
{
	coverage.clear();
	//older generations become stale; only a wrap needs to visit the slots
	++iGeneration;
	if (iGeneration == 0)
	{
		for (size_t i = 0; i < slots.size(); ++i)
			slots[i].iGeneration = 0;
		attackDamage.clear();
		iGeneration = 1;
	}
	iSize = 0;
}

// During a tactical search the board is fixed, so the attacker and target plot determine
// range and origin. Compare the full key: a hash collision only evicts the old forecast.
int CDangerCache::getAttackDamage(const CvUnit* pDefender, const CvUnit* pAttacker, const CvPlot* pPlot, const CvPlot* pFrom, int& iReceived, int iAttackerDamage, int iDefenderDamage)
{
	const unsigned int bits = 13;
	if (attackDamage.empty())
		attackDamage.resize(1u << bits, DamageEntry());

	const unsigned int hash = pAttacker->GetID() * 2654435761u + pDefender->GetID() * 2246822519u
		+ pPlot->GetPlotIndex() * 3266489917u + iAttackerDamage * 668265263u + iDefenderDamage * 374761393u;
	DamageEntry& entry = attackDamage[hash >> (32 - bits)];
	if (entry.iGeneration == iGeneration && entry.pAttacker == pAttacker && entry.pDefender == pDefender && entry.pPlot == pPlot
		&& entry.iAttackerDamage == iAttackerDamage && entry.iDefenderDamage == iDefenderDamage)
	{
		iReceived = entry.iReceived;
		return entry.iDealt;
	}

	const int iDealt = TacticalAIHelpers::GetSimulatedDamageFromAttackOnUnit(pDefender, pAttacker, pPlot, pFrom, iReceived, false, iAttackerDamage, iDefenderDamage, true);
	DamageEntry fresh = { pAttacker, pDefender, pPlot, iAttackerDamage, iDefenderDamage, iDealt, iReceived, iGeneration };
	entry = fresh;
	return iDealt;
}

void CDangerCache::storeDanger(int iDefenderId, int iDefenderPlot, int iPrevDamage, const SUnitIDValueContainer& unitDamageDealt, const PlannedEnemyContainer& moved, int iDanger, int iAirDamage)
{
	DefendKey key;
	key.iDefenderId = iDefenderId;
	key.iPlotId = iDefenderPlot;
	key.iPrevDamage = iPrevDamage;
	key.iDamageHash = unitDamageDealt.GetHash();
	key.moved = moved;

	if (slots.empty())
		Resize(64);

	size_t i = Probe(key);
	if (slots[i].iGeneration == iGeneration)
	{
		slots[i].iDanger = iDanger;
		slots[i].iAirDamage = iAirDamage;
		return;
	}

	//grow before the new entry reaches 75% load
	if (iSize + 1 >= slots.size() - slots.size() / 4)
	{
		Resize(slots.size() * 2);
		i = Probe(key);
	}

	slots[i].key = key;
	slots[i].iDanger = iDanger;
	slots[i].iAirDamage = iAirDamage;
	slots[i].iGeneration = iGeneration;
	++iSize;
}

bool CDangerCache::findDanger(int iDefenderId, int iDefenderPlot, int iPrevDamage, const SUnitIDValueContainer& unitDamageDealt, const PlannedEnemyContainer& moved, int& iDanger, int& iAirDamage) const
{
	DefendKey key;
	key.iDefenderId = iDefenderId;
	key.iPlotId = iDefenderPlot;
	key.iPrevDamage = iPrevDamage;
	key.iDamageHash = unitDamageDealt.GetHash();
	key.moved = moved;

	if (!slots.empty())
	{
		size_t i = Probe(key);
		if (slots[i].iGeneration == iGeneration)
		{
			iDanger = slots[i].iDanger;
			iAirDamage = slots[i].iAirDamage;
			gDangerCacheHit++;
			return true;
		}
	}

	iDanger = 0;
	iAirDamage = 0;
	gDangerCacheMiss++;
	return false;
}

void CAttackCache::clear()
{
	attackStats.clear();
}

void CAttackCache::storeAttack(int iAttackerId, int iAttackerPlot, int iDefenderId, int iGarrisonId, int iPrevSelfDamage, int iPrevUnitDamage, int iPrevCityDamage, const SCombatNeighborhood& neighborhood, int iUnitDamageDealt, int iCityDamageDealt, int iDamageTaken)
{
	AttackKey key;
	key.iAttackerId = iAttackerId;
	key.iAttackerPlot = iAttackerPlot;
	key.iDefenderId = iDefenderId;
	key.iGarrisonId = iGarrisonId;
	key.iPrevSelfDamage = iPrevSelfDamage;
	key.iPrevUnitDamage = iPrevUnitDamage;
	key.iPrevCityDamage = iPrevCityDamage;
	key.neighborhood = neighborhood;

	AttackResult& result = attackStats[key];
	result.iUnitDamageDealt = iUnitDamageDealt;
	result.iCityDamageDealt = iCityDamageDealt;
	result.iDamageTaken = iDamageTaken;
}

bool CAttackCache::findAttack(int iAttackerId, int iAttackerPlot, int iDefenderId, int iGarrisonId, int iPrevSelfDamage, int iPrevUnitDamage, int iPrevCityDamage, const SCombatNeighborhood& neighborhood, int& iUnitDamageDealt, int& iCityDamageDealt, int& iDamageTaken) const
{
	AttackKey key;
	key.iAttackerId = iAttackerId;
	key.iAttackerPlot = iAttackerPlot;
	key.iDefenderId = iDefenderId;
	key.iGarrisonId = iGarrisonId;
	key.iPrevSelfDamage = iPrevSelfDamage;
	key.iPrevUnitDamage = iPrevUnitDamage;
	key.iPrevCityDamage = iPrevCityDamage;
	key.neighborhood = neighborhood;

	std::tr1::unordered_map<AttackKey, AttackResult, AttackKeyHash>::const_iterator it =
		attackStats.find(key);

	if (it != attackStats.end())
	{
		iUnitDamageDealt = it->second.iUnitDamageDealt;
		iCityDamageDealt = it->second.iCityDamageDealt;
		iDamageTaken = it->second.iDamageTaken;
		gAttackCacheHit++;
		return true;
	}

	iUnitDamageDealt = 0;
	iCityDamageDealt = 0;
	iDamageTaken = 0;
	gAttackCacheMiss++;
	return false;
}

const ReachablePlots& CvBasePosition::getReachablePlotsForUnit(const SUnitStats& unit) const
{
	static ReachablePlots emptyResult;

	TCachedMovePlots::const_iterator result = gReachablePlotsLookup.find(SPathFinderStartPos(unit, freedPlots.read(), plannedEnemies, SPathFinderStartPos::LookupOnly()));
	if (result != gReachablePlotsLookup.end())
		return result->second;

	return emptyResult;
}

//do we have to stop now
bool CvBasePosition::isExhausted() const
{
	return availableUnits.read().empty();
}


bool CvBasePosition::plotHasAssignmentOfType(int iToPlotIndex, eUnitAssignmentType assignmentType) const
{
	const vector<STacticalAssignment>& assignedMoves_r = assignedMoves.read();
	for (size_t i = nFirstInterestingAssignment; i < assignedMoves_r.size(); i++)
	{
		const STacticalAssignment& a = assignedMoves_r[i];
		if (a.iToPlotIndex == iToPlotIndex && a.eAssignmentType == assignmentType)
			return true;
	}

	return false;
}


const SUnitStats* CvBasePosition::getAvailableUnitStats(int iUnitID) const
{
	const vector<SUnitStats>& availableUnits_r = availableUnits.read();
	for (vector<SUnitStats>::const_iterator it = availableUnits_r.begin(); it != availableUnits_r.end(); ++it)
		if (it->iUnitID == iUnitID)
			return &(*it);

	return NULL;
}

const SUnitStats* CvBasePosition::GetUnitStats(int iUnitID) const
{
	const vector<SUnitStats>& availableUnits_r = availableUnits.read();
	for (vector<SUnitStats>::const_iterator it = availableUnits_r.begin(); it != availableUnits_r.end(); ++it)
		if (it->iUnitID == iUnitID)
			return &(*it);

	const vector<SUnitStats>& notQuiteFinishedUnits_r = notQuiteFinishedUnits.read();
	for (vector<SUnitStats>::const_iterator it = notQuiteFinishedUnits_r.begin(); it != notQuiteFinishedUnits_r.end(); ++it)
		if (it->iUnitID == iUnitID)
			return &(*it);

	const vector<SUnitStats>& finishedUnits_r = finishedUnits.read();
	for (vector<SUnitStats>::const_iterator it = finishedUnits_r.begin(); it != finishedUnits_r.end(); ++it)
		if (it->iUnitID == iUnitID)
			return &(*it);

	return NULL;
}

// Lists the search units this position has killed or moved off their live plots. A unit it doesn't list,
// including one the search doesn't plan, stands where the live board shows it.
void CvTacticalPosition::getRelocatedUnits(UnitRelocations& relocations) const
{
	relocations.clear();
	const vector<SUnitStats>* lists[] = { &availableUnits.read(), &notQuiteFinishedUnits.read(), &finishedUnits.read() };
	for (int iList = 0; iList < 3; iList++)
	{
		for (vector<SUnitStats>::const_iterator it = lists[iList]->begin(); it != lists[iList]->end(); ++it)
		{
			const CvUnit* pUnit = it->pUnit;
			if (pUnit->isDelayedDeath() || it->iSelfDamage >= pUnit->GetCurrHitPoints())
				relocations.push_back(std::make_pair(pUnit, static_cast<const CvPlot*>(NULL)));
			else if (it->iPlotIndex != pUnit->plot()->GetPlotIndex())
				relocations.push_back(std::make_pair(pUnit, static_cast<const CvPlot*>(GC.getMap().plotByIndexUnchecked(it->iPlotIndex))));
		}
	}
}

const STacticalAssignment* CvBasePosition::getInitialAssignment(int iUnitID) const
{
	const vector<STacticalAssignment>& assignedMoves_r = assignedMoves.read();
	for (vector<STacticalAssignment>::const_iterator it = assignedMoves_r.begin(); it != assignedMoves_r.end(); ++it)
		if (it->iUnitID == iUnitID && it->eAssignmentType == A_INITIAL)
			return &(*it);

	return NULL;
}

STacticalAssignment* CvBasePosition::getInitialAssignmentMutable(int iUnitID)
{
	vector<STacticalAssignment>& assignedMoves_w = assignedMoves.write();
	for (vector<STacticalAssignment>::iterator it = assignedMoves_w.begin(); it != assignedMoves_w.end(); ++it)
		if (it->iUnitID == iUnitID && it->eAssignmentType == A_INITIAL)
			return &(*it);

	return NULL;
}

const STacticalAssignment* CvBasePosition::getLatestMoveAssignment(int iUnitID) const
{
	const vector<STacticalAssignment>& assignedMoves_r = assignedMoves.read();
	for (size_t i = assignedMoves_r.size(); i-- > nFirstInterestingAssignment;)
		if (assignedMoves_r[i].iUnitID == iUnitID)
		{
			eUnitAssignmentType eAssignment = assignedMoves_r[i].eAssignmentType;
			if (eAssignment == A_MOVE || eAssignment == A_MOVE_SWAP || eAssignment == A_CAPTURE || eAssignment == A_MOVE_FORCED
				|| eAssignment == A_MOVE_SWAP_REVERSE || eAssignment == A_MOVE_DOUBLE || assignedMoves_r[i].advances())
				return &(assignedMoves_r[i]);
		}

	return NULL;
}

const STacticalAssignment* CvBasePosition::getLatestAssignment(int iUnitID) const
{
	const vector<STacticalAssignment>& assignedMoves_r = assignedMoves.read();
	for (vector<STacticalAssignment>::const_reverse_iterator it = assignedMoves_r.rbegin(); it != assignedMoves_r.rend(); ++it)
		if (it->iUnitID == iUnitID)
			return &(*it);

	return NULL;
}


//try to detect simple permutations in the unit assigments which result in equivalent results
//the caller knows that the first nShared assignments are the same in both positions, so they are not compared
static bool positionIsEquivalent(const CvBasePosition* ref, const CvBasePosition* other, size_t nShared)
{
	const size_t nFirst = max(nShared, ref->getFirstInterestingAssignment());

	//self comparison is false by definition!
	if (ref == other)
		return false;

	//"ref" is the new position we are evaluating. the "other" may already have finish moves tacked on, so size may be larger!
	if (ref->GetNumAssignments() > other->GetNumAssignments())
		return false;

	//now check the scores (ignoring any extra moves in other)
	int iRefScore = 0;
	int iOtherScore = 0;
	for (size_t i = nFirst; i < ref->GetNumAssignments(); i++)
	{
		iRefScore += ref->GetAssignment(i).Score();
		iOtherScore += other->GetAssignment(i).Score();
	}
	if (iRefScore != iOtherScore)
		return false;

	//now check for simple (A.B -> B.A) and less simple (A.B.C -> C.A.B | B.C.A), (A.B.C.D -> D.A.B.C | C.D.A.B | B.C.D.A ) permutations
	size_t A = INT_MAX;
	size_t B = INT_MAX;
	size_t C = INT_MAX;
	size_t D = INT_MAX;
	bool mismatch = false;
	//the "other" may have more moves assigned but they should all be of type FINISH ...
	//for performance do the iteration in reverse; we expect the differences at the end
	for (size_t i = ref->GetNumAssignments(); i-- > nFirst; )
	{
		//ignore matching elements
		if (ref->GetAssignment(i) == other->GetAssignment(i))
			continue;

		//remember where the differences occurred
		if (A == INT_MAX)
			A = i;
		else if (B == INT_MAX)
			B = i;
		else if (C == INT_MAX)
			C = i;
		else if (D == INT_MAX)
			D = i;

		//if we found two differences, check if the elements are flipped
		if (A != INT_MAX && B != INT_MAX)
		{
			//simple flip?
			if (C == INT_MAX)
			{
				if (ref->GetAssignment(A) == other->GetAssignment(B) && ref->GetAssignment(B) == other->GetAssignment(A))
				{
					//go on checking
					A = INT_MAX;
					B = INT_MAX;
				}
				else
				{
					//check for a three-element permutation before giving up
				}
			}
			else //C != INT_MAX
			{
				if (D == INT_MAX)
				{
					bool CAB = ref->GetAssignment(A) == other->GetAssignment(C) &&
						ref->GetAssignment(B) == other->GetAssignment(A) &&
						ref->GetAssignment(C) == other->GetAssignment(B);
					bool BCA = ref->GetAssignment(A) == other->GetAssignment(B) &&
						ref->GetAssignment(B) == other->GetAssignment(C) &&
						ref->GetAssignment(C) == other->GetAssignment(A);

					if (CAB || BCA)
					{
						//go on checking
						A = INT_MAX;
						B = INT_MAX;
						C = INT_MAX;
					}
					else
					{
						//check for a four-element permutation before giving up
					}
				}
				else //D != INT_MAX
				{
					bool DABC = ref->GetAssignment(A) == other->GetAssignment(D) &&
						ref->GetAssignment(B) == other->GetAssignment(A) &&
						ref->GetAssignment(C) == other->GetAssignment(B) &&
						ref->GetAssignment(D) == other->GetAssignment(C);
					bool CDAB = ref->GetAssignment(A) == other->GetAssignment(C) &&
						ref->GetAssignment(B) == other->GetAssignment(D) &&
						ref->GetAssignment(C) == other->GetAssignment(A) &&
						ref->GetAssignment(D) == other->GetAssignment(B);
					bool BCDA = ref->GetAssignment(A) == other->GetAssignment(B) &&
						ref->GetAssignment(B) == other->GetAssignment(C) &&
						ref->GetAssignment(C) == other->GetAssignment(D) &&
						ref->GetAssignment(D) == other->GetAssignment(A);

					if (DABC || CDAB || BCDA)
					{
						//go on checking
						A = INT_MAX;
						B = INT_MAX;
						C = INT_MAX;
						D = INT_MAX;
					}
					else
					{
						//real difference or more complex permutations
						mismatch = true;
						break;
					}
				}
			}
		}
	}

	//gotcha - there might be an "unfinished" mismatch!
	if (A != INT_MAX)
		mismatch = true;

	if (mismatch)
	{
		giDifferentPos++;
		return false;
	}
	else
	{
		giEquivalentPos++;
		return true;
	}
}

void CvBasePosition::setFirstInterestingAssignment(size_t i)
{
	nFirstInterestingAssignment = (unsigned char)i;
}

size_t CvBasePosition::getFirstInterestingAssignment() const
{
	return (size_t)nFirstInterestingAssignment;
}

void CvBasePosition::UpdateScore(const STacticalAssignment& assignment)
{
	UpdateScore(assignment.iUnitID, assignment.GetPlotScore(), assignment.GetOldPlotScore(), assignment.GetDamageDelta(), assignment.GetBonusScore());
}

void CvBasePosition::UpdateScore(int iUnitId, int iPlotScore, int iOldPlotScore, int iDamageDelta_, int iBonusScore_)
{
	iScoreOverParent += iBonusScore_ + iPlotScore - iOldPlotScore + iDamageDelta_;
	iDamageDelta += iDamageDelta_;
	iBonusScore += iBonusScore_;
	iTotalScore += (iDamageDelta_ + iBonusScore_) * 10;

	const short sPreviousPlotScore = plotScores.read().get(iUnitId);
	iScoreOverParent -= sPreviousPlotScore;
	if (iPlotScore != sPreviousPlotScore)
	{
		short sNewPlotScore = static_cast<short>(iPlotScore);
		plotScores.write().set(iUnitId, sNewPlotScore);
		iTotalScore += sNewPlotScore - sPreviousPlotScore;
	}
}

// whether an escape row that does not predict a retreat plot vacates this plot
static bool HasUnpredictedEscapeAt(const CvTacticalPosition& position, int iPlotIndex)
{
	if (!position.hasEscape())
		return false;
	const vector<STacticalAssignment>& rows = position.getAssignments();
	for (size_t i = 0; i < rows.size(); ++i)
		if (rows[i].escape && rows[i].iEscapePlotIndex < 0 && rows[i].iToPlotIndex == iPlotIndex)
			return true;
	return false;
}

// Where one of our interceptors stands at the end of a plan and the damage it takes until then, or NULL if the plan kills it. A unit that the
// search does not plan stays put.
static const CvPlot* GetPlannedInterceptorPlot(const CvTacticalPosition& position, const CvUnit* pUnit, int& iDamage)
{
	iDamage = 0;
	const SUnitStats* pStats = position.GetUnitStats(pUnit->GetID());
	// A fighter already on duty is not a participant, but its carrier can still sail or sink.
	if (MOD_VOX_TACTICAL_AIR_SEARCH && !pStats && pUnit->getDomainType() == DOMAIN_AIR && pUnit->getTransportUnit())
	{
		const SUnitStats* pCarrier = position.GetUnitStats(pUnit->getTransportUnit()->GetID());
		if (pCarrier)
			return pCarrier->iSelfDamage < pCarrier->pUnit->GetCurrHitPoints() ? GC.getMap().plotByIndexUnchecked(pCarrier->iPlotIndex) : NULL;
	}
	if (!pStats)
		return pUnit->plot();
	if (pStats->iSelfDamage >= pUnit->GetCurrHitPoints())
		return NULL;

	iDamage = pStats->iSelfDamage;
	return GC.getMap().plotByIndexUnchecked(pStats->iPlotIndex);
}

// The chance that our interceptors stop an aircraft striking a plot, with each of them where the plan puts it, or where it stands now if
// bStartingCover is set. The defender, if any, counts as if it stood on the plot with the given damage. Jammers that the plan kills are
// ignored either way.
static int GetSearchAirCover(const CvTacticalPosition& position, const CvUnit* pDefender, int iDefenderDamage, const CvPlot* pPlot, bool bStartingCover, const vector<int>* pPatrols = NULL)
{
	const int iMaxChance = CvDangerPlots::MAX_AIR_COVER_CHANCE;
	const vector<SNeighborhoodCache::SInterceptor>& interceptors = gTactPosStorage.getNeighborhoodCache().getInterceptors(position.getPlayer());
	int iBest = 0;
	for (size_t i = 0; i < interceptors.size() && iBest < iMaxChance; ++i)
	{
		const SNeighborhoodCache::SInterceptor& interceptor = interceptors[i];
		if (interceptor.iChance <= iBest)
			continue;

		int iDamage = 0;
		const CvPlot* pFrom = interceptor.pUnit->plot();
		if (interceptor.pUnit == pDefender)
		{
			pFrom = pPlot;
			iDamage = iDefenderDamage;
		}
		else if (!bStartingCover)
			pFrom = GetPlannedInterceptorPlot(position, interceptor.pUnit, iDamage);
		if (pFrom && plotDistance(*pFrom, *pPlot) <= interceptor.iRange)
			iBest = max(iBest, interceptor.pUnit->GetInterceptChanceAt(*pFrom, position.GetUnitDamageDealt(), iDamage));
	}

	// GetInterceptChanceAt requires an active patrol. These fighters take up duty only after the plan runs.
	for (size_t i = 0; pPatrols && i < pPatrols->size() && iBest < iMaxChance; ++i)
	{
		const SUnitStats* pStats = position.GetUnitStats((*pPatrols)[i]);
		if (!pStats || pStats->pUnit->GetNumInterceptions() <= 0)
			continue;
		const CvUnit* pFighter = pStats->pUnit;
		if (plotDistance(*GC.getMap().plotByIndexUnchecked(pStats->iPlotIndex), *pPlot) <= pFighter->GetAirInterceptRange())
			iBest = max(iBest, pFighter->interceptionProbability(TacticalAIHelpers::GetPatrolDamage(pFighter, &position) - pFighter->getDamage()));
	}
	return min(iBest, iMaxChance);
}

// The danger to a unit ending its turn on a plot. The shared cache holds the danger without our interceptors, because their cover depends on
// where this plan moves them. bStartingCover reads the cover before the plan moved anything.
static int GetUnitDangerForPlot(const CvUnit* pUnit, const CvPlot* pPlot, int iSelfDamage, const CvTacticalPosition& assumedPosition, bool bStartingCover = false, const vector<int>* pPatrols = NULL)
{
	int iDanger = 0;
	int iAirDamage = 0;

	// A civilian lookup with an unpredicted escape sees the vacated plot through the plan, but that escape does not
	// change plannedEnemies, so keep it out of the shared cache.
	const bool bLostBases = assumedPosition.hasLostInterceptorBases();
	const bool bCache = !bLostBases && !(pUnit->IsCivilianUnit() && HasUnpredictedEscapeAt(assumedPosition, pPlot->GetPlotIndex()));
	//first try the cache
	CDangerCache& cache = gTactPosStorage.getDangerCache();
	if (!bCache || !cache.findDanger(pUnit->GetID(), pPlot->GetPlotIndex(), iSelfDamage, assumedPosition.GetUnitDamageDealt(), assumedPosition.getPlannedEnemies(), iDanger, iAirDamage))
	{
		// Vox Deorum: a cached pair holds average rolls, and would hide damage calls from a probe.
		const bool bCacheAttacks = gForecastRolls.IsAverage();
		//predicted retreats change where the threats come from, and can vacate the plot a civilian would stand on
		iDanger = !bLostBases && assumedPosition.getPlannedEnemies().empty() && !(assumedPosition.hasEscape() && pUnit->IsCivilianUnit())
			? pUnit->GetDanger(pPlot, assumedPosition.GetUnitDamageDealt(), iSelfDamage, bCacheAttacks ? &cache : NULL, &iAirDamage)
			: GET_PLAYER(pUnit->getOwner()).GetPlannedPlotDanger(*pPlot, pUnit, assumedPosition, iSelfDamage, cache, bCacheAttacks, &iAirDamage);
		//can happen with garrisons, catch this case as it messes up the math
		if (iDanger == INT_MAX)
			iDanger = 10 * pUnit->GetMaxHitPoints();

		if (bCache)
			cache.storeDanger(pUnit->GetID(), pPlot->GetPlotIndex(), iSelfDamage, assumedPosition.GetUnitDamageDealt(), assumedPosition.getPlannedEnemies(), iDanger, iAirDamage);
	}

	if (iAirDamage > 0)
		iDanger = CvDangerPlots::ApplyAirCover(iDanger, iAirDamage, GetSearchAirCover(assumedPosition, pUnit, iSelfDamage, pPlot, bStartingCover, pPatrols));

	//live danger skips a unit on its own plot, but after withdrawing it can attack back from the adjacent range.
	//this correction stays outside the shared cache. a predicted retreat moves the defender, so it needs none
	if (assumedPosition.hasEscape())
	{
		const vector<STacticalAssignment>& rows = assumedPosition.getAssignments();
		for (size_t i = 0; i < rows.size(); ++i)
		{
			const STacticalAssignment& row = rows[i];
			if (!row.escape || row.iEscapePlotIndex >= 0 || row.iToPlotIndex != pPlot->GetPlotIndex())
				continue;
			const CvUnit* enemy = GET_PLAYER(row.escapeOwner).getUnit(row.escapeID);
			if (enemy && enemy->IsCanAttack())
			{
				int reply = 0;
				iDanger += TacticalAIHelpers::GetSimulatedDamageFromAttackOnUnit(pUnit, enemy, pPlot, NULL, reply,
					false, assumedPosition.GetUnitDamage(row.escapeID), iSelfDamage, true, NULL, NULL, true);
			}
		}
	}

	return iDanger;
}

// The danger to a support unit ending its turn on a plot of a planned board, and the defender that covers it there.
// Without a defender the danger is the unit's own. A city is only dangerous when it may fall.
static int GetSupportDanger(const CvUnit* pUnit, const CvPlot* pPlot, const CvTacticalPosition& board,
	const CvUnit*& pDefender, int& iDefenderDamage)
{
	if (pPlot->isCity())
		return pPlot->getPlotCity()->isInDangerOfFalling() ? INT_MAX : 0;

	const PlayerTypes ePlayer = board.getPlayer();
	const CvTacticalPlot* pTactPlot = board.getTactPlot(pPlot->GetPlotIndex());

	if (pTactPlot && pTactPlot->isCombatEndTurn())
	{
		if (pTactPlot->hasSimUnit())
		{
			// the position lists the units of all plots
			const vector<STacticalUnit>& placedUnits = board.getPlacedUnits();
			for (vector<STacticalUnit>::const_iterator it = placedUnits.begin(); it != placedUnits.end(); ++it)
			{
				if (it->iPlotIndex != pTactPlot->getPlotIndex())
					continue;

				int iCoveringUnitId = it->iUnitID;

				const SUnitStats* pCoveringUnitStats = board.GetUnitStats(iCoveringUnitId);
				if (!pCoveringUnitStats || !IsCombatUnit(*pCoveringUnitStats))
					continue;

				pDefender = GET_PLAYER(ePlayer).getUnit(iCoveringUnitId);
				iDefenderDamage = pCoveringUnitStats->iSelfDamage;
			}
		}
	}
	if (!pDefender)
	{
		pDefender = pPlot->getBestDefender(ePlayer);
		if (pDefender && !pDefender->TurnProcessed() && pDefender->getMoves() > 0)
			pDefender = NULL;
	}

	if (pDefender)
		return GetUnitDangerForPlot(pDefender, pPlot, iDefenderDamage, board);
	else
		return GetUnitDangerForPlot(pUnit, pPlot, 0, board);
}

// Whether a support unit may end its turn somewhere. Under a defender, the defender's projected damage stays within
// two thirds of its hit points. Without one there is no danger at all.
static bool IsSupportFinishSafe(int iDanger, const CvUnit* pDefender, int iDefenderDamage)
{
	if (pDefender)
		return (iDanger + pDefender->getDamage() + iDefenderDamage) * 3 <= pDefender->GetMaxHitPoints() * 2;

	return iDanger == 0;
}

// what is the rough state looking like after this assignment
// Shared with the air search (CvTacticalSearchShared.h)
void GetNextPosition(const CvTacticalPosition& previousPosition, const STacticalAssignment* assignment, CvTacticalPosition& newPosition)
{
	newPosition.initFromParent(previousPosition);

	// An air sweep or strike uses up an interception, and an uncertain strike damages the uncertain record only
	if (MOD_VOX_TACTICAL_AIR_SEARCH)
		newPosition.applyAirInterception(*assignment);

	newPosition.applyStrikeDamage(*assignment);
	if (assignment->escape)
	{
		newPosition.markEscape();
		newPosition.getAssignmentsMutable().push_back(*assignment);
		// Score the rest of the plan with the defender on its retreat plot, as addAssignment does
		if (assignment->iEscapePlotIndex >= 0)
			newPosition.applyEscape(*assignment, false);
	}
	else if (newPosition.hasEscape())
		newPosition.updatePlannedEnemies();
}

// what does the unit look like after this assignment
// Vox Deorum: not static, so the VDRL policy readers can call it through CvTacticalSearchShared.h
SUnitStats GetNextUnit(const SUnitStats& previousUnit, const STacticalAssignment* assignment)
{
	SUnitStats newUnit = previousUnit;

	newUnit.iSelfDamage += assignment->iSelfDamage;
	newUnit.iMovesLeft = assignment->iRemainingMoves;

	return newUnit;
}

// The factor k0 of the HP-squared safety check after an assignment: 42 when the unit could flee, 23 after a kill or
// without a safe plot, and 12 for a kill while only one enemy is counted
static int GetTurnEndSafetyFactor(const CvUnit* pUnit, eUnitAssignmentType eLastAssignment, const CvTacticalPosition& assumedPosition)
{
	//the minimum amount of hitpoint we want a standalone unit to have for the expected counterattacks
	bool isForKill = (eLastAssignment == A_MELEEKILL || eLastAssignment == A_MELEEKILL_NO_ADVANCE || eLastAssignment == A_RANGEKILL);
	bool couldFlee = (gSafePlotCount[pUnit->GetID()] > 0);
	int iMagicNumber = (isForKill || !couldFlee)  ? 23 : 42;

	//if this is the only enemy ...
	if (assumedPosition.getNumEnemies() == 1 && isForKill)
		iMagicNumber = 12;

	return iMagicNumber;
}

// The HP-squared safety margin HP^2 x w(RISK) - k0 x danger x 1000, so the effective factor is
// k0 x 1000 / w(RISK). A negative margin fails the check.
static long long GetTurnEndSafetyMargin(int iHitPoints, int iDanger, int iSafetyFactor, const CvTacticalPosition& assumedPosition)
{
	long long iWeight = assumedPosition.getFlavorWeight(STacticalFlavors::RISK);
	return (long long)iHitPoints * iHitPoints * iWeight - (long long)iSafetyFactor * iDanger * 1000;
}

// orders placed units by plot index
static bool PlacedUnitPlotLess(const SPlacedUnit& lhs, const SPlacedUnit& rhs)
{
	return lhs.pPlot->GetPlotIndex() < rhs.pPlot->GetPlotIndex();
}

// indexes a position's search units, the living ones by plot and all of them by ID
void CvCombatPlacement::bind(const CvTacticalPosition& position, SNeighborhoodCache& cache)
{
	m_pPosition = &position;
	m_ePlayer = position.getPlayer();
	m_pCache = &cache;
	m_placed.clear();
	m_plannedIDs.clear();

	const vector<SUnitStats>* lists[3];
	lists[0] = &position.availableUnits.read();
	lists[1] = &position.notQuiteFinishedUnits.read();
	lists[2] = &position.finishedUnits.read();
	for (int iList = 0; iList < 3; iList++)
	{
		for (vector<SUnitStats>::const_iterator it = lists[iList]->begin(); it != lists[iList]->end(); ++it)
		{
			SPlacedUnit placed;
			if (place(*it, placed))
				m_placed.push_back(placed);
			else
				m_plannedIDs.push_back(make_pair(it->iUnitID, -1));
		}
	}

	std::sort(m_placed.begin(), m_placed.end(), PlacedUnitPlotLess);
	for (size_t i = 0; i < m_placed.size(); i++)
		m_plannedIDs.push_back(make_pair(m_placed[i].pUnit->GetID(), (int)i));
	std::sort(m_plannedIDs.begin(), m_plannedIDs.end());

	m_moved.clear();
	const PlannedEnemyContainer& moved = position.getPlannedEnemies();
	for (size_t i = 0; i < moved.size(); i++)
	{
		const CvUnit* pUnit = moved[i].pUnit;
		const CvPlot* pPlot = GC.getMap().plotByIndexUnchecked(moved[i].iPlotIndex);
		m_moved.push_back(SPlacedUnit(pUnit, pPlot, pUnit->getMoves(), pUnit->isEmbarked()));
	}
}

// a moved defender's entry
const SPlacedUnit* CvCombatPlacement::findMoved(const CvUnit* pUnit) const
{
	for (size_t i = 0; i < m_moved.size(); i++)
		if (m_moved[i].pUnit == pUnit)
			return &m_moved[i];
	return NULL;
}

// lists the units on a plot in the planned position: the real units the search doesn't plan and the plan
// hasn't killed or moved, then the search units and moved defenders planned there
void CvCombatPlacement::getUnitsAt(const CvPlot* pPlot, std::vector<SPlacedUnit>& units) const
{
	units.clear();
	if (!pPlot)
		return;

	if (!m_pPosition)
	{
		for (int i = 0; i < pPlot->getNumUnits(); i++)
		{
			const CvUnit* pUnit = pPlot->getUnitByIndex(i);
			if (pUnit)
				units.push_back(SPlacedUnit(pUnit, pPlot, pUnit->getMoves(), pUnit->isEmbarked()));
		}
	}
	else
	{
		const vector<SPlacedUnit>& boardUnits = m_pCache->getBoardUnits(pPlot);
		for (size_t i = 0; i < boardUnits.size(); i++)
		{
			const CvUnit* pLoopUnit = boardUnits[i].pUnit;
			if (findPlanned(pLoopUnit) == -2 && !isKilled(pLoopUnit) && !findMoved(pLoopUnit))
				units.push_back(boardUnits[i]);
		}

		SPlacedUnit key;
		key.pPlot = pPlot;
		std::pair<vector<SPlacedUnit>::const_iterator, vector<SPlacedUnit>::const_iterator> range =
			std::equal_range(m_placed.begin(), m_placed.end(), key, PlacedUnitPlotLess);
		units.insert(units.end(), range.first, range.second);
		for (size_t i = 0; i < m_moved.size(); i++)
			if (m_moved[i].pPlot == pPlot)
				units.push_back(m_moved[i]);
	}
	if (m_pAttacker)
	{
		for (size_t i = 0; i < units.size(); i++)
			if (units[i].pUnit == m_pAttacker)
			{
				units.erase(units.begin() + i);
				break;
			}
		SPlacedUnit attacker;
		if (pPlot == m_pAttackerPlot && locate(m_pAttacker, attacker))
			units.push_back(attacker);
	}
}

// Checks the live and planned units on a plot without making a temporary list.
bool CvCombatPlacement::hasUnitClassAt(const CvPlot* pPlot, UnitClassTypes eUnitClass, const CvUnit* pReference) const
{
	if (!pPlot)
		return false;

	TeamTypes eTeam = pReference->getTeam();
	if (m_pAttacker && m_pAttacker != pReference && pPlot == m_pAttackerPlot &&
		m_pAttacker->getUnitClassType() == eUnitClass && m_pAttacker->getTeam() == eTeam)
	{
		SPlacedUnit placed;
		if (locate(m_pAttacker, placed))
			return true;
	}

	for (int i = 0; i < pPlot->getNumUnits(); i++)
	{
		const CvUnit* pLoopUnit = pPlot->getUnitByIndex(i);
		if (!pLoopUnit || pLoopUnit == pReference || pLoopUnit == m_pAttacker ||
			pLoopUnit->getUnitClassType() != eUnitClass || pLoopUnit->getTeam() != eTeam)
			continue;
		if (!m_pPosition || (findPlanned(pLoopUnit) == -2 && !isKilled(pLoopUnit) && !findMoved(pLoopUnit)))
			return true;
	}

	if (m_pPosition)
	{
		for (size_t i = 0; i < m_moved.size(); i++)
		{
			const CvUnit* pLoopUnit = m_moved[i].pUnit;
			if (m_moved[i].pPlot == pPlot && pLoopUnit != pReference && pLoopUnit != m_pAttacker &&
				pLoopUnit->getUnitClassType() == eUnitClass && pLoopUnit->getTeam() == eTeam)
				return true;
		}

		SPlacedUnit key;
		key.pPlot = pPlot;
		std::pair<vector<SPlacedUnit>::const_iterator, vector<SPlacedUnit>::const_iterator> range =
			std::equal_range(m_placed.begin(), m_placed.end(), key, PlacedUnitPlotLess);
		for (vector<SPlacedUnit>::const_iterator it = range.first; it != range.second; ++it)
		{
			const CvUnit* pLoopUnit = it->pUnit;
			if (pLoopUnit != pReference && pLoopUnit != m_pAttacker &&
				pLoopUnit->getUnitClassType() == eUnitClass && pLoopUnit->getTeam() == eTeam)
				return true;
		}
	}
	return false;
}

// finds where a unit stands in the planned position
bool CvCombatPlacement::locate(const CvUnit* pUnit, SPlacedUnit& placed) const
{
	if (!pUnit || !pUnit->plot())
		return false;

	int iEntry = m_pPosition ? findPlanned(pUnit) : -2;
	if (iEntry >= 0)
		placed = m_placed[iEntry];
	else
	{
		if (iEntry == -1 || (m_pPosition && isKilled(pUnit)))
			return false;
		const SPlacedUnit* pMoved = m_pPosition ? findMoved(pUnit) : NULL;
		if (pMoved)
			placed = *pMoved;
		else
			placed = SPlacedUnit(pUnit, pUnit->plot(), pUnit->getMoves(), pUnit->isEmbarked());
	}
	if (pUnit == m_pAttacker)
		placed.pPlot = m_pAttackerPlot;
	return true;
}

// a search unit's entry in the index, or -2 when the search doesn't plan the unit
int CvCombatPlacement::findPlanned(const CvUnit* pUnit) const
{
	if (pUnit->getOwner() != m_ePlayer)
		return -2;

	vector<pair<int, int> >::const_iterator it = std::lower_bound(m_plannedIDs.begin(), m_plannedIDs.end(), make_pair(pUnit->GetID(), -2));
	if (it == m_plannedIDs.end() || it->first != pUnit->GetID())
		return -2;
	return it->second;
}

// whether a unit the search doesn't plan is dead in the planned position: about to die for real, or an enemy
// whose planned damage (melee, ranged and splash alike) reaches its hit points
bool CvCombatPlacement::isKilled(const CvUnit* pUnit) const
{
	if (pUnit->isDelayedDeath())
		return true;
	if (!GET_PLAYER(m_ePlayer).IsAtWarWith(pUnit->getOwner()))
		return false;

	// An unpredicted retreat leaves the defender's plot unknown, so it and whoever leaves with it count as gone.
	if (m_pPosition && m_pPosition->hasEscape())
	{
		const vector<STacticalAssignment>& rows = m_pPosition->getAssignments();
		for (size_t i = 0; i < rows.size(); ++i)
			if (rows[i].escape && rows[i].iEscapePlotIndex < 0 && rows[i].iToPlotIndex == pUnit->plot()->GetPlotIndex() &&
				(MOD_CORE_CIVILIANS_RETREAT_WITH_MILITARY || rows[i].escapeID == pUnit->GetID()))
				return true;
	}

	// A friendly advance captures an enemy civilian without damaging it.
	if (!pUnit->IsCanDefend() && m_pPosition)
	{
		const CvTacticalPlot* pTactPlot = m_pPosition->getTactPlot(pUnit->plot()->GetPlotIndex());
		if (pTactPlot && !pTactPlot->isEnemyCivilian())
			return true;
	}

	int iDamage = m_pPosition->GetUnitDamage(pUnit->GetID());
	return iDamage > 0 && iDamage >= pUnit->GetCurrHitPoints();
}

// places a search unit at its planned plot, unless its own planned damage has killed it
bool CvCombatPlacement::place(const SUnitStats& stats, SPlacedUnit& placed) const
{
	const CvUnit* pUnit = stats.pUnit;
	if (!pUnit || stats.iSelfDamage >= pUnit->GetCurrHitPoints())
		return false;

	const CvPlot* pPlot = GC.getMap().plotByIndexUnchecked(stats.iPlotIndex);
	bool bEmbarked = (pPlot == pUnit->plot()) ? pUnit->isEmbarked() : pPlot->needsEmbarkation(pUnit);
	placed = SPlacedUnit(pUnit, pPlot, stats.iMovesLeft, bEmbarked);
	return true;
}

// Takes a support unit that can move and may end its turn here, if every slot it needs is free.
bool SSupportSlots::Claim(const CvUnit* pUnit)
{
	if (!pUnit || !pUnit->canMove() || !pUnit->canEndTurnAtPlot(pUnit->plot()))
		return false;

	if (!pUnit->IsGreatGeneral() && !pUnit->IsGreatAdmiral() && !pUnit->IsSapper())
		return false;

	if (pUnit->IsGreatGeneral())
	{
		if (pGeneral)
			return false;
		pGeneral = pUnit;
	}

	if (pUnit->IsGreatAdmiral())
	{
		if (pAdmiral)
			return false;
		pAdmiral = pUnit;
	}

	if (pUnit->IsSapper())
	{
		if (pSapper)
			return false;
		pSapper = pUnit;
	}

	return true;
}

// Reports whether a unit is embarked at its proposed placement.
static bool IsEmbarkedAtPlacement(const CvUnit* pUnit, const CvPlot* pPlot)
{
	return pPlot == pUnit->plot() ? pUnit->isEmbarked() : pPlot->needsEmbarkation(pUnit);
}

// Checks whether a land or sea unit can provide cover from this placement.
static bool CanDefendPlacement(const CvUnit* pUnit, const CvPlot* pPlot, const SUnitStats* pStats = NULL)
{
	const bool bDefends = pStats && pStats->eMoveStrategy != MS_EMBARKED
		? isCombatUnit(pStats->eMoveStrategy) : pUnit->IsCanDefend();
	return bDefends && DomainForUnit(pUnit) != CvTacticalPlot::TD_BOTH && !IsEmbarkedAtPlacement(pUnit, pPlot);
}

// The stops a support unit can reach on a position's board, cached for the search. The move flags are those of
// CvSupportPosition::updateMovePlotsForUnit.
static const ReachablePlots& GetSupportReach(const CvUnit* pSupport, const PlotIndexContainer& freedPlots,
	const PlannedEnemyContainer& plannedEnemies)
{
	SUnitStats unit(pSupport, 0, MS_SUPPORT);
	TCachedMovePlots::const_iterator itCached = gSupportReachLookup.find(SPathFinderStartPos(unit, freedPlots, plannedEnemies, SPathFinderStartPos::LookupOnly()));
	if (itCached != gSupportReachLookup.end())
		return itCached->second;

	int iMoveFlags = CvUnit::MOVEFLAG_IGNORE_STACKING_SELF | CvUnit::MOVEFLAG_IGNORE_DANGER;
	iMoveFlags |= STacticalStopScope::MoveFlags(*pSupport);
	ReachablePlots reachablePlots = TacticalAIHelpers::GetAllPlotsInReachThisTurn(pSupport, pSupport->plot(), iMoveFlags, 0, unit.iMovesLeft, freedPlots, false /*bCreateIndex*/, &plannedEnemies);

	ReachablePlots& cached = gSupportReachLookup[SPathFinderStartPos(unit, freedPlots, plannedEnemies)];
	cached.swap(reachablePlots);
	return cached;
}

// A support unit's area effects, or NULL when it gives none.
static const SAreaEffectUnitInfo* FindAreaEffectInfo(const CvUnit* pSupport)
{
	const vector<SAreaEffectUnitInfo>& providers = GET_PLAYER(pSupport->getOwner()).GetAreaEffectUnits();
	for (vector<SAreaEffectUnitInfo>::const_iterator itP = providers.begin(); itP != providers.end(); ++itP)
		if (itP->iUnitID == pSupport->GetID())
			return &*itP;

	return NULL;
}

// Whether support placement may end a unit's turn on a reachable plot. It drops forbidden and distant
// stops, but always keeps the unit's own plot.
static bool IsSupportPlacementStop(const CvUnit* pSupport, const CvPlot* pStop)
{
	if (!STacticalStopScope::Allows(pSupport->GetID(), pStop->GetPlotIndex()))
		return false;

	return pStop == pSupport->plot() ||
		TacticalAIHelpers::GetPlotDistanceToTarget(pStop->GetPlotIndex(), pSupport->getDomainType()) <= TACTICAL_COMBAT_MAX_TARGET_DISTANCE + 2;
}

// Raises a modifier to what a support unit can give an attack after moving this turn, over the stops support
// placement may use.
static void RaiseReachableSupport(const CvTacticalPosition& position, const CvCombatPlacement& placement, const CvUnit* pSupport,
	AreaEffectType eType, const CvPlot* pTestPlot, short& iModifier)
{
	// No path search when no stop could raise the modifier, or the unit is gone.
	const SAreaEffectUnitInfo* pInfo = FindAreaEffectInfo(pSupport);
	if (!pInfo)
		return;
	const int iBest = pInfo->GetModifierAt(eType, 0);
	SPlacedUnit placed;
	if (iBest <= iModifier || !placement.locate(pSupport, placed))
		return;

	const ReachablePlots& reachablePlots = GetSupportReach(pSupport, position.getFreedPlots(), position.getPlannedEnemies());
	for (ReachablePlots::const_iterator it = reachablePlots.begin(); it != reachablePlots.end(); ++it)
	{
		const CvPlot* pStop = GC.getMap().plotByIndexUnchecked(it->iPlotIndex);
		if (IsEmbarkedAtPlacement(pSupport, pStop) || !IsSupportPlacementStop(pSupport, pStop))
			continue;

		iModifier = static_cast<short>(std::max<int>(iModifier, pInfo->GetModifierAt(eType, plotDistance(*pStop, *pTestPlot))));
		if (iModifier == iBest)
			return;
	}
}

// Records an attackable enemy city once.
static void AddSupportCity(vector<SSupportAttack>& cities, const CvPlot* pCity)
{
	for (size_t i = 0; i < cities.size(); i++)
		if (cities[i].origins.front() == pCity)
			return;

	SSupportAttack city;
	city.pAttacker = NULL;
	city.origins.push_back(pCity);
	cities.push_back(city);
}

// Rates how much a support unit's move could add to the attacks found on the root, beyond what units already give from
// where they stand. Leadership adds up over the attackers; a siege tower takes its best city.
static void ScoreSupportCandidate(SSupportCandidate& candidate, AreaEffectType eType, const vector<SSupportAttack>& targets,
	const PlotIndexContainer& freedPlots, const PlannedEnemyContainer& plannedEnemies, map<pair<int, int>, int>& standing)
{
	const CvUnit* pSupport = candidate.pUnit;
	const SAreaEffectUnitInfo* pInfo = FindAreaEffectInfo(pSupport);
	if (!pInfo)
		return;

	const CvCombatPlacement board;
	const bool bCity = eType == AE_SAPPER;
	// A siege tower serves every domain and keeps working while embarked.
	const DomainTypes eDomain = bCity ? NO_DOMAIN : pSupport->getDomainType();
	const int iBest = pInfo->GetModifierAt(eType, 0);
	vector<const CvPlot*> stops;
	bool bStopsFound = false;

	for (vector<SSupportAttack>::const_iterator itTarget = targets.begin(); itTarget != targets.end(); ++itTarget)
	{
		if (!bCity && (itTarget->pAttacker->getDomainType() != eDomain || itTarget->pAttacker->IsIgnoreGreatGeneralBenefit()))
			continue;

		// the best bonus already on any plot of this attack
		int iStanding = 0;
		for (vector<const CvPlot*>::const_iterator it = itTarget->origins.begin(); it != itTarget->origins.end(); ++it)
		{
			const pair<int, int> key((*it)->GetPlotIndex(), eDomain);
			map<pair<int, int>, int>::const_iterator itStanding = standing.find(key);
			if (itStanding == standing.end())
				itStanding = standing.insert(std::make_pair(key, GetPlacedAreaEffect(board, pSupport->getOwner(), eType, eDomain, *it))).first;
			iStanding = std::max(iStanding, itStanding->second);

			if ((bCity || !pSupport->isEmbarked()) && pInfo->GetModifierAt(eType, plotDistance(*pSupport->plot(), **it)) > 0)
				candidate.bCovers = true;
		}
		if (iStanding >= iBest)
			continue;

		if (!bStopsFound)
		{
			const ReachablePlots& reachablePlots = GetSupportReach(pSupport, freedPlots, plannedEnemies);
			for (ReachablePlots::const_iterator it = reachablePlots.begin(); it != reachablePlots.end(); ++it)
			{
				const CvPlot* pStop = GC.getMap().plotByIndexUnchecked(it->iPlotIndex);
				if (!IsEmbarkedAtPlacement(pSupport, pStop) && IsSupportPlacementStop(pSupport, pStop))
					stops.push_back(pStop);
			}
			bStopsFound = true;
		}

		int iReach = 0;
		for (size_t i = 0; i < stops.size() && iReach < iBest; i++)
			for (vector<const CvPlot*>::const_iterator it = itTarget->origins.begin(); it != itTarget->origins.end(); ++it)
				iReach = std::max(iReach, pInfo->GetModifierAt(eType, plotDistance(*stops[i], **it)));

		const int iGain = std::max(0, iReach - iStanding);
		candidate.iGain = bCity ? std::max(candidate.iGain, iGain) : candidate.iGain + iGain;
	}
}

// Finds the attacks a support unit could help this turn: each ground or naval unit with the plots it could strike from,
// and each enemy city one of them could strike. Reads the root's reach without moving or scoring anything.
void CvTacticalPosition::findSupportAttacks(vector<SSupportAttack>& attacks, vector<SSupportAttack>& cities) const
{
	const vector<SUnitStats>& availableUnits_r = availableUnits.read();
	const PlotIndexContainer& enemyPlots_r = enemyPlots.read();
	for (vector<SUnitStats>::const_iterator itUnit = availableUnits_r.begin(); itUnit != availableUnits_r.end(); ++itUnit)
	{
		if (!IsCombatUnit(*itUnit) || itUnit->eMoveStrategy == MS_AIR || itUnit->iAttacksLeft <= 0 || itUnit->iMovesLeft <= 0)
			continue;

		// the plot it stands on and every plot it reaches with moves left
		const CvUnit* pUnit = itUnit->pUnit;
		const ReachablePlots& reachablePlots = getReachablePlotsForUnit(*itUnit);
		vector<int> origins(1, itUnit->iPlotIndex);
		for (ReachablePlots::const_iterator it = reachablePlots.begin(); it != reachablePlots.end(); ++it)
			if (it->iMovesLeft > 0 && it->iPlotIndex != itUnit->iPlotIndex)
				origins.push_back(it->iPlotIndex);

		SSupportAttack attack;
		attack.pAttacker = pUnit;
		for (vector<int>::const_iterator itOrigin = origins.begin(); itOrigin != origins.end(); ++itOrigin)
		{
			const CvTacticalPlot* pOrigin = getTactPlotForMove(*itOrigin, pUnit);
			if (!pOrigin || pOrigin->isEnemy() || !pUnit->isNativeDomain(pOrigin->getPlot()) ||
				!STacticalStopScope::Allows(itUnit->iUnitID, *itOrigin))
				continue;

			bool bCanStrike = false;
			if (pUnit->IsCanAttackRanged())
			{
				for (size_t i = 0; i < enemyPlots_r.size(); i++)
				{
					const CvTacticalPlot* pEnemy = getTactPlot(enemyPlots_r[i]);
					if (!pEnemy || !pEnemy->isEnemy() ||
						!pUnit->canEverRangeStrikeAt(pEnemy->getPlot()->getX(), pEnemy->getPlot()->getY(), pOrigin->getPlot(), false))
						continue;

					bCanStrike = true;
					if (pEnemy->isEnemyCity())
						AddSupportCity(cities, pEnemy->getPlot());
				}
			}
			else
			{
				for (ReachablePlots::const_iterator it = reachablePlots.begin(); it != reachablePlots.end(); ++it)
				{
					const CvTacticalPlot* pEnemy = getTactPlotForMove(it->iPlotIndex, pUnit);
					if (!pEnemy || !pEnemy->isEnemy() || !pOrigin->getPlot()->isAdjacent(pEnemy->getPlot()) ||
						!STacticalStopScope::Allows(itUnit->iUnitID, it->iPlotIndex))
						continue;

					bCanStrike = true;
					if (pEnemy->isEnemyCity())
						AddSupportCity(cities, pEnemy->getPlot());
				}
			}

			if (bCanStrike)
				attack.origins.push_back(pOrigin->getPlot());
		}

		if (!attack.origins.empty())
			attacks.push_back(attack);
	}
}

// Whether a support unit may end its turn on a plot of the search root. A battle unit covers the plot it stands on
// here, although it still has its moves.
bool CvTacticalPosition::isSafeSupportStop(const CvUnit* pSupport, const CvPlot* pStop) const
{
	const CvTacticalPlot* pTactPlot = getTactPlot(pStop->GetPlotIndex());
	if (pTactPlot && pTactPlot->getEnemyDistance() == 0)
		return false;

	const CvUnit* pDefender = NULL;
	int iDefenderDamage = 0;
	const int iDanger = GetSupportDanger(pSupport, pStop, *this, pDefender, iDefenderDamage);
	if (IsSupportFinishSafe(iDanger, pDefender, iDefenderDamage))
		return true;

	if (pStop->isCity())
		return false;

	const vector<SUnitStats>* lists[3];
	getTrackedUnitLists(lists);
	for (int i = 0; i < 3; i++)
	{
		for (vector<SUnitStats>::const_iterator it = lists[i]->begin(); it != lists[i]->end(); ++it)
		{
			if (it->iPlotIndex != pStop->GetPlotIndex() || !IsCombatUnit(*it) || it->eMoveStrategy == MS_AIR || it->pUnit == pSupport)
				continue;

			if (IsSupportFinishSafe(GetUnitDangerForPlot(it->pUnit, pStop, it->iSelfDamage, *this), it->pUnit, it->iSelfDamage))
				return true;
		}
	}
	return false;
}

// Whether any plot a support unit reaches on the search root is safe to end its turn on
bool CvTacticalPosition::hasSafeSupportStop(const CvUnit* pSupport) const
{
	// staying put needs no path search
	const CvPlot* pStart = pSupport->plot();
	if (IsSupportPlacementStop(pSupport, pStart) && isSafeSupportStop(pSupport, pStart))
		return true;

	const ReachablePlots& reachablePlots = GetSupportReach(pSupport, getFreedPlots(), getPlannedEnemies());
	for (ReachablePlots::const_iterator it = reachablePlots.begin(); it != reachablePlots.end(); ++it)
	{
		const CvPlot* pStop = GC.getMap().plotByIndexUnchecked(it->iPlotIndex);
		if (pStop != pStart && IsSupportPlacementStop(pSupport, pStop) && isSafeSupportStop(pSupport, pStop))
			return true;
	}
	return false;
}

// Chooses the general, admiral and sapper support placement moves, once on the search root and before any
// attack is scored. Among several units of a kind, the one whose move could add the most bonus wins, unless no plot it
// reaches is safe.
void CvTacticalPosition::chooseSupportUnits(const vector<const CvUnit*>& ourUnits)
{
	// without a ground or naval force there is nothing to place support for
	bool bHasForce = false;
	const vector<SUnitStats>* lists[3];
	getTrackedUnitLists(lists);
	for (int i = 0; i < 3 && !bHasForce; i++)
		for (vector<SUnitStats>::const_iterator it = lists[i]->begin(); it != lists[i]->end() && !bHasForce; ++it)
			bHasForce = (IsCombatUnit(*it) && it->eMoveStrategy != MS_AIR) ||
				(it->eMoveStrategy == MS_EMBARKED && it->pUnit && it->pUnit->IsCombatUnit());

	vector<SSupportAttack> attacks;
	vector<SSupportAttack> cities;
	map<pair<int, int>, int> standing;
	bool bAttacksFound = false;

	const CvUnit* SSupportSlots::* const apSlots[] = { &SSupportSlots::pGeneral, &SSupportSlots::pAdmiral, &SSupportSlots::pSapper };
	for (int iKind = 0; iKind < 3; iKind++)
	{
		if (supportSlots.*apSlots[iKind])
			continue;

		vector<SSupportCandidate> candidates;
		for (vector<const CvUnit*>::const_iterator it = ourUnits.begin(); it != ourUnits.end(); ++it)
		{
			SSupportSlots trial = supportSlots;
			if (trial.Claim(*it) && trial.*apSlots[iKind] == *it)
				candidates.push_back(SSupportCandidate(*it));
		}
		if (candidates.empty())
			continue;

		// A lone candidate needs no comparison.
		if (candidates.size() > 1 && bHasForce)
		{
			if (!bAttacksFound)
			{
				updateMovePlotsIfRequired();
				findSupportAttacks(attacks, cities);
				bAttacksFound = true;
			}

			const AreaEffectType eType = apSlots[iKind] == &SSupportSlots::pSapper ? AE_SAPPER : AE_GREAT_GENERAL;
			for (vector<SSupportCandidate>::iterator it = candidates.begin(); it != candidates.end(); ++it)
				ScoreSupportCandidate(*it, eType, eType == AE_SAPPER ? cities : attacks, getFreedPlots(), getPlannedEnemies(), standing);
			std::stable_sort(candidates.begin(), candidates.end());

			// A trapped unit is passed over, unless every candidate is trapped.
			for (size_t i = 0; i < candidates.size(); i++)
			{
				if (hasSafeSupportStop(candidates[i].pUnit))
				{
					std::swap(candidates.front(), candidates[i]);
					break;
				}
			}
		}

		supportSlots.Claim(candidates.front().pUnit);
	}
}

// Vox Deorum: whether the scorer would predict a withdrawal from this melee attack with these support terms. Only
// scratch results are filled.
static bool PredictsEscape(const CvTacticalPosition& position, const CvUnit* pAttacker, const CvPlot* pAttackerPlot, const CvUnit* pDefender,
	const CvPlot* pTargetPlot, const SCombatNeighborhood& neighborhood, int iSelfDamage)
{
	const int iPrevDamage = position.GetUnitDamage(pDefender->GetID());
	int iDamageReceived = 0;
	int iSupportShotDamage = -1;
	int iDamageDealt = TacticalAIHelpers::GetSimulatedDamageFromAttackOnUnit(pDefender, pAttacker, pTargetPlot, pAttackerPlot, iDamageReceived,
		true, iSelfDamage, iPrevDamage, true, &neighborhood, &iSupportShotDamage, position.hasEscape() && position.hasMovedDefender(pDefender));
	STacticalAssignment row;
	SUnitIDValueContainer hp;
	ForecastWithdrawal(pAttacker, pAttackerPlot, pDefender, pTargetPlot, &position, iSupportShotDamage, iDamageDealt, row, hp);
	return row.escape != STacticalAssignment::NONE;
}

// Builds a record from the held position, reusing its planned-board index.
void TacticalAIHelpers::BuildCombatNeighborhood(const CvTacticalPosition& position, const CvUnit* pAttacker, const CvPlot* pAttackerPlot, const CvUnit* pDefender,
	const CvPlot* pTargetPlot, SCombatNeighborhood& neighborhood, int iSelfDamage)
{
	SNeighborhoodCache& cache = gTactPosStorage.getNeighborhoodCache();
	ASSERT(gTactPosStorage.isHeld(position));
	CvCombatPlacement& placement = gTactPosStorage.getHeldPlacement();
	if (!placement.isBound())
		placement.bind(position, cache);
	placement.setAttacker(pAttacker, pAttackerPlot);
	neighborhood.build(placement, pAttacker, pAttackerPlot, pDefender, pTargetPlot, cache);

	// Support placement runs after the plan, and only for these positions, so count what it can move into range.
	// It arranges nothing for aircraft.
	if (pAttacker->getDomainType() != DOMAIN_AIR &&
		(position.HasSupport(DOMAIN_LAND) || position.HasSupport(DOMAIN_SEA) || position.HasCitySupport()))
	{
		const SSupportSlots& slots = position.getSupportSlots();
		short& iLeadership = neighborhood.sides[SCombatNeighborhood::ATTACKER].iLeadership;
		const short iStandingLeadership = iLeadership;
		const short iStandingSapper = neighborhood.iSapper;
		if (!pAttacker->IsIgnoreGreatGeneralBenefit())
		{
			if (slots.pGeneral && slots.pGeneral->getDomainType() == pAttacker->getDomainType())
				RaiseReachableSupport(position, placement, slots.pGeneral, AE_GREAT_GENERAL, pAttackerPlot, iLeadership);
			if (slots.pAdmiral && slots.pAdmiral->getDomainType() == pAttacker->getDomainType())
				RaiseReachableSupport(position, placement, slots.pAdmiral, AE_GREAT_GENERAL, pAttackerPlot, iLeadership);
		}
		if (slots.pSapper && pTargetPlot->isCity())
			RaiseReachableSupport(position, placement, slots.pSapper, AE_SAPPER, pTargetPlot, neighborhood.iSapper);

		// Vox Deorum: mark a forecast that needs placement to move support (see CheckSupportTiming)
		if (iLeadership > iStandingLeadership || neighborhood.iSapper > iStandingSapper)
			neighborhood.eSupportTiming = SCombatNeighborhood::SUPPORT_MOVES;

		// Vox Deorum: a predicted withdrawal keeps support back until after this attack, so forecast it with the support
		// already standing there
		if (iLeadership > iStandingLeadership && pDefender && !pAttacker->IsCanAttackRanged() && pDefender->getExtraWithdrawal() > 0 &&
			PredictsEscape(position, pAttacker, pAttackerPlot, pDefender, pTargetPlot, neighborhood, iSelfDamage))
		{
			iLeadership = iStandingLeadership;
			neighborhood.eSupportTiming = PredictsEscape(position, pAttacker, pAttackerPlot, pDefender, pTargetPlot, neighborhood, iSelfDamage) ?
				SCombatNeighborhood::SUPPORT_STANDING : SCombatNeighborhood::SUPPORT_CONFLICT;
		}
	}
	placement.setAttacker(NULL, NULL);
}

//note that the score returned from this function is not multiplied by 10 yet
bool ScoreAttackDamage(const CvTacticalPlot* tactPlot, const CvUnit* pUnit, const CvTacticalPlot* assumedPlot, const CvTacticalPosition& assumedPosition, CAttackCache& cache, STacticalAssignment* result, int iSelfDamage,
	const SCombatNeighborhood* pPrebuiltNeighborhood)
{
	eAggressionLevel eAggLvl = assumedPosition.getAggressionLevel();
	float fAggBias = assumedPosition.getAggressionBias();

	int iCityDamageDealt = 0;
	SUnitIDValueContainer unitDamageDealt;
	int iDamageReceived = 0; //always zero for ranged attack
	int iBonusScore = 0; //splash damage and other bonuses
	bool bRanged = pUnit->IsCanAttackRanged();
	bool supportOnly = false; //the defender withdraws from a melee attack, so only its support fire lands

	// Every attack has a landing chance (in 1/10000). It is below 10000 only for an air strike an interceptor may stop.
	// The damage below is what the attack deals if it lands. The score credits that damage, capped at the HP expected to be
	// left after earlier uncertain strikes, times the landing chance. Kills need a sure landing and enough damage for the
	// certain HP, and every kill bonus is weighted by the landing chance and the chance the target is still alive.
	// Without uncertain strikes, all these weights are 1.
	bool bAir = MOD_VOX_TACTICAL_AIR_SEARCH && pUnit->getDomainType() == DOMAIN_AIR;
	int iStrikeChance = 10000;

	// The damage calculation reads flanking, formations and auras from a neighborhood record of the planned
	// board (see SCombatNeighborhood). Air strikes use full modifiers on the current board, as for city strikes.
	SCombatNeighborhood neighborhood;
	const SCombatNeighborhood* pNeighborhood = bAir ? NULL : &neighborhood;

	int iPrevCityDamage = 0;
	SUnitIDValueContainer prevUnitDamage;
	int iPrevCityHitPoints = 0;
	SUnitIDValueContainer prevUnitHitPoints;

	const CvPlot* pUnitPlot = assumedPlot->getPlot();
	const CvPlot* pTestPlot = tactPlot->getPlot();

	CvCity* pEnemyCity = NULL;
	CvUnit* pEnemyUnit = NULL;

	// a ranged attacker that has not moved also damages every enemy on the target's tile, a city's garrison
	// included. The unit forecast adds this from the live unit, so it misses an earlier move or attack in the plan.
	const int iForecastTileDamage = bAir || !bRanged || pUnit->hasMoved() || pUnit->plot() != pUnitPlot ? 0 : pUnit->GetTileDamageIfNotMoved();
	int iTileDamage = iForecastTileDamage;
	if (iTileDamage > 0)
	{
		const STacticalAssignment* pLatest = assumedPosition.getLatestAssignment(pUnit->GetID());
		if (pLatest && pLatest->eAssignmentType != A_INITIAL)
			iTileDamage = 0;
	}

	bool bScoreReduction = false;

	//AL_NONE, AL_LOW, AL_MEDIUM, AL_HIGH, AL_BRAVEHEART
	//braveheart allows attacks for which you need luck to survive
	int hpLimit[5] = {100, 40, 20, 0, -5};

	// Use the unit forecast for a missile even on a city tile.
	const TacticalAIHelpers::PlannedAttackTarget target = TacticalAIHelpers::GetPlannedAttackTarget(*pUnit, *tactPlot);
	if (target == TacticalAIHelpers::TARGET_NONE)
	{
		result->SetImpossible();
		return false;
	}
	if (target == TacticalAIHelpers::TARGET_CITY)
	{
		pEnemyCity = pTestPlot->getPlotCity();
		if (!pEnemyCity)
		{
			result->SetImpossible();
			return false;
		}

		iPrevCityDamage = assumedPosition.GetCityDamage(pEnemyCity->GetID());
		result->iDamagedCityId = pEnemyCity->GetID();
		int iPrevUnitDamage = 0;
		int iPrevUnitHitPoints = 0;

		pEnemyUnit = tactPlot->getEnemyUnit();
		if (pEnemyUnit)
		{
			iPrevUnitDamage = assumedPosition.GetUnitDamage(pEnemyUnit->GetID());
			prevUnitDamage.SetValue(pEnemyUnit->GetID(), iPrevUnitDamage);
			iPrevUnitHitPoints = pEnemyUnit->GetMaxHitPoints() - pEnemyUnit->getDamage() - iPrevUnitDamage;
			prevUnitHitPoints.SetValue(pEnemyUnit->GetID(), iPrevUnitHitPoints);
		}

		int iGarrisonDamage = 0;

		// The city is the defender, so only the attacker's side of the record is filled
		if (pNeighborhood)
		{
			if (pPrebuiltNeighborhood)
				neighborhood = *pPrebuiltNeighborhood;
			else
				TacticalAIHelpers::BuildCombatNeighborhood(assumedPosition, pUnit, pUnitPlot, NULL, pTestPlot, neighborhood, iSelfDamage);
		}

		//first try the cache
		if (!cache.findAttack(pUnit->GetID(),pUnitPlot->GetPlotIndex(), pEnemyCity->GetID(), pEnemyUnit ? pEnemyUnit->GetID() : -1, iSelfDamage, iPrevUnitDamage, iPrevCityDamage, neighborhood, iGarrisonDamage, iCityDamageDealt, iDamageReceived))
		{
			iCityDamageDealt = TacticalAIHelpers::GetSimulatedDamageFromAttackOnCity(pEnemyCity, pUnit, pUnitPlot, iDamageReceived, iGarrisonDamage, true, iSelfDamage, iPrevCityDamage, iPrevUnitDamage, true, true, pEnemyUnit, pNeighborhood);
			cache.storeAttack(pUnit->GetID(),pUnitPlot->GetPlotIndex(), pEnemyCity->GetID(), pEnemyUnit ? pEnemyUnit->GetID() : -1, iSelfDamage, iPrevUnitDamage, iPrevCityDamage, neighborhood, iGarrisonDamage, iCityDamageDealt, iDamageReceived);
		}

		// An air strike's damage is cached like any attack's, as it never looks at interceptors. The landing chance
		// against the interceptors the position has left is worked out on every call, after the damage.
		if (bAir)
			iStrikeChance = TacticalAIHelpers::GetAirStrikeChanceInPosition(pUnit, pTestPlot, assumedPosition, iDamageReceived, iSelfDamage, &result->bUnsafeAirAttack, pEnemyCity);

		// Vox Deorum: aircraft do not splash, and an intercepted strike plunders nothing
		if (!bAir)
			iBonusScore += pUnit->GetRangeCombatSplashDamage(pTestPlot);
		iBonusScore += ((pUnit->GetCityAttackPlunderModifier() / 50) * iStrikeChance) / 10000;
		iPrevCityHitPoints = pEnemyCity->GetMaxHitPoints() - pEnemyCity->getDamage() - iPrevCityDamage;

		bool bBlockaded = pEnemyCity->IsBlockadedWaterAndLand() || tactPlot->getNumAdjacentFriendlies(CvTacticalPlot::TD_BOTH, -1) == pTestPlot->countPassableNeighbors(NO_DOMAIN);

		//but we don't want our melee units to die so take into account self damage and counterattacks
		if (!bRanged)
		{
			if (iCityDamageDealt >= iPrevCityHitPoints - 1)
			{
				// If we take the city, the unit also dies
				if (iPrevUnitHitPoints > 0)
				{
					iGarrisonDamage = iPrevUnitHitPoints;
				}
			}
			else
			{
				//if we have multiple units encircling the city, try to take into account their attacks as well
				//easiest way is to consider damage from last turn. so ideally ranged units start attacking and melee joins in later
				float fRemainingTurnsOnCity = iPrevCityHitPoints / (max(iCityDamageDealt * fAggBias, pEnemyCity->getDamageTakenLastTurn() * 1.0f) + 1);
				if (iPrevUnitHitPoints > 0)
					// killing the garrisoned unit is also valuable
					fRemainingTurnsOnCity = min(fRemainingTurnsOnCity, iPrevUnitHitPoints / (max(iGarrisonDamage * fAggBias, pEnemyUnit->GetDamageTakenLastTurn() * 1.0f) + 1));

				//if the city cannot heal, be even more aggressive
				if (bBlockaded)
					fRemainingTurnsOnCity = max(0.f, fRemainingTurnsOnCity - 1);

				//consider that we have other units around which can soak damage
				int iCounterattackDamage = pEnemyCity->canRangeStrike() ? pEnemyCity->rangeCombatDamage(pUnit, false, pUnitPlot, true) : 0;
				float fScaledCounterattackDamage = iCounterattackDamage / fAggBias;
				float fRemainingTurnsOnAttacker = pUnit->GetCurrHitPoints() / (iDamageReceived + fScaledCounterattackDamage + 1);

				//no attack if it's too early yet
				bool bGoodFirstAttack = pUnit->getDamage() < 13 && iCityDamageDealt + iGarrisonDamage > iDamageReceived && iDamageReceived < 23;
				// Vox Deorum: the policy walk skips this preference so it can list and forecast the attack
				if (gVoxPolicyExpansion != 0)
					bGoodFirstAttack = true;
				if (fRemainingTurnsOnAttacker < fRemainingTurnsOnCity && !bGoodFirstAttack)
				{
					result->SetImpossible();
					return false;
				}
			}
		}

		//city blockaded? not 100% accurate, but anyway TODO actual figure out if it's blockaded
		//air damage already includes a real blockade
		if (bBlockaded && !(bAir && pEnemyCity->IsBlockadedWaterAndLand()))
		{
			iCityDamageDealt *= max(100 + /*0 in CP, 20 in VP*/ GD_INT_GET(BLOCKADED_CITY_ATTACK_MODIFIER), 0);
			iCityDamageDealt /= 100;
			iGarrisonDamage *= max(100 + /*0 in CP, 20 in VP*/ GD_INT_GET(BLOCKADED_CITY_ATTACK_MODIFIER), 0);
			iGarrisonDamage /= 100;
		}

		if (pEnemyUnit)
			unitDamageDealt.ChangeValue(pEnemyUnit->GetID(), iGarrisonDamage);
	}
	else
	{
		pEnemyUnit = tactPlot->getEnemyUnit();

		int iPrevUnitDamage = assumedPosition.GetUnitDamage(pEnemyUnit->GetID());
		int iPrevUnitHitPoints = pEnemyUnit->GetCurrHitPoints() - iPrevUnitDamage;

		prevUnitDamage.SetValue(pEnemyUnit->GetID(), iPrevUnitDamage);
		prevUnitHitPoints.SetValue(pEnemyUnit->GetID(), iPrevUnitHitPoints);

		int iUnitDamageDealt = 0;

		// Neighbors of both sides as the plan has placed them
		if (pNeighborhood)
		{
			if (pPrebuiltNeighborhood)
				neighborhood = *pPrebuiltNeighborhood;
			else
				TacticalAIHelpers::BuildCombatNeighborhood(assumedPosition, pUnit, pUnitPlot, pEnemyUnit, pTestPlot, neighborhood, iSelfDamage);
		}

		//the cache combines the support shot with the blow and knows nothing about retreat plots
		int iUnusedCityDamage = 0;
		const bool withdrawal = !bRanged && !bAir && pEnemyUnit->getExtraWithdrawal() > 0;
		int shot = -1;
		//nor does it key the defender's plot, so a defender a predicted retreat moved skips it
		const bool bMovedDefender = assumedPosition.hasEscape() && assumedPosition.hasMovedDefender(pEnemyUnit);
		if (withdrawal || bMovedDefender || !cache.findAttack(pUnit->GetID(), pUnitPlot->GetPlotIndex(), pEnemyUnit->GetID(), -1, iSelfDamage, iPrevUnitDamage, 0, neighborhood, iUnitDamageDealt, iUnusedCityDamage, iDamageReceived))
		{
			//use the quick and dirty method
			// The neighborhood record supplies flanking, formations, auras and support of the planned board
			iUnitDamageDealt = TacticalAIHelpers::GetSimulatedDamageFromAttackOnUnit(pEnemyUnit, pUnit, pTestPlot, pUnitPlot, iDamageReceived, true, iSelfDamage, iPrevUnitDamage, true, pNeighborhood,
				withdrawal ? &shot : NULL, bMovedDefender);
			if (withdrawal)
			{
				supportOnly = ForecastWithdrawal(pUnit, pUnitPlot, pEnemyUnit, pTestPlot, &assumedPosition, shot, iUnitDamageDealt, *result, prevUnitHitPoints);
				if (supportOnly)
				{
					unitDamageDealt.swap(result->unitDamage);
					iDamageReceived = 0;
				}
			}
			else if (!bMovedDefender)
				cache.storeAttack(pUnit->GetID(), pUnitPlot->GetPlotIndex(), pEnemyUnit->GetID(), -1, iSelfDamage, iPrevUnitDamage, 0, neighborhood, iUnitDamageDealt, iUnusedCityDamage, iDamageReceived);
		}

		// An air strike's damage is cached like any attack's, as it never looks at interceptors. The landing chance
		// against the interceptors the position has left is worked out on every call, after the damage, and applied once in
		// the scoring below.
		if (bAir)
			iStrikeChance = TacticalAIHelpers::GetAirStrikeChanceInPosition(pUnit, pTestPlot, assumedPosition, iDamageReceived, iSelfDamage, &result->bUnsafeAirAttack, NULL, pEnemyUnit);

		// Vox Deorum: keep only the hit here. The tile damage is added below for every unit on the tile.
		iUnitDamageDealt = max(0, iUnitDamageDealt - iForecastTileDamage);

		if (!supportOnly || result->escape)
			iBonusScore += (pUnit->EstimatePlagueDamage(pEnemyUnit) * iStrikeChance) / 10000; // Vox Deorum: weighted by the landing chance

		//repeat attacks may give extra bonus
		if (!supportOnly && iPrevUnitDamage > 0)
		{
			int iBonus = pUnit->getMultiAttackBonus() + GET_PLAYER(pUnit->getOwner()).GetPlayerTraits()->GetMultipleAttackBonus();
			if (iBonus > 0) //the bonus affects attack strength, so the effect is hard to predict ...
				iUnitDamageDealt += (iBonus * (iUnitDamageDealt + iPrevUnitDamage)) / 100;
		}

		//don't be as aggressive when attacking embarked units
		if (!pEnemyUnit->IsCanAttack())
			fAggBias /= 2;

		//don't be distracted by attacks on barbarians or melee units in other domain when there are real enemies around
		// Aircraft attack every domain, so the domain comparison does not apply to them
		if ((pEnemyUnit->getOwner() == BARBARIAN_PLAYER || (!bAir && !pEnemyUnit->IsCanAttackRanged() && pEnemyUnit->getDomainType() != pUnit->getDomainType())) && !tactPlot->isEnemyCity())
			bScoreReduction = true;

		unitDamageDealt.ChangeValue(pEnemyUnit->GetID(), iUnitDamageDealt);
	}

	// Vox Deorum: the record says whether this forecast counts a support move, whether or not the damage was cached
	result->eSupportTiming = neighborhood.eSupportTiming;

	// A missile is expended anyway, so its own loss does not count against the strike
	if (bAir && pUnit->isSuicide())
		iDamageReceived = 0;

	// Support collateral was already applied before the retreat test. As in real combat, only a shot splashes, only
	// onto plots the attacker could strike, and by no more than the hit it lands. Aircraft do not splash, and support fire
	// only shoots a unit that can defend. A phantom hit would take a living enemy off the board.
	const bool bShot = !bAir && (bRanged || (pUnit->isRangedSupportFire() && !pEnemyCity && pEnemyUnit && pEnemyUnit->IsCanDefend()));
	int iSplashDamage = supportOnly || !bShot ? 0 : pUnit->getSplashDamage();
	if (iSplashDamage > 0 || iTileDamage > 0)
	{
		// The landed hit stops at the HP the target has left, and a city keeps 1
		const int iTargetID = pEnemyUnit ? pEnemyUnit->GetID() : -1;
		int iLandedHit = max(0, pEnemyCity ? iPrevCityHitPoints - 1 : prevUnitHitPoints.GetValue(iTargetID));
		// The damage of a melee attack includes the blow, so only a ranged attack's damage limits the splash
		if (bRanged)
			iLandedHit = min(iLandedHit, pEnemyCity ? iCityDamageDealt : unitDamageDealt.GetValue(iTargetID));
		iSplashDamage = min(iSplashDamage, iLandedHit);
		iTileDamage = min(iTileDamage, iLandedHit);
	}
	if (iTileDamage > 0)
	{
		CvUnit* apTileUnits[2] = { tactPlot->getEnemyUnit(), tactPlot->getStackedEnemyUnit() };
		for (int i = 0; i < 2; i++)
		{
			CvUnit* pTileUnit = apTileUnits[i];
			if (!pTileUnit)
				continue;

			prevUnitHitPoints.SetValue(pTileUnit->GetID(), pTileUnit->GetCurrHitPoints() - assumedPosition.GetUnitDamage(pTileUnit->GetID()));
			unitDamageDealt.ChangeValue(pTileUnit->GetID(), iTileDamage);
		}
	}
	if (iSplashDamage > 0)
	{
		CvPlot** aNeighbors = GC.getMap().getNeighborsUnchecked(pTestPlot);
		for (int i = 0; i < NUM_DIRECTION_TYPES; i++)
		{
			CvPlot* pAdjacentPlot = aNeighbors[i];
			if (!pAdjacentPlot)
				continue;

			const CvTacticalPlot* adjacentTactPlot = assumedPosition.getTactPlot(pAdjacentPlot->GetPlotIndex());
			if (!adjacentTactPlot)
				continue;

			// Vox Deorum: splash hits every enemy on the tile
			CvUnit* apAdjacentUnits[2] = { adjacentTactPlot->getEnemyUnit(), adjacentTactPlot->getStackedEnemyUnit() };
			if (!apAdjacentUnits[0] || !pUnit->canEverRangeStrikeAt(pAdjacentPlot->getX(), pAdjacentPlot->getY(), pUnitPlot, false))
				continue;

			for (int j = 0; j < 2; j++)
			{
				CvUnit* pAdjacentUnit = apAdjacentUnits[j];
				if (!pAdjacentUnit || pAdjacentPlot->isFortification(pAdjacentUnit->getTeam()))
					continue;

				prevUnitHitPoints.SetValue(pAdjacentUnit->GetID(), pAdjacentUnit->GetCurrHitPoints() - assumedPosition.GetUnitDamage(pAdjacentUnit->GetID()));
				unitDamageDealt.ChangeValue(pAdjacentUnit->GetID(), iSplashDamage);
			}
		}
	}

	int iTotalUnitDamageDealt = 0;
	SUnitIDValueContainer actualDamageDealt;
	int iTotalActualUnitDamageDealt = 0;
	bool bCityKill = false;
	bool bUnitKill = false;
	// Landing chance model, see the top of the function
	bool bUncertainStrike = iStrikeChance < 10000;
	bool bLethalToTarget = false; //the direct target dies if the attack lands
	int iTargetKillWeight = 0; //in 1/10000: the landing chance times the chance the target is still alive

	//bonus for a kill
	//don't be too precise because of randomness in damage calculation added later
	//if it doesn't work out we can try again
	//better than assuming it's not a kill and having a melee unit end up in a bad place
	if (iPrevCityHitPoints > 0 && iCityDamageDealt >= iPrevCityHitPoints)
	{
		bScoreReduction = false;

		// Weighted by the landing chance
		iBonusScore += (pUnit->GetExtraXPOnKill() * iStrikeChance) / 10000;

		//only melee can capture/kill a city!
		if (!bRanged && pUnit->IsCanAttackWithMove())
			bCityKill = true;
		else
		{
			if (iPrevCityHitPoints > 1)
				iBonusScore += (min(iCityDamageDealt - iPrevCityHitPoints + 1, 3) * iStrikeChance) / 10000;
			iCityDamageDealt = min(iCityDamageDealt, iPrevCityHitPoints - 1);
		}
	}
	for (SUnitIDValueContainer::const_iterator it = unitDamageDealt.begin(); it != unitDamageDealt.end(); ++it)
	{
		// Kills read the certain HP; the damage credit reads the HP expected after earlier uncertain strikes
		int iPrevUnitHitPoints = prevUnitHitPoints.GetValue((*it).first);
		int iExpectedUnitHitPoints = max(0, iPrevUnitHitPoints - assumedPosition.GetUncertainUnitDamage((*it).first));
		int iUnitDamageDealt = (*it).second;
		int iUnitDamageCredit = (min(iExpectedUnitHitPoints, iUnitDamageDealt) * iStrikeChance) / 10000;
		bool bDirectTarget = pEnemyUnit && pEnemyUnit->GetID() == (*it).first;

		if (iUnitDamageDealt > iPrevUnitHitPoints && !bUncertainStrike)
			iBonusScore += min(iUnitDamageDealt - iPrevUnitHitPoints, 10);

		actualDamageDealt.SetValue((*it).first, iUnitDamageCredit);

		iTotalUnitDamageDealt += iUnitDamageDealt;
		iTotalActualUnitDamageDealt += iUnitDamageCredit;

		// Only incidental garrison damage from a city strike loses uncertain kill credit.
		// A missile hits the unit directly, so it earns the same credit as in the field.
		if (iPrevUnitHitPoints > 0 && iUnitDamageDealt >= iPrevUnitHitPoints && !(bUncertainStrike && bDirectTarget && pEnemyCity))
		{
			// Only a sure landing kills in the plan. Every kill bonus counts only the kill chance this attack adds.
			int iKillWeight = ((10000 - range(assumedPosition.GetUncertainKillChance((*it).first), 0, 10000)) * iStrikeChance) / 10000;
			int iKillBonus = 0;
			if (bDirectTarget)
			{
				bLethalToTarget = true;
				iTargetKillWeight = iKillWeight;
				if (bUncertainStrike)
					result->iUncertainKillChance = (short)iKillWeight;
				else
					bUnitKill = true;
			}

			iKillBonus += pUnit->GetExtraXPOnKill();

			// Sinking a ship also destroys the aircraft it carries, which we can see
			if (MOD_VOX_TACTICAL_AIR_SEARCH && bDirectTarget && pEnemyUnit->getDomainType() == DOMAIN_SEA)
				iKillBonus += 15 * TacticalAIHelpers::CountVisibleAircraftCargo(pEnemyUnit, pUnit->getTeam());

			if (!bUncertainStrike)
			{
				bScoreReduction = false;

				if (pUnit->getHPHealedIfDefeatEnemy() > 0)
					// The missing HP includes damage and heals planned earlier
					iDamageReceived = max(iDamageReceived - pUnit->getHPHealedIfDefeatEnemy(), -(pUnit->getDamage() + iSelfDamage)); //may turn negative, but can't heal more than current damage
			}

			// pillage fortification on kill?
			if (pUnit->IsPillageFortificationsOnKill())
			{
				if (pTestPlot->getImprovementType() != NO_IMPROVEMENT && !pTestPlot->IsImprovementPillaged())
				{
					CvImprovementEntry* pkImprovementInfo = GC.getImprovementInfo(pTestPlot->getImprovementType());
					if (pkImprovementInfo->IsNoFollowUp() && GET_PLAYER(pUnit->getOwner()).IsAtWarWith(pTestPlot->getOwner()))
					{
						iKillBonus += 15;
						// Citadel
						if (pkImprovementInfo->GetNearbyEnemyDamage() > 0 || pkImprovementInfo->GetDefenseModifier() >= 50)
						{
							iKillBonus += 15;
						}
					}
				}
			}

			// Only consider yield bonus for direct kills (not kills via splash damage)
			bool bYieldBonus = false;
			if (pEnemyUnit && pEnemyUnit->GetID() == (*it).first && pEnemyUnit->IsCombatUnit())
			{
				bYieldBonus = pUnit->GetGoldenAgeValueFromKills() > 0;

				if (!bYieldBonus)
				{
					UnitTypes eUnitType = pUnit->getUnitType();
					CvUnitEntry* pkUnitInfo = GC.getUnitInfo(eUnitType);

					for (int iI = 0; iI < NUM_YIELD_TYPES; iI++)
					{
						YieldTypes eYield = (YieldTypes)iI;

						bYieldBonus = (pEnemyUnit->isBarbarian() && (pUnit->getYieldFromBarbarianKills(eYield) || pkUnitInfo->GetYieldFromBarbarianKills(eYield)))
							|| pUnit->getYieldFromKills(eYield) || pkUnitInfo->GetYieldFromKills(eYield);

						if (bYieldBonus)
							break;
					}
				}

				if (bYieldBonus)
					iKillBonus += 20;
			}

			iBonusScore += (iKillBonus * iKillWeight) / 10000;
		}
	}

	// The city damage credit, like the unit credit, reads the HP expected after earlier uncertain strikes and is
	// weighted by the landing chance
	int iExpectedCityHitPoints = iPrevCityHitPoints;
	if (pEnemyCity && assumedPosition.GetUncertainCityDamage(pEnemyCity->GetID()) > 0)
		iExpectedCityHitPoints = max(1, iPrevCityHitPoints - assumedPosition.GetUncertainCityDamage(pEnemyCity->GetID()));
	int iActualCityDamageDealt = (min(iCityDamageDealt, iExpectedCityHitPoints + (pUnit->IsCanAttackRanged() ? 2 : 10)) * iStrikeChance) / 10000;

	result->bUncertain = bUncertainStrike;

	if (bCityKill)
		result->eAssignmentType = A_MELEEKILL;
	else if (bUnitKill)
	{
		//the sim sees hidden submarines, but a ranged kill needs a visible defender when it is executed
		//so a strike on a city whose garrison is a hidden submarine stays a plain strike on the city
		if (bRanged)
		{
			//a defender a predicted retreat moved stands on a plot that is empty on the live board
			const bool bUnitThere = tactPlot->getPlot()->isEnemyUnit(pUnit->getOwner(), true, true) ||
				(pEnemyUnit && assumedPosition.hasEscape() && assumedPosition.hasMovedDefender(pEnemyUnit));
			result->eAssignmentType = bUnitThere ? A_RANGEKILL : A_RANGEATTACK;
		}
		else if (pUnitPlot->isFortification(pUnit->getTeam()) || iPrevCityHitPoints > 0)
			result->eAssignmentType = A_MELEEKILL_NO_ADVANCE;
		else
			result->eAssignmentType = A_MELEEKILL;
	}
	else
		result->eAssignmentType = bRanged ? A_RANGEATTACK : A_MELEEATTACK;

	// A sure attack records the damage it deals (certain record); an uncertain strike records its expected
	// credit (uncertain record, see applyStrikeDamage)
	result->iSelfDamage = iDamageReceived;
	result->unitDamage = bUncertainStrike ? actualDamageDealt : unitDamageDealt;
	result->iCityDamage = bUncertainStrike ? iActualCityDamageDealt : iCityDamageDealt;

	//for melee units we check if the damage received is worth it ...
	// Aircraft return to their base, the turn end danger does not apply to them
	if (iDamageReceived > 0 && !bAir && gSafePlotCount[pUnit->GetID()] > 0)
	{
		float fAggFactor = /*100*/ GD_INT_GET(COMBAT_AI_OFFENSE_DAMAGEWEIGHT) / 100.f;
		switch (eAggLvl)
		{
		case AL_LOW:
			//want to do more damage than we take
			fAggFactor *= 0.7f;
			break;
		case AL_MEDIUM:
			//accept slightly more damage than we deal
			fAggFactor *= 1.1f;
			break;
		case AL_HIGH:
			//we check whether we can survive a counterattack in ScoreCombatUnitTurnEnd
			fAggFactor *= 2.3f;
			break;
		case AL_BRAVEHEART:
			//basically suicide
			fAggFactor *= 4.2f;
			break;
		default:
			result->SetImpossible();
			return false;
		}

		//need to consider danger as well
		//if there are many enemies around we need our melee units as shields, don't waste hp on attacks
		const CvPlot* pPlotAfterAttack = result->advances() ? pTestPlot : pUnitPlot;

		CvTacticalPosition pNewPosition;
		GetNextPosition(assumedPosition, result, pNewPosition);
		int iDanger = GetUnitDangerForPlot(pUnit, pPlotAfterAttack, iSelfDamage + iDamageReceived, pNewPosition);

		bool bBelowHpLimitAfterMeleeAttack = iDanger > pUnit->GetMaxHitPoints();
		//should consider self-damage from previous attacks here ... blitz
		if (iDamageReceived > 0 && pUnit->GetCurrHitPoints() - iDamageReceived < hpLimit[eAggLvl])
			bBelowHpLimitAfterMeleeAttack = true;

		//bias depends on the ratio of friendly to enemy units
		int iScaledDamage = int((iTotalUnitDamageDealt + iCityDamageDealt) * fAggBias * fAggFactor + 0.5f);
		int iDamageDelta = iScaledDamage - iDamageReceived;
		bool bVoluntaryCancel = (bBelowHpLimitAfterMeleeAttack && iDamageDelta < 0 && result->eAssignmentType != A_MELEEKILL && result->eAssignmentType != A_MELEEKILL_NO_ADVANCE);
		bool bSuicideCancel = (pUnit->GetCurrHitPoints() - iDamageReceived < 3) && eAggLvl != AL_BRAVEHEART; //in the real event there will be some randomness!
		if (bVoluntaryCancel || bSuicideCancel)
		{
			result->SetImpossible();
			return false;
		}
	}

	//finally the almighty score
	//add previous damage again and again to make concentrated fire attractive
	//todo: consider pEnemy->getUnitInfo().GetProductionCost() and pEnemy->GetBaseCombatStrength()
	//todo: normalize damage done by max hp to balance between city attacks and unit attacks?
	// iActualCityDamageDealt is computed above, with the landing chance

	int iActualDamageTaken = min(iDamageReceived, pUnit->GetCurrHitPoints() - iSelfDamage);
	if (iActualDamageTaken < 0)
		iActualDamageTaken = max(iActualDamageTaken, -(pUnit->getDamage() + iSelfDamage));


	// Focus on low HP units/cities
	int iTotalActualDamageDealt = iActualCityDamageDealt + iTotalActualUnitDamageDealt;
	if (iTotalActualDamageDealt > 0)
	{
		// Against the HP expected after earlier uncertain strikes, like the damage credit
		int iPrevUnitHitPoints = pEnemyUnit ? prevUnitHitPoints.GetValue(pEnemyUnit->GetID()) : 0;
		if (pEnemyUnit && iPrevUnitHitPoints > 0)
			iPrevUnitHitPoints = max(1, iPrevUnitHitPoints - assumedPosition.GetUncertainUnitDamage(pEnemyUnit->GetID()));
		int iHpAfterAttack = iPrevUnitHitPoints > 0 ? iPrevUnitHitPoints - actualDamageDealt.GetValue(pEnemyUnit->GetID()) : -1;
		//the city value only applies when the target is a city (for a unit target it is 0 - 0)
		if (iHpAfterAttack == -1 || (pEnemyCity && iHpAfterAttack > iExpectedCityHitPoints - iActualCityDamageDealt))
			iHpAfterAttack = iExpectedCityHitPoints - iActualCityDamageDealt;
		iBonusScore += min(max(30 - iHpAfterAttack, 0), iTotalActualDamageDealt);
	}

	if (bScoreReduction)
		iBonusScore -= 10;

	// OCCUPATION scales city damage and the capture bonus, ATTRITION unit damage and the kill bonus.
	// A hit on an enemy land unit standing on our land reads ATTRITION as max(ATTRITION, 50 + (HOLD_GROUND - 50) / 2).
	int iUnitDamageWeight = assumedPosition.getFlavorWeight(STacticalFlavors::ATTRITION);
	if (pEnemyUnit && pEnemyUnit->getDomainType() == DOMAIN_LAND && pTestPlot->getTeam() == pUnit->getTeam())
		iUnitDamageWeight = assumedPosition.getGroundAttritionWeight();
	int iCityDamageShift = assumedPosition.scaleAttackByFlavor(STacticalFlavors::OCCUPATION, iActualCityDamageDealt) - iActualCityDamageDealt;
	int iUnitDamageShift = CvTacticalPosition::scaleAttackByWeight(iUnitDamageWeight, iTotalActualUnitDamageDealt) - iTotalActualUnitDamageDealt;
	int iKillBonusShift = (bLethalToTarget && !bCityKill) ? CvTacticalPosition::scaleAttackByWeight(iUnitDamageWeight, 15) - 15 : 0;

	// Fade each positive damage shift by trade quality t x safety s, and the kill bonus shift by s.
	// t = (dealt - max(0, taken)) / dealt and s = 1 - k x danger / HP^2 after the attack, both within [0, 1],
	// with k the turn-end safety factor. Integer math keeps the result exact; negative shifts stay as they are.
	// The capture bonus keeps its full shift.
	if (iCityDamageShift > 0 || iUnitDamageShift > 0 || iKillBonusShift > 0)
	{
		// An aircraft returns to its base, so it has no turn end danger to fade the shifts by
		int iDanger = 0;
		if (!bAir)
		{
			const CvPlot* pPlotAfterAttack = result->advances() ? pTestPlot : pUnitPlot;
			CvTacticalPosition pNewPosition;
			GetNextPosition(assumedPosition, result, pNewPosition);
			iDanger = GetUnitDangerForPlot(pUnit, pPlotAfterAttack, iSelfDamage + iDamageReceived, pNewPosition);
			if (result->escape == STacticalAssignment::EITHER)
				iDanger = max(iDanger, GetUnitDangerForPlot(pUnit, pTestPlot, iSelfDamage + iDamageReceived, pNewPosition));
		}

		int iHitPointsAfterAttack = max(1, pUnit->GetCurrHitPoints() - iSelfDamage - iActualDamageTaken);
		int iSafetyFactor = GetTurnEndSafetyFactor(pUnit, result->eAssignmentType, assumedPosition);
		long long iSafety = max(0LL, GetTurnEndSafetyMargin(iHitPointsAfterAttack, iDanger, iSafetyFactor, assumedPosition));
		long long iSafetyScale = (long long)iHitPointsAfterAttack * iHitPointsAfterAttack * assumedPosition.getFlavorWeight(STacticalFlavors::RISK);
		long long iTrade = max(0, iTotalActualDamageDealt - max(0, iActualDamageTaken));
		long long iTradeSafetyScale = max(1, iTotalActualDamageDealt) * iSafetyScale;

		if (iCityDamageShift > 0)
			iCityDamageShift = (int)(iCityDamageShift * iTrade * iSafety / iTradeSafetyScale);
		if (iUnitDamageShift > 0)
			iUnitDamageShift = (int)(iUnitDamageShift * iTrade * iSafety / iTradeSafetyScale);
		if (iKillBonusShift > 0)
			iKillBonusShift = (int)(iKillBonusShift * iSafety / iSafetyScale);
	}

	// The kill bonus counts only the kill chance this attack adds (all of it for a sure kill of an untouched target)
	if (bCityKill)
		iBonusScore += assumedPosition.scaleAttackByFlavor(STacticalFlavors::OCCUPATION, 100);
	else if (bLethalToTarget)
		iBonusScore += ((15 + iKillBonusShift) * iTargetKillWeight) / 10000;

	// Divide each enemy's fixed city-threat credit across the HP this search removes.
	// Difference cumulative credit so split hits and overkill cannot earn the same protection twice.
	if (!gCityThreatCredits.empty())
	{
		int iCityThreatBonus = 0;
		for (SUnitIDValueContainer::const_iterator it = actualDamageDealt.begin(); it != actualDamageDealt.end(); ++it)
		{
			map<int, SCityThreatCredit>::const_iterator threat = gCityThreatCredits.find((*it).first);
			if (threat == gCityThreatCredits.end() || (*it).second <= 0)
				continue;
			const SCityThreatCredit& credit = threat->second;
			// Earlier uncertain strikes' expected damage already earned its share
			int iDamageBefore = range(assumedPosition.GetUnitDamage((*it).first) + assumedPosition.GetUncertainUnitDamage((*it).first), 0, credit.iRootHP);
			int iDamageAfter = min(credit.iRootHP, iDamageBefore + (*it).second);
			iCityThreatBonus += credit.iCredit * iDamageAfter / credit.iRootHP - credit.iCredit * iDamageBefore / credit.iRootHP;
		}
		// Splash can hit several threats, but the extra attack term keeps the usual score cap.
		iBonusScore += min(iCityThreatBonus, TACTICAL_FLAVOR_ATTACK_SHIFT_LIMIT);
	}

	// A Withdraw attack that neither kills nor captures keeps three tenths of the damage dealt and its
	// bonus, while the damage taken stays in full. A kill or a capture keeps the full score.
	int iDealtScore = iActualCityDamageDealt + iCityDamageShift + iTotalActualUnitDamageDealt + iUnitDamageShift;
	int iDealtBonus = iBonusScore;
	if (assumedPosition.isWithdraw() && !bCityKill && !bUnitKill)
	{
		iDealtScore = iDealtScore * TACTICAL_WITHDRAW_ATTACK_SCALE / TACTICAL_WITHDRAW_ATTACK_SCALE_BASE;
		iDealtBonus = iDealtBonus * TACTICAL_WITHDRAW_ATTACK_SCALE / TACTICAL_WITHDRAW_ATTACK_SCALE_BASE;
	}
	result->SetScore(0, iDealtBonus, iDealtScore - iActualDamageTaken);

	return bCityKill || bUnitKill;
}

bool TacticalAIHelpers::IsPlayerCitadel(const CvPlot* pPlot, PlayerTypes ePlayer)
{
	if (!pPlot || ePlayer==NO_PLAYER || pPlot->getOwner() != ePlayer)
		return false;

	// Citadel here?
	ImprovementTypes eImprovement = pPlot->getImprovementType();
	if (eImprovement != NO_IMPROVEMENT && !pPlot->IsImprovementPillaged())
	{
		CvImprovementEntry* pInfo = GC.getImprovementInfo(eImprovement);
		if (pInfo->GetNearbyEnemyDamage() <= /*10 in CP, 5 in VP*/ GD_INT_GET(ENEMY_HEAL_RATE))
			return false;

		if (pInfo->GetDefenseModifier() < 50)
			return false;

		return true;
	}
	
	return false;
}

int TacticalAIHelpers::GetOtherPlayerImprovementDamage(const CvPlot* pPlot, PlayerTypes ePlayer, bool bCheckWar)
{
	if (!pPlot || ePlayer==NO_PLAYER || !pPlot->isOwned())
		return 0;

	// Citadel here?
	ImprovementTypes eImprovement = pPlot->getImprovementType();
	if (eImprovement != NO_IMPROVEMENT && !pPlot->IsImprovementPillaged())
	{
		CvImprovementEntry* pInfo = GC.getImprovementInfo(eImprovement);
		if (pInfo->GetNearbyEnemyDamage() == 0)
			return 0;

		if (!bCheckWar || GET_PLAYER(ePlayer).IsAtWarWith(pPlot->getOwner()))
			return pInfo->GetNearbyEnemyDamage();
	}
	
	return 0;
}

int TacticalAIHelpers::SentryScore(const CvPlot * pPlot, PlayerTypes ePlayer)
{
	TeamTypes eTeam = GET_PLAYER(ePlayer).getTeam();
	int iScore = pPlot->defenseModifier(eTeam, false, false);

	//basically check for plots with good visibility
	const vector<CvPlot*>& possibleEnemyPlots = GC.getMap().GetPlotsAtRangeX(pPlot, 2, true, true);
	for (size_t i = 0; i < possibleEnemyPlots.size(); i++)
	{
		//there may be a sentinel null pointer
		if (possibleEnemyPlots[i] == NULL)
			continue;
		//really we should consider whether the enemy can move there, not our team ...
		if (!possibleEnemyPlots[i]->isValidMovePlot(ePlayer, false))
			continue;

		iScore += 23; //less than a good defense bonus ...
	}

	return iScore;
}

// Heals our simulated units on the plot, each by no more than the health it is missing
static int HealUnitsInPlot(SUnitIDValueContainer& unitHealing, int& iDamageDelta, const CvTacticalPlot* tactPlot, int iHealAmount, const CvTacticalPosition& assumedPosition)
{
	if (!tactPlot)
		return 0;

	// an empty plot heals nothing, but the running total is still returned
	if (!tactPlot->hasSimUnit())
		return iDamageDelta;

	const vector<STacticalUnit>& units = assumedPosition.getPlacedUnits();
	for (vector<STacticalUnit>::const_iterator it = units.begin(); it != units.end(); ++it)
	{
		if (it->iPlotIndex != tactPlot->getPlotIndex())
			continue;

		CvUnit* pUnit = GET_PLAYER(assumedPosition.getPlayer()).getUnit(it->iUnitID);
		if (!pUnit || pUnit->IsCannotHeal(true))
			continue;

		const SUnitStats* unit = assumedPosition.GetUnitStats(it->iUnitID);
		// A unit whose planned damage kills it has nothing left to heal
		if (unit && unit->iSelfDamage >= pUnit->GetCurrHitPoints())
			continue;

		int iActualHealAmount = min(iHealAmount, pUnit->getDamage() + (unit ? unit->iSelfDamage : 0));
		if (iActualHealAmount <= 0)
			continue;

		unitHealing.ChangeValue(pUnit->GetID(), iActualHealAmount);
		iDamageDelta += iActualHealAmount;
	}

	return iDamageDelta;
}

static int HealAdjacentUnits(SUnitIDValueContainer& unitHealing, int& iDamageDelta, const CvPlot* pPlot, int iDamageAmount, const CvTacticalPosition& assumedPosition)
{
	CvPlot** aNeighbors = GC.getMap().getNeighborsUnchecked(pPlot);
	int iHealing = 0;
	for (int i = 0; i < NUM_DIRECTION_TYPES; i++)
	{
		CvPlot* pAdjacentPlot = aNeighbors[i];
		if (!pAdjacentPlot)
			continue;

		const CvTacticalPlot* adjacentTactPlot = assumedPosition.getTactPlot(pAdjacentPlot->GetPlotIndex());
		if (!adjacentTactPlot)
			continue;

		iHealing += HealUnitsInPlot(unitHealing, iDamageDelta, adjacentTactPlot, iDamageAmount, assumedPosition);
	}
	return iHealing;
}

// Vox Deorum: area damage hits every enemy combat unit on the plot, each up to its remaining HP
static int DamageUnitInPlot(SUnitIDValueContainer& unitDamage, int& iDamageDelta, const CvPlot* pPlot, const CvTacticalPlot* tactPlot, int iDamageAmount, const CvTacticalPosition& assumedPosition)
{
	CvUnit* apUnits[2] = { tactPlot->getEnemyUnit(), tactPlot->getStackedEnemyUnit() };
	int iDamage = 0;
	for (int i = 0; i < 2; i++)
	{
		CvUnit* pUnit = apUnits[i];
		if (!pUnit || pPlot->isFortification(pUnit->getTeam()))
			continue;

		int iActualDamageAmount = min(iDamageAmount, pUnit->GetCurrHitPoints() - assumedPosition.GetUnitDamage(pUnit->GetID()));
		unitDamage.ChangeValue(pUnit->GetID(), iActualDamageAmount);
		iDamage += iActualDamageAmount;
	}
	iDamageDelta += iDamage;
	return iDamage;
}

static int DamageAdjacentUnits(SUnitIDValueContainer& unitDamage, int& iDamageDelta, const CvPlot* pPlot, int iDamageAmount, const CvTacticalPosition& assumedPosition)
{
	int iDamage = 0;
	CvPlot** aNeighbors = GC.getMap().getNeighborsUnchecked(pPlot);
	for (int i = 0; i < NUM_DIRECTION_TYPES; i++)
	{
		const CvPlot* pAdjacentPlot = aNeighbors[i];
		if (!pAdjacentPlot)
			continue;

		const CvTacticalPlot* adjacentTactPlot = assumedPosition.getTactPlot(pAdjacentPlot->GetPlotIndex());
		if (!adjacentTactPlot)
			continue;

		iDamage += DamageUnitInPlot(unitDamage, iDamageDelta, pAdjacentPlot, adjacentTactPlot, iDamageAmount, assumedPosition);
	}
	return iDamage;
}

// the plot score of the unit's latest assignment in the position, or 0
// shared with the air search (CvTacticalSearchShared.h)
int GetPrevPlotScore(int iUnitID, const CvBasePosition& position)
{
	const STacticalAssignment* prevAssignment = position.getLatestAssignment(iUnitID);
	return prevAssignment ? prevAssignment->GetPlotScore() : 0;
}

// Vox Deorum: not static, so the VDRL policy readers can call it through CvTacticalSearchShared.h
STacticalAssignment* ScorePlotForPillageMove(const SUnitStats& unit, const CvTacticalPlot* testPlot, int iAssumedMovesLeft, const CvTacticalPosition& assumedPosition)
{
	//default action is do nothing and invalid score (not -INT_MAX, to prevent overflows!)
	STacticalAssignment* result = gAssignmentStorage.peekNext();
	result->init(unit.iPlotIndex,testPlot->getPlotIndex(), unit.iUnitID, iAssumedMovesLeft, unit.eMoveStrategy, A_PILLAGE, GetPrevPlotScore(unit.iUnitID, assumedPosition));

	//the plot we're checking right now
	const CvPlot* pTestPlot = testPlot->getPlot();
	const CvUnit* pUnit = unit.pUnit;

	int iDamageDelta = 0;
	int iSelfDamage = 0;
	int iBonusScore = 0;

	if (!pUnit->canPillage(pTestPlot) || assumedPosition.plotHasAssignmentOfType(testPlot->getPlotIndex(), A_PILLAGE))
		return result;

	if (pUnit->canPillage(pTestPlot) && !assumedPosition.plotHasAssignmentOfType(testPlot->getPlotIndex(), A_PILLAGE))
	{
		int iPillageCost = pUnit->hasFreePillageMove() ? 0 : pUnit->HasHalfPillageMove() ? (GD_INT_GET(MOVE_DENOMINATOR) / 2) : GD_INT_GET(MOVE_DENOMINATOR);
		result->iRemainingMoves -= min((int)result->iRemainingMoves, iPillageCost);

		int iImprovementDamage = TacticalAIHelpers::GetOtherPlayerImprovementDamage(pTestPlot, assumedPosition.getPlayer(), true);
		if (iImprovementDamage > 0)
			iBonusScore += iImprovementDamage;
		if (iImprovementDamage < 15 && pTestPlot->getResourceType(pUnit->getTeam()) != NO_RESOURCE && GC.getResourceInfo(pTestPlot->getResourceType(pUnit->getTeam()))->getResourceUsage() == RESOURCEUSAGE_STRATEGIC)
			iBonusScore += 15;
		else if (iImprovementDamage < 10 && pTestPlot->getOwner() != NO_PLAYER && pTestPlot->getRouteType() != NO_ROUTE && (pTestPlot->isHills() || pTestPlot->IsTerrainDesert() || pTestPlot->IsFeatureMarsh() || pTestPlot->IsFeatureForest() || pTestPlot->isRiver()))
		{
			// route in rough terrain?
			iBonusScore += 10;
		}
		
		// Take the potential heal, since damage planned earlier in the search can be healed too
		int iPotentialHeal = pUnit->getPillageHealAmount(pTestPlot, true);
		// But a unit whose planned damage kills it has nothing left to heal
		int iHealAmount = unit.iSelfDamage >= pUnit->GetCurrHitPoints() ? 0 : min(iPotentialHeal, pUnit->getDamage() + unit.iSelfDamage);
		if (iHealAmount > 0)
		{
			iSelfDamage -= iHealAmount;
			iDamageDelta += iHealAmount;
		}

		if (pTestPlot->getImprovementType() != NO_IMPROVEMENT && !pTestPlot->IsImprovementPillaged())
		{
			iBonusScore += pUnit->GetXPFromPillaging();

			// As in CvUnit::pillage, neighbors only heal if the pillage can heal the pillager
			int iAOEHeal = pUnit->getAOEHealOnPillage();
			if (iAOEHeal > 0 && iPotentialHeal > 0)
				HealAdjacentUnits(result->unitHealing, iDamageDelta, pTestPlot, iAOEHeal, assumedPosition);

			int iAOEDamage = pUnit->getAOEDamageOnPillage();
			if (iAOEDamage > 0)
				DamageAdjacentUnits(result->unitDamage, iDamageDelta, pTestPlot, iAOEDamage, assumedPosition);
		}
	}

	result->iSelfDamage = iSelfDamage;
	result->SetScore(0, iBonusScore, iDamageDelta);
	
	return result;
}


bool isKillAssignment(eUnitAssignmentType eAssignmentType)
{
	return eAssignmentType == A_MELEEKILL ||
		eAssignmentType == A_MELEEKILL_NO_ADVANCE ||
		eAssignmentType == A_RANGEKILL;
}

// The turn end danger penalty before its adjustments: danger relative to current hit points, flattened above 225
static int ScaleTurnEndDanger(int iDanger, int iCurrHitPoints)
{
	//make it relative to current hitpoints
	int iScaledDanger = (iDanger * /*100*/ GD_INT_GET(COMBAT_AI_OFFENSE_DANGERWEIGHT)) / max(1, iCurrHitPoints);

	//danger values can get very high if there are many enemy units around, so try to normalize this a bit
	//this maps 225 to 225, higher values get flattened
	if (iScaledDanger > 225)
		iScaledDanger = 15 * sqrti(iScaledDanger);

	return iScaledDanger;
}

// Whether a land unit on a plot of its own team's city would see the city fall even with it inside. The city then
// takes lethal damage, and an enemy the search has not killed can capture it. Lethal damage makes the danger INT_MAX, which
// GetUnitDangerForPlot maps to 10 times max hit points; a survivable share of city damage stays far below.
static bool IsCityFallingInSearch(const CvUnit* pUnit, const CvPlot* pPlot, int iSelfDamage, const CvTacticalPosition& assumedPosition)
{
	if (pUnit->getDomainType() != DOMAIN_LAND || !pPlot->isCity() || pPlot->getTeam() != pUnit->getTeam())
		return false;

	return GetUnitDangerForPlot(pUnit, pPlot, iSelfDamage, assumedPosition) >= 10 * pUnit->GetMaxHitPoints() &&
		TacticalAIHelpers::CanEnemyCaptureCity(pUnit->getOwner(), pPlot, assumedPosition.GetUnitDamageDealt(), &assumedPosition);
}

// Counts combat units and committed defenders by domain.
struct SPlacementCounts
{
	SPlacementCounts()
	{
		for (int i = 0; i < 3; ++i)
			aiUnits[i] = aiCommitted[i] = 0;
	}

	// Adds counts from a tile or a placement change.
	void add(const SPlacementCounts& other)
	{
		for (int i = 0; i < 3; ++i)
		{
			aiUnits[i] += other.aiUnits[i];
			aiCommitted[i] += other.aiCommitted[i];
		}
	}

	int aiUnits[3];
	int aiCommitted[3];
};

// Holds the adjacent counts and the directions with a committed defender.
struct SPlacementNeighbors : SPlacementCounts
{
	SPlacementNeighbors() : iCoveredDirections(0) {}

	unsigned int iCoveredDirections;
};

// The unit that would defend this tile and the damage it can absorb.
struct SPlacementProtection
{
	SPlacementProtection() : pDefender(NULL), iHitPoints(0), iDanger(0) {}

	// Returns the part of the penalty that reaches an occupant behind the defender.
	int exposedPenalty(const CvUnit* pUnit, int iPenalty) const
	{
		if (!pDefender || pDefender == pUnit)
			return iPenalty;
		if (iDanger <= iHitPoints)
			return 0;
		return static_cast<int>(static_cast<long long>(iPenalty) * (iDanger - iHitPoints) / iDanger);
	}

	const CvUnit* pDefender;
	int iHitPoints;
	int iDanger;
};

// Score the end position. A caller requesting the score for an unsafe plot receives its safety result separately.
int ScoreCombatUnitTurnEnd(const CvUnit* pUnit, eUnitAssignmentType eLastAssignment, const CvTacticalPlot* testPlot, int iDanger,
							CvTacticalPlot::eTactPlotDomain eRelevantDomain, int iSelfDamage,
							const CvTacticalPosition& assumedPosition, eUnitMoveEvalMode evalMode, bool bRelaxedCheck, bool bOnlyCheckImpossible,
							SCargoCountSnapshot* pCargoSnapshot, bool* pbUnsafe, int* piDangerPenalty = NULL, const SPlacementNeighbors* pNeighbors = NULL)
{
	int iResult = 0;
	const CvPlot* pTestPlot = testPlot->getPlot();

	//the danger value reflects any defensive terrain bonuses
	//but unfortunately danger is not very useful here
	// * ZOC is unclear during simulation
	// * freshly revealed enemy units are not considered
	int iNumAdjFriendlies = (evalMode == EM_FINAL) ? testPlot->getNumAdjacentFriendliesEndTurn(eRelevantDomain, pNeighbors)
		: testPlot->getNumAdjacentFriendlies(eRelevantDomain, -1, pNeighbors);
	const CvTacticalPlot::eTactPlotDomain eUnitDomain = DomainForUnit(pUnit);
	if (bRelaxedCheck) //assume we have friends which might catch up to us later
		iNumAdjFriendlies++;
	bool bIsFrontlineCitadelOrCity = (testPlot->isFriendlyCitadel() || pTestPlot->isCity()) && pUnit->getDomainType() == DOMAIN_LAND && testPlot->getEnemyDistance() < 3;
	// A city that falls even with this unit inside gets neither the bonus nor the exemptions
	if (bIsFrontlineCitadelOrCity && IsCityFallingInSearch(pUnit, pTestPlot, iSelfDamage, assumedPosition))
		bIsFrontlineCitadelOrCity = false;

	//don't do it if it's a death trap (unless there is no other choice ...)
	const int iNumAdjEnemies = testPlot->getNumAdjacentEnemies(CvTacticalPlot::TD_BOTH);
	bool bUnsafe = !bIsFrontlineCitadelOrCity &&
		(iNumAdjEnemies > 3 || (iNumAdjEnemies == 3 && assumedPosition.getAggressionBias() < 1));
	if (bUnsafe && !pbUnsafe)
		return INT_MAX;

	int iMaxHitPoints = pUnit->GetMaxHitPoints();
	int iCurrHitPoints = iMaxHitPoints - pUnit->getDamage() - iSelfDamage;

	//unseen enemies might be hiding behind the edge, so assume danger there (unless it is a city)
	if (testPlot->isEdgePlot() && !pTestPlot->isCity())
	{
		//siege units (with limited visibility) should not move there unless covered (the -1 is important)
		if (pUnit->visibilityRange() < 2 && testPlot->getNumAdjacentFriendlies(eUnitDomain, -1, pNeighbors) < 2)
		{
			if (!pbUnsafe)
				return INT_MAX;
			bUnsafe = true;
		}
		
		iDanger = max(iMaxHitPoints / 2, iDanger);
	}
	if (!MOD_COMBATAI_TWO_PASS_DANGER && !bOnlyCheckImpossible)
	{
		if (iDanger > 0 && (iDanger > iMaxHitPoints || !testPlot->isEdgePlot()) && testPlot->hasCoverFromOtherUnits(assumedPosition, pNeighbors))
			//check for cover and assume this would help us
			iDanger /= 2;
	}

	if (iDanger > 0)
	{
		//avoid extreme danger, except in citadels
		if (!bIsFrontlineCitadelOrCity && assumedPosition.getAggressionLevel() != AL_BRAVEHEART)
		{
			//extra careful with ranged / siege units / carriers
			if (pUnit->AI_getUnitAIType() == UNITAI_RANGED || pUnit->AI_getUnitAIType() == UNITAI_CITY_BOMBARD || pUnit->AI_getUnitAIType() == UNITAI_CARRIER_SEA)
			{
				if (iDanger > iCurrHitPoints)
				{
					if (!pbUnsafe)
						return INT_MAX;
					bUnsafe = true;
				}
			}

			//if there is nothing we would cover or that covers us or we are low on health, don't do it
			// RISK scales the safety factor
			int iSafetyFactor = GetTurnEndSafetyFactor(pUnit, eLastAssignment, assumedPosition);
			if (GetTurnEndSafetyMargin(iCurrHitPoints, iDanger, iSafetyFactor, assumedPosition) < 0)
			{
				if (!pbUnsafe)
					return INT_MAX;
				bUnsafe = true;
			}
		}

		if (!bOnlyCheckImpossible)
		{
			int iScaledDanger = ScaleTurnEndDanger(iDanger, iCurrHitPoints);

			//try to be more careful with highly promoted units
			iScaledDanger += (pUnit->getExperienceTimes100() - GET_PLAYER(assumedPosition.getPlayer()).GetAvgUnitExp100()) / 200;

			//no reason to run into the enemy alone
			if (iNumAdjFriendlies == 0)
				iScaledDanger *= 2;

			// A ship counts the aircraft it carries as lost with it
			if (MOD_VOX_TACTICAL_AIR_SEARCH && pUnit->getDomainType() == DOMAIN_SEA)
				iScaledDanger *= 1 + assumedPosition.countCargoAircraft(pUnit->GetID(), false, pCargoSnapshot);

			//penalty for high danger plots (should this be personality dependent?)
			// RISK divides the danger penalty, so a higher flavor tolerates more danger
			const int iPenalty = assumedPosition.scaleByFlavor(STacticalFlavors::RISK, iScaledDanger, true);
			if (piDangerPenalty)
				*piDangerPenalty = max(0, iPenalty);
			iResult -= iPenalty;
		}
	}

	if (pbUnsafe)
		*pbUnsafe = bUnsafe;

	if (bOnlyCheckImpossible)
		return 1;

	//try to stay together, in pairs at least
	if (iNumAdjFriendlies > 0)
	{
		//very vulnerable units
		if (pUnit->AI_getUnitAIType() == UNITAI_CARRIER_SEA || pUnit->AI_getUnitAIType() == UNITAI_CITY_BOMBARD)
			iResult += iNumAdjFriendlies * 11;
		else
			iResult += 7 + iNumAdjFriendlies;
	}
	//when in doubt, hide from the enemy
	if (!testPlot->isVisibleToEnemy())
		iResult++;

	//try to occupy enemy citadels!
	int iImprovementDamage = testPlot->getHostileImprovementDamage();
	if (iImprovementDamage > 0)
		iResult += iImprovementDamage / 3;

	//also occupy our own citadels
	if (bIsFrontlineCitadelOrCity)
	{
		// The city hold weight scales the bonus in our own city, HOLD_GROUND in a citadel.
		// A city captured during the search keeps the unscaled bonus.
		int iHoldWeight = assumedPosition.getFlavorWeight(STacticalFlavors::HOLD_GROUND);
		bool bOwnCity = pTestPlot->isCity() && pTestPlot->getTeam() == pUnit->getTeam();
		if (pTestPlot->isCity())
			iHoldWeight = bOwnCity ? assumedPosition.getHoldCityWeight() : 1000;
		int iHoldBonus = TACTICAL_COMBAT_CITADEL_BONUS;
		if (pUnit->GetRange() <= 1 && testPlot->getNumAdjacentFriendlies(CvTacticalPlot::TD_LAND, -1, pNeighbors) > 0 && testPlot->getNumAdjacentEnemies(CvTacticalPlot::TD_LAND) == 0)
			iHoldBonus = TACTICAL_COMBAT_CITADEL_BONUS/2;

		// Vox Deorum: the danger penalty already accounts for the city protecting the unit.
		if (bOwnCity)
			iHoldBonus += TacticalAIHelpers::GetGarrisonStrengthScore(pUnit, pTestPlot->getPlotCity());
		iResult += CvTacticalPosition::scaleByWeight(iHoldWeight, iHoldBonus);
	}

	//try not to be a sitting duck (faster than isNativeDomain but not entirely accurate)
	if (pUnit->getDomainType() != pTestPlot->getDomain())
		iResult-=3;

	//sometimes danger is zero, but maybe we're wrong, so look at plot defense too
	int iDefense = pTestPlot->defenseModifier(pUnit->getTeam(),false,false);
	iResult += iDefense / 5;

	// HOLD_GROUND holds ground in friendly territory, more so on good defensive terrain.
	// Below 50 only the flat part applies, so a low flavor never makes cover look worse.
	int iHoldGroundWeight = assumedPosition.getFlavorWeight(STacticalFlavors::HOLD_GROUND);
	if (iHoldGroundWeight != 1000 && pUnit->getDomainType() == DOMAIN_LAND && pTestPlot->getTeam() == pUnit->getTeam())
		iResult += assumedPosition.getFlavorBonus(STacticalFlavors::HOLD_GROUND, iHoldGroundWeight > 1000 ? 5 + iDefense / 5 : 5);

	//todo: take into account mobility at the proposed plot
	//todo: take into account ZOC when ending the turn

	return iResult;
}

// Value of taking a civilian, before converting damage points to plot points.
static int CivilianCaptureValue(const CvUnit* pCivilian)
{
	return pCivilian->AI_getUnitAIType() == UNITAI_WORKER ? 20 : 150;
}

// Both starting scores must come from this unit in assumedPosition. Only intermediate moves use the trade score.
static STacticalAssignment* ScorePlotForCombatUnitMove(const SUnitStats& unit, const CvTacticalPlot* testPlot, const CvTacticalPosition& assumedPosition, eUnitMoveEvalMode evalMode,
	int iPrevPlotScore, int iFromTradeScore, int* piMoveDanger = NULL, SCargoCountSnapshot* pCargoSnapshot = NULL,
	int* piPlacementScore = NULL, int* piDangerPenalty = NULL, const SPlacementNeighbors* pNeighbors = NULL, bool bStartingCover = false, const vector<int>* pPatrols = NULL)
{
	//default action is do nothing and invalid score (not -INT_MAX, to prevent overflows!)
	STacticalAssignment* result = gAssignmentStorage.peekNext();
	result->init(unit.iPlotIndex,testPlot->getPlotIndex(), unit.iUnitID, unit.iMovesLeft, unit.eMoveStrategy, A_MOVE, iPrevPlotScore);

	//the plot we're checking right now
	const CvPlot* pTestPlot = testPlot->getPlot();
	const CvUnit* pUnit = unit.pUnit;

	//different contributions
	int iDangerScore = 0;
	int iPlotScore = 0;
	// A Withdraw search's enemy distance and pull home, in the same plot points as danger
	int iWithdrawScore = 0;
	int iBonusScore = 0;
	int iDamageDelta = 0;
	int iSelfDamage = 0;
	// The heal credit kept aside until the plot's danger is known
	int iHealCredit = 0;
	bool bUnsafeFinalPlot = false;

	int iCurrentHealth = pUnit->GetCurrHitPoints() - unit.iSelfDamage;

	// Compare locations without simulating another move, heal, or attack.
	const bool bPlacementOnly = piPlacementScore != NULL;
	bool bMoving = !bPlacementOnly && unit.iPlotIndex != pTestPlot->GetPlotIndex();

	if (!bMoving)
		result->eAssignmentType = A_FINISH_TEMP;

	//ranged attacks are cross-domain
	CvTacticalPlot::eTactPlotDomain eRelevantDomain = pUnit->IsCanAttackRanged() ? CvTacticalPlot::TD_BOTH : pTestPlot->isWater() ? CvTacticalPlot::TD_SEA : CvTacticalPlot::TD_LAND;

	// Skirmishers should go to the front line when they can attack
	eUnitMovementStrategy eMoveStrategy = unit.eMoveStrategy;
	bool bSkirmisher = unit.iAttacksLeft > 0 && pUnit->GetRange() == 1 && (unit.iMovesLeft > GD_INT_GET(MOVE_DENOMINATOR) || (!pUnit->canMoveAfterAttacking() && unit.iMovesLeft > 0));
	if (bSkirmisher)
		eMoveStrategy = MS_FIRSTLINE;

	//zero to TACTICAL_COMBAT_MAX_TARGET_DISTANCE
	static const int iPlotScoreForEnemyDistanceLandAttack[5][5] = {
		{ -1,-1,-1,-1,-1 }, //none (should not occur)
		{ 12, 12, 6, 1, -1 }, //firstline (note that it's ok to evaluate the score in an enemy plot for a firstline unit -> meleekill) 
		{ -1, 8, 12, 2, -1 }, //secondline
		{  1, 1, 8, 12, -1 }, //thirdline (ranged and damaged melee units)
		{ -1, 1, 8,  8, -1 }, //support (can also happen for damaged melee units)
	};
	static const int iPlotScoreForEnemyDistanceSeaAttack[5][5] = {
		{ -1,-1,-1,-1,-1 }, //none (should not occur)
		{ 12, 8, 6, 1, -1 }, //firstline (note that it's ok to evaluate the score in an enemy plot for a firstline unit -> meleekill) 
		{ -1, 8, 8, 6, -1 }, //secondline
		{  1, 6, 8, 8, -1 }, //thirdline (ranged and damaged melee units)
		{ -1, 1, 8,  8, -1 }, //support (can also happen for damaged melee units)
	};
	static const int iPlotScoreForTargetDistanceEscort[5][5] = {
		{ -1,-1,-1,-1,-1 }, //none (should not occur)
		{  6, 6, 5, 3, 1 }, //firstline can go anywhere but outside when in doubt
		{  8, 8, 3, 2, 1 }, //secondline prefers "inside"
		{  10, 10, 2, 1, 1 }, //thirdline prefers inside even more
		{  8, 8, 2, 1, 1 }, //support (can also happen for damaged melee units)
	};

	//lookup desirability by unit strategy / enemy distance
	//even for intermediate plots, so as not to bias against them
	if (assumedPosition.haveEnemies())
	{
		// A Withdraw search reads the plain enemy distance for every unit, without the line-of-sight
		// filter, and scores it from its own rows.
		if (assumedPosition.isWithdraw())
		{
			int iWithdrawDistance = testPlot->getEnemyDistance(eRelevantDomain);
			// distance 0 scores as 1
			if (iWithdrawDistance < 1)
				iWithdrawDistance = 1;
			// the first row follows the unit's assigned move strategy; a skirmisher's first-line override belongs to the fight search
			const int* aiWithdrawDistanceScore = unit.eMoveStrategy == MS_FIRSTLINE
				? TACTICAL_WITHDRAW_ENEMY_DISTANCE_FIRSTLINE
				: TACTICAL_WITHDRAW_ENEMY_DISTANCE_OTHER;
			iWithdrawScore = aiWithdrawDistanceScore[iWithdrawDistance];

			// the city is the sanctuary
			if (pTestPlot->isFriendlyCity(*pUnit))
				iWithdrawScore = TACTICAL_WITHDRAW_ENEMY_DISTANCE_CITY;
		}
		else
		{
			int iEnemyDistance = !pUnit->IsCanAttackRanged() || pUnit->IsRangeAttackIgnoreLOS() || pUnit->GetRange() < 2
				? testPlot->getEnemyDistance(eRelevantDomain)
				: testPlot->getRangedAttackEnemyDistance(eRelevantDomain);

			iPlotScore = pUnit->getDomainType() != DOMAIN_SEA
				? iPlotScoreForEnemyDistanceLandAttack[eMoveStrategy][iEnemyDistance]
				: iPlotScoreForEnemyDistanceSeaAttack[eMoveStrategy][iEnemyDistance];

			// HOLD_GROUND above 50 weakens the pull toward the enemy outside friendly territory
			if (iPlotScore > 0 && assumedPosition.getFlavorWeight(STacticalFlavors::HOLD_GROUND) > 1000
				&& pUnit->getDomainType() == DOMAIN_LAND && pTestPlot->getTeam() != pUnit->getTeam())
				iPlotScore = assumedPosition.scaleByFlavor(STacticalFlavors::HOLD_GROUND, iPlotScore, true);

			if (pTestPlot->isFriendlyCity(*pUnit))
				iPlotScore = 12;
			// wounded units and scouts can go wherever as long as they don't die (danger checked later)
			else if (iCurrentHealth < gMinHpForTactsim || pUnit->getUnitInfo().GetDefaultUnitAIType() == UNITAI_EXPLORE)
				iPlotScore = 12;

			// move skirmishers in to fire
			if (bSkirmisher && iEnemyDistance == 1)
				iPlotScore += 3;

			// if we are not in a good spot, try moving
			if (!bPlacementOnly && iPlotScore <= 6 && pTestPlot == pUnit->plot() && pUnit->getDamage() + unit.iSelfDamage < 10)
				iPlotScore -= 2;

			// Move melee units in to capture cities
			if (!pUnit->IsCanAttackRanged() && testPlot->getEnemyDistance() == 1)
			{
				CvCity* pAdjacentCity = pTestPlot->GetAdjacentCity();
				if (pAdjacentCity && pAdjacentCity->GetMaxHitPoints() - pAdjacentCity->getDamage() <= 5 && GET_PLAYER(pAdjacentCity->getOwner()).IsAtWarWith(pUnit->getOwner()))
					iPlotScore += 5;
			}

			//if we made a kill, assume we are in a good plot
			//this is very important because enemy distance changes and we might end up with -1
			if (isKillAssignment(unit.eLastAssignment))
				iPlotScore = max(6, iPlotScore);
		}
	}
	else
	{
		//we have no enemies around prepare for the unexpected, melee units screening far from the target, other units closer
		int iTargetDistance = min(plotDistance(*assumedPosition.getTarget(), *pTestPlot), (int)TACTICAL_COMBAT_MAX_TARGET_DISTANCE);

		iPlotScore += iPlotScoreForTargetDistanceEscort[eMoveStrategy][iTargetDistance];
	}

	// A Withdraw search pulls each unit toward the target by the steps beyond the free ones, capped,
	// and treats an unreachable or invalid distance as the cap. The first line trails so that it stays between the
	// enemy and the retreating units.
	if (assumedPosition.isWithdraw())
	{
		int iSteps = TACTICAL_WITHDRAW_DESTINATION_MAX_STEPS;
		if (assumedPosition.getTarget())
		{
			const int iDistance = TacticalAIHelpers::GetPlotDistanceToTarget(pTestPlot->GetPlotIndex(), pUnit->getDomainType());
			// count only the steps beyond the free ones, then cap. The INT_MAX check avoids overflow in the subtraction.
			if (iDistance != INT_MAX)
				iSteps = max(iDistance - TACTICAL_WITHDRAW_DESTINATION_FREE_STEPS, 0);
			if (iSteps > TACTICAL_WITHDRAW_DESTINATION_MAX_STEPS)
				iSteps = TACTICAL_WITHDRAW_DESTINATION_MAX_STEPS;
		}
		const int iPullPerStep = unit.eMoveStrategy == MS_FIRSTLINE
			? TACTICAL_WITHDRAW_DESTINATION_FIRSTLINE
			: TACTICAL_WITHDRAW_DESTINATION_OTHER;
		iWithdrawScore -= iPullPerStep * iSteps;
	}

	if (bMoving && testPlot->isEnemyCivilian()) //unescorted civilian
	{
		if (unit.iMovesLeft > 0 || testPlot->getNumAdjacentEnemies(CvTacticalPlot::TD_LAND) == 0)
		{
			for (int iI = 0; iI < pTestPlot->getNumUnits(); iI++)
			{
				CvUnit* pCivilian = pTestPlot->getUnitByIndex(iI);
				if (pCivilian && pCivilian->IsCivilianUnit() && GET_PLAYER(pUnit->getOwner()).IsAtWarWith(pCivilian->getOwner()))
				{
					//workers are not so important ...
					iBonusScore += CivilianCaptureValue(pCivilian);
					result->eAssignmentType = A_CAPTURE; //important so that the next assignment can be a move again
				}
			}
		}
	}

	// empty barbarian camp
	if (bMoving && testPlot->isRevealedCamp())
	{
		if (!testPlot->isEnemyCombatUnit())
		{
			if (assumedPosition.isEarlyFinish(true))
				iPlotScore = 12;
			iBonusScore += 100;
		}
	}

	//give a bonus for potential fortifying/healing
	const bool bStaying = result->eAssignmentType == A_FINISH_TEMP;
	if (bStaying && !bPlacementOnly)
	{
		if (unit.iMovesLeft == unit.iMaxMoves)
		{
			if (pUnit->getDamage() + unit.iSelfDamage > 0 && !pUnit->IsCannotHeal(/*bConsiderResourceShortage*/ false) && !pUnit->isEmbarked())
			{
				// Medics stand where this position has them.
				UnitRelocations relocations;
				assumedPosition.getRelocatedUnits(relocations);
				int iHealRate = pUnit->ActualHealRate(pTestPlot, false, &relocations);

				if (iHealRate > 0)
				{
					if (iHealRate > pUnit->getDamage() + unit.iSelfDamage)
						iHealRate = pUnit->getDamage() + unit.iSelfDamage;

					iDamageDelta += iHealRate;
					// The credit a Withdraw search may halve once the plot's danger is known
					iHealCredit = iHealRate;
					iSelfDamage -= iHealRate;

					result->eAssignmentType = A_HEAL;
				}
			}
			if (pUnit->IsEverFortifyable() && !pUnit->isEmbarked())
			{
				// This happens at the beginning of our next turn, so we can't assume enemy units will stick around, and we won't deal any damage this turn
				if (pUnit->GetDamageAoEFortified() > 0)
					iBonusScore += testPlot->getNumAdjacentEnemies(CvTacticalPlot::TD_BOTH) * pUnit->GetDamageAoEFortified() / 3;

				if (unit.eMoveStrategy == MS_FIRSTLINE)
					iPlotScore += 1;
			}
		}
		else
		{
			if (pUnit->getDamage() + unit.iSelfDamage > 0 && !pUnit->IsCannotHeal(/*bConsiderResourceShortage*/ true) && !pUnit->isEmbarked())
			{
				if (pUnit->isAlwaysHeal())
				{
					// Medics stand where this position has them.
					UnitRelocations relocations;
					assumedPosition.getRelocatedUnits(relocations);
					int iHealRate = pUnit->ActualHealRate(pTestPlot, false, &relocations);
					if (iHealRate > pUnit->getDamage() + unit.iSelfDamage)
						iHealRate = pUnit->getDamage() + unit.iSelfDamage;

					iSelfDamage -= iHealRate;
				}
				else if (pUnit->GetFlatHealRate() > 0)
				{
					int iHealRate = pUnit->GetFlatHealRate();
					if (iHealRate > pUnit->getDamage() + unit.iSelfDamage)
						iHealRate = pUnit->getDamage() + unit.iSelfDamage;

					iSelfDamage -= iHealRate;
				}
			}
		}

		int iCitadelDamage = testPlot->GetAdjacentImprovementDamage();
		if (iCitadelDamage > 0)
		{
			int iDamageTaken = min(iCurrentHealth, iCitadelDamage);

			iDamageDelta -= iDamageTaken;
			iSelfDamage += iDamageTaken;
		}
	}
	// unit giving extra strength to an adjacent city?
	if (bStaying && pUnit->GetAdjacentCityDefenseMod() > 0 && pTestPlot->IsAdjacentCity(pUnit->getTeam()))
		iPlotScore++;

	// aoe damage on move
	if (bMoving && pUnit->getAoEDamageOnMove() > 0)
		DamageAdjacentUnits(result->unitDamage, iDamageDelta, pTestPlot, pUnit->getAoEDamageOnMove(), assumedPosition);

	// assume difference in danger from AoE damage on move is negligible (it's definitely not worth the CPU time)
	int iDanger = GetUnitDangerForPlot(pUnit, pTestPlot, unit.iSelfDamage + iSelfDamage, assumedPosition, bStartingCover, pPatrols);

	// A Withdraw heal credit is full on a plot with zero danger and halved on a plot with danger
	if (iHealCredit > 0 && assumedPosition.isWithdraw() && iDanger > 0)
		iDamageDelta -= iHealCredit - iHealCredit / TACTICAL_WITHDRAW_HEAL_DIVISOR;

	//many considerations are only relevant if we end the turn here (critical for skirmishers which can move after attacking ...)
	//we only consider this when explicitly ending the turn!
	if (evalMode != EM_INTERMEDIATE)
	{
		result->eAssignmentType = evalMode == EM_FINAL ? A_FINISH : A_INITIAL;

		iDangerScore = ScoreCombatUnitTurnEnd(pUnit, unit.eLastAssignment, testPlot, iDanger,
			eRelevantDomain, unit.iSelfDamage + iSelfDamage, assumedPosition, evalMode, false, false, pCargoSnapshot,
			evalMode == EM_FINAL ? &bUnsafeFinalPlot : NULL, piDangerPenalty, pNeighbors);

		if (iDangerScore == INT_MAX)
		{
			if (gSafePlotCount[unit.iUnitID] > 0)
				return result; //don't do it

			// The initial reference can use the placeholder when the unit has no safe plots.
			//clamp the sentinel to worst-possible arithmetic-safe value
			iDangerScore = SHRT_MIN;
		}
	}
	else
	{
		iDangerScore = -iDanger / 2;

		//scale it up a bit to reduce truncation error during division
		int iOverkillPercent = (100*iDanger) / max(1, iCurrentHealth);
		iDangerScore -= iOverkillPercent / 20;

		//there is a tendency for fast units to move too far ahead without a chance to withdraw later
		//so try to catch this case right here, cannot wait until the end of the sim when it's too late
		//if (iOverkillPercent > 300 && unit.iMovesLeft < 3 * GD_INT_GET(MOVE_DENOMINATOR) && unit.iMovesLeft > 3 * GD_INT_GET(MOVE_DENOMINATOR))
		//	return result; //don't do it

		//give a bonus for occupying a citadel even if it's just intermediate for now
		//but we want our units to take turns soaking damage, so we have to incentivise moving in.
		//bonus should be larger than 60 to override the difference between firstline/secondline base score.
		bool bIsFrontlineCitadelOrCity = (testPlot->isFriendlyCitadel() || pTestPlot->isCity()) && pUnit->getDomainType() == DOMAIN_LAND && testPlot->getEnemyDistance() < 3;
		// But not into a city that falls even with this unit inside
		if (bIsFrontlineCitadelOrCity && IsCityFallingInSearch(pUnit, pTestPlot, unit.iSelfDamage + iSelfDamage, assumedPosition))
			bIsFrontlineCitadelOrCity = false;
		if (bIsFrontlineCitadelOrCity)
		{
			if (pUnit->GetRange()>1 || testPlot->getNumAdjacentFriendlies(CvTacticalPlot::TD_LAND, unit.iPlotIndex) == 0 || testPlot->getNumAdjacentEnemies(CvTacticalPlot::TD_LAND) > 0)
	 			iDangerScore += TACTICAL_COMBAT_CITADEL_BONUS;
			else
				iDangerScore += TACTICAL_COMBAT_CITADEL_BONUS/2;
		}
		else if (testPlot->getHostileImprovementDamage() >= 25)
		{
			if (unit.iMovesLeft > 0) //can pillage this turn
				iDangerScore += TACTICAL_COMBAT_CITADEL_BONUS*2;
			else
				iDangerScore += TACTICAL_COMBAT_CITADEL_BONUS;
		}

		// Plans keep the position's trade score (CvTacticalPosition::computeTradeScore), which addAssignment updates.
		// The trade score this unit gains by the move only picks and orders the search's moves, through the rank bonus.
		result->SetRankBonus(GetTradeRankBonus(pUnit, testPlot, assumedPosition, iFromTradeScore));
	}

	// Check if we are moving into an improvement that restores our moves
	if (bMoving && pTestPlot->getOwner() == pUnit->getOwner() && testPlot->getPlotIndex() != unit.iPlotIndex && pTestPlot->IsRestoreMoves())
	{
		if (evalMode == EM_INTERMEDIATE)
			iBonusScore += unit.iMaxMoves - unit.iMovesLeft;
		result->iRemainingMoves = pUnit->baseMoves(false);
	}

	//final score
	//danger values (typically negative!) are mostly useful as tiebreaker
	result->iSelfDamage = iSelfDamage;
	// GetNextUnit applies exactly this damage before the immediate safety check.
	if (piMoveDanger)
		*piMoveDanger = iDanger;

	//small bias for staying close to our cities, to have a way to retreat if necessary
	int iExtra = testPlot->getCityProximityBonus();

	//often there are multiple identical units which could move into a plot (eg in naval battles)
	//in that case we want to prefer the one which has more movement points left to make the movement animation look better
	iExtra += result->iRemainingMoves / GD_INT_GET(MOVE_DENOMINATOR);

	// Keep a numeric positioning score even when the safety check rejects this tile.
	// Finish validation can still allow some unsafe positions, or a unit may have no safe tile.
	if (bUnsafeFinalPlot && gSafePlotCount[unit.iUnitID] > 0)
		iDamageDelta = TACTICAL_COMBAT_IMPOSSIBLE_SCORE;
	// A Withdraw search adds its enemy and destination distances at the danger scale
	const int iPlotValue = iPlotScore * 10 + iDangerScore + iExtra + iWithdrawScore;
	if (piPlacementScore)
		*piPlacementScore = iPlotValue;
	result->SetScore(iPlotValue, iBonusScore, iDamageDelta);

	return result;
}

//stacking with combat units is allowed here!
static STacticalAssignment* ScorePlotForNonFightingUnitMove(const SUnitStats& unit, const CvTacticalPlot* testPlot, const CvTacticalPosition& assumedPosition, eUnitMoveEvalMode evalMode,
	int iPrevPlotScore, int* piPlacementScore = NULL, int* piDangerPenalty = NULL, bool bStartingCover = false)
{
	//default action is do nothing and invalid score (not -INT_MAX, to prevent overflows!)
	STacticalAssignment* result = gAssignmentStorage.peekNext();
	result->init(unit.iPlotIndex,testPlot->getPlotIndex(), unit.iUnitID, unit.iMovesLeft, unit.eMoveStrategy, A_MOVE, iPrevPlotScore);
	int iScore = 0;
	int iDangerPenalty = 0;

	//the plot we're checking right now
	const CvPlot* pTestPlot = testPlot->getPlot();
	const CvUnit* pUnit = unit.pUnit;

	//cannot deal with enemies here, only friendly/empty plots
	if (testPlot->isEnemy())
		return result;

	if (evalMode == EM_FINAL && unit.eLastAssignment == A_USE_POWER)
	{
		result->SetScore(0, 0, 0);
		return result;
	}

	//check distance to target if gathering (not attacking)
	const CvTacticalPlot* targetPlot = assumedPosition.getTactPlot( assumedPosition.getTarget()->GetPlotIndex() );
	if (targetPlot && !targetPlot->isEnemy())
	{
		//can be treacherous with impassable terrain in between but everything else is much more complex
		int iPlotDistance = plotDistance(*assumedPosition.getTarget(),*pTestPlot);
		iScore += 3 - iPlotDistance;
	}

	//plain embarked units
	if (unit.eMoveStrategy == MS_EMBARKED)
	{
		//check distance to enemy in any case
		switch (testPlot->getEnemyDistance())
		{
		case 0:
			return result; //don't ever go there, wouldn't work anyway
			break;
		case 1:
			iScore = 2; //dangerous, only in emergencies
			break;
		default:
			iScore = 23; //embarked units don't care about getting close to enemies
			break;
		}

		if (evalMode!=EM_INTERMEDIATE)
		{
			const int iSelfDamage = piDangerPenalty ? unit.iSelfDamage : 0;
			int iDanger = 0;
			if (assumedPosition.hasEscape() || assumedPosition.hasLostInterceptorBases())
				iDanger = GetUnitDangerForPlot(pUnit, pTestPlot, iSelfDamage, assumedPosition, bStartingCover);
			else
			{
				//the danger is weighed heavily below, so skip the cache, which rounds the damage dealt to the attackers
				int iAirDamage = 0;
				iDanger = pUnit->GetDanger(pTestPlot, assumedPosition.GetUnitDamageDealt(), iSelfDamage, NULL, &iAirDamage);
				if (iAirDamage > 0)
					iDanger = CvDangerPlots::ApplyAirCover(iDanger, iAirDamage, GetSearchAirCover(assumedPosition, pUnit, iSelfDamage, pTestPlot, bStartingCover));
			}
			//catch the case with infinite danger
			iDanger = min(1000, iDanger);

			//embarked units have limited vision so be careful
			if (testPlot->isEdgePlot())
				iDanger += 50;

			iDangerPenalty = iDanger * 10;
			if (piDangerPenalty)
				*piDangerPenalty = max(0, iDangerPenalty);
		}
	}

	//often there are multiple identical units which could move into a plot
	//in that case we want to prefer the one which has more movement points left
	int iExtra = result->iRemainingMoves / GD_INT_GET(MOVE_DENOMINATOR);

	//scale to be in range with actual fighting units
	const int iPlotValue = iScore * 10 + iExtra - iDangerPenalty;
	if (piPlacementScore)
		*piPlacementScore = iPlotValue;
	result->SetScore(iPlotValue, 0, 0);

	return result;
}

// Vox Deorum: not static, so the VDRL policy readers can call it through CvTacticalSearchShared.h
STacticalAssignment* ScorePlotForRangedAttack(const SUnitStats& unit, const CvTacticalPlot* assumedUnitPlot, const CvTacticalPlot* enemyPlot, const CvTacticalPosition& assumedPosition)
{
	STacticalAssignment* result = gAssignmentStorage.peekNext();
	result->init(unit.iPlotIndex, enemyPlot->getPlotIndex(), unit.iUnitID, unit.iMovesLeft, unit.eMoveStrategy, A_RANGEATTACK, GetPrevPlotScore(unit.iUnitID, assumedPosition));

	int iBonusScore = 0;

	//received damage is zero here but still use the correct unit number ratio so as not to distort scores
	ScoreAttackDamage(enemyPlot, unit.pUnit, assumedUnitPlot, assumedPosition, gTactPosStorage.getAttackCache(), result, unit.iSelfDamage);
	if (!result->IsAcceptable())
		return result;

	//what happens next?
	if (AttackEndsTurn(unit.pUnit, unit.iAttacksLeft))
	{
		result->iRemainingMoves = 0;
	}
	else
	{
		if (!unit.pUnit->IsFreeAttackMoves())
			result->iRemainingMoves -= min((int)result->iRemainingMoves, GD_INT_GET(MOVE_DENOMINATOR));

		//a bonus the further we can disengage after attacking
		iBonusScore += (result->iRemainingMoves * 2) / GD_INT_GET(MOVE_DENOMINATOR);
	}

	//a slight boost for attacking the "real" target
	if ( enemyPlot->getPlotIndex()==assumedPosition.getTarget()->GetPlotIndex() )
		iBonusScore += 2;

	result->AddScore(0, iBonusScore, 0);

	return result;
}

// Vox Deorum: not static, so the VDRL policy readers can call it through CvTacticalSearchShared.h
STacticalAssignment* ScorePlotForMeleeAttack(const SUnitStats& unit, const CvTacticalPlot* assumedUnitPlot, const CvTacticalPlot* enemyPlot, int iAssumedMovesLeft, const CvTacticalPosition& assumedPosition)
{
	//default action is invalid
	STacticalAssignment* result = gAssignmentStorage.peekNext();
	result->init(unit.iPlotIndex, enemyPlot->getPlotIndex(), unit.iUnitID, 0, unit.eMoveStrategy, A_MELEEATTACK, GetPrevPlotScore(unit.iUnitID, assumedPosition));

	int iBonusScore = 0;

	//the plot we're checking right now
	const CvPlot* pEnemyPlot = enemyPlot->getPlot();

	//sanity check
	if (!enemyPlot || !assumedUnitPlot)
		return result;

	//this is only for melee attacks - ranged attacks are handled separately
	const CvUnit* pUnit = unit.pUnit;
	if (!enemyPlot->isEnemy() || pUnit->IsCanAttackRanged())
		return result;

	//how often can we attack this turn (depending on moves left on the unit)
	int iMaxAttacks = NumAttacksForUnit(unit.iMovesLeft, unit.iAttacksLeft, pUnit->IsFreeAttackMoves());

	if (iMaxAttacks == 0)
		return result;

	//check how much damage we could do
	ScoreAttackDamage(enemyPlot, pUnit, assumedUnitPlot, assumedPosition, gTactPosStorage.getAttackCache(), result, unit.iSelfDamage);
	if (!result->IsAcceptable())
		return result;

	//what happens next? capturing a city always ends the turn
	if (result->escape)
	{
		//a withdrawal uses no attack, only the movement
		const bool bZOC = CvUnitMovement::IsSlowedByZOC(pUnit, assumedUnitPlot->getPlot(), pEnemyPlot, assumedPosition.getFreedPlots(), &assumedPosition.getPlannedEnemies());
		const int iCost = bZOC ? unit.iMovesLeft : pEnemyPlot->MovementCostNoZOC(pUnit, assumedUnitPlot->getPlot(), unit.iMovesLeft);
		result->iRemainingMoves = pUnit->IsFreeAttackMoves() ? unit.iMovesLeft : max(0, unit.iMovesLeft - iCost);
	}
	else if (AttackEndsTurn(pUnit, iMaxAttacks) ||
		CvUnitMovement::IsSlowedByZOC(pUnit,assumedUnitPlot->getPlot(),pEnemyPlot,assumedPosition.getFreedPlots(), &assumedPosition.getPlannedEnemies()) ||
		(enemyPlot->isEnemyCity() && result->eAssignmentType == A_MELEEKILL))
		//end turn cost will be checked in time, no need to panic yet
		result->iRemainingMoves = 0;
	else
	{
		int iMoveCost = unit.iMovesLeft - iAssumedMovesLeft;
		int iAttackCost = pUnit->IsFreeAttackMoves() ? 0 : max(iMoveCost, GD_INT_GET(MOVE_DENOMINATOR));
		result->iRemainingMoves = max(0,unit.iMovesLeft - iAttackCost);
	}

	//don't break formation if there are many enemies around
	if (result->eAssignmentType == A_MELEEKILL && !enemyPlot->isEnemyCity() && enemyPlot->getNumAdjacentEnemies(DomainForUnit(pUnit)) > 3
		&& result->iRemainingMoves == 0)
	{
		result->SetImpossible();
		return result;
	}

	//a slight boost for attacking the "real" target or a citadel
	int iImprovementDamage = TacticalAIHelpers::GetOtherPlayerImprovementDamage(pEnemyPlot, assumedPosition.getPlayer(), true);
	const bool bTakesPlot = !result->escape || result->advances();
	if (bTakesPlot && pEnemyPlot == assumedPosition.getTarget())
		iBonusScore += 3;
	else if (bTakesPlot && iImprovementDamage > 0)
		iBonusScore += iImprovementDamage / 10;

	//combo bonus
	if (result->eAssignmentType == A_MELEEKILL && enemyPlot->isEnemyCivilian())
	{
		for (int iI = 0; iI < pEnemyPlot->getNumUnits(); iI++)
		{
			CvUnit* pCivilian = pEnemyPlot->getUnitByIndex(iI);
			if (pCivilian && pCivilian->IsCivilianUnit() && GET_PLAYER(pUnit->getOwner()).IsAtWarWith(pCivilian->getOwner()))
			{
				//workers are not so important ...
				iBonusScore += CivilianCaptureValue(pCivilian);
			}
		}
	}

	// barbarian camp
	if (result->eAssignmentType == A_MELEEKILL && pEnemyPlot->getRevealedImprovementType(pUnit->getTeam()) == GD_INT_GET(BARBARIAN_CAMP_IMPROVEMENT))
		iBonusScore += 100;

	result->AddScore(0, iBonusScore, 0);

	return result;
}

static STacticalAssignment* ScorePlotForAdmiralHeal(const SUnitStats& unit, const CvTacticalPlot* assumedUnitPlot, int iAssumedMovesLeft, const CvTacticalPosition& assumedPosition)
{
	STacticalAssignment* result = gAssignmentStorage.peekNext();
	result->init(unit.iPlotIndex, assumedUnitPlot->getPlotIndex(), unit.iUnitID, 0, unit.eMoveStrategy, A_USE_POWER, GetPrevPlotScore(unit.iUnitID, assumedPosition));

	if (iAssumedMovesLeft == 0)
		return result;

	int iDamageDelta = 0;

	int iNearbyFriendly = assumedUnitPlot->getNumAdjacentFriendlies(CvTacticalPlot::TD_SEA, -1) + (assumedUnitPlot->hasFriendlyCombatUnit() ? 1 : 0);
	if (iNearbyFriendly >= 3)
	{
		vector<SUnitStats> units = assumedPosition.getAvailableUnits();
		units.insert(units.end(), assumedPosition.getFinishedUnits().begin(), assumedPosition.getFinishedUnits().end());
		for (vector<SUnitStats>::const_iterator it = units.begin(); it != units.end(); ++it)
		{
			const CvUnit* pLoopUnit = it->pUnit;
			if (plotDistance(it->iPlotIndex, assumedUnitPlot->getPlotIndex()) > 1 || pLoopUnit->IsCannotHeal(true))
				continue;

			// As in CvUnit::repairFleet, only ships and embarked units are repaired, judged at their planned plot
			const CvPlot* pPlannedPlot = GC.getMap().plotByIndexUnchecked(it->iPlotIndex);
			if (pLoopUnit->getDomainType() != DOMAIN_SEA && !IsEmbarkedAtPlacement(pLoopUnit, pPlannedPlot))
				continue;

			// A unit whose planned damage kills it is not repaired
			if (it->iSelfDamage >= pLoopUnit->GetCurrHitPoints())
				continue;

			// Each unit counts once, for the health it is missing in the plan
			int iHealAmount = pLoopUnit->getDamage() + it->iSelfDamage;
			if (iHealAmount <= 0)
				continue;

			result->unitHealing.ChangeValue(pLoopUnit->GetID(), iHealAmount);
			iDamageDelta += iHealAmount;
		}
	}

	result->SetScore(0, 0, iDamageDelta);

	return result;
}

CvTacticalPlot::CvTacticalPlot(const CvPlot* plot, PlayerTypes ePlayer, const vector<const CvUnit*>& allOurUnits) :
	pPlot(NULL), //important, invalid by default
	nUnitsHere(0), nCombatUnitsHere(0) // no simulated units yet
{
	if (!plot || ePlayer == NO_PLAYER)
		return;

	//minor players ignore barb camps and the units inside
	CvPlayerAI& kPlayer = GET_PLAYER(ePlayer);
	bRevealedCamp = plot->getRevealedImprovementType(kPlayer.getTeam()) == GD_INT_GET(BARBARIAN_CAMP_IMPROVEMENT);
	if (bRevealedCamp && kPlayer.isMinorCiv() && !kPlayer.isBarbarian())
		return;

	//the most important thing
	pPlot = plot;

	//constant
	bfBlockedByNonSimCombatUnit = 0;
	bIsVisibleToEnemy = pPlot->IsKnownVisibleToEnemy(kPlayer.GetID());
	// Read the board once. Simulated pillages change adjacent damage separately.
	bFriendlyCitadel = TacticalAIHelpers::IsPlayerCitadel(pPlot, ePlayer);
	iHostileImprovementDamage = TacticalAIHelpers::GetOtherPlayerImprovementDamage(pPlot, ePlayer, true);
	nCityProximityBonus = (unsigned char)max(10 - kPlayer.GetCityDistanceInPlots(pPlot), 0);
	bHasTradeStep = gTradeSteps.stepsByPlot.count(pPlot->GetPlotIndex()) != 0;

	//updated once at the beginning
	nVisiblePlotsNearEnemyRange2 = 0;
	nVisiblePlotsNearEnemyRange3 = 0;

	//updated if necessary
	bEdgeOfTheKnownWorldUnknown = true;
	bEnemyCivilianPresent = false;
	bEdgeOfTheKnownWorld = false;
	nAdjacentEnemyImprovementDamage = 0;
	pFirstEnemyCombatUnit = NULL;
	pSecondEnemyCombatUnit = NULL;

	//set only once
	for (int i = 0; i < 3; ++i)
		aiFriendlyCombatUnitsEndTurn[i] = 0;
	bSimUnitBlocking[TD_BOTH] = false;
	bSimUnitBlocking[TD_LAND] = false;
	bSimUnitBlocking[TD_SEA] = false;

	//set initial state, update after every move
	aiFriendlyCombatUnitsAdjacent[TD_BOTH] = 0;
	aiFriendlyCombatUnitsAdjacent[TD_LAND] = 0;
	aiFriendlyCombatUnitsAdjacent[TD_SEA] = 0;
	aiFriendlyCombatUnitsAdjacentEndTurn[TD_BOTH] = 0;
	aiFriendlyCombatUnitsAdjacentEndTurn[TD_LAND] = 0;
	aiFriendlyCombatUnitsAdjacentEndTurn[TD_SEA] = 0;

	aiEnemyDistance[TD_BOTH] = TACTICAL_COMBAT_MAX_TARGET_DISTANCE;
	aiEnemyDistance[TD_LAND] = TACTICAL_COMBAT_MAX_TARGET_DISTANCE;
	aiEnemyDistance[TD_SEA] = TACTICAL_COMBAT_MAX_TARGET_DISTANCE;
	aiEnemyCombatUnitsAdjacent[TD_BOTH] = 0;
	aiEnemyCombatUnitsAdjacent[TD_LAND] = 0;
	aiEnemyCombatUnitsAdjacent[TD_SEA] = 0;
	aiRangedAttackEnemyDistance[TD_BOTH] = TACTICAL_COMBAT_MAX_TARGET_DISTANCE;
	aiRangedAttackEnemyDistance[TD_LAND] = TACTICAL_COMBAT_MAX_TARGET_DISTANCE;
	aiRangedAttackEnemyDistance[TD_SEA] = TACTICAL_COMBAT_MAX_TARGET_DISTANCE;

	//enemy distance alone is not enough
	//there may be multiple enemy combat units but we only care about the best defender
	//also ignore the official visibility, we only add tactical plots if we can see them in the sim
	//note that AI can see all submarines at this stage (might be ignored as tactical target though)
	pFirstEnemyCombatUnit = pPlot->getBestDefender(NO_PLAYER,ePlayer,NULL,true,true);
	pSecondEnemyCombatUnit = pPlot->getBestDefender(NO_PLAYER, ePlayer, NULL, true, true, false, false, pFirstEnemyCombatUnit);

	//concerning embarkation. this is complex because it allows combat units to stack, violating the 1UPT rule.
	//note that there are other exceptions as well, eg a fort can hold a naval unit and a land unit.
	//therefore we check for "native domain". we consider non-native domain units in the simulation but only allow moves into the native domain.
	//this means that 1UPT is still valid for all our simulated moves and we can ignore embarked defenders etc.

	//so here comes tricky logic to figure out whether we can use this plot
	for (int i = 0; i < pPlot->getNumUnits(); i++)
	{
		CvUnit* pPlotUnit = pPlot->getUnitByIndex(i);

		//ignore zombies
		if (pPlotUnit->isDelayedDeath())
			continue;

		//enemies
		if (GET_PLAYER(ePlayer).IsAtWarWith(pPlotUnit->getOwner()))
		{
			//combat units (embarked or not)
			if (pPlotUnit->IsCanDefend())
			{
				//enemy distance for other plots will be set afterwards in refreshVolatilePlotProperties
				//but we need to set the zeros here!
				aiEnemyDistance[TD_BOTH] = 0;
				if (pPlotUnit->getDomainType() == DOMAIN_LAND)
					aiEnemyDistance[TD_LAND] = 0;
				else if (pPlotUnit->getDomainType() == DOMAIN_SEA)
					aiEnemyDistance[TD_SEA] = 0;
			}
			else
				//civilian
				bEnemyCivilianPresent = true;
		}
		//neutral units
		else if (ePlayer != pPlotUnit->getOwner())
		{
			//check if we can use the plot for combat units
			if (pPlotUnit->IsCanDefend())
			{
				if (pPlotUnit->getDomainType() == DOMAIN_LAND)
					bfBlockedByNonSimCombatUnit |= 1;
				else if (pPlotUnit->getDomainType() == DOMAIN_SEA)
					bfBlockedByNonSimCombatUnit |= 2;
			}

			//rules for cities are complex so just don't try it
			if (pPlot->isCity())
				bfBlockedByNonSimCombatUnit |= 3;
		}
		//owned units not included in sim
		else if (std::find(allOurUnits.begin(), allOurUnits.end(), pPlotUnit) == allOurUnits.end())
			addNonSimFriendlyUnit(pPlotUnit);
	}

	//important, not every enemy city has a garrison!
	if (pPlot->isCity() && GET_PLAYER(ePlayer).IsAtWarWith(pPlot->getOwner()))
	{
		aiEnemyDistance[TD_BOTH] = 0;
		aiEnemyDistance[TD_LAND] = 0;
		aiEnemyDistance[TD_SEA] = 0;
	}
}

void CvTacticalPlot::resetVolatileProperties()
{
	bEdgeOfTheKnownWorld = false;
	nAdjacentEnemyImprovementDamage = 0;
	//set the distance to maximum but only if it's not a plot with an enemy
	if (aiEnemyDistance[TD_BOTH] != 0)
		aiEnemyDistance[TD_BOTH] = TACTICAL_COMBAT_MAX_TARGET_DISTANCE;
	if (aiEnemyDistance[TD_LAND] != 0)
		aiEnemyDistance[TD_LAND] = TACTICAL_COMBAT_MAX_TARGET_DISTANCE;
	if (aiEnemyDistance[TD_SEA] != 0)
		aiEnemyDistance[TD_SEA] = TACTICAL_COMBAT_MAX_TARGET_DISTANCE;
	aiEnemyCombatUnitsAdjacent[TD_BOTH] = 0;
	aiEnemyCombatUnitsAdjacent[TD_LAND] = 0;
	aiEnemyCombatUnitsAdjacent[TD_SEA] = 0;
	aiRangedAttackEnemyDistance[TD_BOTH] = TACTICAL_COMBAT_MAX_TARGET_DISTANCE;
	aiRangedAttackEnemyDistance[TD_LAND] = TACTICAL_COMBAT_MAX_TARGET_DISTANCE;
	aiRangedAttackEnemyDistance[TD_SEA] = TACTICAL_COMBAT_MAX_TARGET_DISTANCE;
}

//an owned unit that stays outside the simulation keeps its plot, so sim units cannot move in
void CvTacticalPlot::addNonSimFriendlyUnit(const CvUnit* pUnit)
{
	if (!pPlot || !pUnit->IsCanDefend())
		return;

	//mark as friendly
	bfBlockedByNonSimCombatUnit |= 4;

	if (pUnit->getDomainType() == DOMAIN_LAND)
		bfBlockedByNonSimCombatUnit |= 1;
	else if (pUnit->getDomainType() == DOMAIN_SEA)
		bfBlockedByNonSimCombatUnit |= 2;

	// Neighbors may not exist yet, so record the defenders here and count them later.
	if (pUnit->TurnProcessed() && CanDefendPlacement(pUnit, pPlot))
	{
		++aiFriendlyCombatUnitsEndTurn[DomainForUnit(pUnit)];
		++aiFriendlyCombatUnitsEndTurn[TD_BOTH];
	}

	//rules for cities are complex so just don't try it
	//note that owned cities without a garrison are fine to use for tactsim
	if (pPlot->isCity())
		bfBlockedByNonSimCombatUnit |= 3;
}

bool CvTacticalPlot::isBlockedByNonSimUnit(eTactPlotDomain eDomain, bool bMustBeFriendly) const
{
	if (bMustBeFriendly && (bfBlockedByNonSimCombatUnit & 4) == 0)
		return false;

	if (eDomain == TD_BOTH)
		return (bfBlockedByNonSimCombatUnit & 3) != 0;
	else if (eDomain == TD_LAND)
		return (bfBlockedByNonSimCombatUnit & 1) != 0;
	else if (eDomain == TD_SEA)
		return (bfBlockedByNonSimCombatUnit & 2) != 0;

	return false;
}

bool CvTacticalPlot::hasFriendlyCombatUnit() const
{
	return nCombatUnitsHere > 0;
}


// Commits another defender on this tile and updates its neighbors.
void CvTacticalPlot::addCombatUnitEndTurn(CvTacticalPosition& currentPosition, eTactPlotDomain unitDomain)
{
	++aiFriendlyCombatUnitsEndTurn[unitDomain];
	if (unitDomain != TD_BOTH)
		++aiFriendlyCombatUnitsEndTurn[TD_BOTH];
	changeAdjacentEndTurnCount(currentPosition, unitDomain, 1);
}

// Adds committed defenders on this tile to the adjacent plots' counts.
void CvTacticalPlot::changeAdjacentEndTurnCount(CvTacticalPosition& currentPosition, eTactPlotDomain unitDomain, int iChange) const
{
	CvPlot** aNeighbors = GC.getMap().getNeighborsUnchecked(pPlot);
	for (int i = 0; i < NUM_DIRECTION_TYPES; ++i)
	{
		if (!aNeighbors[i])
			continue;
		CvTacticalPlot* tactPlot = currentPosition.getTactPlotMutable(aNeighbors[i]->GetPlotIndex());
		if (!tactPlot)
			continue;
		tactPlot->aiFriendlyCombatUnitsAdjacentEndTurn[unitDomain] += iChange;
		if (unitDomain != TD_BOTH)
			tactPlot->aiFriendlyCombatUnitsAdjacentEndTurn[TD_BOTH] += iChange;

		if (tactPlot->aiFriendlyCombatUnitsAdjacentEndTurn[TD_LAND] > 6 || tactPlot->aiFriendlyCombatUnitsAdjacentEndTurn[TD_SEA] > 6)
			OutputDebugString("implausible amount of neighbors");
	}
}

bool CvTacticalPlot::hasCoverFromOtherUnits(const CvTacticalPosition& currentPosition, const SPlacementNeighbors* pNeighbors) const
{
	//performance optimization
	if (getEnemyDistance() < 2)
		return false;
	if (getEnemyDistance() > 3)
		return true;

	eTactPlotDomain eDomain = getPlot()->isWater() ? TD_SEA : TD_LAND;
	int iMyEnemyDist = getEnemyDistance(eDomain);

	// Check only adjacent approaches, using planned coverage when available.
	CvPlot** aNeighbors = GC.getMap().getNeighborsUnchecked(getPlot());
	for (int i = 0; i < NUM_DIRECTION_TYPES; ++i)
	{
		if (!aNeighbors[i])
			continue;
		const CvTacticalPlot* pNeighbor = currentPosition.getTactPlot(aNeighbors[i]->GetPlotIndex());
		if (pNeighbor && pNeighbor->getEnemyDistance(eDomain) < iMyEnemyDist &&
			!(pNeighbors ? (pNeighbors->iCoveredDirections & (1u << i)) != 0 : pNeighbor->isCombatEndTurn()))
			return false;
	}

	return true;
}

void CvTacticalPlot::changeNeighboringUnitCount(CvTacticalPosition& currentPosition, eUnitMovementStrategy moveType, eTactPlotDomain unitDomain, int iChange) const
{
	//we don't count embarked units
	if (!pPlot || isEmbarkedUnit(moveType))
		return;

	CvPlot** aNeighbors = GC.getMap().getNeighborsUnchecked(pPlot);
	for (int i = 0; i < NUM_DIRECTION_TYPES; i++)
	{
		CvPlot* pNeighbor = aNeighbors[i];
		if (pNeighbor)
		{
			CvTacticalPlot* tactPlot = currentPosition.getTactPlotMutable(pNeighbor->GetPlotIndex());
			if (tactPlot)
			{
				if (isCombatUnit(moveType)) //embarked is already handled
				{
					tactPlot->aiFriendlyCombatUnitsAdjacent[unitDomain] += iChange;
					if (unitDomain != TD_BOTH)
						tactPlot->aiFriendlyCombatUnitsAdjacent[TD_BOTH] += iChange;

					if (tactPlot->aiFriendlyCombatUnitsAdjacentEndTurn[TD_LAND] > 6 || tactPlot->aiFriendlyCombatUnitsAdjacentEndTurn[TD_SEA] > 6)
						OutputDebugString("implausible amount of neighbors");
				}
			}
		}
	}
}

void CvTacticalPlot::friendlyUnitMovingIn(CvTacticalPosition& currentPosition, const STacticalAssignment& assignment)
{
	// Aircraft act from their base without occupying it
	if (assignment.eMoveType == MS_AIR)
		return;

	//no more enemies here
	removeEnemyUnitIfPresent(true);
	removeEnemyUnitIfPresent(true); // there may be several units in the plot
	bEnemyCivilianPresent = false;

	CvUnit* pUnit = GET_PLAYER(currentPosition.getPlayer()).getUnit(assignment.iUnitID);
	CvTacticalPlot::eTactPlotDomain unitDomain = DomainForUnit(pUnit);

	// the position lists the unit and the plot counts it
	currentPosition.placedUnits.write().push_back(STacticalUnit(assignment.iUnitID, getPlotIndex(), assignment.eMoveType));
	nUnitsHere++;
	if (isCombatUnit(assignment.eMoveType))
		nCombatUnitsHere++;
	changeNeighboringUnitCount(currentPosition, assignment.eMoveType, unitDomain, +1);
}

void CvTacticalPlot::friendlyUnitMovingOut(CvTacticalPosition& currentPosition, const STacticalAssignment& assignment)
{
	// Aircraft act from their base without occupying it
	if (assignment.eMoveType == MS_AIR)
		return;

	// find the unit in the position's list and keep the plot's counters in step
	vector<STacticalUnit>& units = currentPosition.placedUnits.write();
	for (vector<STacticalUnit>::iterator it = units.begin(); it != units.end(); it++)
	{
		if (assignment.iUnitID == it->iUnitID && it->iPlotIndex == getPlotIndex())
		{
			CvUnit* pUnit = GET_PLAYER(currentPosition.getPlayer()).getUnit(assignment.iUnitID);
			CvTacticalPlot::eTactPlotDomain unitDomain = DomainForUnit(pUnit);

			nUnitsHere--;
			if (isCombatUnit(it->eMoveType))
				nCombatUnitsHere--;
			units.erase(it);
			changeNeighboringUnitCount(currentPosition, assignment.eMoveType, unitDomain, -1);
			return;
		}
	}

	OutputDebugString("invalid move\n");
}

// Counts adjacent units, optionally excluding the moving unit in provisional scoring.
int CvTacticalPlot::getNumAdjacentFriendlies(eTactPlotDomain eDomain, int iIgnoreUnitPlot, const SPlacementNeighbors* pNeighbors) const
{
	if (pNeighbors)
		return pNeighbors->aiUnits[eDomain];
	if (iIgnoreUnitPlot >= 0)
	{
		CvPlot* pIgnorePlot = GC.getMap().plotByIndexUnchecked(iIgnoreUnitPlot);
		if (pIgnorePlot->isAdjacent(pPlot))
			return aiFriendlyCombatUnitsAdjacent[eDomain] - 1;
	}

	return aiFriendlyCombatUnitsAdjacent[eDomain];
}

// Counts adjacent defenders committed to their tiles.
int CvTacticalPlot::getNumAdjacentFriendliesEndTurn(eTactPlotDomain eDomain, const SPlacementNeighbors* pNeighbors) const
{
	return pNeighbors ? pNeighbors->aiCommitted[eDomain] : aiFriendlyCombatUnitsAdjacentEndTurn[eDomain];
}

// An enemy that a predicted retreat moved here. Call refreshVolatilePlotProperties afterwards.
void CvTacticalPlot::addEnemyDefender(CvUnit* pUnit)
{
	if (!pFirstEnemyCombatUnit)
		pFirstEnemyCombatUnit = pUnit;
	else
		pSecondEnemyCombatUnit = pUnit;

	// Distances for other plots come from the refresh, the zeros here are what it reads
	aiEnemyDistance[TD_BOTH] = 0;
	if (pUnit->getDomainType() == DOMAIN_LAND)
		aiEnemyDistance[TD_LAND] = 0;
	else if (pUnit->getDomainType() == DOMAIN_SEA)
		aiEnemyDistance[TD_SEA] = 0;
}

// Takes one named enemy off this plot and keeps the one stacked with it. Call refreshVolatilePlotProperties afterwards.
void CvTacticalPlot::removeEnemyUnit(const CvUnit* pUnit)
{
	if (pFirstEnemyCombatUnit == pUnit)
		pFirstEnemyCombatUnit = pSecondEnemyCombatUnit;
	else if (pSecondEnemyCombatUnit != pUnit)
		return;
	pSecondEnemyCombatUnit = NULL;

	// A city stays hostile without its garrison
	if (isEnemyCity())
		return;

	aiEnemyDistance[TD_BOTH] = TACTICAL_COMBAT_MAX_TARGET_DISTANCE;
	aiEnemyDistance[TD_LAND] = TACTICAL_COMBAT_MAX_TARGET_DISTANCE;
	aiEnemyDistance[TD_SEA] = TACTICAL_COMBAT_MAX_TARGET_DISTANCE;
	CvUnit* pLeft = pFirstEnemyCombatUnit;
	if (pLeft)
	{
		pFirstEnemyCombatUnit = NULL;
		addEnemyDefender(pLeft);
	}
}

bool CvTacticalPlot::removeEnemyUnitIfPresent(bool bMovingIn)
{
	bool bReturn = false;
	if (pFirstEnemyCombatUnit)
		pFirstEnemyCombatUnit = NULL;
	else
		pSecondEnemyCombatUnit = NULL;

	// Killing the garrison leaves the city hostile until an attacker moves in.
	if (!bMovingIn && isEnemyCity())
		return true;

	if (aiEnemyDistance[TD_BOTH] == 0)
	{
		if (!pSecondEnemyCombatUnit)
			aiEnemyDistance[TD_BOTH] = TACTICAL_COMBAT_MAX_TARGET_DISTANCE;
		bReturn = true;
	}
	if (aiEnemyDistance[TD_LAND]==0)
	{
		if (!pSecondEnemyCombatUnit)
			aiEnemyDistance[TD_LAND] = TACTICAL_COMBAT_MAX_TARGET_DISTANCE;
		bReturn = true;
	}
	if (aiEnemyDistance[TD_SEA]==0)
	{
		if (!pSecondEnemyCombatUnit)
			aiEnemyDistance[TD_SEA] = TACTICAL_COMBAT_MAX_TARGET_DISTANCE;
		bReturn = true;
	}

	//need to call refreshVolatilePlotProperties if return value is true
	return bReturn;
}

unsigned char CvTacticalPlot::getEnemyDistance(eTactPlotDomain eDomain) const
{
	return aiEnemyDistance[eDomain];
}

void CvTacticalPlot::setEnemyDistance(eTactPlotDomain eDomain, int iDistance)
{
	aiEnemyDistance[eDomain] = static_cast<unsigned char>(iDistance);
}

unsigned char CvTacticalPlot::getRangedAttackEnemyDistance(eTactPlotDomain eDomain) const
{
	return aiRangedAttackEnemyDistance[eDomain];
}

void CvTacticalPlot::setRangedAttackEnemyDistance(eTactPlotDomain eDomain, int iDistance)
{
	aiRangedAttackEnemyDistance[eDomain] = static_cast<unsigned char>(iDistance);
}

bool CvTacticalPlot::checkEdgePlotsForSurprises(const CvTacticalPosition& currentPosition, vector<int>& landEnemies, vector<int>& seaEnemies)
{
	//we only ever add plots, so if it's not a new plot and not an edge plot, nothing to do
	if (!bEdgeOfTheKnownWorld && !bEdgeOfTheKnownWorldUnknown)
		return false;

	//performance optimization ... only look at outward neighbors!
	CvPlot* pTarget = currentPosition.getTarget();
	int iRefDistance = plotDistance(pPlot->getX(), pPlot->getY(), pTarget->getX(), pTarget->getY());

	CvPlot** aNeighbors = GC.getMap().getNeighborsUnchecked(pPlot);
	for (int i = 0; i < NUM_DIRECTION_TYPES; i++)
	{
		CvPlot* pNeighbor = aNeighbors[i];
		if (!pNeighbor)
			continue;

		int iNeighborDistance = plotDistance(pNeighbor->getX(), pNeighbor->getY(), pTarget->getX(), pTarget->getY());
		if (iNeighborDistance < iRefDistance)
			continue;

		//minor players ignore barb camps and the units inside
		CvPlayer& kPlayer = GET_PLAYER(currentPosition.getPlayer());
		if (pNeighbor->getRevealedImprovementType(kPlayer.getTeam()) == GD_INT_GET(BARBARIAN_CAMP_IMPROVEMENT) && kPlayer.isMinorCiv() && !kPlayer.isBarbarian())
			continue;

		const CvTacticalPlot* tactPlot = currentPosition.getTactPlot(pNeighbor->GetPlotIndex());
		//if the tactical plot is invalid, it's out of range or invisible on the main map.
		//these are the ones we need to check here
		if (!tactPlot)
		{
			//don't ignore enemy cities, we know they exist even if invisible
			if (pNeighbor->isCity() && GET_PLAYER(currentPosition.getPlayer()).IsAtWarWith(pNeighbor->getOwner()))
			{
				//poor man's deduplication
				if (landEnemies.empty() || landEnemies.back()!=pNeighbor->GetPlotIndex())
					landEnemies.push_back(pNeighbor->GetPlotIndex());
			}
			else if (pNeighbor->isVisible(GET_PLAYER(currentPosition.getPlayer()).getTeam()))
			{
				CvUnit* pEnemy = pNeighbor->getBestDefender(NO_PLAYER, currentPosition.getPlayer(), NULL, true);
				if (pEnemy)
				{
					if (pEnemy->getDomainType() == DOMAIN_LAND)
					{
						//poor man's deduplication
						if (landEnemies.empty() || landEnemies.back()!=pNeighbor->GetPlotIndex())
							landEnemies.push_back(pNeighbor->GetPlotIndex());
					}
					else if (pEnemy->getDomainType() == DOMAIN_SEA)
					{
						//poor man's deduplication
						if (seaEnemies.empty() || seaEnemies.back()!=pNeighbor->GetPlotIndex())
							seaEnemies.push_back(pNeighbor->GetPlotIndex());
					}
				}
			}
			else
				//if the neighbor is invisible but passable be careful as well, enemies might be hiding there
				bEdgeOfTheKnownWorld |= !pNeighbor->isImpassable();

			int iImprovementDamage = TacticalAIHelpers::GetOtherPlayerImprovementDamage(pNeighbor, currentPosition.getPlayer(), true);
			if (iImprovementDamage > 0)
				nAdjacentEnemyImprovementDamage = max((int)nAdjacentEnemyImprovementDamage, iImprovementDamage);
		}

	}

	bEdgeOfTheKnownWorldUnknown = false;
	return bEdgeOfTheKnownWorld;
}

const vector<int>& CvTacticalPosition::getRangeAttackPlotsForUnit(const SUnitStats& unit) const
{
	static vector<int> emptyResult;

	TCachedRangeAttackPlots::const_iterator result = gRangeAttackPlotsLookup.find( make_pair(unit.iUnitID,unit.iPlotIndex) );
	if (result != gRangeAttackPlotsLookup.end())
		return result->second;

	return emptyResult;
}

bool IsCombatUnit(const SUnitStats& unit)
{
	switch (unit.eMoveStrategy)
	{
	case MS_FIRSTLINE:
	case MS_SECONDLINE:
	case MS_THIRDLINE:
		return true;
		break;
	default:
		return false;
	}
}

// Dispatches a unit's move score, passing the optional cargo snapshot to the combat scorer.
// Vox Deorum: not static, so the VDRL policy readers can call it. CvTacticalSearchShared.h declares it with the snapshot's NULL default.
STacticalAssignment* ScorePlotForMove(const SUnitStats& unit, const CvTacticalPlot* testPlot, const CvTacticalPosition& assumedPosition, eUnitMoveEvalMode evalMode, SCargoCountSnapshot* pCargoSnapshot, const vector<int>* pPatrols)
{
	if (unit.eMoveStrategy == MS_AIR)
		return ScorePlotForAirUnitMove(unit, testPlot, assumedPosition, evalMode);

	const int iPrevPlotScore = GetPrevPlotScore(unit.iUnitID, assumedPosition);
	if (IsCombatUnit(unit))
	{
		const int iFromTradeScore = evalMode == EM_INTERMEDIATE
			? GetTradeStepScore(unit.pUnit, assumedPosition.getTactPlot(unit.iPlotIndex), assumedPosition) : 0;
		return ScorePlotForCombatUnitMove(unit, testPlot, assumedPosition, evalMode, iPrevPlotScore, iFromTradeScore, NULL, pCargoSnapshot, NULL, NULL, NULL, false, pPatrols);
	}
	return ScorePlotForNonFightingUnitMove(unit, testPlot, assumedPosition, evalMode, iPrevPlotScore);
}

void CvTacticalPosition::getPreferredAssignmentsForUnit(const SUnitStats& unit, int nMaxCount) const
{
	// Aircraft strike, sweep or stand down from their base
	if (unit.eMoveStrategy == MS_AIR)
	{
		getPreferredAssignmentsForAirUnit(unit, nMaxCount);
		return;
	}

	//the challenge is that often a move can be good or bad depending on what our *other* units end up doing. so there are two strategies:
	//a) return as many moves as possible and check validity at the end.
	//b) return only "safe" moves in the sense that we dare to actually do them.
	//problem eg are generals, we want to move them close to the action but there might not be cover there or the cover might move away.
	//anyway experience shows if we choose an attractive but invalid move at the beginning of the sim this can poison everything
	//because so many positions can be generated from that we never get to examine at alternative beginnings in depth.
	//so we go with option B, even if it means we need to skip some daring moves.
	//on the other hand, the daring moves may still be possible later in the sim when they are not so daring anymore.
	//todo: try "fixup moves", meaning if a possible move is invalid, see if it can be made valid by moving another unit.
	gPossibleMoves.clear();
	gPossibleRangedAttacks.clear();

	const CvTacticalPlot* assumedUnitPlot = getTactPlot(unit.iPlotIndex);
	CvUnit* pUnit = GET_PLAYER(getPlayer()).getUnit(unit.iUnitID);
	if (!pUnit || !assumedUnitPlot)
		return;

	// Reuse starting scores across alternative destinations. Attacks and pillages score their own temporary positions.
	const bool bCombatUnit = IsCombatUnit(unit);
	const int iPrevPlotScore = GetPrevPlotScore(unit.iUnitID, *this);
	const int iFromTradeScore = bCombatUnit ? GetTradeStepScore(unit.pUnit, assumedUnitPlot, *this) : 0;

	//GetNextPosition sets this up for each use, so all calls share one position and its buffers
	static CvTacticalPosition tempPosition;
	int iOldPlotDistanceToTarget = bTargetDistanceRelevant ? TacticalAIHelpers::GetPlotDistanceToTarget(unit.iPlotIndex, pUnit->getDomainType()) : 0;
	if (iOldPlotDistanceToTarget < TACTICAL_COMBAT_MAX_TARGET_DISTANCE)
		iOldPlotDistanceToTarget = TACTICAL_COMBAT_MAX_TARGET_DISTANCE;

	//check moves and melee attacks first
	const ReachablePlots& reachablePlots = getReachablePlotsForUnit(unit);
	for (ReachablePlots::const_iterator it = reachablePlots.begin(); it != reachablePlots.end(); ++it)
	{
		//the plot we're checking right now
		const CvTacticalPlot* testPlot = getTactPlotForMove(it->iPlotIndex, pUnit);
		// A move or an advancing melee attack must use a permitted stop.
		if (!testPlot || !STacticalStopScope::Allows(unit.iUnitID, it->iPlotIndex))
			continue;

		//if there is an enemy in the plot, we want to attack
		if (testPlot->isEnemy())
		{
			//ranged attacks are handled separately below
			if (pUnit->IsCanAttackRanged() || !bCombatUnit)
				continue;

			//for a melee attack we need to move to a defined adjacent plot first
			if (!assumedUnitPlot->getPlot()->isAdjacent(testPlot->getPlot()))
				continue;

			//does the attack make sense
			STacticalAssignment* attack = ScorePlotForMeleeAttack(unit,assumedUnitPlot,testPlot,it->iMovesLeft,*this);
			if (!attack->IsAcceptable())
				continue;

			GetNextPosition(*this, attack, tempPosition);
			SUnitStats tempUnit = GetNextUnit(unit, attack);

			//where would we end the turn? ie are we advancing or not
			const CvTacticalPlot* newPlot = attack->advances() ? testPlot : assumedUnitPlot;
			//an escort that retreats with the defender cannot be captured by the advance
			if (attack->advances() && attack->escape && MOD_CORE_CIVILIANS_RETREAT_WITH_MILITARY && testPlot->isEnemyCivilian())
			{
				CvTacticalPlot* pVacated = tempPosition.getTactPlotMutable(attack->iToPlotIndex);
				pVacated->removeEscorts();
				newPlot = pVacated;
			}
			//the attacker may stay or advance, so it must be able to end its turn on either plot
			if (attack->escape == STacticalAssignment::EITHER &&
				!tempPosition.canProbablyEndTurnAfterAssignment(tempUnit, testPlot, attack->eAssignmentType))
				continue;
			if ((attack->iRemainingMoves == 0 || attack->escape == STacticalAssignment::EITHER) &&
				!tempPosition.canProbablyEndTurnAfterAssignment(tempUnit, newPlot, attack->eAssignmentType))
				continue;

			gAssignmentStorage.consumeOne();

			//also consider which plot we end up in
			STacticalAssignment* moveToPlot = ScorePlotForMove(tempUnit, newPlot, tempPosition, EM_INTERMEDIATE);
			attack->AddScore(moveToPlot);
			// The trade gain of the plot the attack leaves the unit on, for the candidate cuts (moveToPlot starts there).
			// Both plots are judged after the attack, so a kill that removes a threat is not counted as a lost guard.
			const int iTradeAfterAttack = GetTradeStepScore(unit.pUnit, assumedUnitPlot, tempPosition);
			attack->SetRankBonus(GetTradeRankBonus(unit.pUnit, newPlot, tempPosition, iTradeAfterAttack));

			gPossibleMoves.push_back(OptionWithScore<STacticalAssignment*>(attack, attack->RankScore()));
			//done with this plot
			continue;
		}

		//already there?
		if (unit.iPlotIndex == it->iPlotIndex)
		{
			//try pillaging as an intermediate step
			STacticalAssignment* pillaging = ScorePlotForPillageMove(unit, testPlot, it->iMovesLeft, *this);
			if (pillaging->Score() > 0 && pillaging->IsAcceptable())
			{
				GetNextPosition(*this, pillaging, tempPosition);
				SUnitStats tempUnit = GetNextUnit(unit, pillaging);
				
				if (pillaging->iRemainingMoves > 0 || tempPosition.canProbablyEndTurnAfterAssignment(tempUnit, testPlot, pillaging->eAssignmentType))
				{
					gAssignmentStorage.consumeOne();
					STacticalAssignment* stayAfterPillage = ScorePlotForMove(tempUnit, testPlot, tempPosition, EM_INTERMEDIATE);

					pillaging->AddScore(stayAfterPillage);
					//continue with the same plot, maybe in the final analysis we will skip the pillage because we need the movement points
					gPossibleMoves.push_back(OptionWithScore<STacticalAssignment*>(pillaging, pillaging->Score()));
				}
			}

			//try ranged attacks
			if (pUnit->IsCanAttackRanged() && unit.iAttacksLeft > 0 && unit.iMovesLeft > 0)
			{
				//a retreat can put the defender on a live-empty plot, which the cached targets lack.
				//the tactical plot below filters both vacated plots and targets outside the search
				vector<int> allTargets;
				if (!plannedEnemies.empty())
					allTargets = TacticalAIHelpers::GetPlotsUnderRangedAttackFrom(pUnit, assumedUnitPlot->getPlot(), false, true);
				const vector<int>& rangeAttackPlots = plannedEnemies.empty() ? getRangeAttackPlotsForUnit(unit) : allTargets;
				for (vector<int>::const_iterator it = rangeAttackPlots.begin(); it != rangeAttackPlots.end(); ++it)
				{
					//the plot we're checking right now
					const CvTacticalPlot* enemyPlot = getTactPlot(*it);

					//note: all valid plots are visible by definition
					if (enemyPlot && enemyPlot->isEnemy())
					{
						STacticalAssignment* rangedAttack = ScorePlotForRangedAttack(unit, assumedUnitPlot, enemyPlot, *this);
						// A Withdraw search tests the shot on its damage and bonus alone. The total also
						// gives up the current plot score, which the stay or move after the shot returns.
						const int iShotScore = isWithdraw() ? rangedAttack->GetBonusScore() + rangedAttack->GetDamageDelta() : rangedAttack->Score();
						if (iShotScore <= 0 || !rangedAttack->IsAcceptable())
							continue;

						GetNextPosition(*this, rangedAttack, tempPosition);
						SUnitStats tempUnit = GetNextUnit(unit, rangedAttack);

						//this is a catch-22: we really want to allow dangerous attacks because we might be able to kill the enemy unit making it safe.
						//experience shows this leads to a lot of "impossible" positions which have to be discarded later, killing performance.
						//but canProbablyEndTurnAfterThisAssignment() will consider near-kills for danger estimation!
						if (rangedAttack->iRemainingMoves == 0 && !tempPosition.canProbablyEndTurnAfterAssignment(tempUnit, testPlot, rangedAttack->eAssignmentType))
							continue;

						//discourage attacks on cities with non-siege units if the real target is something else
						if (enemyPlot->isEnemyCity() && getTarget() != enemyPlot->getPlot() && pUnit->GetRange() > 1 && pUnit->AI_getUnitAIType() != UNITAI_CITY_BOMBARD)
						{
							rangedAttack->SetScore(0, rangedAttack->GetBonusScore() / 2, rangedAttack->GetDamageDelta() / 2);
						}

						gAssignmentStorage.consumeOne();
						STacticalAssignment* stayAfterAttack = ScorePlotForMove(tempUnit, testPlot, tempPosition, EM_INTERMEDIATE);

						rangedAttack->AddScore(stayAfterAttack);
						gPossibleRangedAttacks.push_back(OptionWithScore<STacticalAssignment*>(rangedAttack, rangedAttack->Score()));
					}
				}
			}

			// Check if we should perform a admiral heal bomb
			if (pUnit->IsGreatAdmiral() && pUnit->canRepairFleet(testPlot->getPlot()))
			{
				STacticalAssignment* repairFleet = ScorePlotForAdmiralHeal(unit, testPlot, it->iMovesLeft, *this);
				if (repairFleet->Score() >= 2000)
				{
					gPossibleMoves.push_back(OptionWithScore<STacticalAssignment*>(repairFleet, repairFleet->Score()));
					gAssignmentStorage.consumeOne();
				}
			}

			// In a Withdraw, staying or healing competes with a parting shot
			if (gPossibleRangedAttacks.empty() || isWithdraw())
			{
				//what is the score for simply staying put and not attacking anybody?
				//use EM_INTERMEDIATE so we're less strict concerning danger, enemies might be killed in the course of the sim
				STacticalAssignment* moveToPlot = ScorePlotForMove(unit, testPlot, *this, EM_INTERMEDIATE);

				GetNextPosition(*this, moveToPlot, tempPosition);
				SUnitStats tempUnit = GetNextUnit(unit, moveToPlot);

				//also try just staying in place
				//doesn't matter if we have movement left in this case
				if (tempPosition.canProbablyEndTurnAfterAssignment(tempUnit, testPlot, moveToPlot->eAssignmentType))
				{
					gPossibleMoves.push_back(OptionWithScore<STacticalAssignment*>(moveToPlot, moveToPlot->RankScore())); // RankScore adds the trade gain (ScorePlotForCombatUnitMove)
					gAssignmentStorage.consumeOne();
				}
			}
		}
		else //moving to a different plot
		{
			if (unit.eLastAssignment == A_MOVE)
				continue;

			//make sure we have a chance to execute this move ... so skip it if there is an unmoveable block
			if (bCombatUnit && testPlot->IsSimUnitBlocking(DomainForUnit(pUnit)))
				continue;

			bool bPreviousWasMove = unit.eLastAssignment == A_MOVE_SWAP || unit.eLastAssignment == A_MOVE_SWAP_REVERSE;

			// Only combat units may ever do two moves in a row
			if (bPreviousWasMove && !bCombatUnit)
				continue;

			int iMoveTowardsTargetScore = 0;

			if (bTargetDistanceRelevant)
			{
				// Try to move towards the target
				int iNewPlotDistanceToTarget = TacticalAIHelpers::GetPlotDistanceToTarget(it->iPlotIndex, pUnit->getDomainType());
				if (iNewPlotDistanceToTarget < TACTICAL_COMBAT_MAX_TARGET_DISTANCE)
					iNewPlotDistanceToTarget = TACTICAL_COMBAT_MAX_TARGET_DISTANCE;
				if (iNewPlotDistanceToTarget > iOldPlotDistanceToTarget)
					continue;
				if (iOldPlotDistanceToTarget != INT_MAX)
					iMoveTowardsTargetScore = (iOldPlotDistanceToTarget - iNewPlotDistanceToTarget) * 40;
			}
			SUnitStats tempUnit = unit;
			tempUnit.iMovesLeft = it->iMovesLeft;

			int iMoveDanger = -1;
			STacticalAssignment* moveToPlot = bCombatUnit
				? ScorePlotForCombatUnitMove(tempUnit, testPlot, *this, EM_INTERMEDIATE, iPrevPlotScore, iFromTradeScore, &iMoveDanger)
				: ScorePlotForNonFightingUnitMove(tempUnit, testPlot, *this, EM_INTERMEDIATE, iPrevPlotScore);
			tempUnit = GetNextUnit(tempUnit, moveToPlot);

			//if the last assignment was a move, we should only do another move if another unit wants to swap us out
			//note: if a move increases tile visibility we change it to MOVE_FORCED so we can move again!
			if (bPreviousWasMove)
				moveToPlot->eAssignmentType = A_MOVE_DOUBLE;

			bool bRanged = pUnit->IsCanAttackRanged();

			//may not be able to end the turn ... 
			bool bMoveInForSkirmish = bRanged && unit.iAttacksLeft > 0 && moveToPlot->iRemainingMoves > (!pUnit->IsFreeAttackMoves() ? GC.getMOVE_DENOMINATOR() : 0) && pUnit->canMoveAfterAttacking();
			bool bMoveInForFrontlineUnit = !bRanged && moveToPlot->iRemainingMoves > 0 && unit.iAttacksLeft > 0 && testPlot->getEnemyDistance() == 1; // need to move here in order to check possible attacks
			bool bCanStay = false;

			if (!bMoveInForSkirmish && !bMoveInForFrontlineUnit)
				bCanStay = canProbablyEndTurnAfterAssignment(tempUnit, testPlot, moveToPlot->eAssignmentType, iMoveDanger);

			if (bMoveInForSkirmish || bMoveInForFrontlineUnit || bCanStay)
			{
				moveToPlot->AddScore(iMoveTowardsTargetScore, 0, 0);

				gPossibleMoves.push_back(OptionWithScore<STacticalAssignment*>(moveToPlot, moveToPlot->RankScore())); // RankScore adds the trade gain (ScorePlotForCombatUnitMove)
				gAssignmentStorage.consumeOne();
			}
		}
	}

	//it can happen that there are a lot of targets to attack - typically this means we should retreat!
	//so make sure we consider at least one MOVE and not only RANGE_ATTACK assignments
	//but keep at least one ranged attack!
	if (gPossibleRangedAttacks.size() >= (size_t)nMaxCount && nMaxCount>1)
	{
		std::stable_sort(gPossibleRangedAttacks.begin(), gPossibleRangedAttacks.end());
		gPossibleRangedAttacks.erase(gPossibleRangedAttacks.begin() + nMaxCount - 1, gPossibleRangedAttacks.end());
	}

	//only now add the ranged attacks
	gPossibleMoves.insert(gPossibleMoves.end(), gPossibleRangedAttacks.begin(), gPossibleRangedAttacks.end());

	//need to return in sorted order. note that we don't filter out bad (negative moves) they just are unlikely to get picked
	std::stable_sort(gPossibleMoves.begin(),gPossibleMoves.end());

	//don't return more than requested unless there is a tie
	if (gPossibleMoves.size() > (size_t)nMaxCount)
	{
		while ((size_t)nMaxCount < gPossibleMoves.size() && gPossibleMoves[nMaxCount].score == gPossibleMoves[nMaxCount - 1].score)
			nMaxCount++;

		gPossibleMoves.erase(gPossibleMoves.begin() + nMaxCount, gPossibleMoves.end());
	}

	//always add a 'do-nothing' move; this does not guarantee that it will get picked but it allows move-attack-flee for damaged units
	//order does not matter, the parent function will sort again ... BLOCKED should be strictly worse than FINISH_TEMP
	//would be nice to have a way to make sure the "important" blocks (no other options) are picked over unimportant blocks (many other options)
	//but we should not give a bonus score for wasting movement points to paint ourselves into a corner!
	//also cannot check for the existamce of good moves here because we don't know yet if we can actually execute the good-looking moves
	//could also sort the moves by a secondary criterion, but best solution seems to be the "bad unit' mechanism to restart the sim
	STacticalAssignment* blocked = gAssignmentStorage.peekNext();
	blocked->init(unit.iPlotIndex, unit.iPlotIndex, unit.iUnitID, unit.iMovesLeft, unit.eMoveStrategy, A_BLOCKED, iPrevPlotScore);
	// A Withdraw plot score is often negative, so its block stays 10 points below the current plot
	// score. A plain -10 would rank the block above every retreat from a plot worth less than that.
	blocked->SetScore(isWithdraw() ? blocked->GetOldPlotScore() - 10 : -10, 0, 0);
	gPossibleMoves.push_back(OptionWithScore<STacticalAssignment*>(blocked, blocked->Score()));
	gAssignmentStorage.consumeOne();
}

//if we have many units we won't look at all of them (for performance reasons)
//obviously needs plot types to be defined
void CvTacticalPosition::dropSuperfluousUnits(int iMaxUnitsToKeep)
{
	//if we have weak units without a clear purpose we drop them
	int iNumAvailableUnits = GetNumAvailableUnits();
	if (iMaxUnitsToKeep > iNumAvailableUnits)
		iMaxUnitsToKeep = iNumAvailableUnits;

	//temporarily raise aggression level to make sure we consider all possible melee attacks (even those which only make sense after other attacks)
	eAggressionLevel actualLevel = getAggressionLevel();

	//very important before calling getPreferredAssignmentsForUnit()
	updateMovePlotsIfRequired();

	vector<SUnitStats>& availableUnits_w = availableUnits.write();

	//get the best move for each unit
	// Ranking changes only importance scores, so all units share one placement index.
	map<int, int> bestStrikeRanks;
	map<int, int> patrolRanks;
	gTactPosStorage.holdPlacement(*this);
	rankUnitGroups(availableUnits_w, iMaxUnitsToKeep, bestStrikeRanks, patrolRanks);
	gTactPosStorage.releasePlacement();

	//reset aggression to the original value
	eAggression = actualLevel;

	std::stable_sort(availableUnits_w.begin(), availableUnits_w.end());

	//simply consider those extra units as blocked.
	//since addAssignment will modify availableUnits, we copy the relevant units first
	// The air search picks the units over its cap by group and carrier
	vector<SUnitStats> unitsToDrop = MOD_VOX_TACTICAL_AIR_SEARCH ? getUnitsToDropWithAircraft(iMaxUnitsToKeep, bestStrikeRanks, patrolRanks) :
		vector<SUnitStats>(availableUnits_w.begin()+iMaxUnitsToKeep, availableUnits_w.end() );
	if (!unitsToDrop.empty())
	{
		vector<STacticalAssignment>& assignedMoves_w = assignedMoves.write();
		for (vector<SUnitStats>::const_iterator itUnit = unitsToDrop.begin(); itUnit != unitsToDrop.end(); ++itUnit)
		{
			vector<SUnitStats>::iterator toDrop = find_if(availableUnits_w.begin(), availableUnits_w.end(), PrMatchingUnit(itUnit->iUnitID));
			availableUnits_w.erase(toDrop);
			STacticalAssignment blocked;
			blocked.init(itUnit->iPlotIndex, itUnit->iPlotIndex, itUnit->iUnitID, itUnit->iMovesLeft, itUnit->eMoveStrategy, A_BLOCKED, GetPrevPlotScore(itUnit->iUnitID, *this));
			blocked.SetScore(0, 0, 0);
			assignedMoves_w.push_back(blocked);
		}
	}
	// Allocate sorties together only after we know which groups can actually hold.
	if (MOD_VOX_TACTICAL_AIR_SEARCH)
		TacticalAIHelpers::InitAirPatrolEstimates(*this);
}

void CvTacticalPosition::addInitialAssignments()
{
	const vector<SUnitStats>& availableUnits_r = availableUnits.read();
	//first pass. problem is scores might be off because officially we don't know where our units are yet
	for (vector<SUnitStats>::const_iterator itUnit = availableUnits_r.begin(); itUnit != availableUnits_r.end(); ++itUnit)
	{
		const CvTacticalPlot* tactPlot = getTactPlot(itUnit->iPlotIndex);
		if (tactPlot) //failsafe
		{
			SUnitStats tmp = *itUnit;
			tmp.iMovesLeft = 0;
			//we pretend the unit has zero moves, this means we do not score any possible attacks
			//this is important for symmetry with canStayInPlot()
			STacticalAssignment eInitialAssignmentNoMoves = *ScorePlotForMove(tmp, tactPlot, *this, EM_INITIAL);
			eInitialAssignmentNoMoves.iRemainingMoves = itUnit->iMovesLeft;
			eInitialAssignmentNoMoves.eAssignmentType = A_INITIAL;
			addAssignment(eInitialAssignmentNoMoves);
		}
	}

	//second pass. fix up the scores with correct number of adjacent units
	for (vector<SUnitStats>::const_iterator itUnit = availableUnits_r.begin(); itUnit != availableUnits_r.end(); ++itUnit)
	{
		const CvTacticalPlot* tactPlot = getTactPlot(itUnit->iPlotIndex);
		if (tactPlot) //failsafe
		{
			SUnitStats tmp = *itUnit;
			tmp.iMovesLeft = 0;
			STacticalAssignment eInitialAssignmentNoMoves = *ScorePlotForMove(tmp, tactPlot, *this, EM_INITIAL);
			STacticalAssignment* pInitial = getInitialAssignmentMutable(itUnit->iUnitID);
			if (pInitial)
			{
				pInitial->SetScore(&eInitialAssignmentNoMoves);
			}
		}
	}
}

//finding a particular unit
struct PrIsMoveForUnit
{
	int iUnitID;
	PrIsMoveForUnit(int iID) : iUnitID(iID) {}
	bool operator()(const STacticalAssignment& other) { return iUnitID == other.iUnitID; }
};

bool CvTacticalPosition::makeNextAssignments(int iMaxBranches, int iMaxChoicesPerUnit, CvTactPosStorage& storage,
	vector<CvTacticalPosition*>& openPositionsHeap, vector<CvTacticalPosition*>& completedPositions, const PrPositionSortHeapGeneration& heapSort,
	const vector<const CvUnit*>& ourUnits, int* piBestNoProgressScore)
{
	/*
	abstract:
	get preferred plots for all combat units
	choose M best overall moves (combine as far as possible)
	create child positions
		assign moves
		update affected tact plots
		update unit reachable plots
	*/

	//very important, lazy update
	updateMovePlotsIfRequired();

	gMovesToAdd.clear();
	gOverAllChoices.clear();
	gAssignmentStorage.reset(false);
	const vector<SUnitStats>& availableUnits_r = availableUnits.read();

	// While this position is expanded, the air scorers remember interceptions and strike values
	if (MOD_VOX_TACTICAL_AIR_SEARCH)
		TacticalAIHelpers::BeginAirExpansion(*this);
	// Scoring doesn't change this position, so its neighborhood records share one planned-board index
	gTactPosStorage.holdPlacement(*this);

	for (size_t i=0; i< availableUnits_r.size(); i++)
	{
		getPreferredAssignmentsForUnit(availableUnits_r[i], iMaxChoicesPerUnit);
		gOverAllChoices.insert( gOverAllChoices.end(), gPossibleMoves.begin(), gPossibleMoves.end() );
	}

	gTactPosStorage.releasePlacement();
	if (MOD_VOX_TACTICAL_AIR_SEARCH)
		TacticalAIHelpers::EndAirExpansion();

	//important that moves are ordered by quality instead of unit id
	std::stable_sort(gOverAllChoices.begin(), gOverAllChoices.end());

	//sometimes we want to do combo moves, ie swaps should have the combined score of two moves
	//be generous when checking the candidates, so 5x the number of children we want in the end
	const size_t iMaxCandidates = max<size_t>(iMaxBranches * 5u, gOverAllChoices.size() / 2);
	const size_t nChoices = gOverAllChoices.size();

	// If every shortlisted move is blocked, keep looking until we have a candidate.
	for (size_t iI = 0; iI < nChoices && (iI < iMaxCandidates || gMovesToAdd.empty()); iI++)
	{
		const STacticalAssignment& assignment = *gOverAllChoices[iI].option;

		if (assignment.eAssignmentType == A_MOVE_DOUBLE)
			continue;

		if (assignment.eAssignmentType != A_MOVE)
		{
			gMovesToAdd.push_back(SComboMove());
			SComboMove& move = gMovesToAdd.back();
			move.addMove(assignment);

			// Bundle a following block/finish move to reduce search depth
			//except after a withdrawal, whose restart marker must stay next to its row
			if (heapSort.bDepthFirst && !assignment.escape && iI + 1 < nChoices)
			{
				eUnitAssignmentType nextType = gOverAllChoices[iI + 1].option->eAssignmentType;
				if (nextType == A_FINISH_TEMP || nextType == A_BLOCKED || nextType == A_HEAL)
					if (move.addMove(*gOverAllChoices[iI + 1].option))
						iI++;
			}
			continue;
		}

		DomainTypes eDomain = GET_PLAYER(ePlayer).getUnit(assignment.iUnitID)->getDomainType();
		if (eDomain != DOMAIN_SEA)
			eDomain = DOMAIN_LAND;

		// A_MOVE: target plot may still be occupied
		int iBlockID = -1;
		int blocks = countBlockingUnitsAtPlot(assignment.iToPlotIndex, assignment.eMoveType, eDomain, &iBlockID);

		if (blocks == 0)
		{ 
			gMovesToAdd.push_back(SComboMove()); gMovesToAdd.back().addMove(assignment);
			continue;
		}
		if (blocks > 1)
		{
			continue;
		}

		// blocks == 1: find best non-blocked move for the blocking unit
		//the blocker can be of the other domain where domains may not mix, eg a ship in a fort outside friendly territory
		DomainTypes eBlockDomain = GET_PLAYER(ePlayer).getUnit(iBlockID)->getDomainType();
		if (eBlockDomain != DOMAIN_SEA)
			eBlockDomain = DOMAIN_LAND;

		for (size_t iJ = 0; iJ < nChoices; iJ++)
		{
			const STacticalAssignment& other = *gOverAllChoices[iJ].option;

			if (other.iUnitID != iBlockID)
				continue;
			if (other.eAssignmentType != A_MOVE && other.eAssignmentType != A_MOVE_DOUBLE)
				continue;

			// Swap: blocker wants to move into our current plot. The swap mission only takes a partner of the same domain
			if (eBlockDomain == eDomain && (iI < iJ || other.eAssignmentType == A_MOVE_DOUBLE) && assignment.iFromPlotIndex == other.iToPlotIndex)
			{
				const STacticalAssignment* pLA = getLatestAssignment(other.iUnitID);
				if (pLA->eAssignmentType == A_MOVE_SWAP)
					continue; // don't swap out a unit that was just swapped in

				const CvUnit* pOtherUnit = GET_PLAYER(ePlayer).getUnit(other.iUnitID);
				if (!pOtherUnit->ReadyToSwap())
					continue;

				gMovesToAdd.push_back(SComboMove());
				SComboMove& move = gMovesToAdd.back();
				move.addMove(assignment);
				move.a().eAssignmentType = A_MOVE_SWAP;
				move.addMove(other);
				move.b().eAssignmentType = A_MOVE_SWAP_REVERSE;
				break;
			}

			// Chain: blocker can vacate to a free plot, judged by the blocker's own domain
			if (!isMoveBlockedByOtherUnit(other, eBlockDomain))
			{
				gMovesToAdd.push_back(SComboMove());
				SComboMove& move = gMovesToAdd.back();
				move.addMove(other);
				move.a().eAssignmentType = A_MOVE;
				move.addMove(assignment);
				break;
			}
		}
	}

	//note that this is a stable sort, meaning in case of ties the original order is maintained
	//since we have a fixed cutoff, the simulation result depends on the order the moves were created in, ie the order of units
	std::stable_sort(gMovesToAdd.begin(), gMovesToAdd.end(), SComboMove::PrEvalOrder());

	for (size_t i = 0; i < gMovesToAdd.size(); i++)
	{
		//we need memory for the new child but we'll commit it only later after the uniqueness check
		CvTacticalPosition* pNewChild = storage.peekNext();
		if (!pNewChild)
			break;

		//important, hook it up to the parent so we can access the history
		addChild(pNewChild);
		gCheckedPositions++;

		const STacticalAssignment& aRef = gMovesToAdd[i].getA();

		// Adds A and the optional B, and an aircraft group leader's stand-down among them stands the rest of its
		// group down too
		AddAssignmentResult a, b;
		pNewChild->addAssignmentsWithAirGroups(aRef, gMovesToAdd[i].hasB() ? &gMovesToAdd[i].getB() : NULL, a, b);

		//cannot add a RESTART in the middle of a combo move for consistency, so add afterwards
		if (a == RESULT_ADDED_W_VIS_CHANGE || b == RESULT_ADDED_W_VIS_CHANGE)
		{
			STacticalAssignment restart;
			restart.init(-1, -1, aRef.iUnitID, 0, aRef.eMoveType, A_RESTART, GetPrevPlotScore(aRef.iUnitID, *this));
			restart.SetScore(0, 0, 0);
			pNewChild->assignedMoves.write().push_back(restart);
		}

		//try to detect duplicates ...
		// Vox Deorum: a withdrawal or restart added here can take away a support move an earlier forecast counted
		bool isConsistent = (a != RESULT_NOT_ADDED && b != RESULT_NOT_ADDED) &&
			TacticalAIHelpers::CheckSupportTiming(pNewChild->getAssignments());
		if (isConsistent && pNewChild->isUnique(TACTSIM_UNIQUENESS_CHECK_GENERATIONS))
		{
			//do we need to keep working on this one?
			if (pNewChild->isEarlyFinish() || pNewChild->isExhausted())
			{
				int iProblemUnit = -1;
				bool bSuccess = true;

				// This returns true as soon as it's found a valid move
				if (bHasGeneral || bHasAdmiral || bHasSiegetower)
					bSuccess = TacticalAIHelpers::AddSupportMoves(*pNewChild, ourUnits, true);

				if (bSuccess && pNewChild->addFinishMovesIfAcceptable(pNewChild->isEarlyFinish(), iProblemUnit, piBestNoProgressScore))
				{
					//good case, we're done
					completedPositions.push_back(pNewChild);
					giValidEndPos++;
					storage.consumeOne();
				}
				else
				{
					//position is illegal, do not remember it so we can re-use the memory
					giInvalidEndPos++;
					removeChild(pNewChild);

					// Count failures for the danger estimate and for retrying without problem units.
					// Once a plan works, keep the same estimate while looking for alternatives.
					if (iProblemUnit != -1 && completedPositions.empty())
						gBadUnitsCount[iProblemUnit]++;
				}
			}
			else
			{
				//also good case, keep this for the next round
				openPositionsHeap.push_back(pNewChild);
				push_heap(openPositionsHeap.begin(), openPositionsHeap.end(), heapSort);
				storage.consumeOne();
			}
		}
		else
			removeChild(pNewChild);

		if (childPositions.size() >= (size_t)iMaxBranches)
			break;
	}

	//can happen we have no children if all were considered redundant or invalid
	//note that we also considered blocked moves for all children, but those also may turn out to be invalid if the unit doesn't have enough moves to flee 
	return !childPositions.empty();
}

//lazy update of move plots
void CvTacticalPosition::updateMovePlotsIfRequired()
{
	const vector<SUnitStats>& availableUnits_r = availableUnits.read();
	if (movePlotUpdateFlagA==-1 && movePlotUpdateFlagB==-1)
	{
		for (vector<SUnitStats>::const_iterator itUnit = availableUnits_r.begin(); itUnit != availableUnits_r.end(); ++itUnit)
			updateMoveAndAttackPlotsForUnit(*itUnit);
	}
	else
	{
		for (vector<SUnitStats>::const_iterator itUnit = availableUnits_r.begin(); itUnit != availableUnits_r.end(); ++itUnit)
			if (itUnit->iUnitID == movePlotUpdateFlagA || itUnit->iUnitID == movePlotUpdateFlagB)
				updateMoveAndAttackPlotsForUnit(*itUnit);
	}

	movePlotUpdateFlagA = 0;
	movePlotUpdateFlagB = 0;
}

bool CvTacticalPosition::isMoveBlockedByOtherUnit(const STacticalAssignment& move, DomainTypes eDomain) const
{
	//only movement can be blocked
	if (move.eAssignmentType != A_MOVE && move.eAssignmentType != A_MOVE_DOUBLE)
		return false;

	return countBlockingUnitsAtPlot(move.iToPlotIndex, move.eMoveType, eDomain) != 0;
}

//counts the units that keep a unit with this move type and domain out of the plot, and optionally returns the first of them
int CvTacticalPosition::countBlockingUnitsAtPlot(int iPlotIndex, eUnitMovementStrategy moveType, DomainTypes eDomain, int* piFirstBlockingUnitID) const
{
	int result = 0;
	if (piFirstBlockingUnitID)
		*piFirstBlockingUnitID = -1;

	const CvTacticalPlot* tactPlot = getTactPlot(iPlotIndex);
	if (!tactPlot || !tactPlot->hasSimUnit())
		return result;

	const CvPlayer& kPlayer = GET_PLAYER(ePlayer);
	//units of different domains share a plot only on water and in a friendly coastal city, as in CvUnit::IsStackingConflict
	//eg a ship in a fort outside friendly territory keeps a land unit out
	const bool bDomainsMayMix = tactPlot->getPlot()->isWater() || tactPlot->getPlot()->isCoastalCityOrPassableImprovement(ePlayer, true, true);

	// the position lists the units of all plots
	const vector<STacticalUnit>& units = placedUnits.read();
	for (size_t i = 0; i < units.size(); i++)
	{
		if (units[i].iPlotIndex != iPlotIndex)
			continue;

		DomainTypes eOtherDomain = kPlayer.getUnit(units[i].iUnitID)->getDomainType();
		if (eOtherDomain != DOMAIN_SEA)
			eOtherDomain = DOMAIN_LAND;

		if (eOtherDomain != eDomain && bDomainsMayMix)
			continue;

		// combat and embarked units take the same stacking slot, eg a land unit moving onto water embarks there
		if ((isCombatUnit(moveType) || isEmbarkedUnit(moveType)) && (isCombatUnit(units[i].eMoveType) || isEmbarkedUnit(units[i].eMoveType)))
		{
			if (result == 0 && piFirstBlockingUnitID)
				*piFirstBlockingUnitID = units[i].iUnitID;
			result++;
		}
	}

	return result;
}

//can we stop now?
bool CvTacticalPosition::isEarlyFinish(bool bExtraKill) const
{ 
	//simple - all enemies are gone (check for non-zero to make sure we aren't trivially complete)
	return nOriginalEnemies > 0 && nOriginalEnemies == nKilledEnemies + (bExtraKill ? 1 : 0);
}

// Give remaining movement credit only for the added danger it could avoid.
static int RelativePlacementScore(int iEndScore, int iStartScore, int iEndDanger, int iStartDanger, int iMovesLeft)
{
	const int iAddedDanger = max(0, iEndDanger - iStartDanger);
	return iEndScore - iStartScore + static_cast<int>(
		static_cast<long long>(iAddedDanger) * iMovesLeft / (GD_INT_GET(MOVE_DENOMINATOR) + iMovesLeft));
}

// Reusable storage for the two friendly layouts around a plan's changed tiles.
class SPlacementLayout
{
public:
	// Reserves the tile list once; the per-plan buffers reuse their storage.
	SPlacementLayout() : m_position(NULL), m_cache(NULL), m_layoutGeneration(0)
	{
		m_affected.reserve(CvTacticalPosition::MAX_TACT_PLOTS);
		m_tracked.reserve(TACTSIM_MAX_UNITS_AIR_SEARCH);
	}

	// Records the changed tiles and their neighbors for the current plan.
	void build(const CvTacticalPosition& position, const vector<SUnitStats>* const aLists[3])
	{
		m_position = &position;
		m_cache = &gTactPosStorage.getNeighborhoodCache();
		m_affected.clear();
		m_tracked.clear();
		m_planned.unbind();
		m_occupants.clear();
		if (++m_layoutGeneration == 0)
		{
			for (size_t i = 0; i < CvTacticalPosition::MAX_TACT_PLOTS; ++i)
				m_tiles[i].iLayoutGeneration = m_tiles[i].iAffectedGeneration = 0;
			m_layoutGeneration = 1;
		}

		bool bInterceptorChanged = false; // moved, died, took damage or healed
		for (int iList = 0; iList < 3; ++iList)
		{
			for (size_t i = 0; i < aLists[iList]->size(); ++i)
			{
				const SUnitStats& unit = (*aLists[iList])[i];
				if (unit.eMoveStrategy == MS_AIR)
					continue;

				const CvPlot* pStart = unit.pUnit->plot();
				const unsigned char iStart = position.findTactPlotSlot(pStart->GetPlotIndex());
				const unsigned char iEnd = unit.iPlotIndex == pStart->GetPlotIndex()
					? iStart : position.findTactPlotSlot(unit.iPlotIndex);
				ASSERT(iStart != UCHAR_MAX && iEnd != UCHAR_MAX);
				if (iStart == UCHAR_MAX || iEnd == UCHAR_MAX)
					continue;
				m_tracked.push_back(&unit);

				const bool bAlive = IsAlive(unit);
				bInterceptorChanged |= (iStart != iEnd || unit.iSelfDamage != 0) && unit.pUnit->GetAirInterceptRange() > 0;
				if (bAlive && iStart == iEnd)
					continue;

				STile& departure = markAffected(iStart);
				STile& arrival = markAffected(iEnd);
				// Exclude units killed by planned damage from both layouts.
				if (bAlive)
				{
					const CvPlot* pEnd = position.getTactPlots()[iEnd].getPlot();
					AddUnit(departure.aCountsByLayout[ENDING], pStart, unit.pUnit, &unit, -1);
					AddUnit(arrival.aCountsByLayout[ENDING], pEnd, unit.pUnit, &unit, 1);
				}
			}
		}

		// Expand the ring around departures and arrivals only, not around the neighbors they add.
		const size_t nChanged = m_affected.size();
		for (size_t i = 0; i < nChanged; ++i)
		{
			const CvPlot* pPlot = position.getTactPlots()[m_affected[i]].getPlot();
			CvPlot** aNeighbors = GC.getMap().getNeighborsUnchecked(pPlot);
			for (int j = 0; j < NUM_DIRECTION_TYPES; ++j)
			{
				if (!aNeighbors[j])
					continue;
				const unsigned char iSlot = position.findTactPlotSlot(aNeighbors[j]->GetPlotIndex());
				if (iSlot != UCHAR_MAX)
					markAffected(iSlot);
			}
		}

		if (bInterceptorChanged)
			markCoverChanges();

		// Add live occupancy to the planned changes to finish both layouts.
		for (size_t i = 0; i < m_affected.size(); ++i)
		{
			const unsigned char iSlot = m_affected[i];
			STile& tile = getTile(iSlot);
			const CvPlot* pPlot = position.getTactPlots()[iSlot].getPlot();
			tile.aCountsByLayout[STARTING] = getStartingCounts(pPlot);
			const STileCounts& starting = tile.aCountsByLayout[STARTING];
			STileCounts& ending = tile.aCountsByLayout[ENDING];
			ending.iOccupants += starting.iOccupants;
			ending.add(starting);
		}
	}

	enum Layout { STARTING, ENDING };

	// Reports whether a tracked unit survives its own planned damage.
	static bool IsAlive(const SUnitStats& unit)
	{
		return !unit.pUnit->isDelayedDeath() && unit.iSelfDamage < unit.pUnit->GetCurrHitPoints();
	}

	// Returns the tactical slots where friendly occupancy or a neighbor can differ.
	const vector<unsigned char>& getAffectedSlots() const { return m_affected; }

	// Reports whether this slot needs to be scored with both layouts.
	bool isAffected(unsigned char iSlot) const
	{
		return iSlot != UCHAR_MAX && m_tiles[iSlot].iAffectedGeneration == m_layoutGeneration;
	}

	// Finds an owned unit in the search, if present.
	const SUnitStats* getTracked(const CvUnit* pUnit) const
	{
		for (size_t i = 0; i < m_tracked.size(); ++i)
			if (m_tracked[i]->pUnit == pUnit)
				return m_tracked[i];
		return NULL;
	}

	// Counts nearby units and marks the directions with committed defenders.
	SPlacementNeighbors getNeighbors(unsigned char iSlot, Layout eLayout) const
	{
		ASSERT(isAffected(iSlot));
		SPlacementNeighbors result;
		const CvPlot* pPlot = m_position->getTactPlots()[iSlot].getPlot();
		CvPlot** aNeighbors = GC.getMap().getNeighborsUnchecked(pPlot);
		for (int i = 0; i < NUM_DIRECTION_TYPES; ++i)
		{
			if (!aNeighbors[i])
				continue;
			// A tile outside the tactical set or the affected ring has the same counts in both layouts.
			const unsigned char iNeighbor = m_position->findTactPlotSlot(aNeighbors[i]->GetPlotIndex());
			const STileCounts counts = isAffected(iNeighbor) ? m_tiles[iNeighbor].aCountsByLayout[eLayout] : getStartingCounts(aNeighbors[i]);
			result.add(counts);
			if (counts.aiCommitted[CvTacticalPlot::TD_BOTH] > 0)
				result.iCoveredDirections |= 1u << i;
		}
		return result;
	}

	// Looks up the game-selected defender and its danger once for each shared tile and layout.
	const SPlacementProtection* getProtection(unsigned char iSlot, Layout eLayout)
	{
		STile& tile = getTile(iSlot);
		const CvPlot* pPlot = m_position->getTactPlots()[iSlot].getPlot();
		if (pPlot->isCity() || tile.aCountsByLayout[eLayout].iOccupants < 2)
			return NULL;

		SPlacementProtection& protection = tile.aProtection[eLayout];
		if (tile.abProtectionReady[eLayout])
			return &protection;
		tile.abProtectionReady[eLayout] = true;

		if (eLayout == STARTING)
		{
			const vector<SPlacedUnit>& live = m_cache->getBoardUnits(pPlot);
			m_occupants.assign(live.begin(), live.end());
		}
		else
		{
			if (!m_planned.isBound())
				m_planned.bind(*m_position, *m_cache);
			m_planned.getUnitsAt(pPlot, m_occupants);
			std::sort(m_occupants.begin(), m_occupants.end(), InBoardOrder);
		}

		for (size_t i = 0; i < m_occupants.size(); ++i)
		{
			SPlacedUnit& occupant = m_occupants[i];
			if (occupant.pUnit->getOwner() != m_position->getPlayer())
				continue;
			const SUnitStats* pUnit = getTracked(occupant.pUnit);
			occupant.iExtraDamage = occupant.pUnit->isDelayedDeath() ? occupant.pUnit->GetCurrHitPoints()
				: pUnit ? pUnit->iSelfDamage : 0;
		}

		protection.pDefender = pPlot->getBestDefender(m_position->getPlayer(), NO_PLAYER, NULL, false, false, false, false, NULL, &m_occupants);
		if (protection.pDefender)
		{
			const SUnitStats* pStats = getTracked(protection.pDefender);
			const int iDamage = pStats ? pStats->iSelfDamage : 0;
			protection.iHitPoints = protection.pDefender->GetCurrHitPoints() - iDamage;
			protection.iDanger = GetUnitDangerForPlot(protection.pDefender, pPlot, iDamage, *m_position, eLayout == STARTING);
		}
		return &protection;
	}

	// Checks capture reach once per tile using the completed plan's surviving enemies.
	bool canCapture(unsigned char iSlot)
	{
		STile& tile = getTile(iSlot);
		if (!tile.bCaptureReady)
		{
			tile.bCaptureReady = true;
			const CvPlot* pPlot = m_position->getTactPlots()[iSlot].getPlot();
			const vector<CvUnit*> capturers = GET_PLAYER(m_position->getPlayer()).GetDangerPlots()->GetPossibleCapturers(*pPlot);
			for (size_t i = 0; i < capturers.size(); ++i)
			{
				if (m_position->GetUnitDamage(capturers[i]->GetID()) < capturers[i]->GetCurrHitPoints())
				{
					tile.bCapturable = true;
					break;
				}
			}
		}
		return tile.bCapturable;
	}

private:
	struct STileCounts : SPlacementCounts
	{
		STileCounts() : iOccupants(0) {}

		int iOccupants;
	};

	struct STile
	{
		// Starts a tile with no layout or cached reads for this plan.
		STile() : iLayoutGeneration(0), iAffectedGeneration(0), bCaptureReady(false), bCapturable(false)
		{
			abProtectionReady[STARTING] = abProtectionReady[ENDING] = false;
		}

		unsigned int iLayoutGeneration;
		unsigned int iAffectedGeneration;
		STileCounts aCountsByLayout[2];
		SPlacementProtection aProtection[2];
		bool abProtectionReady[2];
		bool bCaptureReady;
		bool bCapturable;
	};

	// Adds the tiles where our units gain or lose protection from aircraft because an interceptor moved, died, took damage or healed. They
	// can be farther away than the ring around the move.
	void markCoverChanges()
	{
		const vector<const CvPlot*>& plots = m_cache->getAirThreatPlots(m_position->getPlayer());
		for (size_t i = 0; i < plots.size(); ++i)
		{
			const unsigned char iSlot = m_position->findTactPlotSlot(plots[i]->GetPlotIndex());
			if (iSlot == UCHAR_MAX || isAffected(iSlot) || getStartingCounts(plots[i]).iOccupants == 0)
				continue;
			if (GetSearchAirCover(*m_position, NULL, 0, plots[i], true) != GetSearchAirCover(*m_position, NULL, 0, plots[i], false))
				markAffected(iSlot);
		}

		// The comparison above has no defender. An interceptor defending its own tile counts with its planned health in both layouts, so another
		// interceptor can add cover there that the comparison misses.
		for (size_t i = 0; i < m_tracked.size(); ++i)
		{
			const SUnitStats& unit = *m_tracked[i];
			if (unit.iSelfDamage != 0 && unit.pUnit->GetAirInterceptRange() > 0)
				markAffected(m_position->findTactPlotSlot(unit.iPlotIndex));
		}
	}

	// Resets a slot on first touch and adds it to the affected list once.
	STile& markAffected(unsigned char iSlot)
	{
		STile& tile = m_tiles[iSlot];
		if (tile.iLayoutGeneration != m_layoutGeneration)
		{
			tile = STile();
			tile.iLayoutGeneration = m_layoutGeneration;
		}
		if (tile.iAffectedGeneration != m_layoutGeneration)
		{
			tile.iAffectedGeneration = m_layoutGeneration;
			m_affected.push_back(iSlot);
		}
		return tile;
	}

	// Reads a layout slot already recorded for this plan.
	STile& getTile(unsigned char iSlot)
	{
		ASSERT(isAffected(iSlot) && m_tiles[iSlot].iLayoutGeneration == m_layoutGeneration);
		return m_tiles[iSlot];
	}

	// Compares projected occupants in the same order as the real plot list.
	static bool InBoardOrder(const SPlacedUnit& left, const SPlacedUnit& right)
	{
		return left.pUnit != right.pUnit && isBeforeUnitCycle(left.pUnit, right.pUnit);
	}

	// Updates occupancy and defense counts for one unit on the tile.
	static void AddUnit(STileCounts& counts, const CvPlot* pPlot, const CvUnit* pUnit, const SUnitStats* pStats, int iChange)
	{
		counts.iOccupants += iChange;
		if (!CanDefendPlacement(pUnit, pPlot, pStats))
			return;

		const CvTacticalPlot::eTactPlotDomain eDomain = DomainForUnit(pUnit);
		counts.aiUnits[eDomain] += iChange;
		counts.aiUnits[CvTacticalPlot::TD_BOTH] += iChange;
		if (pStats ? pStats->bCommitsToTurnEnd : pUnit->TurnProcessed())
		{
			counts.aiCommitted[eDomain] += iChange;
			counts.aiCommitted[CvTacticalPlot::TD_BOTH] += iChange;
		}
	}

	// Counts starting occupants that survive the planned actions.
	STileCounts getStartingCounts(const CvPlot* pPlot) const
	{
		const vector<SPlacedUnit>& live = m_cache->getBoardUnits(pPlot);
		STileCounts starting;
		for (size_t i = 0; i < live.size(); ++i)
		{
			const CvUnit* pUnit = live[i].pUnit;
			if (pUnit->getOwner() != m_position->getPlayer() || pUnit->getDomainType() == DOMAIN_AIR || pUnit->isDelayedDeath())
				continue;
			const SUnitStats* pStats = getTracked(pUnit);
			if (!pStats || IsAlive(*pStats))
				AddUnit(starting, pPlot, pUnit, pStats, 1);
		}

		return starting;
	}

	const CvTacticalPosition* m_position;
	SNeighborhoodCache* m_cache;
	unsigned int m_layoutGeneration;
	STile m_tiles[CvTacticalPosition::MAX_TACT_PLOTS];
	vector<unsigned char> m_affected;
	vector<const SUnitStats*> m_tracked;
	CvCombatPlacement m_planned;
	vector<SPlacedUnit> m_occupants;
};

static SPlacementLayout gPlacementLayout;

// Returns the reusable scratch storage for final placement scoring.
static SPlacementLayout& GetPlacementLayoutScratch()
{
	return gPlacementLayout;
}

// Scores a unit on a tile with the chosen friendly layout.
static bool ScoreFinalPlacement(const SUnitStats& unit, unsigned char iSlot,
	const CvTacticalPosition& position, SCargoCountSnapshot& cargoSnapshot, SPlacementLayout& layout,
	SPlacementLayout::Layout eLayout, int& iScore, int& iDangerPenalty)
{
	const CvTacticalPlot* pTactPlot = &position.getTactPlots()[iSlot];
	const CvPlot* pPlot = pTactPlot->getPlot();
	const bool bCivilian = unit.pUnit->IsCivilianUnit();
	const bool bSupport = isSupportUnit(unit.eMoveStrategy);
	const bool bStartingCover = eLayout == SPlacementLayout::STARTING;
	int iPlotScore = 0;
	iDangerPenalty = 0;
	if (!bCivilian || bSupport)
	{
		SUnitStats placement = unit;
		placement.iMovesLeft = 0;
		if (!bSupport)
		{
			if (IsEmbarkedAtPlacement(unit.pUnit, pPlot))
				placement.eMoveStrategy = MS_EMBARKED;
			else if (placement.eMoveStrategy == MS_EMBARKED)
				placement.eMoveStrategy = MS_THIRDLINE; // An embark route can start or finish on land.
		}

		const int iPrevPlotScore = GetPrevPlotScore(unit.iUnitID, position);
		if (IsCombatUnit(placement))
		{
			// Unsafe combat tiles still have a numeric value.
			const SPlacementNeighbors neighbors = layout.getNeighbors(iSlot, eLayout);
			ScorePlotForCombatUnitMove(placement, pTactPlot, position, EM_FINAL, iPrevPlotScore, 0, NULL, &cargoSnapshot, &iPlotScore, &iDangerPenalty, &neighbors, bStartingCover);
		}
		else if (!ScorePlotForNonFightingUnitMove(placement, pTactPlot, position, EM_FINAL, iPrevPlotScore, &iPlotScore, &iDangerPenalty, bStartingCover)->IsAcceptable())
			return false;
	}

	const int iScoreWithoutDanger = iPlotScore + iDangerPenalty;
	// Support units keep their target-distance score and still face capture like other civilians.
	if (bCivilian && !pPlot->isCity() && layout.canCapture(iSlot))
		iDangerPenalty += CivilianCaptureValue(unit.pUnit) * 10;

	if (iDangerPenalty > 0)
	{
		if (const SPlacementProtection* pProtection = layout.getProtection(iSlot, eLayout))
			iDangerPenalty = pProtection->exposedPenalty(unit.pUnit, iDangerPenalty);
	}
	iScore = STacticalAssignment::ClampShort(iScoreWithoutDanger - iDangerPenalty);
	// Credit remaining movement only for danger that fits in the stored plot score.
	iDangerPenalty = STacticalAssignment::ClampShort(iScoreWithoutDanger) - iScore;
	return true;
}

// Compares placement with both layouts using the same enemies and post-action health.
static int RelativeUnitPlacement(const SUnitStats& unit, const CvTacticalPosition& position,
	SCargoCountSnapshot& cargoSnapshot, SPlacementLayout& layout, int& iDangerReduction)
{
	if (unit.eMoveStrategy == MS_AIR || unit.eLastAssignment == A_USE_POWER || !SPlacementLayout::IsAlive(unit))
		return 0;

	const CvPlot* pStart = unit.pUnit->plot();
	const unsigned char iStart = position.findTactPlotSlot(pStart->GetPlotIndex());
	const unsigned char iEnd = unit.iPlotIndex == pStart->GetPlotIndex() ? iStart : position.findTactPlotSlot(unit.iPlotIndex);
	if (!layout.isAffected(iStart) || !layout.isAffected(iEnd))
		return 0;

	int iStartScore = 0;
	int iEndScore = 0;
	int iStartDanger = 0;
	int iEndDanger = 0;
	if (!ScoreFinalPlacement(unit, iStart, position, cargoSnapshot, layout, SPlacementLayout::STARTING, iStartScore, iStartDanger) ||
		!ScoreFinalPlacement(unit, iEnd, position, cargoSnapshot, layout, SPlacementLayout::ENDING, iEndScore, iEndDanger))
		return 0;
	iDangerReduction += iStartDanger - iEndDanger;
	return RelativePlacementScore(iEndScore, iStartScore, iEndDanger, iStartDanger, unit.bCommitsToTurnEnd ? 0 : unit.iMovesLeft);
}

// A held fighter still has its moves. At an early finish other aircraft can also have moves left after an attack.
int CvTacticalPosition::selectAirPatrols(vector<int>& selected) const
{
	selected.clear();
	if (!MOD_VOX_TACTICAL_AIR_SEARCH)
		return 0;

	vector<int> candidates;
	const vector<SUnitStats>* lists[3];
	getTrackedUnitLists(lists);
	for (int j = 0; j < 3; ++j)
		for (size_t i = 0; i < lists[j]->size(); ++i)
		{
			const SUnitStats& unit = (*lists[j])[i];
			if (unit.eMoveStrategy == MS_AIR && unit.iMovesLeft > 0 && unit.eLastAssignment != A_BLOCKED &&
				unit.iSelfDamage < unit.pUnit->GetCurrHitPoints() && unit.pUnit->canAirPatrol(NULL))
				candidates.push_back(unit.iUnitID);
		}
	return candidates.empty() ? 0 : TacticalAIHelpers::ScoreAirPatrols(getPlayer(), this, candidates, selected);
}

//see if all the plots where our units would end their turn are acceptable
//this is a deferred check because in the beginning it's not clear how many enemy units we can eliminate
bool CvTacticalPosition::addFinishMovesIfAcceptable(bool bEarlyFinish, int& iBadUnitID, int* piBestNoProgressScore)
{ 
	//we allow some "bad" units depending on context
	int iUnitLossThreshold = gDefaultUnitLossThreshold + nKilledEnemies;
	int iPotentialUnitLossCounter = 0;

	// One tracked-cargo scan serves every carrier whose loss this pass scores
	SCargoCountSnapshot cargoSnapshot;

	const vector<SUnitStats>& notQuiteFinishedUnits_r = notQuiteFinishedUnits.read();

	// Reject broken movement commitments before forecasting every aircraft on the board.
	if (MOD_VOX_TACTICAL_AIR_SEARCH && (bReturnToStartPositions || nSaveMovement > 0))
		for (size_t i = 0; i < notQuiteFinishedUnits_r.size(); ++i)
		{
			const SUnitStats& unit = notQuiteFinishedUnits_r[i];
			if (unit.eMoveStrategy == MS_AIR || (unit.eLastAssignment == A_BLOCKED && unit.iMovesLeft > 0))
				continue;
			if (unit.iMovesLeft < nSaveMovement || (bReturnToStartPositions && unit.pUnit->plot()->GetPlotIndex() != unit.iPlotIndex))
				return false;
		}

	vector<int> patrols;
	const int iPatrolScore = selectAirPatrols(patrols);
	for (size_t i=0; i < notQuiteFinishedUnits_r.size(); i++)
	{
		const SUnitStats& unit = notQuiteFinishedUnits_r[i];
		const STacticalAssignment* pInitial = getInitialAssignment(unit.iUnitID);
		if (!pInitial)
			return false; //something wrong

		//if the unit is blocked but has movement left and can flee, let's assume that is ok
		if (unit.eLastAssignment == A_BLOCKED && unit.iMovesLeft>0)
			continue;

		//make sure we don't leave a unit in an impossible position
		const CvTacticalPlot* tactPlot = getTactPlot(unit.iPlotIndex);
		STacticalAssignment* nextAssignment = ScorePlotForMove(unit, tactPlot, *this, EM_FINAL, &cargoSnapshot, &patrols);

		// Without patrols retain the original order of movement and safety failures for retries.
		if (!MOD_VOX_TACTICAL_AIR_SEARCH && unit.eMoveStrategy != MS_AIR &&
			(unit.iMovesLeft < nSaveMovement || (bReturnToStartPositions && unit.pUnit->plot()->GetPlotIndex() != unit.iPlotIndex)))
			return false;

		bool bAccept = nextAssignment->IsAcceptable();
		if (!bAccept)
		{
			//second chance
			//allow putting the unit in danger if we can afford it and it's not one of our high-xp champions
			if (unit.pUnit->getExperienceTimes100() < gMedianUnitXP && iPotentialUnitLossCounter < iUnitLossThreshold)
			{
				iPotentialUnitLossCounter++;
				bAccept = true;
			}
		}

		if (bAccept)
		{
			//if the score is acceptable, end their turn. unless the unit is blocked, then we may use them for other tasks
			if (unit.eLastAssignment != A_BLOCKED)
			{
				nextAssignment->iRemainingMoves = unit.iMovesLeft;
				nextAssignment->eAssignmentType = unit.eMoveStrategy == MS_AIR && std::find(patrols.begin(), patrols.end(), unit.iUnitID) != patrols.end()
					? A_AIRPATROL : A_FINISH;
				assignedMoves.write().push_back(*nextAssignment);
			}
		}
		else
		{
			iBadUnitID = unit.iUnitID;
			return false;
		}
	}

	// Replace provisional scores only once the safety checks pass.
	const vector<SUnitStats>* aLists[3];
	getTrackedUnitLists(aLists);
	SPlacementLayout& layout = GetPlacementLayoutScratch();
	layout.build(*this, aLists);
	int iPlotAdjustment = 0;
	int iPlacementGain = 0;
	int iDangerReduction = 0;
	bool bAddsGarrison = false;
	for (int iList = 0; iList < 3; ++iList)
	{
		const vector<SUnitStats>& units = *aLists[iList];
		for (size_t i = 0; i < units.size(); ++i)
		{
			const SUnitStats& unit = units[i];
			const int iGain = RelativeUnitPlacement(unit, *this, cargoSnapshot, layout, iDangerReduction);
			iPlotAdjustment += getFinalPlotAdjustment(unit.iUnitID, iGain);
			iPlacementGain += iGain;

			// Did a surviving unit move into one of our cities that has no garrison?
			if (!bAddsGarrison && unit.iPlotIndex != unit.pUnit->plot()->GetPlotIndex() &&
				SPlacementLayout::IsAlive(unit) && unit.pUnit->CanGarrison())
			{
				const CvCity* pCity = GC.getMap().plotByIndexUnchecked(unit.iPlotIndex)->getPlotCity();
				bAddsGarrison = pCity && pCity->getOwner() == getPlayer() && !pCity->HasGarrison();
			}
		}
	}

	const vector<unsigned char>& affected = layout.getAffectedSlots();
	for (size_t iSlot = 0; iSlot < affected.size(); ++iSlot)
	{
		const CvPlot* pPlot = getTactPlots()[affected[iSlot]].getPlot();
		const vector<SPlacedUnit>& occupants = gTactPosStorage.getNeighborhoodCache().getBoardUnits(pPlot);
		for (size_t i = 0; i < occupants.size(); ++i)
		{
			const CvUnit* pUnit = occupants[i].pUnit;
			if (pUnit->getOwner() != getPlayer() || pUnit->getDomainType() == DOMAIN_AIR ||
				pUnit->isDelayedDeath() || layout.getTracked(pUnit))
				continue;
			// An outsider stays put, so the choice of combat line cancels out.
			SUnitStats unit(pUnit, 0, pUnit->IsCanDefend() ? MS_THIRDLINE : MS_NONE);
			unit.bCommitsToTurnEnd = pUnit->TurnProcessed();
			const int iGain = RelativeUnitPlacement(unit, *this, cargoSnapshot, layout, iDangerReduction);
			iPlotAdjustment += getFinalPlotAdjustment(unit.iUnitID, iGain);
			iPlacementGain += iGain;
		}
	}

	// Rank the completed plan and the no-progress floor on the same positioning values.
	iFinalPlotAdjustment = iPlotAdjustment + iPatrolScore;
	// The gains a Withdraw search tests for progress
	iWithdrawPlacementGain = iPlacementGain;
	//scores look good and target was killed, we're done
	//second chance: did we kill anything (offensive), heal a unit, or at least improve the arrangement of our units (defensive)?
	//order is important here, need to add finish moves first!
	if (bEarlyFinish || isKillOrImprovedPosition(iDangerReduction, bAddsGarrison))
	{
		// A fighter still available at an early finish has no finish row to replace.
		// Zero remaining moves identifies this automatic order in the recorded plan.
		for (size_t i = 0; i < patrols.size(); ++i)
		{
			const SUnitStats* pUnit = getAvailableUnitStats(patrols[i]);
			if (!pUnit)
				continue;
			STacticalAssignment patrol(pUnit->iPlotIndex, pUnit->iPlotIndex, pUnit->iUnitID, 0, MS_AIR, A_AIRPATROL, 0);
			patrol.SetScore(0, 0, 0);
			assignedMoves.write().push_back(patrol);
		}
		vector<SUnitStats>& finishedUnits_w = finishedUnits.write();
		finishedUnits_w.insert(finishedUnits_w.end(), notQuiteFinishedUnits_r.begin(), notQuiteFinishedUnits_r.end());
		notQuiteFinishedUnits.write().clear();
		iBadUnitID = -1;
		return true;
	}

	//do not clear notQuiteFinishedUnits for better debugging
	if (piBestNoProgressScore)
		*piBestNoProgressScore = max(*piBestNoProgressScore, getScoreTotal());
	return false;
}

//although we try to pick "positive" moves only sometimes there are only bad choices
bool CvTacticalPosition::isKillOrImprovedPosition(int iDangerReduction, bool bAddsGarrison) const
{
	// An operational search can shelter units from threats outside the search area, or garrison an empty city.
	// Count the net drop in danger penalties, including nearby friendlies that lose cover.
	if (usesOperationalProgress() && (iDangerReduction > 0 || bAddsGarrison))
		return true;

	//a kill by splash, area damage or support fire counts like any other
	if (nLastCasualtyRow > nFirstInterestingAssignment)
		return true;

	// A Withdraw search makes progress with a kill, a ranged or melee attack, a heal, or a positive
	// sum of the units' placement gains. The gains hold danger, enemy distance and the pull home, so a real retreat
	// counts even when its ranking value stays negative.
	if (isWithdraw())
	{
		const vector<STacticalAssignment>& withdrawMoves = assignedMoves.read();
		for (size_t i = nFirstInterestingAssignment; i < withdrawMoves.size(); i++)
		{
			if (withdrawMoves[i].escape && withdrawMoves[i].unitDamage.GetValue(withdrawMoves[i].escapeID) <= 0)
				continue;
			const eUnitAssignmentType eType = withdrawMoves[i].eAssignmentType;
			if (isKillAssignment(eType) || eType == A_RANGEATTACK || eType == A_MELEEATTACK || eType == A_HEAL)
				return true;
		}
		return iWithdrawPlacementGain > 0;
	}

	const vector<STacticalAssignment>& assignedMoves_r = assignedMoves.read();

	//if we made a kill, that is always good
	//on the other hand it messes up the enemy distance, so we cannot really compare before/after in that case!
	//note that regular attacks are checked below!
	//also a restart means we discovered new enemies so that is also okay
	//a withdrawal is progress only if the attacker advanced or the support fire hurt the defender, and neither is
	//the restart it forces by itself: replanning from the same board would offer the same attack again
	for (size_t i = nFirstInterestingAssignment; i < assignedMoves_r.size(); i++)
	{
		const STacticalAssignment& row = assignedMoves_r[i];
		if (isKillAssignment(row.eAssignmentType) ||
			(row.escape && (row.advances() || row.unitDamage.GetValue(row.escapeID) > 0)) ||
			(row.eAssignmentType == A_RESTART && (!i || !assignedMoves_r[i-1].escapeOnly())))
			return true;
	}

	//find the original position to look up the unit move strategies
	const CvTacticalPosition* root = this;
	while (root->getParent())
		root = root->getParent();

	//if we did not make an attack, see if our units moved in the right way at least
	//note that this comparison only works because we know we did not kill an enemy, which would change enemyDistance!
	int iPositive = 0; //enemy distance change
	int iNegative = 0; //enemy distance change
	int iBefore = 0; //target distance change
	int iAfter = 0; //target distance change
	int iAttacksNoMove = 0;
	int iHealingUnits = 0;
	bool bPillageHealing = false;
	for (size_t i = nFirstInterestingAssignment; i < assignedMoves_r.size(); i++)
	{
		const STacticalAssignment& move = assignedMoves_r[i];
		if (move.eAssignmentType == A_PILLAGE && move.iSelfDamage < 0)
			bPillageHealing = true;
		if (move.eAssignmentType == A_FINISH)
		{
			//compare final to initial and see whether we came closer to the ideal distance
			const STacticalAssignment* initial = getInitialAssignment(move.iUnitID);
			const SUnitStats* unit = root->getAvailableUnitStats(move.iUnitID);

			// support units are not part of combat simulation
			if (!unit)
				continue;

			// Aircraft do not take a position
			if (unit->eMoveStrategy == MS_AIR)
				continue;

			CvUnit* pUnit = GET_PLAYER(ePlayer).getUnit(unit->iUnitID);
			const CvTacticalPlot* initialPlot = root->getTactPlot(initial->iFromPlotIndex);
			const CvTacticalPlot* finalPlot = getTactPlot(move.iFromPlotIndex);

			//only relevant in degenerate cases without enemies
			int iDistBefore = TacticalAIHelpers::GetPlotDistanceToTarget(initial->iFromPlotIndex, pUnit->getDomainType());
			int iDistAfter = TacticalAIHelpers::GetPlotDistanceToTarget(move.iFromPlotIndex, pUnit->getDomainType());
			// Only count if both are reachable - can't meaningfully compare if either is INT_MAX
			if (iDistBefore != INT_MAX && iDistAfter != INT_MAX)
			{
				iBefore += iDistBefore;
				iAfter += iDistAfter;
			}

			//which domain to use here? for simplicity assume firstline is melee and in-domain, everything else cross-domain
			CvTacticalPlot::eTactPlotDomain eRelevantDomain = unit->eMoveStrategy == MS_FIRSTLINE ? (finalPlot->getPlot()->isWater() ? CvTacticalPlot::TD_SEA : CvTacticalPlot::TD_LAND) : CvTacticalPlot::TD_BOTH;
			int iInitialDistance = initialPlot->getEnemyDistance(eRelevantDomain);
			int iFinalDistance = finalPlot->getEnemyDistance(eRelevantDomain);

			//occupying a citadel is always fine
			bool bIsStayingInFrontlineCitadel = (initialPlot->getPlotIndex() == finalPlot->getPlotIndex()) &&
				finalPlot->getEnemyDistance() < 3 && TacticalAIHelpers::IsPlayerCitadel(finalPlot->getPlot(), getPlayer()) && pUnit->getDomainType() == DOMAIN_LAND;

			switch (unit->eMoveStrategy)
			{
			case MS_NONE:
				UNREACHABLE(); // Units are always supposed to be assigned a strategy.
			case MS_FIRSTLINE:
				if (bIsStayingInFrontlineCitadel)
					iPositive++;
				else if (iInitialDistance != 1 && iFinalDistance == 1)
					iPositive++;
				else if (iInitialDistance == 1 && iFinalDistance != 1)
					iNegative++;
				break;
			case MS_SECONDLINE:
				if (bIsStayingInFrontlineCitadel)
					iPositive++;
				else if (iInitialDistance != 2 && iFinalDistance == 2)
					iPositive++;
				else if (iInitialDistance == 2 && iFinalDistance != 2)
					iNegative++;
				break;
			case MS_THIRDLINE:
				//thirdline is a bit different, ignore citadels
				if (iInitialDistance == 1 && iFinalDistance > 1)
					iPositive++;
				if (iInitialDistance > 1 && iFinalDistance == 1)
					iNegative++;
				break;
			case MS_SUPPORT:
			case MS_EMBARKED:
			case MS_AIR:
				//ignore for now
				break;
			}
		}
		else if (move.eAssignmentType == A_RANGEATTACK || (move.eAssignmentType == A_MELEEATTACK && !move.escape) || move.eAssignmentType == A_AIRSWEEP)
			//we already checked for kills!
			iAttacksNoMove++;
		else if (move.eAssignmentType == A_HEAL)
			iHealingUnits++;
		else if (move.eAssignmentType == A_USE_POWER)
			return true;

		//note that RESTARTS are ignored here ... just hope that we still find good moves after the restart
	}

	bool bMovingTowardsTarget = (bTargetDistanceRelevant && iAfter < iBefore);
	// A plan that raises the trade score (an interception or a guard) makes progress too
	bool bTradeGain = iTradeScore > root->iTradeScore;
	if (bTradeGain)
		iPositive++;
	if (haveEnemies())
	{
		//staying in place and bombarding is fine!
		//staying in place and healing is also progress TODO: should we check whether we are healing more than we are taking damage?
		//note that retreating a damaged unit counts as positive because it should be MS_THIRDLINE
		return (iNegative < iPositive) || (iNegative == iPositive && (bMovingTowardsTarget || iAttacksNoMove > 0 || iHealingUnits > 1 || (iHealingUnits == root->GetNumAvailableUnits()) || bPillageHealing));
	}
	else
	{
		//did we get closer to the target plot?
		return bMovingTowardsTarget || iHealingUnits > 0 || bTradeGain;
	}
}

//this influences how daring we'll be
void CvTacticalPosition::countEnemiesAndCheckVisibility()
{
	if (parentPosition != NULL)
		CUSTOMLOG("should not happen");

	const vector<SUnitStats>& availableUnits_r = availableUnits.read();
	PlotIndexContainer& enemyPlots_w = enemyPlots.write();
	vector<CvTacticalPlot>& tactPlots_w = tactPlots.write();

	//will add non-sim friendly units later
	// Aircraft do not count, they do not change how many ground and naval units face the enemy
	nOurOriginalUnits = 0;
	for (size_t i = 0; i < availableUnits_r.size(); i++)
		if (availableUnits_r[i].eMoveStrategy != MS_AIR)
			nOurOriginalUnits++;
	nOriginalEnemies = 0;
	enemyPlots_w.clear();

	for (size_t i = 0; i < tactPlots_w.size(); i++)
	{
		bool bEnemyBarbarianCamp = !GET_PLAYER(ePlayer).isBarbarian() ? tactPlots_w[i].getPlot()->getRevealedImprovementType(GET_PLAYER(ePlayer).getTeam()) == GD_INT_GET(BARBARIAN_CAMP_IMPROVEMENT) : false;
		if (tactPlots_w[i].isEnemy() || bEnemyBarbarianCamp)
		{
			// Cities and barbarian camps count as one enemy each
			if (tactPlots_w[i].isEnemyCity())
				nOriginalEnemies++;
			else if (bEnemyBarbarianCamp)
				nOriginalEnemies++;

			for (int iI = 0; iI < tactPlots_w[i].getPlot()->getNumUnits(); iI++)
			{
				CvUnit* pEnemyUnit = tactPlots_w[i].getPlot()->getUnitByIndex(iI);
				if (pEnemyUnit->IsCombatUnit())
					nOriginalEnemies++;
			}
			enemyPlots_w.push_back(tactPlots_w[i].getPlotIndex());
		}

		//also count our non-sim units which are close to the front
		if (tactPlots_w[i].isBlockedByNonSimUnit(CvTacticalPlot::TD_BOTH, true) && tactPlots_w[i].getEnemyDistance() < 3)
			nOurOriginalUnits++;

		//ignore range 1, we can always see those plots so they are boring
		//ignore range 4+, this is too far out and we don't have those plots cached
		const vector<CvPlot*>& vSeeToPlots2 = GC.getMap().GetPlotsAtRangeX(tactPlots_w[i].getPlot(), 2, true, true);
		const vector<CvPlot*>& vSeeToPlots3 = GC.getMap().GetPlotsAtRangeX(tactPlots_w[i].getPlot(), 3, true, true);
		int iVisiblityScore2 = 0;
		int iVisiblityScore3 = 0;

		//give a bonus to plots with high outward visibility, an enemy might come into range next turn!
		//however, we are only interested in the direction towards the enemy ... look at enemy distance as a proxy 
		for (size_t j = 0; j < vSeeToPlots2.size(); j++)
		{
			//null is used as a sentinel value
			if (vSeeToPlots2[j] == NULL)
				continue;

			const CvTacticalPlot* testPlot = getTactPlot(vSeeToPlots2[j]->GetPlotIndex());
			if (testPlot && testPlot->getEnemyDistance() <= 3)
				iVisiblityScore2++;
		}
		for (size_t j = 0; j < vSeeToPlots3.size(); j++)
		{
			//null is used as a sentinel value
			if (vSeeToPlots3[j] == NULL)
				continue;

			const CvTacticalPlot* testPlot = getTactPlot(vSeeToPlots3[j]->GetPlotIndex());
			if (testPlot && testPlot->getEnemyDistance() <= 3)
				iVisiblityScore3++;
		}

		tactPlots_w[i].setNumVisiblePlotsRange2(iVisiblityScore2);
		tactPlots_w[i].setNumVisiblePlotsRange3(iVisiblityScore3);
	}

	//need this to be sorted for binary search
	std::stable_sort(enemyPlots_w.begin(), enemyPlots_w.end());
}

void CvTacticalPosition::refreshVolatilePlotProperties(bool bInitial)
{
	gLandEnemies.clear();
	gSeaEnemies.clear();
	gCitadels.clear();
	gCities.clear();

	const vector<SUnitStats>& availableUnits_r = availableUnits.read();
	vector<CvTacticalPlot>& tactPlots_w = tactPlots.write();

	for (vector<CvTacticalPlot>::iterator it = tactPlots_w.begin(); it != tactPlots_w.end(); ++it)
	{
		//need to check whether this is a city or actual units
		if (it->isEnemyCity())
			gCities.push_back(it->getPlotIndex());
		//ignore garrisons for enemy distance consideration
		else if (it->isEnemyCombatUnit())
		{
			if (it->getEnemyDistance(CvTacticalPlot::TD_LAND) == 0)
				gLandEnemies.push_back(it->getPlotIndex());
			if (it->getEnemyDistance(CvTacticalPlot::TD_SEA) == 0)
				gSeaEnemies.push_back(it->getPlotIndex());
		}

		it->resetVolatileProperties();

		//include plots with enemies if they are just outside of the simulation range
		//we won't attack them but we won't ignore them either
		it->checkEdgePlotsForSurprises(*this,gLandEnemies,gSeaEnemies);

		int iImprovementDamage = TacticalAIHelpers::GetOtherPlayerImprovementDamage(it->getPlot(), getPlayer(), true);
		if (iImprovementDamage > 0 && !plotHasAssignmentOfType(it->getPlotIndex(), A_PILLAGE))
			gCitadels.push_back(make_pair(it->getPlotIndex(), iImprovementDamage));
	}

	// Some teams have bonus sight range in certain circumstances
	TeamTypes eTeam = !availableUnits_r.empty() ? availableUnits_r[0].pUnit->getTeam() : NO_TEAM;

	//distance transform
	for (vector<CvTacticalPlot>::iterator it = tactPlots_w.begin(); it != tactPlots_w.end(); ++it)
	{
		const CvPlot* pSourcePlot = it->getPlot();
		//pt1
		for (size_t i = 0; i < gLandEnemies.size(); i++)
		{
			const CvPlot* pTargetPlot = GC.getMap().plotByIndexUnchecked(gLandEnemies[i]);
			int iDistance = plotDistance(*pSourcePlot, *pTargetPlot);
			if (iDistance < it->getEnemyDistance(CvTacticalPlot::TD_BOTH))
				it->setEnemyDistance(CvTacticalPlot::TD_BOTH, iDistance);
			if (iDistance < it->getEnemyDistance(CvTacticalPlot::TD_LAND))
				it->setEnemyDistance(CvTacticalPlot::TD_LAND, iDistance);
			if (iDistance == 1)
			{
				it->setNumAdjacentEnemies(CvTacticalPlot::TD_BOTH, it->getNumAdjacentEnemies(CvTacticalPlot::TD_BOTH) + 1);
				it->setNumAdjacentEnemies(CvTacticalPlot::TD_LAND, it->getNumAdjacentEnemies(CvTacticalPlot::TD_LAND) + 1);
			}
			//line of sight does not depend on the domain, so check it at most once per plot pair
			bool bCloserBoth = iDistance < it->getRangedAttackEnemyDistance(CvTacticalPlot::TD_BOTH);
			bool bCloserLand = iDistance < it->getRangedAttackEnemyDistance(CvTacticalPlot::TD_LAND);
			if ((bCloserBoth || bCloserLand) && pSourcePlot->canSeePlot(pTargetPlot, eTeam, iDistance, NO_DIRECTION))
			{
				if (bCloserBoth)
					it->setRangedAttackEnemyDistance(CvTacticalPlot::TD_BOTH, iDistance);
				if (bCloserLand)
					it->setRangedAttackEnemyDistance(CvTacticalPlot::TD_LAND, iDistance);
			}
		}

		//pt2
		for (size_t i = 0; i < gSeaEnemies.size(); i++)
		{
			const CvPlot* pTargetPlot = GC.getMap().plotByIndexUnchecked(gSeaEnemies[i]);
			int iDistance = plotDistance(*pSourcePlot, *pTargetPlot);
			if (iDistance < it->getEnemyDistance(CvTacticalPlot::TD_BOTH))
				it->setEnemyDistance(CvTacticalPlot::TD_BOTH, iDistance);
			if (iDistance < it->getEnemyDistance(CvTacticalPlot::TD_SEA))
				it->setEnemyDistance(CvTacticalPlot::TD_SEA, iDistance);
			if (iDistance == 1)
			{
				it->setNumAdjacentEnemies(CvTacticalPlot::TD_BOTH, it->getNumAdjacentEnemies(CvTacticalPlot::TD_BOTH) + 1);
				it->setNumAdjacentEnemies(CvTacticalPlot::TD_SEA, it->getNumAdjacentEnemies(CvTacticalPlot::TD_SEA) + 1);
			}
			//line of sight does not depend on the domain, so check it at most once per plot pair
			bool bCloserBoth = iDistance < it->getRangedAttackEnemyDistance(CvTacticalPlot::TD_BOTH);
			bool bCloserSea = iDistance < it->getRangedAttackEnemyDistance(CvTacticalPlot::TD_SEA);
			if ((bCloserBoth || bCloserSea) && pSourcePlot->canSeePlot(pTargetPlot, eTeam, iDistance, NO_DIRECTION))
			{
				if (bCloserBoth)
					it->setRangedAttackEnemyDistance(CvTacticalPlot::TD_BOTH, iDistance);
				if (bCloserSea)
					it->setRangedAttackEnemyDistance(CvTacticalPlot::TD_SEA, iDistance);
			}
		}

		//pt3
		for (size_t i = 0; i < gCities.size(); i++)
		{
			const CvPlot* pTargetPlot = GC.getMap().plotByIndexUnchecked(gCities[i]);
			int iDistance = plotDistance(*pSourcePlot, *pTargetPlot);
			if (iDistance < it->getEnemyDistance(CvTacticalPlot::TD_BOTH))
				it->setEnemyDistance(CvTacticalPlot::TD_BOTH, iDistance);
			if (iDistance < it->getEnemyDistance(CvTacticalPlot::TD_LAND))
				it->setEnemyDistance(CvTacticalPlot::TD_LAND, iDistance);
			if (iDistance < it->getEnemyDistance(CvTacticalPlot::TD_SEA))
				it->setEnemyDistance(CvTacticalPlot::TD_SEA, iDistance);
			if (iDistance == 1)
			{
				it->setNumAdjacentEnemies(CvTacticalPlot::TD_BOTH, it->getNumAdjacentEnemies(CvTacticalPlot::TD_BOTH) + 1);
				it->setNumAdjacentEnemies(CvTacticalPlot::TD_LAND, it->getNumAdjacentEnemies(CvTacticalPlot::TD_LAND) + 1);
				it->setNumAdjacentEnemies(CvTacticalPlot::TD_SEA, it->getNumAdjacentEnemies(CvTacticalPlot::TD_SEA) + 1);
			}
			//line of sight does not depend on the domain, so check it at most once per plot pair
			bool bCloserBoth = iDistance < it->getRangedAttackEnemyDistance(CvTacticalPlot::TD_BOTH);
			bool bCloserLand = iDistance < it->getRangedAttackEnemyDistance(CvTacticalPlot::TD_LAND);
			bool bCloserSea = iDistance < it->getRangedAttackEnemyDistance(CvTacticalPlot::TD_SEA);
			if ((bCloserBoth || bCloserLand || bCloserSea) && pSourcePlot->canSeePlot(pTargetPlot, eTeam, iDistance, NO_DIRECTION))
			{
				if (bCloserBoth)
					it->setRangedAttackEnemyDistance(CvTacticalPlot::TD_BOTH, iDistance);
				if (bCloserLand)
					it->setRangedAttackEnemyDistance(CvTacticalPlot::TD_LAND, iDistance);
				if (bCloserSea)
					it->setRangedAttackEnemyDistance(CvTacticalPlot::TD_SEA, iDistance);
			}
		}
	}

	//citadels
	for (size_t i=0; i<gCitadels.size(); i++)
	{
		//iterate neighbors
		CvPlot** aNeighbors = GC.getMap().getNeighborsUnchecked(GC.getMap().plotByIndexUnchecked(gCitadels[i].first));
		for (int iDir = 0; iDir < NUM_DIRECTION_TYPES; iDir++)
		{
			CvPlot* pNeighbor = aNeighbors[iDir];
			if (!pNeighbor)
				continue;

			CvTacticalPlot* tactPlot = getTactPlotMutable(pNeighbor->GetPlotIndex());
			if (tactPlot)
				tactPlot->SetAdjacentImprovementDamage(max(tactPlot->GetAdjacentImprovementDamage(), gCitadels[i].second));
		}
	}

	//deferred update of adjacent unit count for non-sim units
	if (bInitial)
	{
		for (vector<CvTacticalPlot>::iterator it = tactPlots_w.begin(); it != tactPlots_w.end(); ++it)
		{
			//even if we're not sure whether the unit is going to stay, we can get temporary benefits
			if (it->isBlockedByNonSimUnit(CvTacticalPlot::TD_LAND))
				it->changeNeighboringUnitCount(*this, MS_FIRSTLINE, CvTacticalPlot::TD_LAND, +1);
			//don't count cities twice
			if (it->isBlockedByNonSimUnit(CvTacticalPlot::TD_SEA) && !it->getPlot()->isCity())
				it->changeNeighboringUnitCount(*this, MS_FIRSTLINE, CvTacticalPlot::TD_SEA, +1);

			// Committed counts come from real units, including ships in cities.
			for (int iDomain = CvTacticalPlot::TD_LAND; iDomain <= CvTacticalPlot::TD_SEA; ++iDomain)
			{
				const CvTacticalPlot::eTactPlotDomain eDomain = static_cast<CvTacticalPlot::eTactPlotDomain>(iDomain);
				const int iDefenders = it->getCombatUnitsEndTurn(eDomain);
				if (iDefenders > 0)
					it->changeAdjacentEndTurnCount(*this, eDomain, iDefenders);
			}
		}
	}
}

//need a default constructor for stl containers ...
CvTacticalPosition::CvTacticalPosition()
{
	initFromScratch(NO_PLAYER, AL_LOW, NULL, false, false, false);
}

void CvTacticalPosition::initFromScratch(PlayerTypes player, eAggressionLevel eAggLvl, CvPlot* pTarget, bool bTargetDistanceRelevant_, bool bReturnToStartPositions_, int iSaveMovement_,
	const STacticalFlavors& flavors, SearchIntent eSearchIntent_)
{
	// Use the stock score weights when flavors are off.
	// Vox Deorum: also for a RISK that an older recording left unset.
	const bool bUseFlavors = MOD_VOX_TACTICAL_FLAVORS;
	for (int i = 0; i < STacticalFlavors::NUM_SLOTS; i++)
	{
		if (!bUseFlavors || flavors.iFlavor[i] == 50 || (i == STacticalFlavors::RISK && !flavors.bRiskSet))
			aFlavorWeight[i] = 1000;
		else
		{
			double dWeight = 1000.0 * pow(2.0, flavors.fStrength[i] * (flavors.iFlavor[i] - 50) / 50.0);
			aFlavorWeight[i] = (unsigned short)range((int)(dWeight + 0.5), 1, 65535);
		}
	}

	// Below 50 the in-city bonus fades linearly to nothing at HOLD_CITY 0, rather than halving
	int iHoldCity = bUseFlavors ? flavors.iFlavor[STacticalFlavors::HOLD_CITY] : 50;
	nHoldCityWeight = iHoldCity < 50 ? (unsigned short)(20 * max(iHoldCity, 0)) : aFlavorWeight[STacticalFlavors::HOLD_CITY];

	// Hits on enemy land units on our land read ATTRITION as max(ATTRITION, 50 + (HOLD_GROUND - 50) / 2),
	// with ATTRITION's strength, so the two never stack
	double dGroundAttrition = 50.0 + (flavors.iFlavor[STacticalFlavors::HOLD_GROUND] - 50) / 2.0;
	if (!bUseFlavors || dGroundAttrition <= flavors.iFlavor[STacticalFlavors::ATTRITION])
		nGroundAttritionWeight = aFlavorWeight[STacticalFlavors::ATTRITION];
	else
	{
		double dWeight = 1000.0 * pow(2.0, flavors.fStrength[STacticalFlavors::ATTRITION] * (dGroundAttrition - 50.0) / 50.0);
		nGroundAttritionWeight = (unsigned short)range((int)(dWeight + 0.5), 1, 65535);
	}

	ePlayer = player;
	pTargetPlot = pTarget;
	bTargetDistanceRelevant = bTargetDistanceRelevant_;
	// Every child inherits the search intent
	eSearchIntent = eSearchIntent_;
	iWithdrawPlacementGain = 0;
	bReturnToStartPositions = bReturnToStartPositions_;
	bHasGeneral = false;
	bHasAdmiral = false;
	bHasSiegetower = false;
	supportSlots = SSupportSlots();
	nSaveMovement = iSaveMovement_;
	eAggression = eAggLvl;
	nOurOriginalUnits = 0;
	nOriginalEnemies = 0;
	nKilledEnemies = 0;
	nLastCasualtyRow = 0;
	bHasEscape = false;
	bPredictEscapes = false; //the caller of the search turns predicted retreats on
	plannedEnemies.clear();
	nFirstInterestingAssignment = 0;
	iBonusScore = 0;
	iDamageDelta = 0;
	iTotalScore = 0;
	iFinalPlotAdjustment = 0;
	iScoreOverParent = 0; 
	parentPosition = NULL;
	iGeneration = 0;
	iID = 1; //zero doesn't work here
	movePlotUpdateFlagA = 0;
	movePlotUpdateFlagB = 0;

	childPositions.clear();
	tactPlotLookup.clear();
	pRootTactPlotSlots = NULL;
	tactPlots.clear();
	placedUnits.clear();
	availableUnits.clear();
	notQuiteFinishedUnits.clear();
	finishedUnits.clear();
	assignedMoves.clear();
	enemyPlots.clear();
	freedPlots.clear();
	unitDamageDealt.clear();
	uncertainDamage.clear();
	uncertainKillChance.clear();
	interceptorStates.clear();
	plotScores.clear();
	iRankBonusOverParent = 0;
	iTradeGain = 0;
	iTradeScore = 0;
}

void CvTacticalPosition::initFromParent(const CvTacticalPosition& parent)
{
	ePlayer = parent.ePlayer;
	pTargetPlot = parent.pTargetPlot;
	bTargetDistanceRelevant = parent.bTargetDistanceRelevant;
	// Children keep the root's search intent
	eSearchIntent = parent.eSearchIntent;
	iWithdrawPlacementGain = parent.iWithdrawPlacementGain;
	bReturnToStartPositions = parent.bReturnToStartPositions;
	bHasGeneral = parent.bHasGeneral;
	bHasAdmiral = parent.bHasAdmiral;
	bHasSiegetower = parent.bHasSiegetower;
	supportSlots = parent.supportSlots;
	nSaveMovement = parent.nSaveMovement;
	// Children score with the root's flavor weights
	for (int i = 0; i < STacticalFlavors::NUM_SLOTS; i++)
		aFlavorWeight[i] = parent.aFlavorWeight[i];
	nHoldCityWeight = parent.nHoldCityWeight;
	nGroundAttritionWeight = parent.nGroundAttritionWeight;
	eAggression = parent.eAggression;
	nOurOriginalUnits = parent.nOurOriginalUnits;
	nOriginalEnemies = parent.nOriginalEnemies;
	nKilledEnemies = parent.nKilledEnemies;
	nLastCasualtyRow = parent.nLastCasualtyRow;
	bHasEscape = parent.bHasEscape;
	bPredictEscapes = parent.bPredictEscapes;
	plannedEnemies = parent.plannedEnemies;
	nFirstInterestingAssignment = parent.nFirstInterestingAssignment;
	iBonusScore = parent.iBonusScore;
	iDamageDelta = parent.iDamageDelta;
	iTotalScore = parent.iTotalScore;
	iFinalPlotAdjustment = parent.iFinalPlotAdjustment;
	iScoreOverParent = 0;
	iRankBonusOverParent = 0;
	iTradeGain = parent.iTradeGain;
	iTradeScore = parent.iTradeScore;
	parentPosition = &parent;
	movePlotUpdateFlagA = parent.movePlotUpdateFlagA;
	movePlotUpdateFlagB = parent.movePlotUpdateFlagB;
	iGeneration = parent.iGeneration + 1;

	//clever scheme to encode the tree structure into IDs
	//works only if the tree is not too wide or too deep
	if (parent.getID() < ULLONG_MAX / 10 - 10)
		iID = parent.getID() * 10 + parent.childPositions.size();
	else
		iID = ULLONG_MAX;

	//childPositions stays empty!
	childPositions.clear();

	//copied from parent, modified when addAssignment is called
	tactPlotLookup.inheritFrom(parent.tactPlotLookup.read());
	pRootTactPlotSlots = parent.pRootTactPlotSlots;
	tactPlots.inheritFrom(parent.tactPlots.read());
	placedUnits.inheritFrom(parent.placedUnits.read());
	assignedMoves.inheritFrom(parent.assignedMoves.read());
	availableUnits.inheritFrom(parent.availableUnits.read());
	notQuiteFinishedUnits.inheritFrom(parent.notQuiteFinishedUnits.read());
	finishedUnits.inheritFrom(parent.finishedUnits.read());
	freedPlots.inheritFrom(parent.freedPlots.read());
	enemyPlots.inheritFrom(parent.enemyPlots.read());
	unitDamageDealt.inheritFrom(parent.unitDamageDealt.read());
	uncertainDamage.inheritFrom(parent.uncertainDamage.read());
	uncertainKillChance.inheritFrom(parent.uncertainKillChance.read());
	interceptorStates.inheritFrom(parent.interceptorStates.read());
	plotScores.inheritFrom(parent.plotScores.read());
}

// Scales a score term by one flavor slot's weight, rounding half away from zero.
// Inverse divides by the weight instead. A neutral weight returns the term unchanged.
int CvTacticalPosition::scaleByFlavor(STacticalFlavors::eSlot eSlot, int iValue, bool bInverse) const
{
	return scaleByWeight(aFlavorWeight[eSlot], iValue, bInverse);
}

// Scales a score term by a weight in thousandths, rounding half away from zero.
// Inverse divides by the weight instead. A neutral weight returns the term unchanged.
int CvTacticalPosition::scaleByWeight(int iWeight, int iValue, bool bInverse)
{
	if (iWeight == 1000)
		return iValue;

	int iNumerator = iValue * (bInverse ? 1000 : iWeight);
	int iDenominator = bInverse ? iWeight : 1000;
	return (iNumerator >= 0 ? iNumerator + iDenominator / 2 : iNumerator - iDenominator / 2) / iDenominator;
}

// Scales an attack term by one flavor slot's weight, limiting the change to
// TACTICAL_FLAVOR_ATTACK_SHIFT_LIMIT so large hits at high weights keep their order without saturating.
int CvTacticalPosition::scaleAttackByFlavor(STacticalFlavors::eSlot eSlot, int iValue) const
{
	return scaleAttackByWeight(aFlavorWeight[eSlot], iValue);
}

// Scales an attack term by a weight in thousandths, limiting the change to
// TACTICAL_FLAVOR_ATTACK_SHIFT_LIMIT.
int CvTacticalPosition::scaleAttackByWeight(int iWeight, int iValue)
{
	if (iWeight == 1000)
		return iValue;
	return iValue + range(scaleByWeight(iWeight, iValue) - iValue, -TACTICAL_FLAVOR_ATTACK_SHIFT_LIMIT, TACTICAL_FLAVOR_ATTACK_SHIFT_LIMIT);
}

// The extra score a flavor adds to a base value, (weight - 1) x value, rounding half away from
// zero. It is negative below 50 and zero at a neutral weight.
int CvTacticalPosition::getFlavorBonus(STacticalFlavors::eSlot eSlot, int iValue) const
{
	int iNumerator = iValue * (aFlavorWeight[eSlot] - 1000);
	return (iNumerator >= 0 ? iNumerator + 500 : iNumerator - 500) / 1000;
}

bool CvTacticalPosition::haveEnemies() const
{
	return nOriginalEnemies > 0;
}

bool CvTacticalPosition::removeChild(CvTacticalPosition* pChild)
{
	//just unlink the child - do not delete it, the memory is allocated statically
	vector<CvTacticalPosition*>::iterator it = find(childPositions.begin(), childPositions.end(), pChild);
	if (it!=childPositions.end())
		childPositions.erase(it);

	return false;
}

size_t CvTacticalPosition::addChild(CvTacticalPosition* pChild)
{
	if (pChild)
	{
		childPositions.push_back(pChild); //this order is better for generating an ID for the child
		pChild->initFromParent(*this);
	}
	return childPositions.size();
}

void CvTacticalPosition::getPlotsWithChangedVisibility(const STacticalAssignment& assignment, vector<int>& madeVisible) const
{
	madeVisible.clear();

	CvUnit* pUnit = GET_PLAYER(ePlayer).getUnit(assignment.iUnitID);
	CvPlot* pNewPlot = GC.getMap().plotByIndexUnchecked(assignment.iToPlotIndex);

	// A sweep that meets no interceptor shows its target and the neighbors, whatever the line of sight. Plots an earlier
	// command has shown are part of the plan already.
	if (assignment.eAssignmentType == A_AIRSWEEP)
	{
		for (int i = 0; i < RING1_PLOTS; ++i)
		{
			const CvPlot* pSweptPlot = iterateRingPlots(pNewPlot, i);
			if (pSweptPlot && pSweptPlot->getVisibilityCount(pUnit->getTeam()) == 0 && !getTactPlot(pSweptPlot->GetPlotIndex()))
				madeVisible.push_back(pSweptPlot->GetPlotIndex());
		}
		return;
	}

	// The move can change whether the unit is embarked, which changes its sight range.
	const bool bDestinationEmbarked = pNewPlot == pUnit->plot()
		? pUnit->isEmbarked()
		: pNewPlot->needsEmbarkation(pUnit) && (pUnit->isEmbarked() || pUnit->CanEverEmbark());
	const int iSightRange = pUnit->visibilityRange(bDestinationEmbarked);

	// Each ring r adds 6r plots. Index zero is the destination itself.
	const int iSurroundingPlots = 3 * iSightRange * (iSightRange + 1);
	for (int i = 1; i <= iSurroundingPlots; ++i)
	{
		CvPlot* pTestPlot = iterateRingPlots(pNewPlot,i); //iterate around the new plot, not the old plot
		if (!pTestPlot)
			continue;

		//todo: check for distance to target? TACTICAL_COMBAT_MAX_TARGET_DISTANCE

		if (pTestPlot->getVisibilityCount(pUnit->getTeam())==0)
		{
			if (pNewPlot->canSeePlot(pTestPlot, pUnit->getTeam(), iSightRange, pUnit->getFacingDirection(true)))
				madeVisible.push_back(pTestPlot->GetPlotIndex());
		}
	}
}

//gSafePlotCount is only ever tested for > 0 or == 0, so once a unit has a safe plot, counting more of them changes nothing.
//Returns true if the root prunes may stop testing plots for this unit once its count is positive (the caller checks that).
//The tests themselves (GetPlotDanger, canEndTurnAtPlot) only read game state, with two exceptions that keep the full
//count: canMoveInto calls a Lua hook with MOD_EVENTS_CAN_MOVE_INTO, and getUnitByIndex reports stale unit entries in
//network games. The count is an unsigned short: while the plots offered to it stay below 65536 it cannot wrap to zero,
//so the shortcut is only taken below that bound.
static bool CanStopCountingSafePlots(int iUnitID, size_t nPlotsOffered)
{
	if (MOD_EVENTS_CAN_MOVE_INTO || GC.getGame().isNetworkMultiPlayer())
		return false;

	int& iBound = gSafePlotTestBound[iUnitID];
	if (iBound < 65536)
		iBound += (int)nPlotsOffered;
	return iBound < 65536;
}

void CvTacticalPosition::updateMoveAndAttackPlotsForUnit(SUnitStats unit)
{
	// Aircraft reach only their base plot, and their targets come from the position's enemy plots (GetAirTargetPlots),
	// so there is no movement or range table to build for them
	if (unit.eMoveStrategy == MS_AIR)
		return;

	CvUnit* pUnit = GET_PLAYER(ePlayer).getUnit(unit.iUnitID);
	CvPlot* pStartPlot = GC.getMap().plotByIndexUnchecked(unit.iPlotIndex);
	const PlotIndexContainer& freedPlots_r = freedPlots.read();

	TCachedMovePlots::const_iterator itP = gReachablePlotsLookup.find(SPathFinderStartPos(unit, freedPlots_r, plannedEnemies, SPathFinderStartPos::LookupOnly()));
	if (itP != gReachablePlotsLookup.end())
	{
		gMovePlotsCacheHit++;
	}
	else
	{
		gMovePlotsCacheMiss++;

		//note: we allow (intermediate) embarkation here but filter out the non-native plots later (useful for denmark and lategame)
		int iMoveFlags = CvUnit::MOVEFLAG_IGNORE_STACKING_SELF | CvUnit::MOVEFLAG_IGNORE_DANGER |
			STacticalStopScope::MoveFlags(*pUnit);
		ReachablePlots reachablePlots = TacticalAIHelpers::GetAllPlotsInReachThisTurn(pUnit, pStartPlot, iMoveFlags, 0, unit.iMovesLeft, freedPlots_r, false /*bCreateIndex*/, &plannedEnemies);

		//need to know this if we're doing defensive positioning
		bool bTargetIsEnemy = pTargetPlot->isEnemyUnit(ePlayer, true, true) || pTargetPlot->isEnemyCity(*pUnit);
		CvPlayer& kPlayer = GET_PLAYER(ePlayer);

		//try to save some memory here
		ReachablePlots reachablePlotsPruned;
		bool bCountSafePlots = !parentPosition;
		// Vox Deorum: the policy walk leaves the safe plot count empty, so later checks cannot reject a risky legal attack
		if (gVoxPolicyExpansion != 0)
			bCountSafePlots = false;
		bool bCanStopCounting = bCountSafePlots && CanStopCountingSafePlots(unit.iUnitID, reachablePlots.size());
		bool bHaveSafePlot = false;
		if (bCanStopCounting)
		{
			TUnitFlagLookup::const_iterator itSafe = gSafePlotCount.find(unit.iUnitID);
			bHaveSafePlot = (itSafe != gSafePlotCount.end() && itSafe->second > 0);
		}
		for (ReachablePlots::const_iterator it = reachablePlots.begin(); it != reachablePlots.end(); ++it)
		{
			CvPlot* pPlot = GC.getMap().plotByIndexUnchecked(it->iPlotIndex);

			//this is a performance fix / logic simplification
			//all open positions share just one instance of gSafePlotCount
			//we only update the count once at the start of the sim
			//if there is no safe plot then, there will never be one!
			if (bCountSafePlots && !bHaveSafePlot)
			{
				bool bIsSafe = GET_PLAYER(ePlayer).GetPlotDanger(*pPlot, pUnit, GetUnitDamageDealt(), 0) < pUnit->GetCurrHitPoints();
				if (bIsSafe && pUnit->canEndTurnAtPlot(pPlot))
				{
					gSafePlotCount[unit.iUnitID]++;
					bHaveSafePlot = bCanStopCounting;
				}
			}

			//note that if the unit is far away, it won't have any good plots and will be considered blocked
			//+2 is due to the "maneuver space" around each enemy
			if (TacticalAIHelpers::GetPlotDistanceToTarget(it->iPlotIndex, pUnit->getDomainType()) > TACTICAL_COMBAT_MAX_TARGET_DISTANCE+2)
				continue;

			if (unit.eMoveStrategy == MS_EMBARKED)
			{
				//only allow disembarking if it takes us closer to the target
				if (!(STacticalStopScope::UsesEmbarked() && pUnit->isEmbarked()) &&
					TacticalAIHelpers::GetPlotDistanceToTarget(it->iPlotIndex, pUnit->getDomainType()) >= TacticalAIHelpers::GetPlotDistanceToTarget(pUnit->plot()->GetPlotIndex(), pUnit->getDomainType()))
					continue;
			}
			else
			{
				if (haveEnemies())
				{
					//ignore all plots where we cannot fight. allow ships to capture/garrison cities though!
					if (!pUnit->isNativeDomain(pPlot) && !pPlot->isCoastalCityOrPassableImprovement(pUnit->getOwner(),false,false))
						continue;
				}
				else
				{
					//we don't want to fight so embarkation is ok if we're careful
					if (!pUnit->isNativeDomain(pPlot))
					{
						//for embarked units, every attacker is bad news
						if (bTargetIsEnemy || !kPlayer.GetPossibleAttackers(*pPlot, NO_TEAM).empty())
							continue;

						CvTacticalDominanceZone* pZone = GET_PLAYER(ePlayer).GetTacticalAI()->GetTacticalAnalysisMap()->GetZoneByPlot(pPlot);
						if (pZone && pZone->GetOverallDominanceFlag() != TACTICAL_DOMINANCE_FRIENDLY)
							continue;
					}
				}
			}

			// Another unit may reveal this plot after we cache the path. Check the
			// tactical plot and its occupants when considering the move instead.
			reachablePlotsPruned.insertNoIndex(*it);
		}

		// Cached moves are iterated in pathfinder order. Only the outer cache needs a lookup.
		gReachablePlotsLookup[SPathFinderStartPos(unit, freedPlots_r, plannedEnemies)].swap(reachablePlotsPruned);
	}

	//only ranged units ever read the range attack cache
	if (pUnit->IsCanAttackRanged())
	{
		//simply ignore visibility here, later there's a check if there is a valid tactical plot for the targets
		TCachedRangeAttackPlots::const_iterator itA = gRangeAttackPlotsLookup.find(make_pair(unit.iUnitID, unit.iPlotIndex));
		if (itA != gRangeAttackPlotsLookup.end())
			gAttackPlotsCacheHit++;
		else
		{
			gAttackPlotsCacheMiss++;
			vector<int> rangeAttackPlots = TacticalAIHelpers::GetPlotsUnderRangedAttackFrom(pUnit, pStartPlot, true, true);
			gRangeAttackPlotsLookup[make_pair(unit.iUnitID, unit.iPlotIndex)] = rangeAttackPlots;
		}
	}
}


pair<int,int> CvTacticalPosition::doVisibilityUpdate(const STacticalAssignment& newAssignment)
{
	int nNewEnemies = 0;

	//may need to add some new tactical plots - ideally we should reconsider all queued assignments afterwards
	//the next round of assignments will take into account the new plots in any case
	getPlotsWithChangedVisibility(newAssignment, gNewlyVisiblePlots);
	for (size_t i=0; i<gNewlyVisiblePlots.size(); i++)
	{
		//since it was invisible before, we know there are no friendly units around
		CvPlot* pPlot = GC.getMap().plotByIndexUnchecked(gNewlyVisiblePlots[i]);
		if (pPlot) //also create plots for neutral units - otherwise edgeOfTheKnownWorld is not correct
		{
			//can pass empty set of units - the plot was invisible before so we know there is none of our units there
			if (addTacticalPlot(pPlot, vector<const CvUnit*>()))
			{
				//we revealed a new enemy ... need to execute moves up to here, do a danger plot update and reconsider
				// a sweep can also find an enemy city without a garrison, whose aircraft are new targets
				if (pPlot->isEnemyUnit(ePlayer, true, false) || (newAssignment.eAssignmentType == A_AIRSWEEP &&
					pPlot->isCity() && GET_PLAYER(ePlayer).IsAtWarWith(pPlot->getOwner())))
					nNewEnemies++;

#if defined(MOD_CORE_DEBUGGING)
				if (MOD_CORE_DEBUGGING)
				{
					//make sure that the adjacent unit count is correct
					//normally it should because adjacent plots are visible from the beginning but ...
					CvPlot** aNeighbors = GC.getMap().getNeighborsUnchecked(GC.getMap().plotByIndexUnchecked(pPlot->GetPlotIndex()));
					for (int i = 0; i < NUM_DIRECTION_TYPES; i++)
					{
						CvPlot* pNeighbor = aNeighbors[i];
						if (!pNeighbor)
							continue;

						const CvTacticalPlot* neighborPlot = getTactPlot(pNeighbor->GetPlotIndex());
						if (neighborPlot)
							ASSERT(!neighborPlot->hasFriendlyCombatUnit());
					}
				}
#endif
			}
		}
	}

	if (nNewEnemies>0)
		refreshVolatilePlotProperties();

	return make_pair( (int)gNewlyVisiblePlots.size(), nNewEnemies);
}

// Take the enemies this row's splash, area damage or support fire killed off the board, around its target
// and, with bIncludeTarget, on it. They no longer block a move or serve as targets, and each counts once. The direct
// target of a kill row is the caller's, and so is freeing the target tile of an escape row. Reads the live plots and the
// moved defenders, as an advance has cleared the target already. Returns whether there were any; call
// refreshVolatilePlotProperties then.
bool CvTacticalPosition::removeCasualties(const STacticalAssignment& row, bool bIncludeTarget)
{
	// An uncertain strike cannot kill
	if (row.bUncertain || !(row.unitDamage.begin() != row.unitDamage.end()))
		return false;

	const CvPlot* center = GC.getMap().plotByIndexUnchecked(row.iToPlotIndex);
	const TeamTypes eOurTeam = GET_PLAYER(ePlayer).getTeam();
	bool bAny = false;
	vector<const CvUnit*> units;
	for (int i = 0; i < NUM_DIRECTION_TYPES + (bIncludeTarget ? 1 : 0); ++i)
	{
		const CvPlot* pPlot = i < NUM_DIRECTION_TYPES ? plotDirection(center->getX(), center->getY(), (DirectionTypes)i) : center;
		if (!pPlot || !getTactPlot(pPlot->GetPlotIndex()))
			continue;
		const int plotIndex = pPlot->GetPlotIndex();

		units.clear();
		for (int j = 0; j < pPlot->getNumUnits(); ++j)
		{
			const CvUnit* unit = pPlot->getUnitByIndex(j);
			if (unit && !hasMovedDefender(unit))
				units.push_back(unit);
		}
		for (size_t j = 0; j < plannedEnemies.size(); ++j)
			if (plannedEnemies[j].iPlotIndex == plotIndex)
				units.push_back(plannedEnemies[j].pUnit);

		bool bCleared = false;
		for (size_t j = 0; j < units.size(); ++j)
		{
			const CvUnit* unit = units[j];
			if (!unit->IsCombatUnit() || !unit->isEnemy(eOurTeam))
				continue;
			// Killed by this row, not by an earlier one
			const int iHit = row.unitDamage.GetValue(unit->GetID());
			const int iLeft = unit->GetCurrHitPoints() - GetUnitDamage(unit->GetID());
			if (iHit <= 0 || iLeft > 0 || iLeft + iHit <= 0)
				continue;
			// Vox Deorum: a kill row has already taken its direct target off the tile and counted it
			if (pPlot == center && !row.escape && getTactPlot(plotIndex)->getEnemyUnit() != unit && getTactPlot(plotIndex)->getStackedEnemyUnit() != unit)
				continue;
			if (MOD_VOX_TACTICAL_AIR_SEARCH && unit->getDomainType() == DOMAIN_SEA)
				markAircraftBasesLost(NULL, unit);
			getTactPlotMutable(plotIndex)->removeEnemyUnit(unit);
			++nKilledEnemies;
			bCleared = true;
		}
		bAny |= bCleared;
		// The target of an escape row is the caller's to free
		if (bCleared && (pPlot != center || !row.escape) && !getTactPlot(plotIndex)->isEnemyCity() && !getTactPlot(plotIndex)->getEnemyUnit())
		{
			freedPlots.write().push_back(plotIndex);
			PlotIndexContainer& enemies = enemyPlots.write();
			enemies.erase(std::remove(enemies.begin(), enemies.end(), plotIndex), enemies.end());
		}
	}

	if (bAny)
		nLastCasualtyRow = (unsigned char)assignedMoves.read().size();
	return bAny;
}

// Takes the defender of an escape row off its plot and, with a predicted plot, puts it there.
// The attacker's own movement is the caller's.
void CvTacticalPosition::applyEscape(const STacticalAssignment& row, bool bAttackerAdvanced)
{
	const int target = row.iToPlotIndex;
	// Drop the casualties before anything clears the plot. Splash can also open the retreat route.
	removeCasualties(row, true);

	// An advance has removed the defender already
	if (!bAttackerAdvanced)
	{
		CvTacticalPlot* plot = getTactPlotMutable(target);
		if (MOD_CORE_CIVILIANS_RETREAT_WITH_MILITARY)
		{
			plot->removeEscorts();
			plot->removeEnemyUnitIfPresent();
		}
		else
		{
			CvUnit* pDefender = GET_PLAYER(row.escapeOwner).getUnit(row.escapeID);
			if (pDefender)
				plot->removeEnemyUnit(pDefender);
		}
	}

	if (!getTactPlot(target)->getEnemyUnit())
	{
		freedPlots.write().push_back(target);
		PlotIndexContainer& enemies = enemyPlots.write();
		enemies.erase(std::remove(enemies.begin(), enemies.end(), target), enemies.end());
	}

	// With a predicted retreat the defender stays on the board: it blocks, exerts control and can be attacked there
	if (row.iEscapePlotIndex >= 0)
	{
		const int destination = row.iEscapePlotIndex;
		CvUnit* pDefender = GET_PLAYER(row.escapeOwner).getUnit(row.escapeID);
		CvTacticalPlot* plot = getTactPlotMutable(destination);
		if (pDefender && plot && GetUnitDamage(row.escapeID) < pDefender->GetCurrHitPoints())
		{
			plot->addEnemyDefender(pDefender);
			PlotIndexContainer& freed = freedPlots.write();
			freed.erase(std::remove(freed.begin(), freed.end(), destination), freed.end());
			PlotIndexContainer& enemies = enemyPlots.write();
			PlotIndexContainer::iterator it = std::lower_bound(enemies.begin(), enemies.end(), destination);
			if (it == enemies.end() || *it != destination)
				enemies.insert(it, destination);
		}
	}

	updatePlannedEnemies();
	refreshVolatilePlotProperties();
}

// Rebuilds the moved defenders from this branch's escape rows and planned damage
void CvTacticalPosition::updatePlannedEnemies()
{
	plannedEnemies.clear();
	const vector<STacticalAssignment>& rows = assignedMoves.read();
	for (size_t i = 0; i < rows.size(); ++i)
	{
		const STacticalAssignment& row = rows[i];
		if (!row.escape || row.iEscapePlotIndex < 0)
			continue;
		const CvUnit* pDefender = GET_PLAYER(row.escapeOwner).getUnit(row.escapeID);
		if (!pDefender)
			continue;
		size_t j = 0;
		while (j < plannedEnemies.size() && plannedEnemies[j].pUnit != pDefender)
			++j;
		if (j == plannedEnemies.size())
			plannedEnemies.push_back(SPlannedEnemy(row.iEscapePlotIndex, pDefender));
		else
			plannedEnemies[j].iPlotIndex = row.iEscapePlotIndex;
	}

	// A later kill removes the placement
	for (size_t i = plannedEnemies.size(); i-- > 0;)
		if (GetUnitDamage(plannedEnemies[i].pUnit->GetID()) >= plannedEnemies[i].pUnit->GetCurrHitPoints())
			plannedEnemies.erase(plannedEnemies.begin() + i);
}

// Whether a predicted escape has moved this unit off its live plot, alive or since killed
bool CvBasePosition::hasMovedDefender(const CvUnit* pUnit) const
{
	const vector<STacticalAssignment>& rows = assignedMoves.read();
	for (size_t i = 0; i < rows.size(); ++i)
		if (rows[i].escape && rows[i].iEscapePlotIndex >= 0 && rows[i].escapeID == pUnit->GetID() &&
			rows[i].escapeOwner == pUnit->getOwner())
			return true;
	return false;
}

CvTacticalPosition::AddAssignmentResult CvTacticalPosition::addAssignment(const STacticalAssignment& newAssignment)
{
	//if we killed an enemy ZOC will change
	bool bRecomputeAllMoves = false;
	//newly visible plots, newly visible enemies
	std::pair<int, int> visibilityResult(0, 0);
	//a sweep no interceptor meets, which damages units on the ground
	bool bUnopposedSweep = false;
	vector<SUnitStats>& availableUnits_w = availableUnits.write();
	
	vector<SUnitStats>::iterator itUnit = find_if(availableUnits_w.begin(), availableUnits_w.end(), PrMatchingUnit(newAssignment.iUnitID));

	if (itUnit == availableUnits_w.end() || itUnit->iPlotIndex != newAssignment.iFromPlotIndex)
		return RESULT_NOT_ADDED;

	//tactical plots are only touched for "real" moves. blocked units may be on invalid plots.
	//a unit may also start out on an invalid plot (eg. too far away)
	if (newAssignment.eAssignmentType != A_BLOCKED && itUnit->eLastAssignment != A_INITIAL)
	{
		if (!getTactPlot(newAssignment.iToPlotIndex))
			return RESULT_NOT_ADDED;
		if (!getTactPlot(newAssignment.iFromPlotIndex))
			return RESULT_NOT_ADDED;
	}

	//i know what you did last summer!
	itUnit->eLastAssignment = newAssignment.eAssignmentType;

	//store the assignment
	assignedMoves.write().push_back(newAssignment);

	//now deal with the consequencess
	bool bAffectsScore = true;
	bool bEndOfSim = false;
	switch (newAssignment.eAssignmentType)
	{
	case A_INITIAL:
		getTactPlotMutable(newAssignment.iToPlotIndex)->friendlyUnitMovingIn(*this, newAssignment);
		bAffectsScore = false;
		break;
	case A_MOVE_FORCED:
	case A_MOVE_SWAP_REVERSE:
	case A_MOVE:
	case A_MOVE_SWAP:
	case A_CAPTURE:
	{
		itUnit->iMovesLeft = newAssignment.iRemainingMoves;
		itUnit->iPlotIndex = newAssignment.iToPlotIndex;

		// The aircraft carried by this ship sail along, so their later rows start from the new plot
		if (MOD_VOX_TACTICAL_AIR_SEARCH)
			moveCargoWithCarrier(itUnit->iUnitID, newAssignment.iToPlotIndex);

		//do the visibility update first so all newly neighboring plots become part of the sim
		visibilityResult = doVisibilityUpdate(newAssignment);

		//now do the accounting for the neighbor plots
		getTactPlotMutable(newAssignment.iFromPlotIndex)->friendlyUnitMovingOut(*this, newAssignment);
		getTactPlotMutable(newAssignment.iToPlotIndex)->friendlyUnitMovingIn(*this, newAssignment);

		//in case this was a move which revealed new enemies, pretend it was a forced move so we can move again
		if (visibilityResult.second > 0 && newAssignment.eAssignmentType == A_MOVE)
			itUnit->eLastAssignment = A_MOVE_FORCED;

		if (!GET_PLAYER(ePlayer).isBarbarian())
		{
			CvPlot* pFuturePlot = GC.getMap().plotByIndexUnchecked(newAssignment.iToPlotIndex);
			if (pFuturePlot->getRevealedImprovementType(GET_PLAYER(ePlayer).getTeam()) == GD_INT_GET(BARBARIAN_CAMP_IMPROVEMENT))
			{
				//barbarian camps are counted as a separate enemy
				nKilledEnemies++;
			}
		}
		//aoe damage on move
		for (SUnitIDValueContainer::const_iterator it = newAssignment.unitDamage.begin(); it != newAssignment.unitDamage.end(); ++it)
			ChangeUnitDamage((*it).first, (*it).second);
		if (newAssignment.iDamagedCityId != -1)
			ChangeCityDamage(newAssignment.iDamagedCityId, newAssignment.iCityDamage);
		break;
	}
	case A_RANGEATTACK:
	case A_MELEEATTACK:
	{
		itUnit->iMovesLeft = newAssignment.iRemainingMoves;
		if (!newAssignment.escape)
			itUnit->iAttacksLeft--;
		itUnit->iSelfDamage += newAssignment.iSelfDamage;
		// An air strike spends an interception, and damage from a strike an interceptor may stop goes into
		// the uncertain record
		if (MOD_VOX_TACTICAL_AIR_SEARCH)
			applyAirInterception(newAssignment);
		applyStrikeDamage(newAssignment);
		// Vacate the tile without removing a living threat or spending an attack.
		if (newAssignment.escape)
		{
			markEscape();
			const int target = newAssignment.iToPlotIndex;
			if (newAssignment.advances())
			{
				itUnit->iPlotIndex = target;
				if (MOD_VOX_TACTICAL_AIR_SEARCH)
					moveCargoWithCarrier(itUnit->iUnitID, target);
				visibilityResult = doVisibilityUpdate(newAssignment);
				getTactPlotMutable(newAssignment.iFromPlotIndex)->friendlyUnitMovingOut(*this, newAssignment);
				getTactPlotMutable(target)->friendlyUnitMovingIn(*this, newAssignment);
			}
			applyEscape(newAssignment, newAssignment.advances());
			bRecomputeAllMoves = true;
		}
		break;
	}
	case A_AIRSWEEP:
	{
		// The sweeper spends an attack and a move, takes the interceptor's reply, and the interceptor
		// spends an interception and takes the sweep damage. Without an interceptor the sweep keeps its attack, shows the
		// plots around the target and damages the units in the record.
		itUnit->iMovesLeft = newAssignment.iRemainingMoves;
		itUnit->iSelfDamage += newAssignment.iSelfDamage;
		bUnopposedSweep = !applyAirInterception(newAssignment);
		if (bUnopposedSweep)
			visibilityResult = doVisibilityUpdate(newAssignment);
		else
			itUnit->iAttacksLeft--;
		for (SUnitIDValueContainer::const_iterator it = newAssignment.unitDamage.begin(); it != newAssignment.unitDamage.end(); ++it)
			ChangeUnitDamage((*it).first, (*it).second);
		break;
	}
	case A_RANGEKILL:
	{
		itUnit->iMovesLeft = newAssignment.iRemainingMoves;
		itUnit->iAttacksLeft--;
		// An aircraft that kills still takes the retaliation damage, like one that does not
		if (itUnit->eMoveStrategy == MS_AIR)
			itUnit->iSelfDamage += newAssignment.iSelfDamage;
		// An air strike spends the interception it faces, even one with no chance to stop it
		if (MOD_VOX_TACTICAL_AIR_SEARCH)
			applyAirInterception(newAssignment);
		// Sinking a ship destroys the aircraft it carries, so they no longer intercept
		if (MOD_VOX_TACTICAL_AIR_SEARCH)
			markBasesLostForKill(newAssignment.iToPlotIndex, false);
		CvTacticalPlot* pKillPlot = getTactPlotMutable(newAssignment.iToPlotIndex);
		pKillPlot->removeEnemyUnitIfPresent();
		const bool bKeepCity = pKillPlot->isEnemyCity();
		refreshVolatilePlotProperties();
		bRecomputeAllMoves = true; //ZOC changed
		for (SUnitIDValueContainer::const_iterator it = newAssignment.unitDamage.begin(); it != newAssignment.unitDamage.end(); ++it)
			ChangeUnitDamage((*it).first, (*it).second);
		if (newAssignment.iDamagedCityId != -1)
			ChangeCityDamage(newAssignment.iDamagedCityId, newAssignment.iCityDamage);
		nKilledEnemies++;
		// A kept city or a surviving defender still holds the plot, so pathfinding must not ignore it
		if (!bKeepCity && !getTactPlot(newAssignment.iToPlotIndex)->getEnemyUnit())
		{
			freedPlots.write().push_back(newAssignment.iToPlotIndex);
			PlotIndexContainer& enemyPlots_w = enemyPlots.write();
			enemyPlots_w.erase(std::remove(enemyPlots_w.begin(), enemyPlots_w.end(), newAssignment.iToPlotIndex), enemyPlots_w.end());
		}
		break;
	}
	case A_MELEEKILL_NO_ADVANCE:
	case A_MELEEKILL:
	{
		itUnit->iMovesLeft = newAssignment.iRemainingMoves;
		itUnit->iAttacksLeft--;
		itUnit->iSelfDamage += newAssignment.iSelfDamage;

		// A captured city loses its aircraft and a sunk ship its cargo; checked before the enemy leaves the plot
		if (MOD_VOX_TACTICAL_AIR_SEARCH)
			markBasesLostForKill(newAssignment.iToPlotIndex, newAssignment.eAssignmentType == A_MELEEKILL);

		if (newAssignment.eAssignmentType == A_MELEEKILL)
		{
			itUnit->iPlotIndex = newAssignment.iToPlotIndex; //this is because we're advancing
			if (MOD_VOX_TACTICAL_AIR_SEARCH)
				moveCargoWithCarrier(itUnit->iUnitID, newAssignment.iToPlotIndex);

			//do the visibility update first so all newly neighboring plots become part of the sim
			//do this before the distance update
			visibilityResult = doVisibilityUpdate(newAssignment);
			
			//now the accounting
			getTactPlotMutable(newAssignment.iFromPlotIndex)->friendlyUnitMovingOut(*this, newAssignment); //this is because we're advancing
			getTactPlotMutable(newAssignment.iToPlotIndex)->friendlyUnitMovingIn(*this, newAssignment); //this implicitly removes the enemyUnit flag
		}
		else //NO_ADVANCE
			getTactPlotMutable(newAssignment.iToPlotIndex)->removeEnemyUnitIfPresent();

		const CvTacticalPlot* pTarget = getTactPlot(newAssignment.iToPlotIndex);
		if (pTarget->isEnemyCity())
		{
			// A melee kill without advancing took only the garrison.
			nKilledEnemies++;
		}
		else
		{
			const CvPlot* pFutureExEnemyPlot = pTarget->getPlot();
			if (pFutureExEnemyPlot->isCity() || pFutureExEnemyPlot->getRevealedImprovementType(GET_PLAYER(ePlayer).getTeam()) == GD_INT_GET(BARBARIAN_CAMP_IMPROVEMENT))
				nKilledEnemies++;

			// Count defenders before applying this attack's damage. A previous attack may have killed the garrison.
			// On a predicted retreat tile the live plot can still hold a former occupant the plan already counted,
			// so count the planned defender instead of the live occupants.
			bool bPlannedOnTarget = false;
			for (size_t i = 0; i < plannedEnemies.size(); ++i)
				if (plannedEnemies[i].iPlotIndex == newAssignment.iToPlotIndex)
					bPlannedOnTarget = true;

			if (!bPlannedOnTarget)
			{
				for (int iI = 0; iI < pFutureExEnemyPlot->getNumUnits(); iI++)
				{
					CvUnit* pEnemyUnit = pFutureExEnemyPlot->getUnitByIndex(iI);
					//a defender the plan has moved away is no longer here
					if (hasEscape() && hasMovedDefender(pEnemyUnit))
						continue;
					// one the plan has already killed is counted
					if (pEnemyUnit->IsCombatUnit() && GetUnitDamage(pEnemyUnit->GetID()) < pEnemyUnit->GetCurrHitPoints())
						nKilledEnemies++;
				}
			}
			//a defender the plan moved here dies with this plot
			for (size_t i = 0; i < plannedEnemies.size(); ++i)
				if (plannedEnemies[i].iPlotIndex == newAssignment.iToPlotIndex)
					nKilledEnemies++;

			if (!pTarget->getEnemyUnit())
			{
				freedPlots.write().push_back(newAssignment.iToPlotIndex);
				PlotIndexContainer& enemyPlots_w = enemyPlots.write();
				enemyPlots_w.erase(std::remove(enemyPlots_w.begin(), enemyPlots_w.end(), newAssignment.iToPlotIndex), enemyPlots_w.end());
			}
		}

		//includes splash damage
		for (SUnitIDValueContainer::const_iterator it = newAssignment.unitDamage.begin(); it != newAssignment.unitDamage.end(); ++it)
			ChangeUnitDamage((*it).first, (*it).second);
		if (newAssignment.iDamagedCityId != -1)
			ChangeCityDamage(newAssignment.iDamagedCityId, newAssignment.iCityDamage);

		//important that we do the visibility update first!
		refreshVolatilePlotProperties();
		bRecomputeAllMoves = true; //ZOC changed
		break;
	}
	case A_PILLAGE:
		itUnit->iMovesLeft = newAssignment.iRemainingMoves;
		//heal from pillaging (negative self damage)
		itUnit->iSelfDamage += newAssignment.iSelfDamage;
		if (TacticalAIHelpers::GetOtherPlayerImprovementDamage( GC.getMap().plotByIndexUnchecked(newAssignment.iToPlotIndex), getPlayer(), true) > 0)
			refreshVolatilePlotProperties();
		//aoe damage on pillage
		for (SUnitIDValueContainer::const_iterator it = newAssignment.unitDamage.begin(); it != newAssignment.unitDamage.end(); ++it)
			ChangeUnitDamage((*it).first, (*it).second);
		//aoe heal on pillage
		for (SUnitIDValueContainer::const_iterator it = newAssignment.unitHealing.begin(); it != newAssignment.unitHealing.end(); ++it)
			HealFriendlyUnit((*it).first, (*it).second);
		break;
	case A_USE_POWER:
		itUnit->iMovesLeft = newAssignment.iRemainingMoves;
		bEndOfSim = true;
		//admiral heal
		for (SUnitIDValueContainer::const_iterator it = newAssignment.unitHealing.begin(); it != newAssignment.unitHealing.end(); ++it)
			HealFriendlyUnit((*it).first, (*it).second);
		break;
	case A_FINISH:
		OutputDebugString("this should not happen\n");
	case A_HEAL:
	case A_FINISH_TEMP:
		bEndOfSim = true;
		break;
	case A_BLOCKED:
		bAffectsScore = false;
		bEndOfSim = true;
		break;
	default:
		UNREACHABLE();
	}

	//splash and area damage can kill enemies around the target. applyEscape has done this for its rows.
	// Vox Deorum: a shot can also kill enemies sharing the target's tile
	const bool bShot = newAssignment.eAssignmentType == A_RANGEATTACK || newAssignment.eAssignmentType == A_RANGEKILL;
	const bool bCasualties = !newAssignment.escape && removeCasualties(newAssignment, bShot || bUnopposedSweep);

	//a later kill takes a moved defender off the board
	if (hasEscape())
		updatePlannedEnemies();

	if (bCasualties)
	{
		refreshVolatilePlotProperties();
		bRecomputeAllMoves = true; //ZOC changed
	}

	//we update the moveplots lazily because it takes a while and we don't know yet if we will ever follow up on this position
	if (bRecomputeAllMoves)
	{
		movePlotUpdateFlagA = -1;
		movePlotUpdateFlagB = -1;
	}
	else if (itUnit->iMovesLeft>0 && !bEndOfSim)
	{
		//make sure we don't regress to a "lower" level
		if (movePlotUpdateFlagA==0) 
			movePlotUpdateFlagA = itUnit->iUnitID; //need to update only this one
		else if (movePlotUpdateFlagB==0)
			movePlotUpdateFlagB = itUnit->iUnitID; //need to update this one as well
		else
		{
			//need to update more than 2 units, simply do all
			movePlotUpdateFlagA = -1;
			movePlotUpdateFlagB = -1;
		}
	}

	// Any assignment can move the position's trade score: a unit takes or leaves a step, takes a route from a unit
	// on a later step, kills a threat or captures a city on a route. A row that affects the score adds the change to the plan's
	// trade gain, which getScoreTotal includes in the total.
	// Only a row that touches a trade step, kills, heals, or damages a unit whose death matters to the trade score (splash and
	// area damage included) can move it; our own units' health only counts on a step. Rows that leave the score alone (initial
	// and blocked units) change none of these, so the plan's trade gain stays its trade score less the root's.
	int iTradeChange = 0;
	bool bTradeRow = bAffectsScore && !gSearchTradeRoutes.empty() && (isKillAssignment(newAssignment.eAssignmentType) ||
		DamagesTradeScoreUnit(newAssignment.unitDamage) || newAssignment.unitHealing.begin() != newAssignment.unitHealing.end() ||
		gTradeSteps.stepsByPlot.count(newAssignment.iFromPlotIndex) > 0 || gTradeSteps.stepsByPlot.count(newAssignment.iToPlotIndex) > 0);
	if (bTradeRow)
	{
		int iNewTradeScore = computeTradeScore();
		iTradeChange = iNewTradeScore - iTradeScore;
		iTradeScore = iNewTradeScore;
	}

	//forced moves don't even affect the score
	if (bAffectsScore)
	{
		//when in doubt, increasing our visibility is good
		//but only for our first line units ... need to be careful with the others
		//a sweep looks from its base, so it earns this without moves left too
		STacticalAssignment modifiedAssignment = newAssignment;
		if (newAssignment.iRemainingMoves > 0 || bUnopposedSweep)
		{
			modifiedAssignment.AddScore(0, visibilityResult.first, 0);
		}

		iTradeGain += iTradeChange;
		iScoreOverParent += iTradeChange;
		UpdateScore(modifiedAssignment);

		// The heap counts damage points. Hold estimates use ten score points per damage point.
		if (itUnit->eMoveStrategy == MS_AIR)
			addRankBonusLastRound(newAssignment.eAssignmentType == A_FINISH_TEMP ? newAssignment.GetRankBonus() / 10 : newAssignment.GetRankBonus());
	}

	// An aircraft that has acted leaves its group of interchangeable aircraft. A fired missile, or an aircraft whose
	// predicted self damage kills it, is spent and gets no later strike, sweep or finish row. A ship that is predicted to die
	// takes its cargo with it.
	if (MOD_VOX_TACTICAL_AIR_SEARCH)
	{
		if (itUnit->eMoveStrategy == MS_AIR)
		{
			bool bAttackRow = newAssignment.eAssignmentType == A_RANGEATTACK || newAssignment.eAssignmentType == A_RANGEKILL || newAssignment.eAssignmentType == A_AIRSWEEP;
			if (bAttackRow)
			{
				itUnit->iAirGroup = -1;
				if (itUnit->pUnit->isSuicide() || itUnit->pUnit->GetCurrHitPoints() - itUnit->iSelfDamage <= 0)
				{
					removeSpentAircraft(itUnit->iUnitID);
					return RESULT_ADDED;
				}
			}
		}
		else if (itUnit->iSelfDamage > 0 && itUnit->pUnit->GetCurrHitPoints() - itUnit->iSelfDamage <= 0)
		{
			int iShipID = itUnit->iUnitID;
			removeCargoOfCarrier(iShipID);
			//removing the cargo may have moved the ship in the list
			itUnit = find_if(availableUnits_w.begin(), availableUnits_w.end(), PrMatchingUnit(iShipID));
		}
	}

	//are we done or can we do further moves with this unit?
	if (itUnit->iMovesLeft == 0 || bEndOfSim)
	{
		const CvUnit* pUnit = itUnit->pUnit;
		itUnit->bCommitsToTurnEnd = newAssignment.eAssignmentType != A_BLOCKED &&
			itUnit->iSelfDamage < pUnit->GetCurrHitPoints() &&
			(itUnit->iMovesLeft == 0 || pUnit->isBarbarian() || !pUnit->shouldHeal(false));
		const bool bCombat = IsCombatUnit(*itUnit);
		const bool bCommittedDefender = itUnit->bCommitsToTurnEnd &&
			CanDefendPlacement(pUnit, GC.getMap().plotByIndexUnchecked(itUnit->iPlotIndex), &*itUnit);
		if (bCombat || bCommittedDefender)
		{
			CvTacticalPlot::eTactPlotDomain tactDomain = DomainForUnit(pUnit);
			CvTacticalPlot* tactPlot = getTactPlotMutable(itUnit->iPlotIndex);
			//blocked units might still move away
			if (bCombat)
				tactPlot->SetSimUnitBlocking(tactDomain);
			if (bCommittedDefender)
				tactPlot->addCombatUnitEndTurn(*this, tactDomain);
		}
		notQuiteFinishedUnits.write().push_back(*itUnit);
		availableUnits_w.erase(itUnit);
	}

	//any new enemies in sight or borders changed?
	bool bCityCapture = (newAssignment.eAssignmentType == A_MELEEKILL && GC.getMap().plotByIndexUnchecked(newAssignment.iToPlotIndex)->isCity());
	if (newAssignment.escape)
		assignedMoves.write().back().revealed = visibilityResult.second > 0;
	//an escape with a predicted retreat plot keeps planning, any other waits for the live board
	bool bRestartRequired = (newAssignment.escape && newAssignment.iEscapePlotIndex < 0) || (visibilityResult.second > 0) || bCityCapture;
	if (bRestartRequired)
	{
		if (!availableUnits_w.empty())
			return RESULT_ADDED_W_VIS_CHANGE;

		// A temporary finish issues no mission, so a retry can still use the unit.
		const vector<SUnitStats>& pending = notQuiteFinishedUnits.read();
		for (size_t i = 0; i < pending.size(); i++)
		{
			const SUnitStats& unit = pending[i];
			if (unit.eLastAssignment != A_FINISH_TEMP || unit.iMovesLeft <= 0 ||
				unit.pUnit->isDelayedDeath() || unit.iSelfDamage >= unit.pUnit->GetCurrHitPoints())
				continue;

			const DomainTypes eDomain = unit.pUnit->getDomainType();
			if (eDomain == DOMAIN_LAND || eDomain == DOMAIN_SEA)
				return RESULT_ADDED_W_VIS_CHANGE;
		}
	}

	return RESULT_ADDED;
}

bool STacticalAssignment::operator==(const STacticalAssignment& rhs) const
{
	return iTotalScore == rhs.iTotalScore &&
		iUnitID == rhs.iUnitID &&
		iFromPlotIndex == rhs.iFromPlotIndex &&
		iToPlotIndex == rhs.iToPlotIndex &&
		iRemainingMoves == rhs.iRemainingMoves &&
		eMoveType == rhs.eMoveType &&
		eAssignmentType == rhs.eAssignmentType &&
		escape == rhs.escape &&
		escapeOwner == rhs.escapeOwner &&
		escapeID == rhs.escapeID &&
		iEscapePlotIndex == rhs.iEscapePlotIndex;
}

//do not allow one unit to be present multiple times!
bool SComboMove::addMove(const STacticalAssignment& move)
{
	if (!aPtr)
	{
		aPtr = &move;
		aIsLocal = false;
		return true;
	}
	else if (!bPtr && aPtr->iUnitID != move.iUnitID)
	{
		bPtr = &move;
		bIsLocal = false;
		return true;
	}
	else
	{
		return false;
	}
}

//whether two damage records list the same damage, in any order
static bool SameDamage(const SUnitIDValueContainer& lhs, const SUnitIDValueContainer& rhs)
{
	for (SUnitIDValueContainer::const_iterator it = lhs.begin(); it != lhs.end(); ++it)
		if (rhs.GetValue((*it).first) != (*it).second)
			return false;
	for (SUnitIDValueContainer::const_iterator it = rhs.begin(); it != rhs.end(); ++it)
		if (lhs.GetValue((*it).first) != (*it).second)
			return false;
	return true;
}

//try to detect whether this new position is equivalent to one we already have
static bool tacticalPositionIsEquivalentToAnyChild(const CvTacticalPosition* ref, const CvTacticalPosition* current, size_t nShared)
{
	//go depth first
	const vector<CvTacticalPosition*>& children = current->getChildren();
	for (size_t i = 0; i < children.size(); i++)
	{
		bool bMatch = tacticalPositionIsEquivalentToAnyChild(ref, children[i], nShared);
		if (bMatch)
			return bMatch;
	}

	//permutations can leave the same spent defender on different plots, with the damage dealt in another order
	if (ref->hasEscape() != current->hasEscape() || (ref->hasEscape() && !(ref->getPlannedEnemies() == current->getPlannedEnemies() &&
		SameDamage(ref->GetUnitDamageDealt(), current->GetUnitDamageDealt()))))
		return false;

	if (!positionIsEquivalent(ref, current, nShared))
		return false;

	// Vox Deorum: rows compare equal whether or not their forecast counts a support move, but a later withdrawal
	// rejects only the ones that do, so such positions are not interchangeable
	// A sweep row also compares equal whether or not it met an interceptor, which decides if it spent an attack. The damage
	// it dealt and took tells the two apart.
	const int iFirst = static_cast<int>(nShared);
	const int iCount = static_cast<int>(ref->GetNumAssignments());
	for (int i = iFirst; i < iCount; i++)
	{
		const STacticalAssignment& row = ref->GetAssignment(i);
		bool bFound = false;
		for (int j = iFirst; j < iCount && !bFound; j++)
		{
			const STacticalAssignment& other = current->GetAssignment(j);
			bFound = row == other && row.eSupportTiming == other.eSupportTiming && (row.eAssignmentType != A_AIRSWEEP ||
				(row.iSelfDamage == other.iSelfDamage && SameDamage(row.unitDamage, other.unitDamage)));
		}
		if (!bFound)
			return false;
	}

	// Sweeps over different tiles can engage different interceptors depending on their order,
	// so equal assignment sets are only equivalent when the interceptor state and the damage records match too
	return (!MOD_VOX_TACTICAL_AIR_SEARCH && !ref->hasEscape()) || ref->airStateEquals(*current);
}

bool CvTacticalPosition::isUnique(int levels) const
{
	//go up x levels
	const CvTacticalPosition* start = this;
	while (start->parentPosition && levels > 0)
	{
		start = start->parentPosition;
		levels--;
	}

	//then recurse downwards to all leaves
	//every position below start begins with start's assignments
	return !tacticalPositionIsEquivalentToAnyChild(this, start, start->GetNumAssignments());
}

struct TacticalPosition_PairCompareFirst
{
	bool operator() (const std::pair<unsigned short, unsigned char>& l, const std::pair<unsigned short, unsigned char>& r) const { return l.first < r.first; }
};

struct TacticalPosition_EqualRangeComparison
{
	bool operator() (const pair<unsigned short, unsigned char>& a, unsigned short b) const { return a.first < b; }
	bool operator() (unsigned short a, const pair<unsigned short, unsigned char>& b) const { return a < b.first; }
};

CvTacticalPlot* CvTacticalPosition::findTactPlotMutable(int iPlotIndex)
{
	const unsigned char slot = findRootTactPlotSlot(iPlotIndex);
	if (slot != UCHAR_MAX)
		return &tactPlots.write()[slot];

	if (iPlotIndex >= 0 && iPlotIndex < USHRT_MAX)
	{
		const TactPlotIndexByPlotIndex& tactPlotLookup_r = tactPlotLookup.read();
		TactPlotIndexByPlotIndex::const_iterator it =
			lower_bound(tactPlotLookup_r.begin(), tactPlotLookup_r.end(),
				(unsigned short)iPlotIndex, TacticalPosition_EqualRangeComparison());
		if (it != tactPlotLookup_r.end() && it->first == (unsigned short)iPlotIndex)
			return &tactPlots.write()[it->second];
	}
	return NULL;
}

const CvTacticalPlot* CvTacticalPosition::findTactPlot(int iPlotIndex) const
{
	const unsigned char slot = findRootTactPlotSlot(iPlotIndex);
	if (slot != UCHAR_MAX)
		return &tactPlots.read()[slot];

	if (iPlotIndex >= 0 && iPlotIndex < USHRT_MAX)
	{
		const TactPlotIndexByPlotIndex& tactPlotLookup_r = tactPlotLookup.read();
		TactPlotIndexByPlotIndex::const_iterator it =
			lower_bound(tactPlotLookup_r.begin(), tactPlotLookup_r.end(),
				(unsigned short)iPlotIndex, TacticalPosition_EqualRangeComparison());
		if (it != tactPlotLookup_r.end() && it->first == (unsigned short)iPlotIndex)
			return &tactPlots.read()[it->second];
	}
	return NULL;
}

// Use the regular lookup to get a slot before any copy on write.
unsigned char CvTacticalPosition::findTactPlotSlot(int iPlotIndex) const
{
	const CvTacticalPlot* pTactPlot = findTactPlot(iPlotIndex);
	return pTactPlot ? static_cast<unsigned char>(pTactPlot - &tactPlots.read().front()) : UCHAR_MAX;
}

bool CvTacticalPosition::addTacticalPlot(const CvPlot* pPlot, const vector<const CvUnit*>& allOurUnits)
{
	//don't check the official visibility here, we might want to create a tactplot that only became visible during simulation
	if (!pPlot)
		return false;

	//already added?
	if (getTactPlot(pPlot->GetPlotIndex()))
		return false; 

	//cannot process more than this
	if (tactPlots.read().size() == MAX_TACT_PLOTS)
		return false;

	CvTacticalPlot newPlot(pPlot, ePlayer, allOurUnits);
	if (newPlot.getPlot() != NULL)
	{
		TactPlotIndexByPlotIndex& tactPlotLookup_w = tactPlotLookup.write();
		vector<CvTacticalPlot>& tactPlots_w = tactPlots.write();
		//cast to smaller types to save memmory ...
		TactPlotIndexByPlotIndex::value_type newEntry( (TactPlotIndexByPlotIndex::value_type::first_type)pPlot->GetPlotIndex(), (TactPlotIndexByPlotIndex::value_type::second_type)tactPlots_w.size());
		tactPlotLookup_w.insert(upper_bound(tactPlotLookup_w.begin(), tactPlotLookup_w.end(), newEntry, TacticalPosition_PairCompareFirst()), newEntry);
		tactPlots_w.push_back(newPlot);

#if defined(MOD_CORE_DEBUGGING)
		if (GC.getLogging() && GC.getAILogging() && MOD_CORE_DEBUGGING && iID==1) //log only initial position
		{
			CvString strMsg;
			strMsg.Format("added sim plot (%d:%d), %s, %s",
				pPlot->getX(), pPlot->getY(),
				newPlot.isEnemy() ? "enemy" : (newPlot.isBlockedByNonSimUnit(CvTacticalPlot::TD_BOTH) ? "blocked" : "available"),
				newPlot.isVisibleToEnemy() ? "enemy_can_see" : "enemy_cannot_see"
			);
			GET_PLAYER(ePlayer).GetTacticalAI()->LogTacticalMessage(strMsg);
		}
#endif

		return true;
	}

	return false;
}

bool CvTacticalPosition::addAvailableUnit(const CvUnit* pUnit)
{
	if (!pUnit || !pUnit->canMove() || !pUnit->canEndTurnAtPlot(pUnit->plot()))
		return false;

	eUnitMovementStrategy eStrategy = MS_NONE;

	//ok this is a bit involved
	//case a) we want to fight (enemies around). units should stay in their native domain so they can fight.
	//case b) we don't want to fight (no enemies). units may embark if the target is not their native domain
	//later in updateMoveAndAttackPlotsForUnits we try and filter the reachable plots according to unit strategy
	//also, only land units can embark and but melee ships can move into certain land plots (cities) so it's tricky

	//if were not looking to fight but about to embark then keep the unit away from enemies
	if ((STacticalStopScope::UsesEmbarked() && pUnit->isEmbarked()) ||
		(!haveEnemies() && !pUnit->isNativeDomain(pTargetPlot) && pUnit->CanEverEmbark() && pUnit->IsCombatUnit()))
	{
		eStrategy = MS_EMBARKED;
	}
	else
	{
		//normal combat units
		switch (pUnit->getUnitInfo().GetDefaultUnitAIType())
		{
			//front line units
		case UNITAI_ATTACK:
		case UNITAI_DEFENSE:
		case UNITAI_COUNTER:
		case UNITAI_PARADROP:
		case UNITAI_ATTACK_SEA:
		case UNITAI_RESERVE_SEA:
		case UNITAI_ESCORT_SEA:
		case UNITAI_FAST_ATTACK:
			//ranged units
		case UNITAI_RANGED:
		case UNITAI_CITY_BOMBARD:
		case UNITAI_ASSAULT_SEA:
		case UNITAI_SKIRMISHER:
		case UNITAI_SUBMARINE:
			if (pUnit->GetRange() > 2 || (MOD_AI_UNIT_PRODUCTION && pUnit->canIntercept())) // MOD_AI_UNIT_PRODUCTION : AA to back
				eStrategy = MS_THIRDLINE;
			else if (pUnit->GetRange() == 2)
				eStrategy = MS_SECONDLINE;
			else
			{
				//the unit AI type is unreliable, so we do this manually
				if (pUnit->IsCanAttackRanged() && pUnit->getDomainType() == DOMAIN_SEA && pUnit->maxMoves() > 3 && pUnit->canMoveAfterAttacking())
					eStrategy = MS_THIRDLINE; //very fast units can stay even further back
				else if (pUnit->IsCanAttackRanged() && pUnit->canMoveAfterAttacking() && pUnit->maxMoves() > 2)
					eStrategy = MS_SECONDLINE; //skirmishers are second line always
				else
					eStrategy = MS_FIRSTLINE; //regular melee and slingers
			}
			break;
		//carriers should stay back
		case UNITAI_CARRIER_SEA:
			eStrategy = MS_THIRDLINE;
			break;

		//explorers are an edge case, the visibility can be useful, so include them
		//they shouldn't fight if the odds are bad
		case UNITAI_EXPLORE:
		case UNITAI_EXPLORE_SEA:
			eStrategy = MS_THIRDLINE;
			break;

		//combat support, stay out of danger
		case UNITAI_GENERAL:
			bHasGeneral = true;
			eStrategy = MS_SUPPORT;
			break;
		case UNITAI_ADMIRAL:
			bHasAdmiral = true;
			eStrategy = MS_SUPPORT;
			break;
		case UNITAI_CITY_SPECIAL:
			bHasSiegetower = true;
			eStrategy = MS_SUPPORT;
			break;

		// With the air search, bombers, fighters and missiles take part in the search
		case UNITAI_ATTACK_AIR:
		case UNITAI_DEFENSE_AIR:
		case UNITAI_MISSILE_AIR:
			if (MOD_VOX_TACTICAL_AIR_SEARCH && pUnit->getDomainType() == DOMAIN_AIR && !pUnit->isOutOfAttacks())
			{
				eStrategy = MS_AIR;
				break;
			}
			return false;

		//air units. ignore here, attack / rebase is handled elsewhere
		case UNITAI_ICBM:
		default:
			//skip the unit (other civilians as well)
			return false;
		}
	}

	// We want to set the properties above, but not actually add them to the combat sim
	if (pUnit->IsGreatGeneral() || pUnit->IsGreatAdmiral() || pUnit->IsSapper())
		return false;

	//careful with damaged units
	if (eStrategy != MS_AIR && pUnit->isProjectedToDieNextTurn())
	{
		//do not use for purely defensive moves
		if (!haveEnemies())
			return false;
		//pull back our melee units if they have soaked enough damage, but maybe we can still score a kill!
		if (eStrategy == MS_FIRSTLINE)
			eStrategy = MS_THIRDLINE;
	}

	//we will update the importance later, use 0 for now
	SUnitStats newUnit(pUnit, 0, eStrategy);
	// The carrying ship, the carrier-move need, an endangered base and the group of an aircraft
	if (eStrategy == MS_AIR)
		initAircraftStats(newUnit);
	availableUnits.write().push_back(newUnit);

	//lazy update of move plots later
	movePlotUpdateFlagA = -1; 
	movePlotUpdateFlagB = -1;

#if defined(MOD_CORE_DEBUGGING)
	if (GC.getLogging() && GC.getAILogging() && MOD_CORE_DEBUGGING)
	{
		CvString strMsg;
		strMsg.Format("added sim unit %s, id %d, at (%d:%d), moves %d, damage %d, pathfinder count %d",
			pUnit->getName().c_str(),
			pUnit->GetID(),
			pUnit->getX(),
			pUnit->getY(),
			pUnit->getMoves(),
			pUnit->getDamage(),
			GC.GetPathFinder().GetCurrentGenerationID()
		);
		GET_PLAYER(ePlayer).GetTacticalAI()->LogTacticalMessage(strMsg);
	}
#endif

	return true;
}

// Vox Deorum: not static, so the VDRL policy readers can call it through CvTacticalSearchShared.h
bool IsAttackMove(eUnitAssignmentType eAssignmentType)
{
	return eAssignmentType == A_MELEEATTACK || eAssignmentType == A_MELEEKILL || eAssignmentType == A_MELEEKILL_NO_ADVANCE
		|| eAssignmentType == A_RANGEATTACK || eAssignmentType == A_RANGEKILL;
}

// Whether support units should line up behind this attack. With the air search, air strikes are skipped, since generals,
// admirals and siege towers give aircraft no bonus.
// Vox Deorum: not static, so the VDRL policy readers can call it through CvTacticalSearchShared.h.
bool IsSupportCheckpointAttack(const STacticalAssignment& assignment, PlayerTypes ePlayer)
{
	if (!IsAttackMove(assignment.eAssignmentType))
		return false;
	if (!MOD_VOX_TACTICAL_AIR_SEARCH)
		return true;
	const CvUnit* pUnit = GET_PLAYER(ePlayer).getUnit(assignment.iUnitID);
	return !pUnit || pUnit->getDomainType() != DOMAIN_AIR;
}

// Trailing finish, bundled stay-put, and restart rows do not hide this position's attack.
const STacticalAssignment* CvTacticalPosition::getSupportCheckpointAttack() const
{
	const vector<STacticalAssignment>& assignments = getAssignments();
	size_t iFirstNewAssignment = getParent() ? getParent()->getAssignments().size() : 0;
	for (size_t i = assignments.size(); i > iFirstNewAssignment; --i)
		// The merge in AddSupportMoves uses the same rule
		if (IsSupportCheckpointAttack(assignments[i - 1], getPlayer()))
			return &assignments[i - 1];

	return NULL;
}

// Whether a stationary support unit's aura reaches a plot. As in the placed area effects, the aura serves only the
// provider's own domain and stops while the provider is embarked. A NO_DOMAIN effect, such as a siege tower's city
// attack bonus, serves every domain and keeps working while the tower is embarked.
static bool StationarySupportReaches(const CvUnit* pSupport, DomainTypes eDomain, int iPlotIndex)
{
	if (!pSupport->plot())
		return false;
	if (eDomain != NO_DOMAIN && (pSupport->isEmbarked() || pSupport->getDomainType() != eDomain))
		return false;

	int iEffectRange = pSupport->GetAuraRangeChange() + /*2*/ GD_INT_GET(GREAT_GENERAL_RANGE);
	return iEffectRange >= plotDistance(pSupport->plot()->GetPlotIndex(), iPlotIndex);
}

// Vox Deorum: not static, so the VDRL policy readers can call it through CvTacticalSearchShared.h
STacticalAssignment* ScorePlotForSupportMove(const SUnitStats& unit, const CvPlot* pPlot, int iAssumedMovesLeft, const CvSupportPosition& assumedPosition, eUnitMoveEvalMode evalMode, bool bLastPosition)
{
	STacticalAssignment* result = gAssignmentStorage.peekNext();
	result->init(unit.iPlotIndex, pPlot->GetPlotIndex(), unit.iUnitID, iAssumedMovesLeft, unit.eMoveStrategy, A_MOVE, GetPrevPlotScore(unit.iUnitID, assumedPosition));

	int iPlotScore = 0;
	int iBonusScore = 0;
	int iDangerScore = 0;

	int iLastAttackFromPlotIndex = assumedPosition.GetLastFromAttackPlotIndex();
	int iLastAttackToPlotIndex = assumedPosition.GetLastToAttackPlotIndex();
	DomainTypes eAttackerDomain = assumedPosition.GetLastAttackerDomain();
	bool bAttackMove = eAttackerDomain != NO_DOMAIN;

	CvPlayer& kPlayer = GET_PLAYER(assumedPosition.getPlayer());

	CvUnit* pUnit = kPlayer.getUnit(unit.iUnitID);
	int iEffectRange = pUnit->GetAuraRangeChange() + /*2*/ GD_INT_GET(GREAT_GENERAL_RANGE);

	const CvUnit* pDefender = NULL;
	int iDefenderDamage = 0;
	int iDanger = bLastPosition ? assumedPosition.GetUnitDanger(unit, pPlot, pDefender, iDefenderDamage) : 0;
	const bool bIsSafe = IsSupportFinishSafe(iDanger, pDefender, iDefenderDamage);

	if ((iAssumedMovesLeft == 0 || bLastPosition) && !bIsSafe)
		return result;

	DomainTypes eDomain = pUnit->getDomainType();
	bool bInNativeDomain = (eDomain == DOMAIN_LAND && pPlot->getDomain() == DOMAIN_LAND) || eDomain == DOMAIN_SEA;

	if (evalMode == EM_INTERMEDIATE)
	{
		if (unit.iPlotIndex == pPlot->GetPlotIndex())
		{
			if (bLastPosition)
				result->eAssignmentType = A_FINISH_TEMP;
			else
				result->eAssignmentType = A_WAIT;
		}
		else
		{
			// unit may not move twice in a row (if we are in a new position, there was a "wait" assignment before this)
			if (unit.eLastAssignment == A_MOVE)
				return result;
		}

		if (bAttackMove)
		{
			if (pUnit->IsGreatGeneral() || pUnit->IsGreatAdmiral())
			{
				bool bCorrectDomain = bInNativeDomain &&
					((eDomain != DOMAIN_SEA && eAttackerDomain != DOMAIN_SEA)
					|| (eDomain == DOMAIN_SEA && eAttackerDomain == DOMAIN_SEA));
				// if the attack is already receiving a bonus, do nothing (including if it's us giving the bonus)
				bool bWillGiveBonus = bCorrectDomain && !assumedPosition.HasCombatBonus(iLastAttackFromPlotIndex, eDomain) && iEffectRange >= plotDistance(pPlot->GetPlotIndex(), iLastAttackFromPlotIndex);

				if (bWillGiveBonus)
					iBonusScore += (kPlayer.GetGreatGeneralCombatBonus() + kPlayer.GetPlayerTraits()->GetGreatGeneralExtraBonus() + pUnit->GetAuraEffectChange());
				else if (!bLastPosition && result->eAssignmentType != A_WAIT)
					return result;
			}
			else if (pUnit->IsSapper())
			{
				int iBonusDelta = 0;
				if (bInNativeDomain && GC.getMap().plotByIndexUnchecked(iLastAttackToPlotIndex)->isCity())
				{
					int iOldCityAttackBonus = assumedPosition.GetCityAttackBonus(iLastAttackToPlotIndex);

					int iPlotDistance = plotDistance(pPlot->GetPlotIndex(), iLastAttackToPlotIndex);

					int iNewCityAttackBonus = 0;
					if (iPlotDistance <= iEffectRange)
						iNewCityAttackBonus = iEffectRange == iPlotDistance ? 1 : 2;

					iBonusDelta = iNewCityAttackBonus - iOldCityAttackBonus;
				}

				if (iBonusDelta > 0)
					iBonusScore += (/*50 in CP, 40 in VP*/ GD_INT_GET(SAPPED_CITY_ATTACK_MODIFIER) * iBonusDelta) / 2;
				else if (!bLastPosition && result->eAssignmentType != A_WAIT)
					return result;
			}
		}

	}

	// Use the same placement terms at the last checkpoint and for final ranking.
	if (evalMode == EM_INTERMEDIATE || evalMode == EM_FINAL)
	{
		if (bLastPosition)
		{
			const vector<SUnitStats>& finalCombatPositionUnits = assumedPosition.GetFinalCombatPositions();

			if (bInNativeDomain)
			{
				if (pUnit->IsGreatGeneral() || pUnit->IsGreatAdmiral())
				{
					for (vector<SUnitStats>::const_iterator it = finalCombatPositionUnits.begin(); it != finalCombatPositionUnits.end(); ++it)
					{
						const CvUnit* pLoopUnit = kPlayer.getUnit(it->iUnitID);

						if (pUnit->IsGreatGeneral() && (pLoopUnit->getDomainType() == DOMAIN_SEA || pLoopUnit->isEmbarked()))
							continue;

						if (pUnit->IsGreatAdmiral() && pLoopUnit->getDomainType() != DOMAIN_SEA)
							continue;

						// A unit the combat plan kills needs no leader
						if (it->iSelfDamage >= pLoopUnit->GetCurrHitPoints())
							continue;

						// A unit that a stationary general or admiral already covers earns nothing more here
						if (assumedPosition.IsCoveredByStationary(pUnit->IsGreatAdmiral(), pLoopUnit->getDomainType(), it->iPlotIndex))
							continue;

						const CvPlot* pLoopPlot = GC.getMap().plotByIndexUnchecked(it->iPlotIndex);
						int iPlotDistance = plotDistance(*pPlot, *pLoopPlot);

						if (iPlotDistance <= iEffectRange)
						{
							iPlotScore += kPlayer.GetGreatGeneralCombatBonus() + kPlayer.GetPlayerTraits()->GetGreatGeneralExtraBonus() + pUnit->GetAuraEffectChange();
							if (pLoopUnit->IsRequiresLeadership())
								iPlotScore += 50;
						}
					}
				}

				if (pUnit->getSameTileHeal() > 0 || pUnit->getAdjacentTileHeal() > 0)
				{
					// Compare each unit's own heal rate without this medic and with it on this plot, so only healing it adds counts
					UnitRelocations relocations;
					assumedPosition.GetFinalTacticalPosition()->getRelocatedUnits(relocations);
					relocations.push_back(std::make_pair(static_cast<const CvUnit*>(pUnit), static_cast<const CvPlot*>(NULL)));

					for (vector<SUnitStats>::const_iterator it = finalCombatPositionUnits.begin(); it != finalCombatPositionUnits.end(); ++it)
					{
						const CvUnit* pLoopUnit = kPlayer.getUnit(it->iUnitID);
						const CvPlot* pLoopPlot = GC.getMap().plotByIndexUnchecked(it->iPlotIndex);

						if (plotDistance(*pPlot, *pLoopPlot) > 1)
							continue;

						int iDamage = pLoopUnit->getDamage() + it->iSelfDamage;
						bool bHealing = it->iMovesLeft == pLoopUnit->maxMoves() || pLoopUnit->isAlwaysHeal();

						// A unit the combat plan kills has nothing left to heal
						if (!bHealing || iDamage <= 0 || it->iSelfDamage >= pLoopUnit->GetCurrHitPoints())
							continue;

						relocations.back().second = NULL;
						const int iHealWithout = pLoopUnit->ActualHealRate(pLoopPlot, false, &relocations);
						relocations.back().second = pPlot;
						const int iHealWith = pLoopUnit->ActualHealRate(pLoopPlot, false, &relocations);

						iPlotScore += (min(iHealWith, iDamage) - min(iHealWithout, iDamage)) * 4;
					}
				}
			}

			const CvTacticalPlot* finalTactPlot = assumedPosition.GetFinalTacticalPosition()->getTactPlot(pPlot->GetPlotIndex());

			if (!pPlot->isCity())
			{
				if (!pDefender)
				{
					iDangerScore -= min(max(iDanger, pUnit->GetMaxHitPoints() / 3), pUnit->GetMaxHitPoints());
				}
				else
				{
					int iDefenderDamageTotal = iDanger + iDefenderDamage + pDefender->getDamage();
					// if the unit is not close to dying, consider it safe
					if (iDefenderDamageTotal * 3 > pDefender->GetMaxHitPoints() * 2)
					{
						if (iDanger == 0)
							iDefenderDamageTotal /= 3;
						iDangerScore -= iDefenderDamageTotal * pUnit->GetMaxHitPoints() / (pDefender->GetMaxHitPoints() * 3);
					}
				}
			}

			if (finalTactPlot)
			{
				switch (finalTactPlot->getEnemyDistance())
				{
				case 0:
					if (evalMode == EM_INTERMEDIATE)
						return result;
					break;
				case 1:
					iPlotScore += pPlot->isCity() ? 1 : 0; //dangerous to end the turn, avoid
					break;
				case 2:
					iPlotScore += 1; //good for defense support, good for attack support, but risky
					break;
				case 3:
					iPlotScore += 1; //good for defense support, not so good for attack support
					break;
				default:
					break; //usual case for gathering moves, otherwise not really interesting
				}
			}
		}
	}
	//small bias for staying close to our cities, to have a way to retreat if necessary
	int iCityDistanceScore = 10 - GET_PLAYER(assumedPosition.getPlayer()).GetCityDistanceInPlots(pPlot);
	int iExtra = max(iCityDistanceScore, 0);

	// Stay close to the center of the army
	iExtra -= plotDistance(*assumedPosition.GetCenterOfMass(), *pPlot);

	iExtra += result->iRemainingMoves / GD_INT_GET(MOVE_DENOMINATOR);

	result->SetScore(iPlotScore * 10 + iDangerScore + iExtra, iBonusScore, 0);

	return result;
}

bool CvSupportPosition::HasCombatBonus(int iPlotIndex, DomainTypes eDomain) const
{

	const vector<SUnitStats>& availableUnits_r = availableUnits.read();
	for (vector<SUnitStats>::const_iterator it = availableUnits_r.begin(); it != availableUnits_r.end(); ++it)
	{
		const CvUnit* pUnit = it->pUnit;
		bool bProvidesBuff = (pUnit->IsGreatGeneral() && eDomain != DOMAIN_SEA) || (pUnit->IsGreatAdmiral() && eDomain == DOMAIN_SEA);

		if (!bProvidesBuff)
			continue;

		int iEffectRange = pUnit->GetAuraRangeChange() + /*2*/ GD_INT_GET(GREAT_GENERAL_RANGE);
		if (iEffectRange < plotDistance(iPlotIndex, it->iPlotIndex))
			continue;

		return true;
	}

	const vector<SUnitStats>& notQuiteFinishedUnits_r = notQuiteFinishedUnits.read();
	for (vector<SUnitStats>::const_iterator it = notQuiteFinishedUnits_r.begin(); it != notQuiteFinishedUnits_r.end(); ++it)
	{
		const CvUnit* pUnit = it->pUnit;
		bool bProvidesBuff = (pUnit->IsGreatGeneral() && eDomain != DOMAIN_SEA) || (pUnit->IsGreatAdmiral() && eDomain == DOMAIN_SEA);

		if (!bProvidesBuff)
			continue;

		int iEffectRange = pUnit->GetAuraRangeChange() + /*2*/ GD_INT_GET(GREAT_GENERAL_RANGE);
		if (iEffectRange < plotDistance(iPlotIndex, it->iPlotIndex))
			continue;

		return true;
	}

	// a general that placement does not move still gives its aura where it stands
	return IsCoveredByStationary(eDomain == DOMAIN_SEA, eDomain, iPlotIndex);
}

bool CvSupportPosition::IsCoveredByStationary(bool bAdmiral, DomainTypes eDomain, int iPlotIndex) const
{
	for (vector<const CvUnit*>::const_iterator it = stationarySupportUnits.begin(); it != stationarySupportUnits.end(); ++it)
	{
		const CvUnit* pUnit = *it;
		if (bAdmiral ? !pUnit->IsGreatAdmiral() : !pUnit->IsGreatGeneral())
			continue;

		if (StationarySupportReaches(pUnit, eDomain, iPlotIndex))
			return true;
	}

	return false;
}

int CvSupportPosition::GetCityAttackBonus(int iPlotIndex) const
{

	int iMaxBuff = 0;

	const vector<SUnitStats>& availableUnits_r = availableUnits.read();
	const vector<SUnitStats>& notQuiteFinishedUnits_r = notQuiteFinishedUnits.read();

	// a siege tower that placement does not move counts at its current tile, at half strength at the edge
	for (vector<const CvUnit*>::const_iterator it = stationarySupportUnits.begin(); it != stationarySupportUnits.end(); ++it)
	{
		const CvUnit* pUnit = *it;

		if (!pUnit->IsSapper() || !StationarySupportReaches(pUnit, NO_DOMAIN, iPlotIndex))
			continue;

		int iEffectRange = pUnit->GetAuraRangeChange() + /*2*/ GD_INT_GET(GREAT_GENERAL_RANGE);
		int iPlotDist = plotDistance(iPlotIndex, pUnit->plot()->GetPlotIndex());

		iMaxBuff = max(iMaxBuff, iEffectRange == iPlotDist ? 1 : 2);
	}

	for (vector<SUnitStats>::const_iterator it = availableUnits_r.begin(); it != availableUnits_r.end(); ++it)
	{
		const CvUnit* pUnit = it->pUnit;

		if (!pUnit->IsSapper())
			continue;

		int iEffectRange = pUnit->GetAuraRangeChange() + /*2*/ GD_INT_GET(GREAT_GENERAL_RANGE);
		int iPlotDist = plotDistance(iPlotIndex, it->iPlotIndex);

		if (iEffectRange < iPlotDist)
			continue;

		iMaxBuff = max(iMaxBuff, iEffectRange == iPlotDist ? 1 : 2);
	}

	for (vector<SUnitStats>::const_iterator it = notQuiteFinishedUnits_r.begin(); it != notQuiteFinishedUnits_r.end(); ++it)
	{
		const CvUnit* pUnit = it->pUnit;

		if (!pUnit->IsSapper())
			continue;

		int iEffectRange = pUnit->GetAuraRangeChange() + /*2*/ GD_INT_GET(GREAT_GENERAL_RANGE);
		int iPlotDist = plotDistance(iPlotIndex, it->iPlotIndex);

		if (iEffectRange < iPlotDist)
			continue;

		iMaxBuff = max(iMaxBuff, iEffectRange == iPlotDist ? 1 : 2);
	}

	return iMaxBuff;
}

int CvSupportPosition::GetUnitDanger(const SUnitStats& unit, const CvPlot* pPlot, const CvUnit*& pDefender, int& iDefenderDamage) const
{
	if (!pPlot)
		return INT_MAX;

	CvUnit* pUnit = GET_PLAYER(ePlayer).getUnit(unit.iUnitID);
	if (!pUnit)
		return INT_MAX;

	return GetSupportDanger(pUnit, pPlot, *finalTacticalPosition, pDefender, iDefenderDamage);
}

void CvSupportPosition::getPreferredAssignmentsForUnit(const SUnitStats& unit, int nMaxCount, bool bLastPosition) const
{
	gPossibleMoves.clear();

	const CvPlot* pAssumedUnitPlot = GC.getMap().plotByIndexUnchecked(unit.iPlotIndex);
	CvUnit* pUnit = GET_PLAYER(getPlayer()).getUnit(unit.iUnitID);
	if (!pUnit || !pAssumedUnitPlot)
		return;

	int iOldPlotDistanceToTarget = GetFinalTacticalPosition()->IsTargetToDistanceRelevant() ? TacticalAIHelpers::GetPlotDistanceToTarget(unit.iPlotIndex, pUnit->getDomainType()) : 0;

	//check moves and melee attacks first
	const ReachablePlots& reachablePlots = getReachablePlotsForUnit(unit);
	for (ReachablePlots::const_iterator it = reachablePlots.begin(); it != reachablePlots.end(); ++it)
	{
		//the plot we're checking right now
		// Support moves follow the same stop limits as combat moves.
		if (!STacticalStopScope::Allows(unit.iUnitID, it->iPlotIndex))
			continue;
		const CvPlot* pTestPlot = GC.getMap().plotByIndexUnchecked(it->iPlotIndex);
		if (!pTestPlot)
			continue;

		int iMoveTowardsTargetScore = 0;

		if (GetFinalTacticalPosition()->IsTargetToDistanceRelevant())
		{
			// Try to move towards the target
			int iNewPlotDistanceToTarget = TacticalAIHelpers::GetPlotDistanceToTarget(it->iPlotIndex, pUnit->getDomainType());
			// INT_MAX means unreachable - can't meaningfully compare distances then
			if (iOldPlotDistanceToTarget != INT_MAX && iNewPlotDistanceToTarget != INT_MAX)
				iMoveTowardsTargetScore = iOldPlotDistanceToTarget - iNewPlotDistanceToTarget;
		}

		STacticalAssignment* moveToPlot = ScorePlotForSupportMove(unit, pTestPlot, it->iMovesLeft, *this, EM_INTERMEDIATE, bLastPosition);

		if (moveToPlot->IsAcceptable())
		{
			moveToPlot->AddScore(iMoveTowardsTargetScore, 0, 0);
			gPossibleMoves.push_back(OptionWithScore<STacticalAssignment*>(moveToPlot, moveToPlot->Score()));
			gAssignmentStorage.consumeOne();
		}
	}

	//need to return in sorted order. note that we don't filter out bad (negative moves) they just are unlikely to get picked
	std::stable_sort(gPossibleMoves.begin(), gPossibleMoves.end());

	//don't return more than requested unless there is a tie
	if (gPossibleMoves.size() > (size_t)nMaxCount)
	{
		while ((size_t)nMaxCount < gPossibleMoves.size() && gPossibleMoves[nMaxCount].score == gPossibleMoves[nMaxCount - 1].score)
			nMaxCount++;

		gPossibleMoves.erase(gPossibleMoves.begin() + nMaxCount, gPossibleMoves.end());
	}
}

//cheaper version of getPreferredAssignmentsForUnit for feasibility checks: stops at the first acceptable move
//the move towards target bonus is skipped since it does not affect acceptability, and no assignment storage is consumed
bool CvSupportPosition::hasAcceptableMoveForUnit(const SUnitStats& unit, bool bLastPosition) const
{
	const CvPlot* pAssumedUnitPlot = GC.getMap().plotByIndexUnchecked(unit.iPlotIndex);
	CvUnit* pUnit = GET_PLAYER(getPlayer()).getUnit(unit.iUnitID);
	if (!pUnit || !pAssumedUnitPlot)
		return false;

	const ReachablePlots& reachablePlots = getReachablePlotsForUnit(unit);
	for (ReachablePlots::const_iterator it = reachablePlots.begin(); it != reachablePlots.end(); ++it)
	{
		// Support moves follow the same stop limits as combat moves.
		if (!STacticalStopScope::Allows(unit.iUnitID, it->iPlotIndex))
			continue;
		const CvPlot* pTestPlot = GC.getMap().plotByIndexUnchecked(it->iPlotIndex);
		if (!pTestPlot)
			continue;

		STacticalAssignment* moveToPlot = ScorePlotForSupportMove(unit, pTestPlot, it->iMovesLeft, *this, EM_INTERMEDIATE, bLastPosition);
		if (moveToPlot->IsAcceptable())
			return true;
	}

	return false;
}

bool CvSupportPosition::addInitialAssignments()
{
	const vector<SUnitStats>& availableUnits_r = availableUnits.read();
	for (vector<SUnitStats>::const_iterator itUnit = availableUnits_r.begin(); itUnit != availableUnits_r.end(); ++itUnit)
	{
		CvPlot* pPlot = GC.getMap().plotByIndexUnchecked(itUnit->iPlotIndex);
		// Check if there's a valid move
		STacticalAssignment eInitialAssignmentNoMoves = *ScorePlotForSupportMove(*itUnit, pPlot, 0, *this, EM_INITIAL, false);
		eInitialAssignmentNoMoves.iRemainingMoves = itUnit->iMovesLeft;
		eInitialAssignmentNoMoves.eAssignmentType = A_INITIAL;
		addAssignment(eInitialAssignmentNoMoves, NULL);
	}
	return true;
}

bool CvSupportPosition::makeNextAssignments(int iMaxBranches, int iMaxChoicesPerUnit, CvSupportPosStorage& storage,
	vector<CvSupportPosition*>& openPositionsHeap, vector<CvSupportPosition*>& completedPositions, const PrPositionSortHeapGeneration& heapSort,
	const vector<const CvTacticalPosition*>& checkpoints)
{
	/*
	abstract:
	get preferred plots for all combat units
	choose M best overall moves (combine as far as possible)
	create child positions
		assign moves
		update affected tact plots
		update unit reachable plots
	*/

	//very important, lazy update
	updateMovePlotsIfRequired();

	// Each completed support group advances one checkpoint, even on the same board.
	const size_t iNext = supportGroupEnds.size() + 1;
	const bool bLastPosition = iNext == checkpoints.size();
	const CvTacticalPosition* nextPosition = bLastPosition ? NULL : checkpoints[iNext];

	gOverAllChoices.clear();
	gAssignmentStorage.reset(false);
	const vector<SUnitStats>& availableUnits_r = availableUnits.read();
	for (size_t i = 0; i < availableUnits_r.size(); i++)
	{
		getPreferredAssignmentsForUnit(availableUnits_r[i], iMaxChoicesPerUnit, bLastPosition);
		gOverAllChoices.insert(gOverAllChoices.end(), gPossibleMoves.begin(), gPossibleMoves.end());
	}

	//important that moves are ordered by quality instead of unit id
	std::stable_sort(gOverAllChoices.begin(), gOverAllChoices.end());

	for (size_t i = 0; i < gOverAllChoices.size(); i++)
	{
		//we need memory for the new child but we'll commit it only later after the uniqueness check
		CvSupportPosition* pNewChild = storage.peekNext();
		if (!pNewChild)
			break;

		//important, hook it up to the parent so we can access the history
		addChild(pNewChild);
		gCheckedPositions++;

		AddAssignmentResult assignmentResult = pNewChild->addAssignment(*gOverAllChoices[i].option, nextPosition);

		//cannot add a RESTART in the middle of a combo move for consistency, so add afterwards
		if (assignmentResult == RESULT_ADDED_W_VIS_CHANGE)
		{
			STacticalAssignment restart;
			restart.init(-1, -1, gOverAllChoices[i].option->iUnitID, 0, gOverAllChoices[i].option->eMoveType, A_RESTART, GetPrevPlotScore(gOverAllChoices[i].option->iUnitID, *this));
			restart.SetScore(0, 0, 0);
			pNewChild->assignedMoves.write().push_back(restart);
		}

		//try to detect duplicates ...
		bool isConsistent = assignmentResult != RESULT_NOT_ADDED;
		if (isConsistent && pNewChild->isUnique(TACTSIM_UNIQUENESS_CHECK_GENERATIONS))
		{
			//do we need to keep working on this one?
			if (pNewChild->isExhausted())
			{
				if (pNewChild->addFinishMovesIfAcceptable())
				{
					//good case, we're done
					completedPositions.push_back(pNewChild);
					giValidEndPos++;
					storage.consumeOne();
				}
				else
				{
					//position is illegal, do not remember it so we can re-use the memory
					giInvalidEndPos++;
					removeChild(pNewChild);
				}
			}
			else
			{
				//also good case, keep this for the next round
				openPositionsHeap.push_back(pNewChild);
				push_heap(openPositionsHeap.begin(), openPositionsHeap.end(), heapSort);
				storage.consumeOne();
			}
		}
		else
			removeChild(pNewChild);

		if (childPositions.size() >= (size_t)iMaxBranches)
			break;
	}

	//can happen we have no children if all were considered redundant or invalid
	//note that we also considered blocked moves for all children, but those also may turn out to be invalid if the unit doesn't have enough moves to flee 
	return !childPositions.empty();
}

//lazy update of move plots
void CvSupportPosition::updateMovePlotsIfRequired()
{
	const vector<SUnitStats>& availableUnits_r = availableUnits.read();
	if (movePlotUpdateFlagA == -1 && movePlotUpdateFlagB == -1)
	{
		for (vector<SUnitStats>::const_iterator itUnit = availableUnits_r.begin(); itUnit != availableUnits_r.end(); ++itUnit)
			updateMovePlotsForUnit(*itUnit);
	}
	else
	{
		for (vector<SUnitStats>::const_iterator itUnit = availableUnits_r.begin(); itUnit != availableUnits_r.end(); ++itUnit)
			if (itUnit->iUnitID == movePlotUpdateFlagA || itUnit->iUnitID == movePlotUpdateFlagB)
				updateMovePlotsForUnit(*itUnit);
	}

	movePlotUpdateFlagA = 0;
	movePlotUpdateFlagB = 0;
}

//see if all the plots where our units would end their turn are acceptable
//this is a deferred check because in the beginning it's not clear how many enemy units we can eliminate
bool CvSupportPosition::addFinishMovesIfAcceptable()
{
	int iPlotAdjustment = 0;
	const vector<SUnitStats>& notQuiteFinishedUnits_r = notQuiteFinishedUnits.read();
	//only units which have exhausted their moves are in this array! if the sim was aborted, somebody else will hopefully pick up the pieces
	for (size_t i = 0; i < notQuiteFinishedUnits_r.size(); i++)
	{
		const SUnitStats& unit = notQuiteFinishedUnits_r[i];
		const STacticalAssignment* pInitial = getInitialAssignment(unit.iUnitID);
		if (!pInitial)
			return false; //something wrong

		//if the unit is blocked but has movement left and can flee, let's assume that is ok
		if (unit.eLastAssignment == A_BLOCKED && unit.iMovesLeft > 0)
			continue;

		//make sure we don't leave a unit in an impossible position
		const CvPlot* pPlot = GC.getMap().plotByIndexUnchecked(unit.iPlotIndex);
		STacticalAssignment* nextAssignment = ScorePlotForSupportMove(unit, pPlot, 0, *this, EM_FINAL, true);

		if (nextAssignment->IsAcceptable())
		{
			//if the score is acceptable, end their turn. unless the unit is blocked, then we may use them for other tasks
			if (unit.eLastAssignment != A_BLOCKED)
			{
				nextAssignment->iRemainingMoves = unit.iMovesLeft;
				nextAssignment->eAssignmentType = A_FINISH;
				iPlotAdjustment += getFinalPlotAdjustment(unit.iUnitID, nextAssignment->GetPlotScore());
				assignedMoves.write().push_back(*nextAssignment);
			}
		}
		else
		{
			return false;
		}
	}

	iFinalPlotAdjustment = iPlotAdjustment;
	vector<SUnitStats>& finishedUnits_w = finishedUnits.write();
	finishedUnits_w.insert(finishedUnits_w.end(), notQuiteFinishedUnits_r.begin(), notQuiteFinishedUnits_r.end());
	notQuiteFinishedUnits.write().clear();

	return true;
}

//need a default constructor for stl containers ...
CvSupportPosition::CvSupportPosition()
{
	ePlayer = NO_PLAYER;
	nFirstInterestingAssignment = 0;
	iBonusScore = 0;
	iDamageDelta = 0;
	iTotalScore = 0;
	iScoreOverParent = 0;
	iRankBonusOverParent = 0;
	iFinalPlotAdjustment = 0;
	iTradeGain = 0;
	parentPosition = NULL;
	tacticalPosition = NULL;
	finalTacticalPosition = NULL;
	iGeneration = 0;
	iID = 1; //zero doesn't work here
	movePlotUpdateFlagA = 0;
	movePlotUpdateFlagB = 0;
	iWaitingUnits = 0;

	iLastFromAttackPlotIndex = -1;
	iLastToAttackPlotIndex = -1;
	eLastAttackerDomain = NO_DOMAIN;

	childPositions.clear();
	assignedMoves.clear();
	availableUnits.clear();
	freedPlots.clear();
	plannedEnemies.clear();
	availableUnits.clear();
	notQuiteFinishedUnits.clear();
	finishedUnits.clear();
	finalCombatPositionUnits.clear();
	plotScores.clear();

	pCenterOfMass = NULL;
}

static const CvPlot* CalculateCenterOfMass(const vector<SUnitStats>& positions)
{
	if (positions.empty())
		return NULL;

	int iTotalX = 0;
	int iTotalY = 0;

	int iTotalX2 = 0;
	int iTotalY2 = 0;
	int iWorldWidth = GC.getMap().getGridWidth();
	int iWorldHeight = GC.getMap().getGridHeight();

	//the first unit is our reference ...

	CvPlot* pPlot = GC.getMap().plotByIndexUnchecked(positions.front().iPlotIndex);

	int iRefX = pPlot->getX();
	int iRefY = pPlot->getY();

	for (vector<SUnitStats>::const_iterator it = positions.begin() + 1; it != positions.end(); ++it)
	{
		pPlot = GC.getMap().plotByIndexUnchecked(it->iPlotIndex);
		int iDX = pPlot->getX() - iRefX;
		int iDY = pPlot->getY() - iRefY;

		if (GC.getMap().isWrapX())
		{
			if (iDX > +(iWorldWidth / 2))
				iDX -= iWorldWidth;
			if (iDX < -(iWorldWidth / 2))
				iDX += iWorldWidth;
		}
		if (GC.getMap().isWrapY())
		{
			if (iDY > +(iWorldHeight / 2))
				iDY -= iWorldHeight;
			if (iDY < -(iWorldHeight / 2))
				iDY += iWorldHeight;
		}

		iTotalX += iDX;
		iTotalY += iDY;
		iTotalX2 += iDX * iDX;
		iTotalY2 += iDY * iDY;
	}

	//finally, compute average
	float fNUnits = (float)positions.size();
	float fAvgX = (iTotalX / fNUnits) + iRefX;
	float fAvgY = (iTotalY / fNUnits) + iRefY;

	//rounding to nearest integer
	int iAvgX = fAvgX > 0 ? int(fAvgX + 0.5f) : int(fAvgX - 0.5f);
	int iAvgY = fAvgY > 0 ? int(fAvgY + 0.5f) : int(fAvgY - 0.5f);

	//this handles wrapped coordinates
	CvPlot* pCOM = GC.getMap().plot(iAvgX, iAvgY);
	if (!pCOM)
		return NULL;

	return pCOM;
}

void CvSupportPosition::initFromTacticalPosition(const CvTacticalPosition& tactPos, const CvTacticalPosition& finalTactPos, const vector<const CvUnit*>& ourUnits, bool bFinalOnly)
{
	ePlayer = tactPos.getPlayer();
	nFirstInterestingAssignment = 0;
	iBonusScore = 0;
	iDamageDelta = 0;
	iTotalScore = 0;
	iScoreOverParent = 0;
	iRankBonusOverParent = 0;
	iFinalPlotAdjustment = 0;
	iTradeGain = 0;
	parentPosition = NULL;
	UpdateTacticalPosition(tactPos, bFinalOnly);
	finalTacticalPosition = &finalTactPos;
	iGeneration = 0;
	iID = 1; //zero doesn't work here
	// Placement moves the units the root chose.
	supportSlots = tactPos.getSupportSlots();

	childPositions.clear();
	assignedMoves.clear();
	availableUnits.clear();
	notQuiteFinishedUnits.clear();
	finishedUnits.clear();
	finalCombatPositionUnits.clear();
	plotScores.clear();
	plotScores.write().reserve(ourUnits.size());
	supportGroupEnds.clear();

	vector<SUnitStats>& finalCombatPositionUnits_w = finalCombatPositionUnits.write();
	finalCombatPositionUnits_w.clear();

	for (vector<const CvUnit*>::const_iterator it = ourUnits.begin(); it != ourUnits.end(); ++it)
	{
		const CvUnit* pUnit = *it;

		// With the air search, aircraft act from their bases and do not take part in the support search
		if (!AddAvailableUnit(pUnit) && pUnit->IsCombatUnit() && !(MOD_VOX_TACTICAL_AIR_SEARCH && pUnit->getDomainType() == DOMAIN_AIR))
		{
			// Take the tile, moves and damage the combat plan leaves the unit with. One it does not list stays as it is.
			const SUnitStats* pPlanned = finalTacticalPosition->GetUnitStats(pUnit->GetID());
			finalCombatPositionUnits_w.push_back(pPlanned ? *pPlanned : SUnitStats(pUnit, 0, MS_NONE));
		}
	}

	// the support units the search does not move stay where they stand, so they count for every attack.
	// units outside ourUnits count too, which the battle's unit list would miss.
	stationarySupportUnits.clear();
	CvPlayer& kPlayer = GET_PLAYER(ePlayer);
	int iLoop = 0;
	for (CvUnit* pLoopUnit = kPlayer.firstUnit(&iLoop); pLoopUnit != NULL; pLoopUnit = kPlayer.nextUnit(&iLoop))
	{
		if (!pLoopUnit->IsGreatGeneral() && !pLoopUnit->IsGreatAdmiral() && !pLoopUnit->IsSapper())
			continue;

		if (getAvailableUnitStats(pLoopUnit->GetID()))
			continue;

		// cargo sits on its carrier's plot, so it does not give its aura from there
		if (pLoopUnit->isCargo() || !pLoopUnit->plot())
			continue;

		stationarySupportUnits.push_back(pLoopUnit);
	}

	pCenterOfMass = CalculateCenterOfMass(finalCombatPositionUnits_w);
}

// Keep attack metadata separate from the last row of the combat position.
void CvSupportPosition::UpdateTacticalPosition(const CvTacticalPosition& tactPos, bool bAfterAttack)
{
	tacticalPosition = &tactPos;
	// The final checkpoint can reuse the attack node, but the attack has already happened.
	const STacticalAssignment* attack = bAfterAttack ? NULL : tactPos.getSupportCheckpointAttack();
	iLastFromAttackPlotIndex = attack ? attack->iFromPlotIndex : -1;
	iLastToAttackPlotIndex = attack ? attack->iToPlotIndex : -1;
	const CvUnit* pAttacker = attack ? GET_PLAYER(ePlayer).getUnit(attack->iUnitID) : NULL;
	eLastAttackerDomain = pAttacker ? pAttacker->getDomainType() : NO_DOMAIN;

	//support moves are executed right before the attack they support, so the plot that attack frees is still occupied.
	//eg a melee kill on a ship frees its plot, but an admiral cannot sail through it until the kill has happened.
	//the plots freed by earlier attacks are open, so take the freed plots of the position before this attack
	const CvTacticalPosition* pBeforeAttack = (attack && tactPos.getParent()) ? tactPos.getParent() : &tactPos;
	freedPlots.inheritFrom(pBeforeAttack->getFreedPlots());
	plannedEnemies = pBeforeAttack->getPlannedEnemies();

	//reachable plots are looked up by the freed plots, so recompute them for every unit
	movePlotUpdateFlagA = -1;
	movePlotUpdateFlagB = -1;
}

void CvSupportPosition::initFromParent(const CvSupportPosition& parent)
{
	ePlayer = parent.ePlayer;
	nFirstInterestingAssignment = parent.nFirstInterestingAssignment;
	iBonusScore = parent.iBonusScore;
	iDamageDelta = parent.iDamageDelta;
	iTotalScore = parent.iTotalScore;
	iScoreOverParent = 0;
	iRankBonusOverParent = 0;
	iFinalPlotAdjustment = parent.iFinalPlotAdjustment;
	supportGroupEnds = parent.supportGroupEnds;
	iTradeGain = 0;
	parentPosition = &parent;
	tacticalPosition = parent.tacticalPosition;
	finalTacticalPosition = parent.finalTacticalPosition;
	movePlotUpdateFlagA = parent.movePlotUpdateFlagA;
	movePlotUpdateFlagB = parent.movePlotUpdateFlagB;
	supportSlots = parent.supportSlots;
	stationarySupportUnits = parent.stationarySupportUnits;
	iLastFromAttackPlotIndex = parent.iLastFromAttackPlotIndex;
	iLastToAttackPlotIndex = parent.iLastToAttackPlotIndex;
	eLastAttackerDomain = parent.eLastAttackerDomain;
	plannedEnemies = parent.plannedEnemies;
	iGeneration = parent.iGeneration + 1;
	pCenterOfMass = parent.pCenterOfMass;
	iWaitingUnits = parent.iWaitingUnits;

	//clever scheme to encode the tree structure into IDs
	//works only if the tree is not too wide or too deep
	if (parent.getID() < ULLONG_MAX / 10 - 10)
		iID = parent.getID() * 10 + parent.childPositions.size();
	else
		iID = ULLONG_MAX;

	//childPositions stays empty!
	childPositions.clear();

	//copied from parent, modified when addAssignment is called
	assignedMoves.inheritFrom(parent.assignedMoves.read());
	availableUnits.inheritFrom(parent.availableUnits.read());
	notQuiteFinishedUnits.inheritFrom(parent.notQuiteFinishedUnits.read());
	finishedUnits.inheritFrom(parent.finishedUnits.read());
	freedPlots.inheritFrom(parent.freedPlots.read());
	finalCombatPositionUnits.inheritFrom(parent.finalCombatPositionUnits.read());
	plotScores.inheritFrom(parent.plotScores.read());
}

bool CvSupportPosition::removeChild(CvSupportPosition* pChild)
{
	//just unlink the child - do not delete it, the memory is allocated statically
	vector<CvSupportPosition*>::iterator it = find(childPositions.begin(), childPositions.end(), pChild);
	if (it != childPositions.end())
		childPositions.erase(it);

	return false;
}

// Links a child before its search state is initialized.
size_t CvSupportPosition::addChild(CvSupportPosition* pChild)
{
	if (pChild)
	{
		childPositions.push_back(pChild); //this order is better for generating an ID for the child
		pChild->initFromParent(*this);
	}
	return childPositions.size();
}

void CvSupportPosition::updateMovePlotsForUnit(SUnitStats unit)
{
	CvUnit* pUnit = GET_PLAYER(ePlayer).getUnit(unit.iUnitID);
	CvPlot* pStartPlot = GC.getMap().plotByIndexUnchecked(unit.iPlotIndex);

	const PlotIndexContainer& freedPlots_r = freedPlots.read();

	TCachedMovePlots::const_iterator itP = gReachablePlotsLookup.find(SPathFinderStartPos(unit, freedPlots_r, plannedEnemies, SPathFinderStartPos::LookupOnly()));
	if (itP != gReachablePlotsLookup.end())
	{
		gMovePlotsCacheHit++;
	}
	else
	{
		gMovePlotsCacheMiss++;

		// A unit that has not moved yet shares the raw reach the root choice and the forecast read.
		ReachablePlots movedReachablePlots;
		const ReachablePlots* pReachablePlots = &movedReachablePlots;
		if (unit.iPlotIndex == pUnit->plot()->GetPlotIndex() && unit.iMovesLeft == pUnit->getMoves())
		{
			pReachablePlots = &GetSupportReach(pUnit, freedPlots_r, plannedEnemies);
		}
		else
		{
			//note: we allow (intermediate) embarkation here but filter out the non-native plots later (useful for denmark and lategame)
			int iMoveFlags = CvUnit::MOVEFLAG_IGNORE_STACKING_SELF | CvUnit::MOVEFLAG_IGNORE_DANGER;
			iMoveFlags |= STacticalStopScope::MoveFlags(*pUnit);
			movedReachablePlots = TacticalAIHelpers::GetAllPlotsInReachThisTurn(pUnit, pStartPlot, iMoveFlags, 0, unit.iMovesLeft, freedPlots_r, false /*bCreateIndex*/, &plannedEnemies);
		}
		const ReachablePlots& reachablePlots = *pReachablePlots;

		//try to save some memory here
		ReachablePlots reachablePlotsPruned;
		bool bCanStopCounting = !parentPosition && CanStopCountingSafePlots(unit.iUnitID, reachablePlots.size());
		bool bHaveSafePlot = false;
		if (bCanStopCounting)
		{
			TUnitFlagLookup::const_iterator itSafe = gSafePlotCount.find(unit.iUnitID);
			bHaveSafePlot = (itSafe != gSafePlotCount.end() && itSafe->second > 0);
		}
		for (ReachablePlots::const_iterator it = reachablePlots.begin(); it != reachablePlots.end(); ++it)
		{
			CvPlot* pPlot = GC.getMap().plotByIndexUnchecked(it->iPlotIndex);

			// Keep staying put as an option even outside the two-plot maneuver margin.
			if (it->iPlotIndex != unit.iPlotIndex &&
				TacticalAIHelpers::GetPlotDistanceToTarget(it->iPlotIndex, pUnit->getDomainType()) > TACTICAL_COMBAT_MAX_TARGET_DISTANCE + 2)
				continue;

			//this is a performance fix / logic simplification
			//all open positions share just one instance of gSafePlotCount
			//we only update the count once at the start of the sim
			//if there is no safe plot then, there will never be one!
			if (!parentPosition && !bHaveSafePlot)
			{
				bool bIsSafe = GET_PLAYER(ePlayer).GetPlotDanger(*pPlot, pUnit, SUnitIDValueContainer(), 0) < pUnit->GetCurrHitPoints();
				if (bIsSafe && pUnit->canEndTurnAtPlot(pPlot))
				{
					gSafePlotCount[unit.iUnitID]++;
					bHaveSafePlot = bCanStopCounting;
				}
			}

			//last (expensive) check, need to have a tact plot for each reachable plot
			reachablePlotsPruned.insertNoIndex(*it);
		}

		// Cached moves are iterated in pathfinder order. Only the outer cache needs a lookup.
		gReachablePlotsLookup[SPathFinderStartPos(unit, freedPlots_r, plannedEnemies)].swap(reachablePlotsPruned);
	}
}

static bool supportPositionIsEquivalentToAnyChild(const CvSupportPosition* ref, const CvSupportPosition* current)
{
	//go depth first
	const vector<CvSupportPosition*>& children = current->getChildren();
	for (size_t i = 0; i < children.size(); i++)
	{
		bool bMatch = supportPositionIsEquivalentToAnyChild(ref, children[i]);
		if (bMatch)
			return bMatch;
	}

	return positionIsEquivalent(ref->GetTacticalPosition(), current->GetTacticalPosition(), 0) && positionIsEquivalent(ref, current, 0);
}

bool CvSupportPosition::isUnique(int levels) const
{
	//go up x levels
	const CvSupportPosition* start = this;
	while (start->parentPosition && levels > 0)
	{
		start = start->parentPosition;
		levels--;
	}

	//then recurse downwards to all leaves
	return !supportPositionIsEquivalentToAnyChild(this, start);
}

CvSupportPosition::AddAssignmentResult CvSupportPosition::addAssignment(const STacticalAssignment& newAssignment, const CvTacticalPosition* nextTacticalPosition)
{
	vector<SUnitStats>& availableUnits_w = availableUnits.write();
	vector<SUnitStats>::iterator itUnit = find_if(availableUnits_w.begin(), availableUnits_w.end(), PrMatchingUnit(newAssignment.iUnitID));

	if (itUnit == availableUnits_w.end() || itUnit->iPlotIndex != newAssignment.iFromPlotIndex)
		return RESULT_NOT_ADDED;

	//i know what you did last summer!
	itUnit->eLastAssignment = newAssignment.eAssignmentType;

	//store the assignment
	assignedMoves.write().push_back(newAssignment);

	//now deal with the consequences
	bool bAffectsScore = true;
	bool bEndOfSim = false;
	bool bNoMove = false;
	switch (newAssignment.eAssignmentType)
	{
	case A_INITIAL:
		bAffectsScore = false;
		break;
	case A_MOVE:
	{
		itUnit->iMovesLeft = newAssignment.iRemainingMoves;
		itUnit->iPlotIndex = newAssignment.iToPlotIndex;
		break;
	}
	case A_USE_POWER:
		itUnit->iMovesLeft = newAssignment.iRemainingMoves;
		bEndOfSim = true;
		break;
	case A_FINISH:
		OutputDebugString("this should not happen\n");
	case A_HEAL:
	case A_FINISH_TEMP:
		bEndOfSim = true;
		break;
	case A_BLOCKED:
		bAffectsScore = false;
		bEndOfSim = true;
		break;
	case A_WAIT:
		bNoMove = true;
		bAffectsScore = false;
		iWaitingUnits++;
		//a unit that used up its moves leaves without a wait, so the count can pass the units left
		//eg the general waits, then the admiral spends its last move, then the general's next wait ends the group
		if (iWaitingUnits >= (int)GetNumAvailableUnits())
		{
			iWaitingUnits = 0;
			if (nextTacticalPosition)
			{
				//AddSupportMoves puts the assignments up to here before the attack of this group
				supportGroupEnds.push_back(assignedMoves.read().size());
				UpdateTacticalPosition(*nextTacticalPosition, nextTacticalPosition == tacticalPosition);
			}
		}
		break;
	default:
		UNREACHABLE();
	}

	//we update the moveplots lazily because it takes a while and we don't know yet if we will ever follow up on this position
	if (itUnit->iMovesLeft > 0 && !bEndOfSim && !bNoMove)
	{
		//make sure we don't regress to a "lower" level
		if (movePlotUpdateFlagA == 0)
			movePlotUpdateFlagA = itUnit->iUnitID; //need to update only this one
		else if (movePlotUpdateFlagB == 0)
			movePlotUpdateFlagB = itUnit->iUnitID; //need to update this one as well
		else
		{
			//need to update more than 2 units, simply do all
			movePlotUpdateFlagA = -1;
			movePlotUpdateFlagB = -1;
		}
	}

	//forced moves don't even affect the score
	if (bAffectsScore)
	{
		UpdateScore(newAssignment);
	}

	//are we done or can we do further moves with this unit?
	if (itUnit->iMovesLeft == 0 || bEndOfSim)
	{
		notQuiteFinishedUnits.write().push_back(*itUnit);
		availableUnits.write().erase(itUnit);
	}

	return RESULT_ADDED;
}

bool CvSupportPosition::AddAvailableUnit(const CvUnit* pUnit)
{
	// Admits the units chosen on the search root, once each
	if (!supportSlots.Holds(pUnit) || getAvailableUnitStats(pUnit->GetID()))
		return false;

	availableUnits.write().push_back(SUnitStats(pUnit, 0, MS_SUPPORT));

	//lazy update of move plots later
	movePlotUpdateFlagA = -1;
	movePlotUpdateFlagB = -1;

	return true;
}

int CvTacticalPosition::countChildren() const
{
	int iCount = (int)childPositions.size();
	for (size_t i = 0; i < childPositions.size(); i++)
		iCount += childPositions[i]->countChildren();

	return iCount;
}

float CvTacticalPosition::getAggressionBias() const
{
	//avoid extreme ratios, use the sqrt
	float fUnitNumberRatio = sqrtf(nOurOriginalUnits / float(max(1,(int)nOriginalEnemies)));
	return max( 0.9f, fUnitNumberRatio ); //<1 indicates we're fewer but don't stop attacking because of that
}

//this is intended to filter out the no-chance-in-hell moves
//it's not intended to be the final check, the situation can still change as the sim progresses
bool CvTacticalPosition::canProbablyEndTurnAfterAssignment(const SUnitStats& unit, const CvTacticalPlot* assumedUnitPlot, eUnitAssignmentType eAssignmentType, int iMoveDanger) const
{
	const CvUnit* pUnit = unit.pUnit;
	if (!pUnit || !assumedUnitPlot)
		return false;

	// Aircraft return to their base, there is no turn end plot to check
	if (unit.eMoveStrategy == MS_AIR)
		return true;

	if (pUnit->IsCanDefend())
	{
		//if we have nowhere to flee to, we can just as well stay?
		if (gSafePlotCount[unit.iUnitID] == 0)
			return true;

		// Only a move scored in this position supplies danger. Recompute after attacks and pillaging.
		int iDanger = iMoveDanger >= 0 ? iMoveDanger : GetUnitDangerForPlot(pUnit, assumedUnitPlot->getPlot(), unit.iSelfDamage, *this);

		int iDiscount = iDanger - iDanger / max(1, (int)getAggressionLevel());
		// A later move may remove the threat, but repeated failures for this unit suggest otherwise.
		// Halve the discount after one search width of failures. Less experienced units
		// can still qualify for the loss allowance in addFinishMovesIfAcceptable.
		if (iDiscount > 0 && !gBadUnitsCount.empty() && pUnit->getExperienceTimes100() >= gMedianUnitXP)
		{
			map<int, int>::const_iterator it = gBadUnitsCount.find(unit.iUnitID);
			if (it != gBadUnitsCount.end())
				iDiscount = int((long long)iDiscount * gTacticalSearchWidth / (gTacticalSearchWidth + it->second));
		}
		iDanger -= iDiscount;

		// This filter counts carrier cargo directly, without a scoring-pass snapshot
		return ScoreCombatUnitTurnEnd(pUnit, eAssignmentType, assumedUnitPlot, iDanger, CvTacticalPlot::TD_BOTH,
			unit.iSelfDamage, *this, EM_FINAL, availableUnits.read().size() > 1, true, NULL, NULL) != INT_MAX;
	}
	else
		//civilians need cover. full scoring logic in ScorePlotForNonFightingUnitMove is more complex; here we just need a rule of thumb
		return assumedUnitPlot->isCombatEndTurn();
}

std::ostream& operator<<(ostream& os, const CvPlot& p)
{
    os << "(" << p.getX() << "," << p.getY() << ")";
    return os;
}

ostream& operator << (ostream& out, const STacticalAssignment& arg)
{
	const char* eType = assignmentTypeNames[arg.eAssignmentType];
	//CvPlot* pFromPlot = GC.getMap().plotByIndexUnchecked( arg.iFromPlotIndex );
	//CvPlot* pToPlot = GC.getMap().plotByIndexUnchecked( arg.iToPlotIndex );
	out << arg.iUnitID << " " << eType << " from " << arg.iFromPlotIndex << " to " << arg.iToPlotIndex << " (" << arg.Score() << ")";
	return out;
}

void CvTacticalPosition::dumpChildren(ofstream& out) const
{
	out << "n" << (void*)this << " [ label = \"id " << (void*)this << ": score " << getScoreTotal() << ", " << GetNumAvailableUnits() << " units\" ";
	if (isEarlyFinish() || isExhausted())
		out << " shape=box ";
	out << "];\n";

	size_t nAssignments = assignedMoves.read().size();
	for (size_t i = 0; i < childPositions.size(); i++)
	{
		out << "n" << (void*)this << " -> n" << (void*)childPositions[i] << " [ label = \"";

		size_t nAssignmentsChild = childPositions[i]->getAssignments().size();
		for (size_t j = nAssignments; j < nAssignmentsChild; j++)
		{
			const STacticalAssignment& assignment = childPositions[i]->getAssignments()[j];
			CvUnit* pUnit = GET_PLAYER(ePlayer).getUnit(assignment.iUnitID);
			out << pUnit->getName().c_str() << " " << assignment << "\\n";
		}
		out << "\" color=blue ];\n";
	}

	for (size_t i = 0; i < childPositions.size(); i++)
		childPositions[i]->dumpChildren(out);
}

void CvTacticalPosition::dumpPlotStatus(const char* fname) const
{
	ofstream out(fname);
	if (out)
	{
		const vector<CvTacticalPlot>& tactPlots_r = tactPlots.read();
		out << "#x,y,terrain,owner,isEnemy,isFriendly,nAdjEnemy,nAdjFriendly,nAdjFirstline,isEdge,iEnemyDist\n"; 
		for (vector<CvTacticalPlot>::const_iterator it = tactPlots_r.begin(); it != tactPlots_r.end(); ++it)
		{
			CvPlot* pPlot =  GC.getMap().plotByIndexUnchecked( it->getPlotIndex() );
			out << pPlot->getX() << "," << pPlot->getY() << "," << pPlot->getTerrainType() << "," << pPlot->getOwner() << "," << (it->isEnemy() ? 1 : 0) << "," << (it->hasFriendlyCombatUnit() ? 1 : 0) << "," 
				<< it->getNumAdjacentEnemies(CvTacticalPlot::TD_BOTH) << "," << it->getNumAdjacentFriendlies(CvTacticalPlot::TD_BOTH,-1) << "," << it->getNumAdjacentFriendliesEndTurn(CvTacticalPlot::TD_BOTH) << "," 
				<< (it->isEdgePlot() ? 1 : 0) << "," << (int)(it->getEnemyDistance()) << "\n";
		}
	}
	out.close();
}

void CvTacticalPosition::exportToDotFile(const char* fname) const
{
	std::ofstream out;
	out.open(fname);
	if (out)
	{
		out << "digraph tacticalmoves {\n";
		dumpChildren(out);
		out << "}\n";
	}
	out.close();
}

//warning: only keep the reference returned around if you know what you are doing!
//it may get invalidated by additional calls to this function!
CvTacticalPlot* CvTacticalPosition::getTactPlotMutable(int plotindex)
{
	return findTactPlotMutable(plotindex);
}

const CvTacticalPlot* CvTacticalPosition::getTactPlot(int plotindex) const
{
	return findTactPlot(plotindex);
}

// Check a cached destination against the plots known in this position.
const CvTacticalPlot* CvTacticalPosition::getTactPlotForMove(int plotindex, const CvUnit* pUnit) const
{
	const CvTacticalPlot* plot = getTactPlot(plotindex);
	if (!plot || !plot->isBlockedByNonSimUnit())
		return plot;

	// Different domains can share water or a friendly coastal city, but not a fort outside friendly territory.
	const CvPlot* pPlot = plot->getPlot();
	const bool bDomainsMayMix = pPlot->isWater() || pPlot->isCoastalCityOrPassableImprovement(ePlayer, true, true);
	return bDomainsMayMix && !plot->isBlockedByNonSimUnit(DomainForUnit(pUnit)) ? plot : NULL;
}

int CvTacticalPosition::GetUnitDamage(int iUnitID) const
{
	return unitDamageDealt.read().GetValue(iUnitID);
}

int CvTacticalPosition::GetCityDamage(int iCityID) const
{
	return unitDamageDealt.read().GetValue(-iCityID);
}

void CvTacticalPosition::ChangeUnitDamage(int iUnitID, int iChange)
{
	unitDamageDealt.write().ChangeValue(iUnitID, iChange);
}
void CvTacticalPosition::ChangeCityDamage(int iCityID, int iChange)
{
	unitDamageDealt.write().ChangeValue(-iCityID, iChange);
}

void CvTacticalPosition::HealFriendlyUnit(int iUnitID, int iChange)
{
	vector<SUnitStats>& availableUnits_w = availableUnits.write();
	vector<SUnitStats>::iterator it = find_if(availableUnits_w.begin(), availableUnits_w.end(), PrMatchingUnit(iUnitID));
	if (it != availableUnits_w.end())
	{
		it->iSelfDamage -= iChange;
		return;
	}

	// A unit that is out of moves still stands on its plot and can be healed there
	vector<SUnitStats>& notQuiteFinishedUnits_w = notQuiteFinishedUnits.write();
	it = find_if(notQuiteFinishedUnits_w.begin(), notQuiteFinishedUnits_w.end(), PrMatchingUnit(iUnitID));
	if (it != notQuiteFinishedUnits_w.end())
		it->iSelfDamage -= iChange;
}

// Gives each withdrawing defender one free replan. Returns false if this one already had it.
bool TacticalAIHelpers::ContinueAfterEscape(const STacticalAssignment* pEscape, set<pair<int, int> >& handledDefenders,
	vector<CvUnit*>& vUnits, int& iAttemptCount)
{
	if (!pEscape || !handledDefenders.insert(make_pair((int)pEscape->escapeOwner, pEscape->escapeID)).second)
		return false;
	--iAttemptCount;
	for (size_t i = vUnits.size(); i-- > 0;)
		if (!vUnits[i]->canMove() || vUnits[i]->TurnProcessed() || vUnits[i]->isDelayedDeath())
			vUnits.erase(vUnits.begin() + i);
	return true;
}

// Searches for the best plan for one intent and executes it, planning again when the board turns out differently.
bool TacticalAIHelpers::FindAndExecuteBestUnitAssignments(PlayerTypes ePlayer, vector<CvUnit*>& vUnits, CvPlot* pTarget, eAggressionLevel eAggLvl, SearchIntent eSearchIntent)
{
	int iCount = 0;
	bool bSuccess = false;
	set<int> unuseableUnits;
	vector<int> vCurrentIDs = GetUnitIDs(vUnits);
	vector<CvUnit*> currentUnits = vUnits;
	set<pair<int, int> > escaped;
	TacticalAIHelpers::UpdatePlotDistanceToTarget(ePlayer, pTarget);
	// Every retry searches with the same resolved flavors
	STacticalFlavors flavors = TacticalAIHelpers::ResolveSearchFlavors(ePlayer, pTarget, eSearchIntent);
	// Vox Deorum: open the capture engagement scope for this caller; every
	// retry attempt inside the loop joins the same decision id.
	if (MOD_IPC_CHANNEL && gVoxRlCaptureEnabled)
	{
		VoxRlCapture::GetInstance().BeginEngagement(VOX_RL_CALLER_FULL, ePlayer);
	}
	do
	{
		iCount++;

		vector<STacticalAssignment> vAssignments;
#if defined(MOD_IPC_CHANNEL)
		// Vox Deorum: the capture adapter flushes synchronization inputs,
		// builds the decision request, invokes the same native search once,
		// and snapshots the result before execution.
		if (MOD_IPC_CHANNEL && gVoxRlCaptureEnabled)
		{
			vAssignments = VoxRlCapture::GetInstance().SearchAssignments(VOX_RL_CALLER_FULL, eSearchIntent, ePlayer,
				currentUnits, pTarget, static_cast<int>(eAggLvl), unuseableUnits, true, false, 0, flavors);
		}
		else
#endif
		{
			// The Withdraw intent turns on the retreat scoring
			vAssignments = TacticalAIHelpers::FindBestUnitAssignments(currentUnits, pTarget, eAggLvl, unuseableUnits, true, false, 0, flavors,
				eSearchIntent, true);
		}
		if (vAssignments.empty())
		{
			if (!unuseableUnits.empty() && currentUnits.size()>unuseableUnits.size())
			{
				//drop the offending units and try again
				vector<int> vRemainingIDs;
				for (vector<int>::const_iterator it = vCurrentIDs.begin(); it != vCurrentIDs.end(); ++it)
				{
					if (unuseableUnits.find(*it)==unuseableUnits.end())
						vRemainingIDs.push_back(*it);
				}
				vCurrentIDs = vRemainingIDs;
				GetUnitsByID(ePlayer, vCurrentIDs, currentUnits);
			}
			else
				break; //give up
		}
		else
		{
			//restarts might happen when new enemies become visible
			const STacticalAssignment* escape = NULL;
			bSuccess = TacticalAIHelpers::ExecuteUnitAssignments(ePlayer, vAssignments, NULL, NULL, &escape);
			GetUnitsByID(ePlayer, vCurrentIDs, currentUnits);
			if (ContinueAfterEscape(escape, escaped, currentUnits, iCount))
			{
				// Vox Deorum: the free replan is recorded as a new engagement.
				if (MOD_IPC_CHANNEL && gVoxRlCaptureEnabled)
					VoxRlCapture::GetInstance().RestartEngagement(VOX_RL_CALLER_FULL, ePlayer);
				vCurrentIDs = GetUnitIDs(currentUnits);
				bSuccess = currentUnits.empty();
				continue;
			}
			// Vox Deorum: the execution result feeds the next retry's
			// outcome metadata.
			if (MOD_IPC_CHANNEL && gVoxRlCaptureEnabled)
			{
				VoxRlCapture::GetInstance().NoteExecutionResult(bSuccess);
			}
		}
	}
	while (!bSuccess && iCount < 4);

	gDistanceToTargetPlots.clear();
	// Vox Deorum: close the capture engagement scope.
	if (MOD_IPC_CHANNEL && gVoxRlCaptureEnabled)
	{
		VoxRlCapture::GetInstance().EndEngagement();
	}

	return bSuccess;
}

//make sure our units come in a defined order (important for reproducability, don't want to sort pointers!)
template<typename T>
struct PrSortPairBySecondAsc
{
	bool operator()(const pair<T, T>& lhs, const pair<T, T>& rhs) const { return lhs.second < rhs.second; }
};

// Adds an intent's default points to a resolved vector, clamping each slot to 0..100. A slot that
// the operation or zone modifier sets (nonzero) keeps that modifier instead, since the intent default only
// stands in for them. Either modifier may be NULL. Returns true when the applied row changes RISK.
bool TacticalAIHelpers::ApplyIntentFlavorDefaults(SearchIntent eSearchIntent, int (&aiFlavor)[STacticalFlavors::NUM_SLOTS],
	const short* pOperationModifier, const short* pZoneModifier)
{
	if (eSearchIntent < 0 || eSearchIntent >= kSearchIntentCount)
		return false;

	const signed char* aiIntentAdjustments = TACTICAL_INTENT_FLAVOR_DEFAULTS[eSearchIntent];
	bool bRiskApplied = false;
	for (int i = 0; i < STacticalFlavors::NUM_SLOTS; i++)
	{
		if ((pOperationModifier && pOperationModifier[i] != 0) || (pZoneModifier && pZoneModifier[i] != 0))
			continue;
		aiFlavor[i] = range(aiFlavor[i] + aiIntentAdjustments[i], 0, 100);
		if (i == STacticalFlavors::RISK && aiIntentAdjustments[i] != 0)
			bRiskApplied = true;
	}
	return bRiskApplied;
}

// Moves a general vector by the civ, operation, and zone modifiers, which add up in game scale,
// then adds the intent default in 0..100 points when enabled, except in slots the operation or zone modifier
// sets. Any modifier may be NULL. Returns true when a modifier or the intent default changes RISK.
bool TacticalAIHelpers::ApplyFlavorModifiers(int (&aiFlavor)[STacticalFlavors::NUM_SLOTS], const short* pCivModifier,
	const short* pOperationModifier, const short* pZoneModifier, SearchIntent eSearchIntent, bool bIntentDefaults)
{
	bool bRiskModified = false;
	for (int i = 0; i < STacticalFlavors::NUM_SLOTS; i++)
	{
		int iDelta = 0;
		if (pCivModifier)
			iDelta += pCivModifier[i];
		if (pOperationModifier)
			iDelta += pOperationModifier[i];
		if (pZoneModifier)
			iDelta += pZoneModifier[i];
		if (i == STacticalFlavors::RISK && iDelta != 0)
			bRiskModified = true;
		aiFlavor[i] = CvFlavorManager::ShiftFlavor(aiFlavor[i], iDelta);
	}
	if (bIntentDefaults && ApplyIntentFlavorDefaults(eSearchIntent, aiFlavor, pOperationModifier, pZoneModifier))
		bRiskModified = true;
	return bRiskModified;
}

// The start value and the game-scale strategy change of one general flavor. The start value is iDefault, or the custom value
// while custom flavors are active. The change is the active flavor less the base personality, and less the custom
// value's own change so it is not counted twice. CvFlavorManager::ShiftFlavor(iBase, iDelta) gives the 0 to 100 value.
void GetGeneralFlavorTerms(const CvFlavorManager* pFlavorManager, FlavorTypes eFlavor, int iDefault, int& iBase, int& iDelta)
{
	iBase = iDefault;
	iDelta = pFlavorManager->GetActiveFlavor(eFlavor) - pFlavorManager->GetBasePersonalityFlavor(eFlavor);
	if (pFlavorManager->HasCustomFlavors())
	{
		iBase = pFlavorManager->GetCustomFlavor(eFlavor);
		iDelta -= CvFlavorManager::FlavorToGameScale(iBase);
	}
}

// Reads all five custom combat flavors. The manager stores omitted values as 50.
bool ReadCustomTacticalFlavors(const CvFlavorManager& flavorManager, int (&aiFlavors)[STacticalFlavors::NUM_SLOTS])
{
	if (!flavorManager.HasCustomFlavors())
		return false;

	for (int i = 0; i < STacticalFlavors::NUM_SLOTS; i++)
	{
		FlavorTypes eFlavor = (FlavorTypes)GC.getInfoTypeForString(TACTICAL_FLAVOR_TYPES[i], true);
		aiFlavors[i] = eFlavor == NO_FLAVOR ? 50 : flavorManager.GetCustomFlavor(eFlavor);
	}
	return true;
}

// Fills the player's general tactical flavors, from custom values if there are any. Otherwise RISK uses the operational
// loop's mapping from VP flavors, so it means the same in every search, and the other slots start at 50 and shift by the
// active value less the base personality, which strategies change.
void TacticalAIHelpers::GetGeneralTacticalFlavors(PlayerTypes ePlayer, STacticalFlavors& flavors)
{
	// Skip all player flavor estimates when the switch is off.
	if (!MOD_VOX_TACTICAL_FLAVORS)
	{
		flavors = STacticalFlavors();
		flavors.iFlavor[STacticalFlavors::RISK] = 50;
		return;
	}

	CvPlayer& kPlayer = GET_PLAYER(ePlayer);
	CvFlavorManager* pFlavorManager = kPlayer.GetFlavorManager();
	flavors.bRiskSet = true;
	if (ReadCustomTacticalFlavors(*pFlavorManager, flavors.iFlavor))
		return;

	int aiMapped[STacticalFlavors::NUM_SLOTS];
	MapPlayerMilitaryFlavors(kPlayer, aiMapped);
	for (int i = 0; i < STacticalFlavors::NUM_SLOTS; i++)
	{
		if (i == STacticalFlavors::RISK)
		{
			flavors.iFlavor[i] = aiMapped[i];
			continue;
		}
		FlavorTypes eFlavor = (FlavorTypes)GC.getInfoTypeForString(TACTICAL_FLAVOR_TYPES[i], true);
		int iDelta = eFlavor == NO_FLAVOR ? 0 : pFlavorManager->GetActiveFlavor(eFlavor) - pFlavorManager->GetBasePersonalityFlavor(eFlavor);
		flavors.iFlavor[i] = CvFlavorManager::ShiftFlavor(50, iDelta);
	}
}

// Resolves one search's flavors: the player's general vector, moved by the modifiers against the
// counterpart civ, the running operation, and the target's zone, plus the default for the search purpose.
STacticalFlavors TacticalAIHelpers::ResolveSearchFlavors(PlayerTypes ePlayer, const CvPlot* pTarget, SearchIntent eSearchIntent)
{
	STacticalFlavors flavors;
	GetGeneralTacticalFlavors(ePlayer, flavors);
	if (!MOD_VOX_TACTICAL_FLAVORS)
		return flavors;

	CvPlayer& kPlayer = GET_PLAYER(ePlayer);
	CvTacticalAnalysisMap* pZoneMap = kPlayer.GetTacticalAI()->GetTacticalAnalysisMap();
	// Use one snapshot for both the counterpart and city order.
	const CvMilitaryAI* military = kPlayer.GetMilitaryAI();
	const CvTacticalDominanceZone* pZone = NULL;
	if (pTarget && (military->HasTacticalFlavorModifiers() || military->HasCityTacticalFlavorModifiers()))
		pZone = pZoneMap->GetZoneByIDWithoutRefresh(pZoneMap->GetDominanceZoneIDWithoutRefresh(pTarget->GetPlotIndex()));

	// civ: the zone's owner if we are at war with it, otherwise the target plot's owner if we are at war with it
	const short* pCivModifier = NULL;
	if (military->HasTacticalFlavorModifiers() && pTarget)
	{
		PlayerTypes eZoneOwner = pZone ? pZone->GetOwner() : NO_PLAYER;
		if (eZoneOwner != NO_PLAYER && kPlayer.IsAtWarWith(eZoneOwner))
			flavors.iCounterpart = eZoneOwner;
		else if (pTarget->getOwner() != NO_PLAYER && kPlayer.IsAtWarWith(pTarget->getOwner()))
			flavors.iCounterpart = pTarget->getOwner();
		if (flavors.iCounterpart != NO_PLAYER)
			pCivModifier = military->GetTacticalFlavorModifiers((PlayerTypes)flavors.iCounterpart);
	}

	// operation: the innermost operation this player is running
	const short* pOperationModifier = NULL;
	int iOperationID = CvCurrentOperationScope::GetOperationID(ePlayer);
	if (iOperationID >= 0)
	{
		CvAIOperation* pOperation = kPlayer.getAIOperation(iOperationID);
		if (pOperation)
			pOperationModifier = pOperation->GetTacticalFlavorModifiers();
	}

	// Land and sea orders follow the city across zone rebuilds.
	const short* pZoneModifier = military->GetZoneTacticalFlavorModifiers(pZone);

	// Vox Deorum: the general RISK is already set, except in a replay of an older campaign that recorded a leader default as unset.
	if (ApplyFlavorModifiers(flavors.iFlavor, pCivModifier, pOperationModifier, pZoneModifier, eSearchIntent, true))
		flavors.bRiskSet = true;
	return flavors;
}

// Set accepted losses and minimum HP from RISK, or use the stock offense rules when flavors are off.
void TacticalAIHelpers::SetSearchRiskThresholds(PlayerTypes ePlayer, int iRisk, size_t nUnits)
{
	if (!MOD_VOX_TACTICAL_FLAVORS)
	{
		FlavorTypes eOffense = (FlavorTypes)GC.getInfoTypeForString("FLAVOR_OFFENSE");
		int iOffense = range(GET_PLAYER(ePlayer).GetGrandStrategyAI()->GetPersonalityAndGrandStrategy(eOffense), 0, 10);
		gDefaultUnitLossThreshold = (iOffense > 6 && nUnits > 6) ? 1 : 0;
		gMinHpForTactsim = 50 - 2 * iOffense;
		return;
	}
	gDefaultUnitLossThreshold = (iRisk >= 70 && nUnits > 6) ? 1 : 0;
	gMinHpForTactsim = 50 - iRisk / 5;
}

// Cache the city-threat credit of each visible enemy in the root's tactical plots.
// Reuse the danger map's possible attackers, then estimate each relevant unit/city pair once.
// Every root clears the cache; neutral HOLD_CITY does no danger queries or damage forecasts.
void TacticalAIHelpers::SetSearchCityFlavorTerms(const CvTacticalPosition* pRoot, PlayerTypes ePlayer)
{
	gCityThreatCredits.clear();
	if (pRoot->getFlavorWeight(STacticalFlavors::HOLD_CITY) <= 1000)
		return;

	CvPlayer& kPlayer = GET_PLAYER(ePlayer);
	const vector<CvTacticalPlot>& plots = pRoot->getTactPlots();
	vector<CvCity*> friendlyCities;
	for (size_t i = 0; i < plots.size(); ++i)
	{
		CvCity* pCity = plots[i].getPlot()->getPlotCity();
		if (pCity && pCity->getTeam() == kPlayer.getTeam())
			friendlyCities.push_back(pCity);
	}
	// An engagement without a friendly city in its tactical area has no city-threat work.
	if (friendlyCities.empty())
		return;

	for (size_t i = 0; i < plots.size(); ++i)
	{
		if (!plots[i].isEnemyCombatUnit())
			continue;
		const CvPlot* pPlot = plots[i].getPlot();
		// Stacked defenders can become targets after the first defender dies.
		for (int unit = 0; unit < pPlot->getNumUnits(); ++unit)
		{
			const CvUnit* pEnemy = pPlot->getUnitByIndex(unit);
			if (pEnemy && kPlayer.IsAtWarWith(pEnemy->getOwner()) && !pEnemy->isDelayedDeath() && pEnemy->GetCurrHitPoints() > 0)
				gCityThreatCredits[pEnemy->GetID()] = SCityThreatCredit(pEnemy->GetCurrHitPoints());
		}
	}
	if (gCityThreatCredits.empty())
		return;

	for (size_t city = 0; city < friendlyCities.size(); ++city)
	{
		CvCity* pCity = friendlyCities[city];
		vector<CvUnit*> attackers = kPlayer.GetPossibleAttackers(*pCity->plot(), kPlayer.getTeam());
		for (size_t i = 0; i < attackers.size(); ++i)
		{
			CvUnit* pEnemy = attackers[i];
			map<int, SCityThreatCredit>::iterator threat = gCityThreatCredits.find(pEnemy->GetID());
			if (threat == gCityThreatCredits.end())
				continue;
			int iAttackerDamage = 0;
			int iGarrisonDamage = 0;
			const CvPlot* pAttackerPlot = pCity->plot()->isAdjacent(pEnemy->plot()) ? pEnemy->plot() : NULL;
			int iCityDamage = GetSimulatedDamageFromAttackOnCity(pCity, pEnemy, pAttackerPlot,
				iAttackerDamage, iGarrisonDamage, true, 0, 0, 0, true);
			int iCredit = range(pRoot->getFlavorBonus(STacticalFlavors::HOLD_CITY, max(0, iCityDamage)), 0, TACTICAL_FLAVOR_ATTACK_SHIFT_LIMIT);
			threat->second.iCredit = max(threat->second.iCredit, iCredit);
		}
	}
	// Keep only enemies with credit, so a search without a threatened city leaves the map
	// empty and every attack skips the bonus.
	for (map<int, SCityThreatCredit>::iterator it = gCityThreatCredits.begin(); it != gCityThreatCredits.end(); )
	{
		if (it->second.iCredit <= 0)
			gCityThreatCredits.erase(it++);
		else
			++it;
	}
}

// Resets the pools and lookups every search starts from.
// Vox Deorum: not static, so policy walks can start from the same state.
void ResetEngagementState(PlayerTypes ePlayer)
{
	gCanConcealNearby = -1;
	//clean up from the last run, more if the player changed to limit memory usage
	gTactPosStorage.reset(eLastTactSimPlayer!=ePlayer);
	// The search can use a larger share of the pool when air search is on
	gTactPosStorage.setUsableSize(MOD_VOX_TACTICAL_AIR_SEARCH ? TACTSIM_POSITIONS_AIR_SEARCH : TACTSIM_POSITIONS);
	gSupportPosStorage.reset(eLastTactSimPlayer!=ePlayer);
	gAssignmentStorage.reset(eLastTactSimPlayer != ePlayer);
	eLastTactSimPlayer = ePlayer;

	gReachablePlotsLookup.clear();
	gSupportReachLookup.clear();
	gRangeAttackPlotsLookup.clear();
	gSafePlotCount.clear();
	gSafePlotTestBound.clear();
	gBadUnitsCount.clear();

	// Rebuilds the trade steps only when a route changed since the last search. The search's own routes are set
	// once the root is built.
	TacticalAIHelpers::UpdateTradeSteps();
	gSearchTradeRoutes.clear();
	gTradeScoreUnits.clear();
	gTradeStepThreats.clear();
	TacticalAIHelpers::ResetAirSearchCaches();
}

// Let the UI thread run between search steps. The caller decides how often.
static void YieldGameCoreLock()
{
#ifdef _WIN64
	// Headless games have no UI thread waiting for the lock.
	if (VP64HeadlessHost())
		return;
#endif
	if (!gDLL->HasGameCoreLock())
		return;
#if defined(_WIN64) && defined(VP64_SPEED_TRADE)
	VP64Trade::LockYield(); // the UI thread may change game state here, so the trade caches must know
#endif
	gDLL->ReleaseGameCoreLock();
	Sleep(1);
	gDLL->GetGameCoreLock();
}

// No progress rejection leaves no floor, and otherwise the plan must reach 80% of the highest rejected score.
static bool ReachesNoProgressFloor(int iScore, int iBestNoProgressScore)
{
	if (iBestNoProgressScore == INT_MIN)
		return true;
	// Judge progress relative to what the same roster earns by staying put.
	const int iAllowance = MOD_VOX_TACTICAL_AIR_SEARCH ? TacticalAIHelpers::GetStartingAirPatrolValue() : 0;
	iBestNoProgressScore -= iAllowance;
	return iScore - iAllowance >= (iBestNoProgressScore < 0 ? iBestNoProgressScore : 0.8 * iBestNoProgressScore);
}

// Adds the support moves to a finished plan that has any support unit or city support.
static void PlaceSupport(CvTacticalPosition& position, const vector<const CvUnit*>& ourUnits)
{
	if (position.HasSupport(DOMAIN_LAND) || position.HasSupport(DOMAIN_SEA) || position.HasCitySupport())
		TacticalAIHelpers::AddSupportMoves(position, ourUnits);
}

#if defined(MOD_IPC_CHANNEL)
// Vox Deorum: reports the winner, whose support is already placed, and then the next accepted plans in rank order.
static void CollectSearchCandidates(const vector<CvTacticalPosition*>& rankedPositions, int iMaxCandidates, int iBestNoProgressScore,
	const vector<const CvUnit*>& ourUnits, const CvTacticalPosition& winner, int iWinnerScore, vector<STacticalSearchCandidate>& candidates)
{
	for (int i = 0; i == 0 || (i < iMaxCandidates && i < (int)rankedPositions.size()); i++)
	{
		const int iScore = i == 0 ? iWinnerScore : rankedPositions[i]->getScoreTotal();
		if (i > 0)
		{
			if (!ReachesNoProgressFloor(iScore, iBestNoProgressScore))
				break;
			PlaceSupport(*rankedPositions[i], ourUnits);
		}
		candidates.push_back(STacticalSearchCandidate());
		candidates.back().iRank = i + 1;
		candidates.back().iScore = iScore;
		candidates.back().vAssignments = (i == 0 ? winner : *rankedPositions[i]).getAssignments();
	}
}
#endif

//try to find a combination of unit actions (move, attack etc) which does maximal damage to the enemy while exposing us to minimal risk
vector<STacticalAssignment> TacticalAIHelpers::FindBestUnitAssignments(
	const vector<CvUnit*>& vUnits, CvPlot* pTarget, eAggressionLevel eAggLvl, set<int>& unuseableUnits, bool bTargetDistanceRelevant, bool bReturnToStartPositions, int iSaveMovement,
	const STacticalFlavors& flavors, SearchIntent eSearchIntent, bool bPredictEscapes
#if defined(MOD_IPC_CHANNEL)
	, vector<STacticalSearchCandidate>* pCandidates, int iMaxCandidates
#endif
	)
{
#if defined(MOD_IPC_CHANNEL)
	// Vox Deorum: every search replaces the caller's ranked result, including when nothing is accepted.
	if (pCandidates != NULL)
		pCandidates->clear();
#endif

	/*
	abstract:

	----
	create tactical plots
	add all units with reachable plots
 
	create open position
	while (pop open positions)
	 if (make next assignments)
	  add children to open positions
	 else if (completed and legal)
	   add to completed positions

	return best completed position
	----

	units are position according to their attack range (melee has range 1 for this purpose)
	distance to enemy is main criterion, danger is secondary
	ranged attack are always possible; melee attacks are accepted or not depending on aggression level
	final confirmation whether an assignement is acceptable happens only at the end

	if aggression level is zero, we do not plan any attacks. only movement.
		if target is friendly, we try to stay within N plots around it with melee units covering ranged units.
		if target is hostile, we try to come close but no closer than N plots with melee units covering ranged units.
	*/

	vector<STacticalAssignment> result;
	if (vUnits.empty() || vUnits.front()==NULL || pTarget==NULL)
		return result;

	//meta parameters depending on difficulty setting
#if defined(MOD_IPC_CHANNEL)
	const CvHandicapInfo& search = GC.getGame().getTacticalSearchHandicap(vUnits.front()->getOwner()); // Vox Deorum: launch settings can replace these limits
#else
	const CvHandicapInfo& search = GC.getGame().getHandicapInfo();
#endif
	int iMaxBranches = range(search.getTacticalSimMaxBranches(),2,9); //cannot do more, else our ID scheme doesn't work
	int iMaxChoicesPerUnit = range(search.getTacticalSimMaxChoicesPerUnit(),2,9);
	int iMaxCompletedPositions = range(search.getTacticalSimMaxCompletedPositions(), 1, 4000);
	gCheckedPositions = 0;

	PlayerTypes ePlayer = vUnits.front()->getOwner();
	if (MOD_VOX_TACTICAL_AIR_SEARCH)
		GET_PLAYER(ePlayer).UpdateDangerPlotsIfDirty();
	TeamTypes ourTeam = GET_PLAYER(ePlayer).getTeam();

	static vector<CvTacticalPosition*> openPositionsHeap;
	static vector<CvTacticalPosition*> completedPositions;

#if defined(VPDEBUG)
	if (GC.getLogging() && GC.getAILogging())
	{
		CvString strMsg = CvString::format("simulating assignments around %d:%d with %d units, agg level %d", pTarget->getX(), pTarget->getY(), vUnits.size(), eAggLvl);
		for (size_t i = 0; i < vUnits.size(); i++)
			strMsg += CvString::format("; %d", vUnits[i]->GetID());

		GET_PLAYER(ePlayer).GetTacticalAI()->LogTacticalMessage(strMsg);

		// Assertions for critical conditions
		ASSERT(iMaxBranches >= 2 && iMaxBranches <= 9 && "Invalid branch count");
		ASSERT(iMaxChoicesPerUnit >= 2 && iMaxChoicesPerUnit <= 9 && "Invalid choices per unit");
	}
#endif

	ResetEngagementState(ePlayer); // Vox Deorum: shared with policy walks
	gTacticalSearchWidth = iMaxBranches;
	unuseableUnits.clear();

	// A caller that leaves the flavors unresolved gets the player's general flavors. RISK sets the
	// accepted losses and the minimum HP.
	STacticalFlavors searchFlavors = flavors;
	if (searchFlavors.iFlavor[STacticalFlavors::RISK] < 0)
		TacticalAIHelpers::GetGeneralTacticalFlavors(ePlayer, searchFlavors);
	// With the air search the thresholds are sized by the ground and naval participants only
	size_t nRiskUnits = vUnits.size();
	if (MOD_VOX_TACTICAL_AIR_SEARCH)
	{
		nRiskUnits = 0;
		for (size_t i = 0; i < vUnits.size(); i++)
			if (vUnits[i] && vUnits[i]->getDomainType() != DOMAIN_AIR)
				nRiskUnits++;
	}
	TacticalAIHelpers::SetSearchRiskThresholds(ePlayer, searchFlavors.iFlavor[STacticalFlavors::RISK], nRiskUnits);
	
	//set up the initial position
	CvTacticalPosition* initialPosition = gTactPosStorage.peekNext(); gTactPosStorage.consumeOne();
	if (!initialPosition)
		return result;

	// The root carries the flavor weights and the search intent for its children
	initialPosition->initFromScratch(ePlayer, eAggLvl, pTarget, bTargetDistanceRelevant, bReturnToStartPositions, iSaveMovement, searchFlavors, eSearchIntent);
	initialPosition->setPredictEscapes(bPredictEscapes);

	//the initial position absorbs all the tactical plots (up to the hard cap)
	//in the passes below; reserve up front so the setup never reallocates.
	//under address-space exhaustion the reallocation copy is exactly what
	//fails (see issue #13254). child positions inherit the same capacity.
	initialPosition->reservePlotStorage(vUnits.size());

	//first pass: make sure there are no duplicates and other invalid inputs
	vector<const CvUnit*> ourUnits;
	vector<int> unitXP;

	ourUnits.reserve(vUnits.size());
	unitXP.reserve(vUnits.size());

	for (size_t i = 0; i < vUnits.size(); i++)
	{
		CvUnit* pUnit = vUnits[i];

		//do not use a set for enforcing uniqueness - the iteration order would depend on memory address by default
		//unfortunately the simulation result sometimes seems to depend on the order of the units being processed ...
		if (std::find(ourUnits.begin(), ourUnits.end(), pUnit) != ourUnits.end())
			continue;

		//units outside of their native domain are a problem because they violate 1UPT. 
		//we accept them only if they are alone in the plot and only allow movement into the native domain.
		//exception: since we ignore garrisoned units for tactsim, we can still use units (ships) in cities if a (land) garrison is present
		if (pUnit && pUnit->canUseNow())
		{
			if (pUnit->isNativeDomain(pUnit->plot()) || pUnit->plot()->getNumUnits() == 1 || pUnit->plot()->isCity() ||
				(STacticalStopScope::UsesEmbarked() && pUnit->isEmbarked()))
			{
				ourUnits.push_back(vUnits[i]);
				unitXP.push_back(vUnits[i]->getExperienceTimes100());
			}
		}
	}

	if (ourUnits.empty())
		return result;

	//remember the median xp so that we can protect our experienced units over the rookies
	std::nth_element(unitXP.begin(), unitXP.begin() + unitXP.size()/2, unitXP.end());
	gMedianUnitXP = (unitXP[unitXP.size()/2]);

	//create the tactical plots around the target (up to distance 5)
	//not equivalent to the union of all reachable plots: we need to consider unreachable enemies as well!
	//some units may have their initial plots outside of this range but that's ok, we'll fix it later
	vector<CvPlot*> enemyPlots;
	for (int i = 0; i < RING_PLOTS[TACTICAL_COMBAT_MAX_TARGET_DISTANCE + 1]; i++)
	{
		CvPlot* pPlot = iterateRingPlots(pTarget, i);
		if (pPlot && pPlot->isVisible(ourTeam))
		{
			initialPosition->addTacticalPlot(pPlot, ourUnits);
			//need this for later
			if (pPlot->isEnemyUnit(initialPosition->getPlayer(), true, false))
				enemyPlots.push_back(pPlot);
		}
	}

	//second pass, ensure we have space to maneuver around our enemies
	//this might reveal new enemies but there has to be a line somewhere ...
	for (size_t j = 0; j < enemyPlots.size(); j++)
	{
		for (int i = RING0_PLOTS; i < RING_PLOTS[2]; i++)
		{
			CvPlot* pPlot = iterateRingPlots(enemyPlots[j], i);
			if (pPlot && pPlot->isVisible(ourTeam))
				initialPosition->addTacticalPlot(pPlot, ourUnits);
		}
	}

	//do this once before we start adding units
	initialPosition->countEnemiesAndCheckVisibility();

	//third pass, now that we know which units will be used, add them to the initial position
	vector<const CvUnit*> unitsLeftOut;
	for(vector<const CvUnit*>::const_iterator it=ourUnits.begin(); it!=ourUnits.end(); ++it)
	{
		const CvUnit* pUnit = *it;

		// An aircraft acts from its base plot, which needs a tactical plot of its own but no ring around it.
		// Without that plot it cannot take part.
		if (MOD_VOX_TACTICAL_AIR_SEARCH && pUnit->getDomainType() == DOMAIN_AIR)
		{
			initialPosition->addTacticalPlot(pUnit->plot(), ourUnits);
			if (initialPosition->getTactPlot(pUnit->plot()->GetPlotIndex()))
				initialPosition->addAvailableUnit(pUnit);
			continue;
		}

		if (initialPosition->addAvailableUnit(pUnit))
		{
			//make sure we know the immediate surroundings of every unit
			for (int j = 0; j < RING1_PLOTS; j++)
			{
				CvPlot* pPlot = iterateRingPlots(pUnit->plot(), j);
				if (pPlot)
					initialPosition->addTacticalPlot(pPlot, ourUnits);
			}
		}
		else if (pUnit->getDomainType() != DOMAIN_AIR)
			unitsLeftOut.push_back(pUnit);
	}

	//the plots were built expecting these units in the sim. they stay where they are, so they block their plots
	//like any other unit outside the sim. eg two units overstacked on a plot cannot end the turn there; without
	//this their plot looks empty and every new search plans the same failing move into it
	for (vector<const CvUnit*>::const_iterator it = unitsLeftOut.begin(); it != unitsLeftOut.end(); ++it)
	{
		CvTacticalPlot* pTactPlot = initialPosition->getTactPlotMutable((*it)->plot()->GetPlotIndex());
		if (pTactPlot)
			pTactPlot->addNonSimFriendlyUnit(*it);
	}

	gTactPosStorage.buildRootTactPlotSlots(*initialPosition, GC.getMap().numPlots());

	// A loaded ship's danger counts all its cargo, including aircraft that already acted or were not
	// recruited. Recorded before any scoring, and again once the cap has dropped units.
	if (MOD_VOX_TACTICAL_AIR_SEARCH)
		initialPosition->recordCarrierCargo();

	// Prepare city-threat credit after all root enemies are known, before any scoring.
	TacticalAIHelpers::SetSearchCityFlavorTerms(initialPosition, ePlayer);

	//find out which plot is frontline, second line etc
	initialPosition->refreshVolatilePlotProperties(true);

	//now associate our units with their initial plots (after we know the plot types)
	initialPosition->addInitialAssignments();

	//number of enemies influences how aggressive we can be
	//note that for defensive positioning we do not require any enemies to be nearby
	initialPosition->countEnemiesAndCheckVisibility();

	//small performance optimization
	initialPosition->setFirstInterestingAssignment(initialPosition->getAssignments().size());

	// The routes this search can intercept or guard, and the root's trade score, before the unit cap ranks units by
	// their best move. A dropped unit stays on its plot, so the drop leaves the root's trade score as it is.
	TacticalAIHelpers::SetSearchTradeRoutes(initialPosition, ePlayer);

	// Choose the support movers while every unit is still admitted, before anything scores an attack
	initialPosition->chooseSupportUnits(ourUnits);

	//around 15 units everything becomes slow so don't use too many
	// The cap is 19 with the air search, where each group of interchangeable aircraft counts once
	initialPosition->dropSuperfluousUnits(TacticalAIHelpers::GetTactSimMaxUnits());

	// Aircraft the cap dropped are now untracked cargo
	if (MOD_VOX_TACTICAL_AIR_SEARCH)
		initialPosition->recordCarrierCargo();

	openPositionsHeap.clear();
	completedPositions.clear();
	size_t iUsedPositions = 0;
	// A candidate rejected only for lack of progress sets the score an accepted plan must reach.
	int iBestNoProgressScore = INT_MIN;

	//don't need to call make_heap for a single element
	openPositionsHeap.push_back(initialPosition);

	//initially we go breadth-first, later switch to depth-first
	CvTacticalPosition::PrPositionSortHeapGeneration heapSort(false);

	cvStopWatch timer("tactsim", NULL, 0, true);
	timer.StartPerfTest();
	while (!openPositionsHeap.empty())
	{
		pop_heap( openPositionsHeap.begin(), openPositionsHeap.end(), heapSort);
		CvTacticalPosition* current = openPositionsHeap.back();

		//switch our strategy?
		if (!heapSort.bDepthFirst && current->getGeneration() > TACTSIM_BREADTH_FIRST_GENERATIONS)
		{
			heapSort.bDepthFirst = true;
			make_heap(openPositionsHeap.begin(), openPositionsHeap.end(), heapSort);
			//pick again after re-sorting
			continue;
		}
		else
			//go on with the selected position, remove it from the heap
			openPositionsHeap.pop_back();

		//just pick the "best" move in depth first mode
		int iMaxBranchesNow = heapSort.bDepthFirst ? 1 : iMaxBranches;
		//allow two moves per unit in case one is invalid
		int iMaxChoicesPerUnitNow = heapSort.bDepthFirst ? 2 : iMaxChoicesPerUnit;

		//here the magic happens!
		current->makeNextAssignments(iMaxBranchesNow, iMaxChoicesPerUnitNow, gTactPosStorage, openPositionsHeap, completedPositions, heapSort, ourUnits, &iBestNoProgressScore);

		int iOldPauseCount = iUsedPositions / 500;
		iUsedPositions += current->getChildren().size();
		int iNewPauseCount = iUsedPositions / 500;

		//at some point we have seen enough good positions to pick one
		if (completedPositions.size() > (size_t)iMaxCompletedPositions)
			break;

		//be a good citizen and let the UI run in between ... stupid design
		if (iOldPauseCount != iNewPauseCount)
			YieldGameCoreLock();

		//did we run out of resources?
		//this typically happens if there are only invalid positions to be found ...
		if (gTactPosStorage.peekNext() == NULL)
		{
			timer.EndPerfTest();
			int iStartingUnits = initialPosition->GetNumAvailableUnits();

			std::stringstream ss;
			ss << "warning: tactsim abandoned after, " << std::setprecision(3) << timer.GetDeltaInSeconds() << " s, " <<
				completedPositions.size() << " completed, " <<
				openPositionsHeap.size() << " open, " <<
				iUsedPositions << " processed, " <<
				iStartingUnits << " starting units, " <<
				current->GetNumAvailableUnits() << " remaining units";
				CUSTOMLOG(ss.str().c_str());
			break;
		}

		// an expanded position keeps only what its descendants and the support search
		// read. The root stays whole because later steps look up the start state there.
		if (current != initialPosition)
			gTactPosStorage.releaseScratch(current);
	}
	timer.EndPerfTest();
	int durationMs = int(timer.GetDeltaInSeconds() * 1000);

	if (completedPositions.empty())
	{
		//bad but maybe we can recover ... we should have picked BLOCKED moves for impossible units but that doesn't always happen
		//since search breadth is limited and it only turns out at the end whether a chosen move was actually impossible
		//the next best thing is to try again without the problematic units
		for (map<int,int>::const_iterator i = gBadUnitsCount.begin(); i != gBadUnitsCount.end(); ++i)
			unuseableUnits.insert(i->first);
	}
	else
	{
#if defined(MOD_IPC_CHANNEL)
		// Vox Deorum: rank the plans when alternatives are requested. Equivalent positions keep their order, so the winner is the same.
		if (pCandidates && iMaxCandidates > 1)
			std::stable_sort(completedPositions.begin(), completedPositions.end(), CvTacticalPosition::PrPositionSortArrayTotalScore());
#endif
		//good case, pick the best one
		//need the predicate, else we compare the pointers by address!
		CvTacticalPosition* pBestPosition = *std::min_element(completedPositions.begin(), completedPositions.end(), CvTacticalPosition::PrPositionSortArrayTotalScore());
		const int iBestScore = pBestPosition->getScoreTotal();

		// Compare before support placement; a declined search leaves its participants available.
		if (ReachesNoProgressFloor(iBestScore, iBestNoProgressScore))
		{
			PlaceSupport(*pBestPosition, ourUnits);
			result = pBestPosition->getAssignments();
#if defined(MOD_IPC_CHANNEL)
			// Vox Deorum: a teacher search also reports the plans behind the winner.
			if (pCandidates)
				CollectSearchCandidates(completedPositions, iMaxCandidates, iBestNoProgressScore, ourUnits, *pBestPosition, iBestScore, *pCandidates);
#endif
		}
	}

	if(GC.getLogging() && GC.getAILogging())
	{
		{
			GET_PLAYER(ePlayer).GetTacticalAI()->LogTacticalMessage(CvString::format("tactsim around (%d:%d) with agg %d finished in %d ms. started with %d units and %d enemies on %d plots. used %d positions, %d completed.",
				pTarget->getX(),pTarget->getY(), eAggLvl, durationMs, initialPosition->GetNumAvailableUnits(), initialPosition->getNumEnemies(), initialPosition->getNumPlots(), iUsedPositions, completedPositions.size()));
		}

		//debug dump
#if defined(MOD_CORE_DEBUGGING)
		if (gCurrentUnitToTrack == -1)
		{
			ofstream out("c:\\temp\\positionscores.csv", std::ios::app);
			if (out)
			{
				for (int i = 0; i < gTactPosStorage.getSize(); i++)
				{
					CvTacticalPosition* pos = gTactPosStorage.first() + i;
					bool isComplete = pos->isEarlyFinish() || pos->isExhausted();
					out << pos->getID() << "," << pos->getScoreLastRound() << "," << pos->getScoreTotal() << "," << (isComplete ? 1:0) << ";";
				}
				out << std::endl;
			}
			out.close();
		}
#endif
	}


#if defined(VPDEBUG)
	// Additional debug info
	char szDebugInfo[256];
	sprintf_s(szDebugInfo, "TacticalAI: Target (%d,%d), Units %lu, Agg %d, Enemies %d, Checked Positions %d, Used %d, Completed %lu, Bad Units %lu, %d ms, Player %d\n",
		pTarget->getX(), pTarget->getY(), (unsigned long)vUnits.size(), eAggLvl, initialPosition->getNumEnemies(), gCheckedPositions, iUsedPositions, (unsigned long)completedPositions.size(), (unsigned long)unuseableUnits.size(), durationMs, ePlayer);
	OutputDebugString(szDebugInfo);
#endif

	return result;
}

// Validates every unit an assignment could move, including a swap partner.
static bool AllowsTacticalAssignment(PlayerTypes ePlayer, const vector<STacticalAssignment>& assignments, size_t i,
	const CvUnit& unit, const CvPlot& destination, const STacticalMovementGate& gate)
{
	const STacticalAssignment& row = assignments[i];
	if (!gate.Allows(unit, *unit.plot()))
		return false;
	switch (row.eAssignmentType)
	{
	case A_MOVE_SWAP:
	{
		if (i + 1 >= assignments.size() || assignments[i + 1].eAssignmentType != A_MOVE_SWAP_REVERSE)
			return false;
		const CvUnit* pOther = GET_PLAYER(ePlayer).getUnit(assignments[i + 1].iUnitID);
		// The swap mission moves both units only when both arrive this turn, and neither walk stops for a reveal,
		// so the two end plots are the only stops to check, at any distance.
		if (!pOther || pOther->plot() != &destination || !gate.Allows(*pOther, *unit.plot()))
			return false;
		// The swap mission picks its partner from the destination's stack.
		for (int j = 0; j < destination.getNumUnits(); j++)
		{
			const CvUnit* pCandidate = destination.getUnitByIndex(j);
			if (pCandidate != pOther && pCandidate->IsCombatUnit() && pCandidate->getDomainType() == unit.getDomainType() &&
				pCandidate->ReadyToSwap())
				return false;
		}
		return gate.Allows(unit, destination);
	}
	case A_MOVE:
	case A_MOVE_FORCED:
	case A_CAPTURE:
	case A_MELEEATTACK:
	case A_MELEEKILL:
	case A_MELEEKILL_NO_ADVANCE:
		return gate.Allows(unit, destination);
	default:
		return true;
	}
}

// A wounded unit may still need to move to a healing tile.
static bool ShouldProcessHeldUnit(const CvUnit& unit)
{
	return !unit.shouldHeal(false) || unit.getMoves() == 0 || unit.isBarbarian();
}

// Vox Deorum: only scalar state survives a mission, which can delete a unit.
struct STacticalUnitBefore
{
	PlayerTypes owner;
	int id;
	int plot;
	int moves;
	int attacks;
};

// Vox Deorum: sample actual counters rather than the assignment's predictions.
static STacticalUnitBefore GetUnitSnapshot(const CvUnit& unit)
{
	STacticalUnitBefore before = { unit.getOwner(), unit.GetID(), unit.plot()->GetPlotIndex(),
		unit.getMoves(), unit.getNumAttacksMadeThisTurn() };
	return before;
}

// Vox Deorum: what a pillage can change on a tile.
struct STacticalTileBefore
{
	ImprovementTypes improvement;
	RouteTypes route;
	bool improvementPillaged;
	bool routePillaged;
};

// Vox Deorum: sample the tile a unit is about to pillage.
static STacticalTileBefore GetTileSnapshot(const CvPlot& plot)
{
	STacticalTileBefore before = { plot.getImprovementType(), plot.getRouteType(), plot.IsImprovementPillaged(), plot.IsRoutePillaged() };
	return before;
}

// Vox Deorum: did a pillage change the tile?
static bool HasTileChanged(const STacticalTileBefore& before, const CvPlot& plot)
{
	return plot.getImprovementType() != before.improvement || plot.getRouteType() != before.route ||
		plot.IsImprovementPillaged() != before.improvementPillaged || plot.IsRoutePillaged() != before.routePillaged;
}

// Vox Deorum: read any surviving counters, even for a unit awaiting removal.
static bool MeasureUnitMovement(const STacticalUnitBefore& before, STacticalUnitEffect& result, int* attacks)
{
	const CvUnit* unit = GET_PLAYER(before.owner).getUnit(before.id);
	result.iOwner = before.owner;
	result.iUnitID = before.id;
	result.iFromPlot = before.plot;
	result.iToPlot = unit && !unit->isDelayedDeath() && !unit->IsDead() && unit->plot() ? unit->plot()->GetPlotIndex() : -1;
	result.iMovesSpent = unit ? max(0, before.moves - unit->getMoves()) : -1;
	if (attacks)
		*attacks = unit ? max(0, unit->getNumAttacksMadeThisTurn() - before.attacks) : -1;
	return result.iMovesSpent > 0 || (result.iToPlot >= 0 && result.iToPlot != before.plot);
}

// Vox Deorum: keep partial effects independently of the mission's expected outcome.
static void RecordTacticalAction(STacticalExecutionReport& report, size_t row, eUnitAssignmentType type,
	const STacticalUnitBefore& before, const STacticalUnitEffect& partner, bool pillaged, bool escaped)
{
	STacticalActionEffect action;
	action.iRow = row;
	action.partner = partner;
	bool moved = MeasureUnitMovement(before, action.actor, &action.iAttacksSpent);
	switch (type)
	{
	case A_MOVE:
	case A_MOVE_FORCED:
	case A_CAPTURE:
	case A_MOVE_SWAP:
		if (!moved && partner.iUnitID < 0)
			return;
		break;
	case A_PILLAGE:
		if (!pillaged && action.actor.iMovesSpent <= 0)
			return;
		break;
	case A_USE_POWER:
		if (action.actor.iToPlot >= 0 && action.actor.iMovesSpent <= 0)
			return;
		break;
	case A_RANGEATTACK:
	case A_RANGEKILL:
	case A_MELEEATTACK:
	case A_MELEEKILL:
	case A_MELEEKILL_NO_ADVANCE:
	case A_AIRSWEEP:
		// Vox Deorum: a confirmed escape is an action even when it cost the attacker neither moves nor attacks.
		if (!escaped && action.actor.iToPlot >= 0 && action.actor.iMovesSpent <= 0 && action.iAttacksSpent <= 0)
			return;
		break;
	default:
		return;
	}
	report.actions.push_back(action);
}

// Marks units done after plan completion or a formation refusal.
static void FinishTacticalAssignments(PlayerTypes ePlayer, const vector<int>& finishedUnits)
{
	for (vector<int>::const_iterator it = finishedUnits.begin(); it != finishedUnits.end(); ++it)
		GET_PLAYER(ePlayer).GetTacticalAI()->UnitProcessed(*it);
}

// Checks whether any later assignment targets the given plot.
static bool LaterRowsDependOnPlot(const vector<STacticalAssignment>& vAssignments, size_t iIndex, int iPlotIndex)
{
	for (size_t j = iIndex + 1; j < vAssignments.size(); j++)
	{
		if (vAssignments[j].iToPlotIndex == iPlotIndex)
			return true;
	}
	return false;
}

bool TacticalAIHelpers::ExecuteUnitAssignments(PlayerTypes ePlayer, const std::vector<STacticalAssignment>& vAssignments, size_t* pnAssignmentsConsumed,
	STacticalMovementGate* pGate, const STacticalAssignment** pEscaped
#if defined(MOD_IPC_CHANNEL)
	, STacticalExecutionReport* pReport // Vox Deorum: optional replay facts
#endif
	)
{
	if (pEscaped)
		*pEscaped = NULL;
	if (pReport)
	{
		pReport->SetStop(TACTICAL_COMPLETED, size_t(-1));
		pReport->actions.clear();
		pReport->processedUnits.clear();
	}

	static const BuildTypes eCitadel = (BuildTypes)GC.getInfoTypeForString("BUILD_CITADEL");
	static const BuildTypes eOrdo = MOD_BALANCE_VP ? (BuildTypes)GC.getInfoTypeForString("BUILD_ORDO") : NO_BUILD;
	static const BuildTypes eIsibaya = MOD_BALANCE_VP ? (BuildTypes)GC.getInfoTypeForString("BUILD_ISIBAYA") : NO_BUILD;

	// A skipped row counts as run, and so does a row whose precondition held, even if its outcome failed
	if (pnAssignmentsConsumed)
		*pnAssignmentsConsumed = 0;

	//take the assigned moves one by one and try to execute them faithfully. 
	//may fail if a melee kill unexpectedly happens or does not happen

	vector<int> heldUnits; // A later attack can delete a unit, so keep IDs.
	vector<int> patrols;
	vector<int> finishedUnits;
	vector<int> partialFinishes; // only a formation refusal commits earlier finishes

	for (size_t i = 0; i < vAssignments.size(); i++)
	{
		if (pnAssignmentsConsumed)
			*pnAssignmentsConsumed = i;
		// Restart markers have no plots or mission. Only a confirmed withdrawal reaches its marker.
		if (vAssignments[i].eAssignmentType == A_RESTART)
		{
			if (pEscaped && i && vAssignments[i-1].escape && vAssignments[i-1].iEscapePlotIndex < 0)
				*pEscaped = &vAssignments[i-1];
			if (pReport)
				pReport->SetStop(TACTICAL_RESTART, i);
			return false;
		}
		CvUnit* pUnit = GET_PLAYER(ePlayer).getUnit(vAssignments[i].iUnitID);
		//be extra careful with the unit here, if we capture cities and liberate them strange instakills can happen
		//so we need to guess whether the pointer is still valid
		// With the air search this also covers aircraft killed by an interception or a sweep earlier in the stream
		if (!pUnit || pUnit->isDelayedDeath() || (MOD_VOX_TACTICAL_AIR_SEARCH && pUnit->IsDead()) || pUnit->plot()==NULL)
		{
			// A skipped actor cannot confirm a withdrawal for the next restart.
			if (vAssignments[i].escape)
			{
				if (pReport)
					pReport->SetStop(TACTICAL_FAILED, i);
				return false;
			}
			continue;
		}

		CvPlot* pFromPlot = GC.getMap().plotByIndexUnchecked(vAssignments[i].iFromPlotIndex);
		CvPlot* pToPlot = GC.getMap().plotByIndexUnchecked(vAssignments[i].iToPlotIndex);

		// Check Gather stops against the current board.
		if (pGate && !AllowsTacticalAssignment(ePlayer, vAssignments, i, *pUnit, *pToPlot, *pGate))
		{
			if (pReport)
			{
				pReport->SetStop(TACTICAL_FORMATION_REFUSED, i);
				pReport->processedUnits = partialFinishes;
			}
			FinishTacticalAssignments(ePlayer, partialFinishes);
			return false;
		}

		//abort movement and retry if we find eg an enemy submarine
		int iMoveflags = CvUnit::MOVEFLAG_IGNORE_DANGER | CvUnit::MOVEFLAG_NO_STOPNODES | CvUnit::MOVEFLAG_ABORT_IF_NEW_ENEMY_REVEALED;
		// Gather adds the army's corridor limits.
		if (pGate)
			iMoveflags |= pGate->MoveFlags(*pUnit);
		bool bPrecondition = false;
		bool bPostcondition = false;
		bool bUnexpectedRangedKill = false;
		bool bUnexpectedEscape = false;
		bool bWithdrew = false; // Vox Deorum: kept for the execution report

		CvUnit* pEnemy = NULL;

		// Vox Deorum: sample only potential actions. Holds can consume moves without making progress.
		STacticalUnitBefore before;
		STacticalUnitEffect partner;
		bool pillaged = false;
		const eUnitAssignmentType type = vAssignments[i].eAssignmentType;
		const bool observe = pReport && type != A_INITIAL && type != A_FINISH_TEMP && type != A_MOVE_DOUBLE &&
			type != A_WAIT && type != A_MOVE_SWAP_REVERSE && type != A_HEAL && type != A_FINISH &&
			type != A_BLOCKED && type != A_RESTART && type != A_AIRPATROL;
		if (observe)
		{
			before = GetUnitSnapshot(*pUnit);
			const STacticalUnitEffect absent = { -1, -1, -1, -1, -1 };
			partner = absent;
		}

		switch (type)
		{
		case A_INITIAL:
		case A_FINISH_TEMP:
		case A_MOVE_DOUBLE:
		case A_WAIT:
			continue; //skip this!
			break;
		case A_MOVE:
		case A_MOVE_FORCED:
		case A_CAPTURE:
			pUnit->ClearPathCache(); //make sure there's no stale path which coincides with our target
			bPrecondition = pUnit->canMove() && (pUnit->plot() == pFromPlot) && !(pToPlot->isEnemyUnit(ePlayer,true,true) || pToPlot->isEnemyCity(*pUnit)); //no enemy
			if (bPrecondition && pGate)
				bPrecondition = pUnit->GeneratePath(pToPlot, iMoveflags, 0) &&
					pUnit->GetPathEndFirstTurnPlot() == pToPlot && pGate->CommitTacticalPath(*pUnit);
#ifdef TACTDEBUG
			if (bPrecondition)
			{
				//see if we can indeed reach the target plot this turn ... 
				pUnit->ClearPathCache(); 
				if (!pUnit->GeneratePath(pToPlot, iMoveflags) || pUnit->GetPathEndFirstTurnPlot() != pToPlot)
					OutputDebugString("ouch, pathfinding problem\n");
			}
#endif
			if (bPrecondition)
				pUnit->PushMission(CvTypes::getMISSION_MOVE_TO(), pToPlot->getX(), pToPlot->getY(), iMoveflags, false, false, MISSIONAI_OPMOVE);

			//movement may indeed fail if we stumble upon an invisible unit!
			bPostcondition = (pUnit->plot() == pToPlot);

#ifdef TACTDEBUG
			//check this only for moves, eg melee kills can fail this check because the pathfinder assumes attacks end the turn!
			if (vAssignments[i].iRemainingMoves != pUnit->getMoves() && bPostcondition)
				OutputDebugString("ouch, inconsistent movement points\n");
#endif
			break;
		case A_MOVE_SWAP:
			pUnit->ClearPathCache(); //make sure there's no stale path which coincides with our target
			bPrecondition = (pUnit->plot() == pFromPlot) && !(pToPlot->isEnemyUnit(ePlayer,true,true) || pToPlot->isEnemyCity(*pUnit)); //no enemy
			if (bPrecondition)
			{
				// Vox Deorum: path checks can make the mission skip the first ready partner.
				vector<STacticalUnitBefore> candidates;
				if (observe)
				{
					for (int j = 0; j < pToPlot->getNumUnits(); ++j)
					{
						const CvUnit* candidate = pToPlot->getUnitByIndex(j);
						if (candidate != pUnit && candidate->IsCombatUnit() && candidate->getDomainType() == pUnit->getDomainType())
							candidates.push_back(GetUnitSnapshot(*candidate));
					}
				}
				pUnit->PushMission(CvTypes::getMISSION_SWAP_UNITS(), pToPlot->getX(), pToPlot->getY(), iMoveflags, false, false, MISSIONAI_OPMOVE);
				for (size_t j = 0; j < candidates.size(); ++j)
				{
					STacticalUnitEffect effect;
					if (MeasureUnitMovement(candidates[j], effect, NULL))
					{
						partner = effect;
						break;
					}
				}
			}
			bPostcondition = (pUnit->plot() == pToPlot); //plot changed
			break;
		case A_MOVE_SWAP_REVERSE:
			//nothing to do, this is just a dummy which always occurs after MOVE_SWAP for bookkeeping
			bPrecondition = (pUnit->plot() == pToPlot);
			bPostcondition = (pUnit->plot() == pToPlot);
			break;
		case A_RANGEATTACK:
		{
			bool bCityBefore = pToPlot->isEnemyCity(*pUnit);
			bool bUnitBefore = pToPlot->isEnemyUnit(ePlayer, true, true);
			bPrecondition = (pUnit->plot() == pFromPlot) && (bCityBefore || bUnitBefore); //enemy present
			pEnemy = pToPlot->getBestDefender(NO_PLAYER, ePlayer, pUnit);
			const IDInfo kEnemy = pEnemy ? IDInfo(pEnemy->getOwner(), pEnemy->GetID()) : IDInfo();
			if (bPrecondition)
				pUnit->PushMission(CvTypes::getMISSION_RANGE_ATTACK(), pToPlot->getX(), pToPlot->getY());
			const bool bCitySurvived = !bCityBefore || pToPlot->isEnemyCity(*pUnit);
			const CvUnit* pEnemyAfter = bUnitBefore && !kEnemy.isInvalid() ? ::GetPlayerUnit(kEnemy) : NULL;
			bPostcondition = bCitySurvived && (!bUnitBefore || (pEnemyAfter && !pEnemyAfter->IsDead())); //enemy should survive
			// Air strikes share this row type. An interceptor makes their kills uncertain, so they surprise more often.
			bUnexpectedRangedKill = bPrecondition && bCitySurvived && bUnitBefore && !kEnemy.isInvalid() && !bPostcondition;
			break;
		}
		case A_RANGEKILL:
			bPrecondition = (pUnit->plot() == pFromPlot) && pToPlot->isEnemyUnit(ePlayer,true,true); //defending unit present. does not apply to cities
			pEnemy = pToPlot->getBestDefender(NO_PLAYER, ePlayer, pUnit);
			if (bPrecondition)
				pUnit->PushMission(CvTypes::getMISSION_RANGE_ATTACK(), pToPlot->getX(), pToPlot->getY());
			bPostcondition = pEnemy && pEnemy->IsDead(); //defending unit is gone
			break;
		case A_MELEEATTACK:
			//a withdrawal leaves the defender alive on another plot
			if (vAssignments[i].escape)
			{
				const STacticalAssignment& row = vAssignments[i];
				const IDInfo kDefender(row.escapeOwner, row.escapeID);
				const CvUnit* pDefender = ::GetPlayerUnit(kDefender);
				bPrecondition = pUnit->plot() == pFromPlot && pDefender && pDefender == pToPlot->getBestDefender(NO_PLAYER, ePlayer, pUnit);
				if (bPrecondition)
				{
					pUnit->PushMission(CvTypes::getMISSION_MOVE_TO(), pToPlot->getX(), pToPlot->getY());
					pDefender = ::GetPlayerUnit(kDefender);
					//check the identified defender's live withdrawal separately from the attacker's endpoint
					bWithdrew = pDefender && !pDefender->IsDead() && !pDefender->isDelayedDeath() && pDefender->plot() && pDefender->plot() != pToPlot;
					const bool bExpectedAttacker = (row.escape != STacticalAssignment::STAY && pUnit->plot() == pToPlot) ||
						(row.escape != STacticalAssignment::ADVANCE && pUnit->plot() == pFromPlot);
					bPostcondition = bWithdrew && bExpectedAttacker;
					//the rest of the plan counted on the predicted attacker and defender plots
					bUnexpectedEscape = bWithdrew && (!bExpectedAttacker ||
						(row.iEscapePlotIndex >= 0 && pDefender->plot()->GetPlotIndex() != row.iEscapePlotIndex));
				}
				break;
			}
			bPrecondition = (pUnit->plot() == pFromPlot) && (pToPlot->isEnemyUnit(ePlayer,true,true) || pToPlot->isEnemyCity(*pUnit)); //enemy present
			if (bPrecondition)
				pUnit->PushMission(CvTypes::getMISSION_MOVE_TO(), pToPlot->getX(), pToPlot->getY());
			bPostcondition = (pUnit->plot() == pFromPlot) && (pToPlot->isEnemyUnit(ePlayer,true,true) || pToPlot->isEnemyCity(*pUnit)); //enemy still present
			break;
		case A_MELEEKILL:
		case A_MELEEKILL_NO_ADVANCE:
		{
			bPrecondition = (pUnit->plot() == pFromPlot) && (pToPlot->isEnemyUnit(ePlayer, true, true) || pToPlot->isEnemyCity(*pUnit)); //enemy present
			CvCity* pCity = pToPlot->getPlotCity();
			CvUnit* pEnemy = pToPlot->getBestDefender(NO_PLAYER, ePlayer, pUnit);
			//the attack can delete the defender: when we take the city and move in, CvUnit::setXY kills the garrison
			//at once (kill(false)), so afterwards look it up again by ID instead of using the pointer
			const IDInfo kEnemy = pEnemy ? IDInfo(pEnemy->getOwner(), pEnemy->GetID()) : IDInfo();
			bool bCityKill = false;
			bool bUnitKill = false;
			//because of randomness in previous combat results, it may happen that we cannot actually kill the enemy
			if (bPrecondition)
			{
				int iDamageDealt = 0;
				int iDamageReceived = 0;
				int iGarrisonDamageDealt = 0;
				if (pToPlot->isEnemyCity(*pUnit))
				{
					iDamageDealt = TacticalAIHelpers::GetSimulatedDamageFromAttackOnCity(pCity, pUnit, pUnit->plot(), iDamageReceived, iGarrisonDamageDealt);
					if (iDamageDealt >= (pCity->GetMaxHitPoints() - pCity->getDamage()))
						bCityKill = true;
					if (pEnemy && (bCityKill || iGarrisonDamageDealt >= pEnemy->GetCurrHitPoints()))
						bUnitKill = true;
				}
				else
				{
					iDamageDealt = TacticalAIHelpers::GetSimulatedDamageFromAttackOnUnit(pEnemy, pUnit, pEnemy->plot(), pUnit->plot(), iDamageReceived);
					if (iDamageDealt >= pEnemy->GetCurrHitPoints())
						bUnitKill = true;
				}
			}

			if (bPrecondition)
				pUnit->PushMission(CvTypes::getMISSION_MOVE_TO(), pToPlot->getX(), pToPlot->getY());

			//because of randomness in previous combat results, it may happen that we cannot actually kill the enemy
			if (vAssignments[i].eAssignmentType == A_MELEEKILL)
			{
				bPostcondition = pUnit->plot() == pToPlot; //advanced into enemy plot
			}
			else
			{
				bPostcondition = pUnit->plot() == pFromPlot;
			}
			if (bPostcondition && bUnitKill)
			{
				CvUnit* pEnemyAfter = ::GetPlayerUnit(kEnemy);
				bPostcondition = !pEnemyAfter || pEnemyAfter->IsDead(); //defending unit is dead or gone
			}
			break;
		}
		case A_AIRSWEEP:
			// A sweep flies if it meets an interceptor over the target, or if it damages a unit we can see there or next
			// to it. Otherwise the row is skipped. Its outcome never fails the plan.
			bPrecondition = true;
			bPostcondition = true;
			if (pUnit->plot() == pFromPlot && pUnit->canAirSweepAt(pToPlot->getX(), pToPlot->getY()) &&
				(pToPlot->GetBestInterceptor(ePlayer, pUnit) != NULL || TacticalAIHelpers::HasVisibleGroundSweepTarget(pUnit, pToPlot)))
				pUnit->PushMission(CvTypes::getMISSION_AIR_SWEEP(), pToPlot->getX(), pToPlot->getY());
			break;
		case A_PILLAGE:
		{
			// Vox Deorum: a free pillage can damage or remove an improvement or route.
			STacticalTileBefore tile;
			if (observe)
				tile = GetTileSnapshot(*pUnit->plot());
			pUnit->PushMission(CvTypes::getMISSION_PILLAGE());
			if (observe)
				pillaged = HasTileChanged(tile, *GC.getMap().plotByIndexUnchecked(before.plot));
			bPrecondition = true;
			bPostcondition = true;
			break;
		}
		case A_USE_POWER:
			bPrecondition = true;
			bPostcondition = true;
			if (eOrdo != NO_BUILD && pUnit->canBuild(pUnit->plot(), eOrdo))
				pUnit->PushMission(CvTypes::getMISSION_BUILD(), eOrdo);
			else if (eIsibaya != NO_BUILD && pUnit->canBuild(pUnit->plot(), eIsibaya))
				pUnit->PushMission(CvTypes::getMISSION_BUILD(), eIsibaya);
			else if (pUnit->canBuild(pUnit->plot(), eCitadel))
				pUnit->PushMission(CvTypes::getMISSION_BUILD(), eCitadel);
			else if (pUnit->canRepairFleet(pUnit->plot()))
				pUnit->PushMission(CvTypes::getMISSION_REPAIR_FLEET());
			else
				bPrecondition = false;
			break;
		case A_AIRPATROL:
			// Leave the fighter available if any later action interrupts the plan.
			patrols.push_back(pUnit->GetID());
			continue;
		case A_HEAL:
		case A_FINISH:
			if (vAssignments[i].eMoveType == MS_AIR)
			{
				// An aircraft that did not act pushes no mission and stays available, for example for patrols.
				// One that has used up its attacks or its moves is done for the turn.
				if (pUnit->getMoves() <= 0 || (pUnit->getNumAttacksMadeThisTurn() > 0 && pUnit->isOutOfAttacks()))
				{
					finishedUnits.push_back(pUnit->GetID());
					if (pGate) partialFinishes.push_back(pUnit->GetID());
				}
				bPrecondition = true;
				bPostcondition = true;
				break;
			}
			pUnit->PushMission(CvTypes::getMISSION_SKIP());
			// A unit can have both a heal and a finish order.
			if (std::find(heldUnits.begin(), heldUnits.end(), pUnit->GetID()) == heldUnits.end())
				heldUnits.push_back(pUnit->GetID());
			// Keep this decision in case the formation refuses a later row.
			if (pGate && ShouldProcessHeldUnit(*pUnit))
				partialFinishes.push_back(pUnit->GetID());
			bPrecondition = true;
			bPostcondition = true;
			break;
		case A_BLOCKED:
			// A blocked aircraft is left alone
			if (vAssignments[i].eMoveType != MS_AIR)
				pUnit->PushMission(CvTypes::getMISSION_SKIP());
			//do not mark the unit as processed, it can be reused for other tasks!
			bPrecondition = true;
			bPostcondition = true;
			break;
		case A_RESTART:
			break; // handled before actor and plot lookup
		}

		// Vox Deorum: a failed or yielding row may already have changed the board.
		if (observe && bPrecondition)
			RecordTacticalAction(*pReport, i, type, before, partner, pillaged, bWithdrew);

		// Count the row for the operational loop once its precondition held
		if (pnAssignmentsConsumed && bPrecondition)
			*pnAssignmentsConsumed = i + 1;

		// Even a move whose postcondition failed may have revealed a new threat.
		if (pGate && bPrecondition && vAssignments[i].eAssignmentType != A_MOVE_SWAP_REVERSE && pGate->AfterAction())
		{
			if (pReport)
				pReport->SetStop(TACTICAL_YIELDED, i + (type == A_MOVE_SWAP && bPostcondition ? 2 : 1));
			if (pnAssignmentsConsumed && vAssignments[i].eAssignmentType == A_MOVE_SWAP && bPostcondition)
				*pnAssignmentsConsumed = i + 2;
			if (!bPostcondition && (vAssignments[i].eAssignmentType == A_MOVE || vAssignments[i].eAssignmentType == A_MOVE_FORCED ||
				vAssignments[i].eAssignmentType == A_CAPTURE))
				pUnit->ClearMissionQueue();
			// Keep the moves, but let the next fight recruit units held before contact.
			return false;
		}

		// a confirmed withdrawal with an unexpected attacker or defender endpoint stops the plan and earns a free replan
		if (bUnexpectedEscape)
		{
			if (pEscaped)
				*pEscaped = &vAssignments[i];
			if (pReport)
				pReport->SetStop(TACTICAL_RESTART, i + 1);
			return false;
		}

		// A surprise ranged kill only removes danger. Keep going if no later row targets the plot.
		if (bUnexpectedRangedKill && !LaterRowsDependOnPlot(vAssignments, i, vAssignments[i].iToPlotIndex))
			bPostcondition = true;

		if (pReport && (!bPrecondition || !bPostcondition))
			pReport->SetStop(TACTICAL_FAILED, i);

#ifdef TACTDEBUG
		//this can happen sometimes because of randomness or splash damage etc
		if (!bPrecondition || !bPostcondition)
		{
			CvString strLogString;
			const char* unitName = pUnit->getUnitInfo().GetDescription();
			strLogString.Format(
				"Turn %d: tactsim: could not execute %s from (%d,%d) to (%d,%d) with %s (%d) now at (%d,%d) (%s failed)\n",
				GC.getGame().getGameTurn(),
				assignmentTypeNames[vAssignments[i].eAssignmentType],
				pFromPlot ? pFromPlot->getX() : -1,
				pFromPlot ? pFromPlot->getY() : -1,
				pToPlot ? pToPlot->getX() : -1,
				pToPlot ? pToPlot->getY() : -1,
				unitName,
				vAssignments[i].iUnitID,
				(pUnit&& pUnit->plot()) ? pUnit->plot()->getX() : -1,
				(pUnit&& pUnit->plot()) ? pUnit->plot()->getY() : -1,
				!bPrecondition ? "precondition" : "postcondition"
			);
			OutputDebugString(strLogString);
			return false;
		}
#else
		if (!bPrecondition || !bPostcondition)
			return false;
#endif
	}
	// Every row ran
	if (pnAssignmentsConsumed)
		*pnAssignmentsConsumed = vAssignments.size();

	// A later attack can remove the last enemy next to a wounded unit. Check every hold
	// on the final board before UnitProcessed can upgrade any of the units.
	for (vector<int>::const_iterator it = heldUnits.begin(); it != heldUnits.end(); ++it)
	{
		CvUnit* pUnit = GET_PLAYER(ePlayer).getUnit(*it);
		if (!pUnit || pUnit->isDelayedDeath() || (MOD_VOX_TACTICAL_AIR_SEARCH && pUnit->IsDead()) || !pUnit->plot())
			continue;

		// Leave units that need healing and can still move available for another assignment.
		if (ShouldProcessHeldUnit(*pUnit))
			finishedUnits.push_back(*it);
		else
			GET_PLAYER(ePlayer).GetTacticalAI()->MarkDeferredGarrisonHeld(*it);
	}

	// Combat may have killed a fighter or used its remaining moves.
	for (size_t i = 0; i < patrols.size(); ++i)
	{
		CvUnit* pFighter = GET_PLAYER(ePlayer).getUnit(patrols[i]);
		if (!pFighter || !pFighter->canUseNow() || pFighter->IsDead() || !pFighter->plot() || !pFighter->canAirPatrol(NULL))
			continue;
		pFighter->PushMission(CvTypes::getMISSION_AIRPATROL());
		finishedUnits.push_back(patrols[i]);
	}
	if (pReport)
		pReport->processedUnits = finishedUnits;
	FinishTacticalAssignments(ePlayer, finishedUnits);

	return true;
}

// Vox Deorum: moving support before a predicted withdrawal could block or change the retreat, so support moves only come
// after the last one, and never once a restart marker follows a withdrawal. The rows are inconsistent when an earlier
// forecast counted a move that placement can then no longer make, or when a forecast fits no order.
bool TacticalAIHelpers::CheckSupportTiming(const vector<STacticalAssignment>& rows, size_t* piAfterEscape, bool* pbStopped)
{
	size_t afterEscape = 0;
	size_t firstMove = rows.size();
	bool bStopped = false;
	bool bConflict = false;
	for (size_t i = 0; i < rows.size(); ++i)
	{
		if (rows[i].eSupportTiming == SCombatNeighborhood::SUPPORT_CONFLICT)
			bConflict = true;
		else if (rows[i].eSupportTiming == SCombatNeighborhood::SUPPORT_MOVES)
			firstMove = std::min(firstMove, i);

		if (rows[i].escape)
			afterEscape = i + 1;
		else if (afterEscape && rows[i].eAssignmentType == A_RESTART)
			bStopped = true;
	}

	if (piAfterEscape)
		*piAfterEscape = afterEscape;
	if (pbStopped)
		*pbStopped = bStopped;
	return !bConflict && (firstMove == rows.size() || (!bStopped && firstMove >= afterEscape));
}

bool TacticalAIHelpers::AddSupportMoves(CvTacticalPosition& positionAfterCombatMoves, const vector<const CvUnit*>& ourUnits, bool bEarlyExit)
{
	vector<STacticalAssignment> result;

	gSupportPosStorage.reset(false);

	static vector<CvSupportPosition*> openPositionsHeap;
	static vector<CvSupportPosition*> completedPositions;
	size_t iUsedPositions = 0;

#if defined(MOD_IPC_CHANNEL)
	const CvHandicapInfo& search = GC.getGame().getTacticalSearchHandicap(positionAfterCombatMoves.getPlayer()); // Vox Deorum: launch settings can replace these limits
#else
	const CvHandicapInfo& search = GC.getGame().getHandicapInfo();
#endif
	int iMaxBranches = range(search.getTacticalSimMaxBranches(), 2, 9); //cannot do more, else our ID scheme doesn't work
	int iMaxChoicesPerUnit = range(search.getTacticalSimMaxChoicesPerUnit(), 2, 9);
	int iMaxCompletedPositions = range(search.getTacticalSimMaxCompletedPositions(), 1, 4000);

	CvSupportPosition* initialPosition = gSupportPosStorage.peekNext(); gSupportPosStorage.consumeOne();
	if (!initialPosition)
	{
		return true;
	}

	// breadth first
	CvTacticalPosition::PrPositionSortHeapGeneration heapSort(false);

	if (bEarlyExit)
	{
		// Check final reach with any plots freed by the last attack.
		initialPosition->initFromTacticalPosition(positionAfterCombatMoves, positionAfterCombatMoves, ourUnits, true);
		// With the air search a force of aircraft alone leaves nothing on the map to support, so support units sit out
		if (initialPosition->GetFinalCombatPositions().empty())
			return true;
		initialPosition->addInitialAssignments();
		initialPosition->setFirstInterestingAssignment(initialPosition->getAssignments().size());

		initialPosition->updateMovePlotsIfRequired();

		for (size_t i = 0; i < initialPosition->GetNumAvailableUnits(); i++)
		{
			if (!initialPosition->hasAcceptableMoveForUnit(initialPosition->getAvailableUnits()[i], true))
				return false;
		}

		return true;
	}

	// Give support a chance to reposition after the last attack even if no
	// combat unit acts after it. In that case the same node supplies both checkpoints.
	// Support moves only come after the last withdrawal (see CheckSupportTiming).
	size_t afterEscape = 0;
	bool bStopped = false;
	CheckSupportTiming(positionAfterCombatMoves.getAssignments(), &afterEscape, &bStopped);
	if (bStopped)
		return true;

	vector<const CvTacticalPosition*> checkpoints;
	for (const CvTacticalPosition* pos = &positionAfterCombatMoves; pos; pos = pos->getParent())
	{
		const STacticalAssignment* attack = pos->getSupportCheckpointAttack();
		if (attack && (size_t)(attack - &pos->getAssignments().front()) >= afterEscape)
			checkpoints.push_back(pos);
	}

	std::reverse(checkpoints.begin(), checkpoints.end());
	checkpoints.push_back(&positionAfterCombatMoves);
	initialPosition->initFromTacticalPosition(*checkpoints.front(), positionAfterCombatMoves, ourUnits, checkpoints.size() == 1);
	// As in the feasibility check, support units sit out when there is nothing on the map to support
	if (initialPosition->GetFinalCombatPositions().empty())
		return true;
	initialPosition->addInitialAssignments();
	initialPosition->setFirstInterestingAssignment(initialPosition->getAssignments().size());

	openPositionsHeap.clear();
	completedPositions.clear();

	openPositionsHeap.push_back(initialPosition);

	while (!openPositionsHeap.empty())
	{
		pop_heap(openPositionsHeap.begin(), openPositionsHeap.end(), heapSort);
		CvSupportPosition* current = openPositionsHeap.back();

		//switch our strategy?
		if (!heapSort.bDepthFirst && current->getGeneration() > TACTSIM_BREADTH_FIRST_GENERATIONS)
		{
			heapSort.bDepthFirst = true;
			make_heap(openPositionsHeap.begin(), openPositionsHeap.end(), heapSort);
			//pick again after re-sorting
			continue;
		}
		else
			//go on with the selected position, remove it from the heap
			openPositionsHeap.pop_back();

		//just pick the "best" move in depth first mode
		int iMaxBranchesNow = heapSort.bDepthFirst ? 1 : iMaxBranches;
		//allow two moves per unit in case one is invalid
		int iMaxChoicesPerUnitNow = heapSort.bDepthFirst ? 2 : iMaxChoicesPerUnit;

		//here the magic happens!
		current->makeNextAssignments(iMaxBranchesNow, iMaxChoicesPerUnitNow, gSupportPosStorage, openPositionsHeap, completedPositions, heapSort, checkpoints);

		int iOldPauseCount = iUsedPositions / 500;
		iUsedPositions += current->getChildren().size();
		int iNewPauseCount = iUsedPositions / 500;

		//at some point we have seen enough good positions to pick one
		if (completedPositions.size() > (size_t)iMaxCompletedPositions)
			break;

		//be a good citizen and let the UI run in between ... stupid design
		if (iOldPauseCount != iNewPauseCount)
			YieldGameCoreLock();
	}

	if (!completedPositions.empty())
	{
		//good case, pick the best one
		//need the predicate, else we sort the pointers by address!
		//min_element returns the first of several equally good positions, same as the front after a stable sort
		const CvSupportPosition* pBestPosition = *std::min_element(completedPositions.begin(), completedPositions.end(), CvTacticalPosition::PrPositionSortArrayTotalScore());

		const vector<STacticalAssignment>& combatMoves = positionAfterCombatMoves.getAssignments();
		const vector<STacticalAssignment>& supportMoves = pBestPosition->getAssignments();
		const vector<size_t>& supportGroupEnds = pBestPosition->GetSupportGroupEnds();
		size_t iSupportMove = 0;
		size_t iSupportGroup = 0;

		// Keep the final group before the closing row as usual. If the
		// attack itself is the last row, the final group belongs after it.
		const PlayerTypes ePlayer = positionAfterCombatMoves.getPlayer();
		const size_t iFinal = combatMoves.empty() || IsSupportCheckpointAttack(combatMoves.back(), ePlayer)
			? combatMoves.size() : combatMoves.size() - 1;
		for (size_t i = 0; i <= combatMoves.size(); ++i)
		{
			if (i >= afterEscape && (i == iFinal || (i < combatMoves.size() && IsSupportCheckpointAttack(combatMoves[i], ePlayer))))
			{
				//each group goes right before the attack it was planned for, the group the search ended in takes the rest.
				//cutting where the search moved on keeps the groups aligned, eg when a unit used up its moves without a wait
				size_t iGroupEnd = iSupportGroup < supportGroupEnds.size() ? supportGroupEnds[iSupportGroup] : supportMoves.size();
				iSupportGroup++;
				for (; iSupportMove < iGroupEnd; ++iSupportMove)
				{
					//waits only mark the end of a group in the search
					if (supportMoves[iSupportMove].eAssignmentType == A_WAIT)
						continue;
					result.push_back(supportMoves[iSupportMove]);
					positionAfterCombatMoves.UpdateScore(supportMoves[iSupportMove]);
				}
			}

			if (i < combatMoves.size())
				result.push_back(combatMoves[i]);
		}
	}
	else
		// no viable positions found
		return false;

	positionAfterCombatMoves.SetAssignments(result);
	return true;
}

// The tactical pool decides for all three pools on a player change.
// Support reads the decision next and assignments clear it last.
static bool s_bKeepTacticalBuffers = false;

// A rejected child can already own buffers in the next unconsumed slot.
// Remember the largest search across soft resets until we actually wipe.
static void RecordTouchedSlots(int& iTouched, int iCount, int iSize)
{
	iTouched = std::max(iTouched, std::min(iSize, iCount + 1));
}

// Count owned capacity, including empty buffers waiting for reuse.
template<typename T> static size_t TacticalBufferBytes(const vector<T>& v)
{
	return v.capacity() * sizeof(T);
}

// Use the tactical pool as the estimate for all three pools.
// Borrowed fields belong to another slot, so count only local storage.
size_t CvTactPosStorage::retainedBytes() const
{
	size_t n = 0;
	// The search limit can shrink while slots above it still retain buffers.
	for (int i = 0; i < iCapacity; i++)
	{
		const CvTacticalPosition& p = aPositions[i];
		n += p.plotScoreBytes() + TacticalBufferBytes(p.assignedMoves.localData);
		n += TacticalBufferBytes(p.freedPlots.localData) + TacticalBufferBytes(p.availableUnits.localData);
		n += TacticalBufferBytes(p.notQuiteFinishedUnits.localData) + TacticalBufferBytes(p.finishedUnits.localData);
		n += TacticalBufferBytes(p.tactPlotLookup.localData) + TacticalBufferBytes(p.tactPlots.localData);
		n += TacticalBufferBytes(p.enemyPlots.localData) + TacticalBufferBytes(p.unitDamageDealt.localData.m_aExtraStorage);
		n += TacticalBufferBytes(p.childPositions) + TacticalBufferBytes(p.placedUnits.localData);
		// Include the air search's damage and interception records.
		n += TacticalBufferBytes(p.uncertainDamage.localData.m_aExtraStorage)
			+ TacticalBufferBytes(p.uncertainKillChance.localData.m_aExtraStorage);
		n += TacticalBufferBytes(p.interceptorStates.localData);
	}
	for (size_t i = 0; i < spareTactPlots.size(); i++)
		n += TacticalBufferBytes(spareTactPlots[i]);
	for (size_t i = 0; i < spareUnitLists.size(); i++)
		n += TacticalBufferBytes(spareUnitLists[i]);
	return n + TacticalBufferBytes(rootTactPlotSlots);
}

// Clear search state every time, even when the next player can reuse the buffers.
void CvTactPosStorage::reset(bool bHard)
{
	RecordTouchedSlots(iTouched, iCount, iSize);
	iCount = 0;
	attackCache.clear();
	dangerCache.clear();
	// Release all per-search state even when reusing pool buffers.
	neighborhoodCache.clear();
	releasePlacement();

	if (!bHard)
		return;

	s_bKeepTacticalBuffers = retainedBytes() <= 16u * 1024u * 1024u;
	if (s_bKeepTacticalBuffers)
		return;

	for (int i = 0; i < iTouched; i++)
		aPositions[i].wipe();
	iTouched = 0;
	spareTactPlots.clear();
	spareUnitLists.clear();
}

// Follow the tactical pool's decision on a player change.
void CvSupportPosStorage::reset(bool bHard)
{
	RecordTouchedSlots(iTouched, iCount, iSize);
	iCount = 0;
	if (bHard && !s_bKeepTacticalBuffers)
	{
		for (int i = 0; i < iTouched; i++)
			aPositions[i].wipe();
		iTouched = 0;
	}
}

// Finish the three-pool reset. Within a search only rewind the assignments.
void CvTactAssignmentStorage::reset(bool bHard)
{
	RecordTouchedSlots(iTouched, iCount, iSize);
	iCount = 0;
	if (bHard && !s_bKeepTacticalBuffers)
	{
		for (int i = 0; i < iTouched; i++)
			aAssignments[i].wipe();
		iTouched = 0;
	}
	s_bKeepTacticalBuffers = false;
}

const char* tacticalMoveNames[] =
{
	"T_NONE",

	"T_UNASSIGNED",
	"T_GUARD",
	"T_GARRISON",
	"T_OPERATION",

	"T_PILLAGE",
	"T_PLUNDER",
	"T_GOODY",

	"T_HEAL",
	"T_SAFETY",
	"T_REPOSITION",
	"T_ESCORT",

	"T_AIRSWEEP",
	"T_AIRPATROL",

	"T_HEDGEHOG",
	"T_COUNTERATTACK",
	"T_WITHDRAW",
	"T_REINFORCE",
	"T_ATTRITION",
	"T_SURGICAL_STRIKE",
	"T_STEAMROLL",
	"T_FLANKATTACK",

	"T_AIRLIFT",
	"T_BLOCKADE",
	"T_CAPTURE",

	"B_CAMP",
	"B_ROAM",
	"B_HUNT",
};

const char* postureNames[] =
{
	"P_NONE",
    "P_WITHDRAW",
    "P_ATTRIT_FROM_RANGE",
    "P_EXPLOIT_FLANKS",
    "P_STEAMROLL",
    "P_SURGICAL_CITY_STRIKE",
    "P_HEDGEHOG",
    "P_COUNTERATTACK",
    "P_SHORE_BOMBARDMENT",
};

const char* assignmentTypeNames[] = 
{
	"INITIAL",
	"MOVE", 
	"MELEEATTACK", 
	"MELEEKILL", 
	"RANGEATTACK", 
	"RANGEKILL", 
	"FINISH",
	"BLOCKED",
	"PILLAGE",
	"CAPTURE",
	"FORCEDMOVE",
	"RESTART",
	"MELEEKILL_NOADVANCE",
	"SWAP",
	"SWAPREVERSE",
	"MOVEDOUBLE",
	"USEPOWER",
	"FINISHTEMP",
	"HEAL",
	"WAIT",
	"AIRSWEEP",
	"AIRPATROL"
};
