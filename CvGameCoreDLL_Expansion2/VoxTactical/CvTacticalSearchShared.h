// Tactical search helpers shared by the operational, air and trade searches.
// Include after CvTacticalAI.h.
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
// a caller that already has the attack's neighborhood record may pass it, otherwise it is built here
bool ScoreAttackDamage(const CvTacticalPlot* tactPlot, const CvUnit* pUnit, const CvTacticalPlot* assumedPlot, const CvTacticalPosition& assumedPosition, CAttackCache& cache, STacticalAssignment* result, int iSelfDamage,
	const SCombatNeighborhood* pPrebuiltNeighborhood = NULL);
// the known living units the plan leaves on a plot. The certain list omits those an uncertain strike may have killed.
void GetKnownUnitsAt(const CvCombatPlacement& placement, const CvPlot* pPlot, const CvTacticalPosition& position,
	const SUnitIDValueContainer& hits, TeamTypes eOurTeam, vector<SPlacedUnit>& known, vector<SPlacedUnit>* pCertainUnits = NULL);
// the plot score of the unit's latest assignment in the position, or 0
int GetPrevPlotScore(int iUnitID, const CvBasePosition& position);

// an aircraft staying on its base: the stand-down, initial or final row, scored into the next free row of the pool
STacticalAssignment* ScorePlotForAirUnitMove(const SUnitStats& unit, const CvTacticalPlot* testPlot, const CvTacticalPosition& assumedPosition, eUnitMoveEvalMode evalMode);

// get the start value and strategy change of the trade search's gold flavor.
void GetGeneralFlavorTerms(const CvFlavorManager* pFlavorManager, FlavorTypes eFlavor, int iDefault, int& iBase, int& iDelta);

// read the player's custom combat flavors if they are active.
bool ReadCustomTacticalFlavors(const CvFlavorManager& flavorManager, int (&aiFlavors)[STacticalFlavors::NUM_SLOTS]);

// the trade search state CvTacticalAI.cpp reads and resets: the next steps of every route, and this search's routes, the other
// players' units whose death can change its trade score, and the threats to our steps (CvTacticalTradeSearch.cpp)
extern STradeSteps gTradeSteps;
extern vector<int> gSearchTradeRoutes;
extern vector<int> gTradeScoreUnits;
extern tr1::unordered_map<int, vector<const CvUnit*> > gTradeStepThreats;
// the trade score at one end of a candidate move, or zero for a missing plot.
int GetTradeStepScore(const CvUnit* pUnit, const CvTacticalPlot* testPlot, const CvTacticalPosition& assumedPosition);
// the rank bonus for a unit's trade gain from one plot to another, in damage points
int GetTradeRankBonus(const CvUnit* pUnit, const CvTacticalPlot* pToPlot, const CvTacticalPosition& position, int iFromTradeScore);
// whether an assignment damages a unit whose death can change the search's trade score
bool DamagesTradeScoreUnit(const SUnitIDValueContainer& unitDamage);

// reset the search pools and lookups for a new engagement.
void ResetEngagementState(PlayerTypes ePlayer);

// can this unit plunder the route at this step?
bool CanPlunderTradeStep(const CvUnit* pUnit, const CvPlot* pPlot, TeamTypes eRouteTeam);
// does the route team see this unit as an enemy defender at this step?
bool IsTradeStepDefender(const CvUnit* pUnit, const CvPlot* pPlot, TeamTypes eRouteTeam);

#endif //CIV5_TACTICAL_SEARCH_SHARED_H
