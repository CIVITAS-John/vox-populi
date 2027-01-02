// Installed from simulator/src/replica/commands/command_internal.h. Edit that source, then reinstall.

#pragma once

#ifdef VOX_SIMULATOR_GENERATED_HEADER
#include "execution/move_route_reasons.h"
#else
#include "move_route_reasons.h"
#endif
#include "simulator_native_helpers.h"

// Ring plot counts defined by the extracted source's prologue.
extern int RING_PLOTS[6];

// Native helpers defined by the extracted source without generated-header declarations.
int plotDistance(const CvPlot& plotA, const CvPlot& plotB);
CvPlot* iterateRingPlots(const CvPlot* pCenter, int iIndex);

namespace simulatorCommands {

// Ring plot counts from CvDefines.h, mirroring the values the extracted prologue carries.
extern const int kRing0Plots;
extern const int kRing1Plots;
extern const int kRing2Plots;

// Stable diagnostic reasons. Harness fixtures match these strings verbatim.
// This list also includes the exact move route reasons in execution/move_route_reasons.h.
extern const char* const kReasonNoSearchContext;
extern const char* const kReasonNoParticipant;
extern const char* const kReasonNoActingUnit;
extern const char* const kReasonAllHandedBack;
extern const char* const kReasonGrammarVersion;
extern const char* const kReasonUnknownKind;
extern const char* const kReasonMoveToCurrentPlot;
extern const char* const kReasonSwapSelf;
extern const char* const kReasonSwapExchange;
extern const char* const kReasonNotInPosition;
extern const char* const kReasonNoActionsLeft;
extern const char* const kReasonAlreadyFinished;
extern const char* const kReasonPredictedDead;
extern const char* const kReasonUnreachableDestination;
extern const char* const kReasonNoTacticalPlot;
extern const char* const kReasonBlockedDestination;
extern const char* const kReasonEnemyDestination;
extern const char* const kReasonTransitionRejected;
extern const char* const kReasonNoEnemyAtTarget;
extern const char* const kReasonTargetHiddenAtRoot;
extern const char* const kReasonActorPlotOutside;
extern const char* const kReasonNotAdjacent;
extern const char* const kReasonTargetUnreachable;
extern const char* const kReasonOutsideNativeDomain;
extern const char* const kReasonWrongAttackMode;
extern const char* const kReasonNoAttacksLeft;
extern const char* const kReasonNoMovesToFire;
extern const char* const kReasonNotUnderRangedAttack;
extern const char* const kReasonAttackRejected;
extern const char* const kReasonNothingToPillage;
extern const char* const kReasonAlreadyPillaged;
extern const char* const kReasonSwapPreconditions;
extern const char* const kReasonSwapPartnerUnreachable;
extern const char* const kReasonSwapJustSwapped;
extern const char* const kReasonRestartRemaining;
extern const char* const kReasonReserveViolation;
extern const char* const kReasonFinalizedAwayFromStart;
extern const char* const kReasonFamilyUnsupported;
extern const char* const kReasonSupportOrder;
extern const char* const kReasonSupportTiming;
extern const char* const kReasonPositionArena;
extern const char* const kReasonAssignmentArena;
extern const char* const kReasonAirGroupLeader;
extern const char* const kReasonNotAirTarget;
extern const char* const kReasonNoInterceptor;
extern const char* const kReasonSweepPlot;
extern const char* const kReasonStoodDownWithGroup;
extern const char* const kReasonCannotPatrol;

// Sets the native policy-expansion flag for one scope and puts back the enclosing value, so
// native search outside a walk or expansion call always runs with the flag clear.
struct ScopedPolicyExpansion
{
    // Saves the enclosing value and sets the flag.
    ScopedPolicyExpansion() : saved(gVoxPolicyExpansion) { gVoxPolicyExpansion = 1; }
    // Restores the enclosing value.
    ~ScopedPolicyExpansion() { gVoxPolicyExpansion = saved; }
    // The enclosing value.
    int saved;
};

// Fills the first rejected command's diagnostic.
void Fail(DecisionStatus status, u32 commandIndex, const UnitRef& unit, const char* reason, DecisionFailure* failure);
// Qualifies a native unit identity with the acting player.
UnitRef OwnUnit(i8 player, int bareId);
// Compares the assignment fields that preserve command order.
bool SameCommandEntry(const STacticalAssignment& lhs, const STacticalAssignment& rhs);
} // namespace simulatorCommands
