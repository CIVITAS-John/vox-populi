// Installed from simulator/src/replica/commands/simulator_native_helpers.h. Edit that source, then reinstall.

#ifndef VOX_SIMULATOR_NATIVE_HELPERS_H
#define VOX_SIMULATOR_NATIVE_HELPERS_H

#include "policy_host.h"

// Native caller identifiers shared by teacher search and plan replay.
const i32 kCallerFindAndExecute = 0;
const i32 kCallerRangedOpportunity = 1;

// Reads the previous assignment's plot score from the native position.
int PreviousPlotScore(int unitId, const CvTacticalPosition& position);
// Maps the unit to the domain used by native blocking checks.
DomainTypes BlockingDomainForUnit(const CvUnit* unit);
// Clears engagement arenas and cached lookups at the native search boundary.
void ResetEngagementState(PlayerTypes player);
#ifdef VOX_SIMULATOR_GENERATED_HEADER
// The move flags of the reach a decision session's caches keep: it ignores danger, so it reads only the real map.
const int kSessionReachFlags = CvUnit::MOVEFLAG_IGNORE_STACKING_SELF | CvUnit::MOVEFLAG_IGNORE_DANGER;
// Returns one unit state's unpruned danger-blind reach with the freed plots from a decision session's
// caches, filling them on a miss.
const ReachablePlots& SessionDangerBlindReach(SVoxSessionCaches& caches, const SUnitStats& unit, const PlotIndexContainer& freedPlots);
#endif
// Sets the loss threshold and minimum HP the native search reads from the request's risk,
// for the requested participant count, or for its ground and naval units with the air search.
void ApplyRequestPersonalityGlobals(const PolicyContext& context, size_t requestedCount,
    const std::vector<const CvUnit*>& participants);
// Builds the flavors native search scores with from the request's military flavors.
STacticalFlavors RequestSearchFlavors(const PolicyContext& context);
// Prepares target distances and returns the caller's effective target.
CvPlot* PrepareCallerTarget(i32 caller, PlayerTypes player, CvPlot* requestTarget, const CvUnit* singleParticipant);
// Builds the shared native root from the reconstructed request.
CvTacticalPosition* InitializeNativeRoot(PolicyContext& context, const std::vector<const CvUnit*>& participants,
    eAggressionLevel aggression, CvPlot* target, bool targetDistanceRelevant, bool returnToStart,
    i32 saveMovement, DecisionFailure* failure);
// Resolves requested units in caller order and rejects missing or foreign participants.
DecisionStatus ResolveParticipants(PolicyContext& staged, std::vector<const CvUnit*>* participants,
    DecisionFailure* failure);
// Applies the native search admission gate to one resolved unit.
bool NativeEligible(const CvUnit* unit);

#endif
