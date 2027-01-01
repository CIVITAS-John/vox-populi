/*	-------------------------------------------------------------------------------------------------------
	Vox Deorum: tactical search internals that CvTacticalAI.cpp shares with the air search scorers in
	CvTacticalAirSearch.cpp (VOX_TACTICAL_AIR_SEARCH), the trade search in CvTacticalTradeSearch.cpp
	(VOX_TACTICAL_TRADE_SEARCH) and the operational loop's search copies in CvTacticalOperationalLoop.cpp
	(VOX_TACTICAL_OPERATIONAL_LOOP). Native keeps these file-local in CvTacticalAI.cpp. Those files and VP64 policy readers in
	VoxDeorumRL/inference/ include this header, after CvTacticalAI.h. The VDRL simulator also extracts declarations from this header for
	its policy readers: the command adapter, the local token reader and the native plan checker.
	------------------------------------------------------------------------------------------------------- */
#pragma once

#ifndef CIV5_TACTICAL_SEARCH_SHARED_H
#define CIV5_TACTICAL_SEARCH_SHARED_H

// the search's position and assignment pools, and the options scored for the current unit
extern CvTactPosStorage gTactPosStorage;
extern CvTactAssignmentStorage gAssignmentStorage;
extern vector<OptionWithScore<STacticalAssignment*> > gPossibleMoves;

// Search state the operational loop resets or reads.
extern CvSupportPosStorage gSupportPosStorage;
extern TCachedMovePlots gReachablePlotsLookup;
extern TCachedMovePlots gSupportReachLookup;
extern TCachedRangeAttackPlots gRangeAttackPlotsLookup;
extern TCachedDistanceToTargetPlots gDistanceToTargetPlots;
extern CvPlot* gTargetPlot;
extern TUnitFlagLookup gSafePlotCount;
extern map<int, int> gBadUnitsCount;
extern int gDefaultUnitLossThreshold;
extern int gMinHpForTactsim;
extern PlayerTypes eLastTactSimPlayer;

// Keep unit IDs across real moves, then rebuild the list in order, omitting units that were deleted.
vector<int> GetUnitIDs(const vector<CvUnit*>& vUnits);
void GetUnitsByID(PlayerTypes ePlayer, const vector<int>& vIDs, vector<CvUnit*>& vUnits);

// true if this attack ends the unit's turn
bool AttackEndsTurn(const CvUnit* pUnit, int iNumAttacksLeft);
// the rough state of the position after the assignment
void GetNextPosition(const CvTacticalPosition& previousPosition, const STacticalAssignment* assignment, CvTacticalPosition& newPosition);
// the effects and score of an air strike or an air sweep on one plot
void ScorePlotForAirStrike(const SUnitStats& unit, const CvTacticalPlot* assumedUnitPlot, const CvTacticalPlot* enemyPlot, const CvTacticalPosition& assumedPosition, STacticalAssignment& result);
void ScorePlotForAirSweep(const SUnitStats& unit, const CvTacticalPlot* assumedUnitPlot, const CvTacticalPlot* targetPlot, const CvTacticalPosition& assumedPosition, STacticalAssignment& result);
// the effects and score of a move that ends on the plot
STacticalAssignment* ScorePlotForMove(const SUnitStats& unit, const CvTacticalPlot* testPlot, const CvTacticalPosition& assumedPosition, eUnitMoveEvalMode evalMode, SCargoCountSnapshot* pCargoSnapshot = NULL, const vector<int>* pPatrols = NULL);
// whether the search treats the unit as a fighter
bool IsCombatUnit(const SUnitStats& unit);
// scores the damage of an attack on the plot into the result, with the search's own damage adjustments
// Vox Deorum: a caller that already has the attack's neighborhood record may pass it, otherwise it is built here
bool ScoreAttackDamage(const CvTacticalPlot* tactPlot, const CvUnit* pUnit, const CvTacticalPlot* assumedPlot, const CvTacticalPosition& assumedPosition, CAttackCache& cache, STacticalAssignment* result, int iSelfDamage,
	const SCombatNeighborhood* pPrebuiltNeighborhood = NULL);
// the known living units the plan leaves on a plot. The certain list omits those an uncertain strike may have killed.
void GetKnownUnitsAt(const CvCombatPlacement& placement, const CvPlot* pPlot, const CvTacticalPosition& position,
	const SUnitIDValueContainer& hits, TeamTypes eOurTeam, vector<SPlacedUnit>& known, vector<SPlacedUnit>* pCertainUnits = NULL);
// the plot score of the unit's latest assignment in the position, or 0
int GetPrevPlotScore(int iUnitID, const CvBasePosition& position);

// an aircraft staying on its base: the stand-down, initial or final row, scored into the next free row of the pool
STacticalAssignment* ScorePlotForAirUnitMove(const SUnitStats& unit, const CvTacticalPlot* testPlot, const CvTacticalPosition& assumedPosition, eUnitMoveEvalMode evalMode);

// Vox Deorum: get the start value and strategy change of the trade search's gold flavor.
void GetGeneralFlavorTerms(const CvFlavorManager* pFlavorManager, FlavorTypes eFlavor, int iDefault, int& iBase, int& iDelta);

// Vox Deorum: read the player's custom combat flavors if they are active.
bool ReadCustomTacticalFlavors(const CvFlavorManager& flavorManager, int (&aiFlavors)[STacticalFlavors::NUM_SLOTS]);

// the trade search state CvTacticalAI.cpp reads and resets: the next steps of every route, and this search's routes, the other
// players' units whose death can change its trade score, and the threats to our steps (CvTacticalTradeSearch.cpp)
extern STradeSteps gTradeSteps;
extern vector<int> gSearchTradeRoutes;
extern vector<int> gTradeScoreUnits;
extern tr1::unordered_map<int, vector<const CvUnit*> > gTradeStepThreats;
// Vox Deorum: the trade score at one end of a candidate move, or zero for a missing plot.
int GetTradeStepScore(const CvUnit* pUnit, const CvTacticalPlot* testPlot, const CvTacticalPosition& assumedPosition);
// the rank bonus for a unit's trade gain from one plot to another, in damage points
int GetTradeRankBonus(const CvUnit* pUnit, const CvTacticalPlot* pToPlot, const CvTacticalPosition& position, int iFromTradeScore);
// whether an assignment damages a unit whose death can change the search's trade score
bool DamagesTradeScoreUnit(const SUnitIDValueContainer& unitDamage);

// Vox Deorum: reset the search pools and lookups for a new engagement.
void ResetEngagementState(PlayerTypes ePlayer);

// Vox Deorum: can this unit plunder the route at this step?
bool CanPlunderTradeStep(const CvUnit* pUnit, const CvPlot* pPlot, TeamTypes eRouteTeam);
// Vox Deorum: does the route team see this unit as an enemy defender at this step?
bool IsTradeStepDefender(const CvUnit* pUnit, const CvPlot* pPlot, TeamTypes eRouteTeam);

#if defined(MOD_IPC_CHANNEL)
// Vox Deorum: nonzero while the VDRL policy walk expands commands. It skips two search preferences, the melee city "too
// early" check in ScoreAttackDamage and the root safe plot count, and changes no rule. Off by default.
extern int gVoxPolicyExpansion;
// Vox Deorum: skip the ranking bonus only for discarded sweep trials.
extern int gVoxSkipSweepRankBonus;

// Vox Deorum: what the VDRL policy readers call to build a command's effects, one scorer per command kind. The air
// scorers, GetNextPosition and ScoreAttackDamage are declared above. The bodies stay where they are.
STacticalAssignment* ScorePlotForPillageMove(const SUnitStats& unit, const CvTacticalPlot* testPlot, int iAssumedMovesLeft, const CvTacticalPosition& assumedPosition);
STacticalAssignment* ScorePlotForRangedAttack(const SUnitStats& unit, const CvTacticalPlot* assumedUnitPlot, const CvTacticalPlot* enemyPlot, const CvTacticalPosition& assumedPosition);
STacticalAssignment* ScorePlotForMeleeAttack(const SUnitStats& unit, const CvTacticalPlot* assumedUnitPlot, const CvTacticalPlot* enemyPlot, int iAssumedMovesLeft, const CvTacticalPosition& assumedPosition);
STacticalAssignment* ScorePlotForSupportMove(const SUnitStats& unit, const CvPlot* pPlot, int iAssumedMovesLeft, const CvSupportPosition& assumedPosition, eUnitMoveEvalMode evalMode, bool bLastPosition);

// Vox Deorum: the rule and unit helpers and the lookahead the VDRL policy readers share with candidate generation
int NumAttacksForUnit(int iMovesLeft, int iMaxAttacks, bool bFreeAttackMoves);
bool IsAttackMove(eUnitAssignmentType eAssignmentType);
bool IsSupportCheckpointAttack(const STacticalAssignment& assignment, PlayerTypes ePlayer);
CvTacticalPlot::eTactPlotDomain DomainForUnit(const CvUnit* pUnit);
SUnitStats GetNextUnit(const SUnitStats& previousUnit, const STacticalAssignment* assignment);

// Vox Deorum: the search's participant caps without and with the air search, its position pool shares and the assignment
// pool size, so the VDRL policy readers use the native values. CvTacticalAI.cpp defines them after including this header.
extern const int TACTSIM_MAX_UNITS;
extern const int TACTSIM_MAX_UNITS_AIR_SEARCH;
extern const int TACTSIM_POSITIONS;
extern const int TACTSIM_POSITIONS_AIR_SEARCH;
extern const int TACTSIM_ASSIGNMENTS;
#endif

#endif //CIV5_TACTICAL_SEARCH_SHARED_H
