// Installed from simulator/src/replica/commands/command_support.cpp. Edit that source, then reinstall.

#include "CvGameCoreDLLPCH.h"
#include "command_internal.h"

#include <climits>
#include <utility>

namespace simulatorCommands {

// Ring plot counts from CvDefines.h, mirroring the values the extracted prologue carries.
const int kRing0Plots = 1;
const int kRing1Plots = 7;
const int kRing2Plots = 19;

// Stable diagnostic reasons. Harness fixtures match these strings verbatim.
const char* const kReasonNoSearchContext = "the applied request carries no search caller context";
const char* const kReasonNoParticipant = "no admitted participant matches the named unit";
const char* const kReasonNoActingUnit = "no admitted participant is available to the tactical search";
const char* const kReasonAllHandedBack = "every admitted participant is handed back to native: none can reach the search area or act from its plot";
const char* const kReasonGrammarVersion = "the command list names an unsupported grammar version";
const char* const kReasonUnknownKind = "the command kind is unknown";
const char* const kReasonMoveToCurrentPlot = "a move must name a destination other than the actor's plot";
const char* const kReasonSwapSelf = "the swap partner must differ from the actor";
const char* const kReasonSwapExchange = "the swap destinations must exchange the two participants' plots";
const char* const kReasonNotInPosition = "the actor is not part of the speculative position";
const char* const kReasonNoActionsLeft = "the actor has already ended its simulated actions";
const char* const kReasonAlreadyFinished = "the actor was already finished";
const char* const kReasonPredictedDead = "the actor is predicted dead";
const char* const kReasonUnreachableDestination = "the destination is not reachable this turn";
const char* const kReasonNoTacticalPlot = "the destination has no tactical plot";
const char* const kReasonBlockedDestination = "the destination is blocked by another unit";
const char* const kReasonEnemyDestination = "the destination holds an enemy";
const char* const kReasonTransitionRejected = "the native transition rejected the assignment";
const char* const kReasonNoEnemyAtTarget = "the target plot holds no enemy";
const char* const kReasonTargetHiddenAtRoot = "the target holds no enemy unit or city the acting team saw at the decision root";
const char* const kReasonActorPlotOutside = "the actor's plot is not part of the engagement";
const char* const kReasonNotAdjacent = "the target is not adjacent to the actor's plot";
const char* const kReasonTargetUnreachable = "the actor cannot reach the target plot to attack it";
const char* const kReasonOutsideNativeDomain = "the actor cannot fire outside its native domain";
const char* const kReasonWrongAttackMode = "the unit cannot attack in this way";
const char* const kReasonNoAttacksLeft = "the unit has no attacks left";
const char* const kReasonNoMovesToFire = "a ranged attack needs moves left";
const char* const kReasonNotUnderRangedAttack = "the target is not under ranged attack from the actor's plot";
const char* const kReasonAttackRejected = "the native effect construction rejected the attack";
const char* const kReasonNothingToPillage = "nothing can be pillaged at the actor's plot";
const char* const kReasonAlreadyPillaged = "the plot was already pillaged in this plan";
const char* const kReasonSwapPreconditions = "the native swap preconditions failed";
const char* const kReasonSwapPartnerUnreachable = "the swap partner cannot reach the actor's plot";
const char* const kReasonSwapJustSwapped = "the swap partner was just swapped in";
const char* const kReasonRestartRemaining = "a transition revealed new enemies or captured a city; a refreshed decision is required";
const char* const kReasonReserveViolation = "the command finalizes a unit below the requested movement reserve";
const char* const kReasonFinalizedAwayFromStart = "the command finalizes a unit away from its start plot";
const char* const kReasonFamilyUnsupported = "the runtime caller does not support this command family";
const char* const kReasonSupportOrder = "support placement changed the policy actions' order";
const char* const kReasonSupportTiming = "an attack counts a support move that placement cannot make";
const char* const kReasonPositionArena = "the position arena is exhausted";
const char* const kReasonAssignmentArena = "the assignment arena is exhausted";
const char* const kReasonAirGroupLeader = "only the leader of a group of interchangeable aircraft acts for the group";
const char* const kReasonNotAirTarget = "the target is not among the aircraft's air targets from its base";
const char* const kReasonNoInterceptor = "no interceptor covers the swept plot, and native picks no sweep of ground units there";
const char* const kReasonSweepPlot = "native sweeps this interceptor over a different plot";
const char* const kReasonStoodDownWithGroup = "the aircraft already stood down with its group's leader";
const char* const kReasonCannotPatrol = "only a fighter that can patrol at its base patrols, with air search enabled";

// Fills one failure record with the status, command index, unit, and stable reason.
void Fail(DecisionStatus status, u32 commandIndex, const UnitRef& unit, const char* reason, DecisionFailure* failure)
{
    if (failure == 0) return;
    failure->status = status;
    failure->commandIndex = commandIndex;
    failure->unit = unit;
    failure->reason = reason;
}

// Converts a bare native unit ID into the acting player's owner-qualified reference.
UnitRef OwnUnit(i8 player, int bareId)
{
    UnitRef ref = { player, bareId };
    return ref;
}

// Compares two native assignments by their replay identity quadruple.
bool SameCommandEntry(const STacticalAssignment& lhs, const STacticalAssignment& rhs)
{
    return lhs.eAssignmentType == rhs.eAssignmentType && lhs.iUnitID == rhs.iUnitID &&
        lhs.iFromPlotIndex == rhs.iFromPlotIndex && lhs.iToPlotIndex == rhs.iToPlotIndex;
}



} // namespace simulatorCommands

using namespace simulatorCommands;

// Reads the adapter's canonical predicted-death verdict without interpreting command history.
bool DecisionFailure::ActorPredictedDead() const
{
    return status == DECISION_UNIT_UNUSABLE && reason == kReasonPredictedDead;
}

// Reads the adapter's verdict that an aircraft's finish came with its group leader's.
bool DecisionFailure::ActorStoodDownWithGroup() const
{
    return status == DECISION_ILLEGAL_COMMAND && reason == kReasonStoodDownWithGroup;
}

// Returns the caller capability needed by one native assignment kind.
u32 AssignmentActionFamily(eUnitAssignmentType kind)
{
    // Native runs A_CAPTURE through the same move mission as A_MOVE.
    if (kind == A_MOVE || kind == A_MOVE_FORCED || kind == A_MOVE_DOUBLE || kind == A_CAPTURE) return POLICY_ACTION_MOVEMENT;
    if (kind == A_MOVE_SWAP || kind == A_MOVE_SWAP_REVERSE) return POLICY_ACTION_SWAP;
    if (kind == A_MELEEATTACK || kind == A_MELEEKILL || kind == A_MELEEKILL_NO_ADVANCE ||
        kind == A_RANGEATTACK || kind == A_RANGEKILL || kind == A_AIRSWEEP) return POLICY_ACTION_COMBAT;
    if (kind == A_PILLAGE) return POLICY_ACTION_PILLAGE;
    if (kind == A_FINISH || kind == A_AIRPATROL || kind == A_HEAL) return POLICY_ACTION_FINISH;
    if (kind == A_INITIAL || kind == A_RESTART || kind == A_FINISH_TEMP || kind == A_WAIT ||
        kind == A_BLOCKED) return 0U;
    return UINT_MAX;
}

// Returns the unit's previous plot score exactly like the native helper does.
int PreviousPlotScore(int unitId, const CvTacticalPosition& position)
{
    const STacticalAssignment* previous = position.getLatestAssignment(unitId);
    return previous != 0 ? previous->GetPlotScore() : 0;
}

// Maps one unit to the blocking domain the native blockers check uses: sea units block
// sea movement, and every other domain blocks land movement.
DomainTypes BlockingDomainForUnit(const CvUnit* unit)
{
    return unit->getDomainType() == DOMAIN_SEA ? DOMAIN_SEA : DOMAIN_LAND;
}


// Sets the same loss and HP thresholds as native search, counting ground and naval units only
// when air search is on. Native uses the request's RISK or the player's stock offense flavor.
void ApplyRequestPersonalityGlobals(const PolicyContext& context, size_t requestedCount,
    const std::vector<const CvUnit*>& participants)
{
    size_t riskUnits = requestedCount;
    if (MOD_VOX_TACTICAL_AIR_SEARCH)
    {
        riskUnits = 0;
        for (size_t index = 0; index < participants.size(); ++index)
            if (participants[index] != 0 && participants[index]->getDomainType() != DOMAIN_AIR) ++riskUnits;
    }
    TacticalAIHelpers::SetSearchRiskThresholds(context.Player(), RequestSearchFlavors(context).iFlavor[STacticalFlavors::RISK], riskUnits);
}

// Builds the native root position through the setup sequence the teacher and the policy
// expansion share: one arena slot, initFromScratch, the target rings, the enemy maneuvering
// rings, the visibility count, unit admission with each admitted unit's ring plots (only an
// aircraft's base plot with the air search), the carrier cargo record, the city flavor terms,
// the volatile refresh, the initial assignments, the second visibility count, and
// the interesting-assignment boundary, and the route set and starting trade score. Returns the root or null when the arena is
// exhausted; the caller owns the follow-up steps that differ between callers.
CvTacticalPosition* InitializeNativeRoot(PolicyContext& context, const std::vector<const CvUnit*>& participants,
    eAggressionLevel aggression, CvPlot* target, bool targetDistanceRelevant, bool returnToStart,
    i32 saveMovement, DecisionFailure* failure)
{
    CvTacticalPosition* root = gTactPosStorage.peekNext();
    if (root == 0)
    {
        Fail(DECISION_CAPACITY, 0, UnitRef(), kReasonPositionArena, failure);
        return 0;
    }
    // Native danger is current when a search starts. Bring the cache up to date before the root is built, so every root
    // read, the trade score's attacker lists included, sees one danger map whether or not the trade search is on.
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    context.DangerPlots(static_cast<PlayerTypes>(context.Player()));
#endif
    gTactPosStorage.consumeOne();
    root->initFromScratch(static_cast<PlayerTypes>(context.Player()), aggression, target, targetDistanceRelevant,
        returnToStart, saveMovement, RequestSearchFlavors(context), static_cast<SearchIntent>(context.RequestSearchPurpose()));
    // The policy expansion and plan checks follow a certain escape to its predicted plot, as the native searches do.
    root->setPredictEscapes(true);
    // The target rings and enemy maneuvering space follow the native setup order.
    const TeamTypes team = context.FindPlayer(static_cast<PlayerTypes>(context.Player())) != 0
        ? context.FindPlayer(static_cast<PlayerTypes>(context.Player()))->getTeam()
        : NO_TEAM;
    std::vector<CvPlot*> enemyPlots;
    for (int index = 0; index < RING_PLOTS[TACTICAL_COMBAT_MAX_TARGET_DISTANCE + 1]; ++index)
    {
        CvPlot* plot = iterateRingPlots(target, index);
        if (plot == 0 || !plot->isVisible(team)) continue;
        root->addTacticalPlot(plot, participants);
        if (plot->isEnemyUnit(static_cast<PlayerTypes>(context.Player()), true, false)) enemyPlots.push_back(plot);
    }
    for (size_t enemy = 0; enemy < enemyPlots.size(); ++enemy)
        for (int index = kRing0Plots; index < kRing2Plots; ++index)
        {
            CvPlot* plot = iterateRingPlots(enemyPlots[enemy], index);
            if (plot != 0 && plot->isVisible(team)) root->addTacticalPlot(plot, participants);
        }
    root->countEnemiesAndCheckVisibility();
    std::vector<const CvUnit*> unitsLeftOut;
    for (size_t index = 0; index < participants.size(); ++index)
    {
        const CvUnit* unit = participants[index];
        // With the air search, an aircraft acts from its base plot, which gets a tactical plot but no ring.
        if (MOD_VOX_TACTICAL_AIR_SEARCH && unit->getDomainType() == DOMAIN_AIR)
        {
            root->addTacticalPlot(unit->plot(), participants);
            if (root->getTactPlot(unit->plot()->GetPlotIndex()) != 0) root->addAvailableUnit(unit);
            continue;
        }
        if (!root->addAvailableUnit(unit))
        {
            if (unit->getDomainType() != DOMAIN_AIR) unitsLeftOut.push_back(unit);
            continue;
        }
        for (int ring = 0; ring < kRing1Plots; ++ring)
        {
            CvPlot* plot = iterateRingPlots(unit->plot(), ring);
            if (plot != 0) root->addTacticalPlot(plot, participants);
        }
    }
    // Plot setup assumed all participants would join. Restore the blockers native
    // search leaves in place, including units already over the stacking limit.
    for (const CvUnit* unit : unitsLeftOut)
        if (CvTacticalPlot* plot = root->getTactPlotMutable(unit->plot()->GetPlotIndex()))
            plot->addNonSimFriendlyUnit(unit);
    // A loaded ship's danger counts all its cargo, recorded before any scoring as native does.
    if (MOD_VOX_TACTICAL_AIR_SEARCH) root->recordCarrierCargo();
    // Prepare the extracted city-threat credit once all root tactical plots are populated.
    TacticalAIHelpers::SetSearchCityFlavorTerms(root, static_cast<PlayerTypes>(context.Player()));
    root->refreshVolatilePlotProperties(true);
    root->addInitialAssignments();
    root->countEnemiesAndCheckVisibility();
    root->setFirstInterestingAssignment(root->getAssignments().size());
    // Prepare the route set and starting trade score after all initial assignments.
    TacticalAIHelpers::SetSearchTradeRoutes(root, static_cast<PlayerTypes>(context.Player()));
    // Choose the support movers where native search does, before the cap and before any attack is scored.
    root->chooseSupportUnits(participants);
    return root;
}

// Resolves the admitted participant facades for one decision in caller order.
DecisionStatus ResolveParticipants(PolicyContext& staged, std::vector<const CvUnit*>* participants, DecisionFailure* failure)
{
    const std::vector<UnitRef>& requested = staged.RequestParticipants();
    const i8 player = static_cast<i8>(staged.Player());
    participants->clear();
    for (size_t index = 0; index < requested.size(); ++index)
    {
        if (requested[index].owner != player)
        {
            Fail(DECISION_MISSING_PARTICIPANT, 0, requested[index], kReasonNoParticipant, failure);
            return DECISION_MISSING_PARTICIPANT;
        }
        CvUnit* unit = staged.FindUnit(requested[index]);
        if (unit == 0)
        {
            Fail(DECISION_MISSING_PARTICIPANT, 0, requested[index], kReasonNoParticipant, failure);
            return DECISION_MISSING_PARTICIPANT;
        }
        participants->push_back(unit);
    }
    return DECISION_OK;
}

// Applies the native admission gate the search's first pass uses.
bool NativeEligible(const CvUnit* unit)
{
    return unit != 0 && unit->canUseNow() &&
        (unit->isNativeDomain(unit->plot()) || unit->plot()->getNumUnits() == 1 || unit->plot()->isCity() ||
            (STacticalStopScope::UsesEmbarked() && unit->isEmbarked()));
}

// Answers whether a plot lies within the search area native search prunes reach to.
bool InSearchArea(i32 plotIndex, DomainTypes domain)
{
    return TacticalAIHelpers::GetPlotDistanceToTarget(plotIndex, domain) <= kSearchAreaDistance;
}

// Collects the unit's own plot and both reach walks' plots that lie in the search area, or stops at
// the first one when no set is given. With the air search an aircraft never moves in the search: it
// has only its base, which its carrier may bring into reach of the target this turn.
bool SearchAreaReach(const CvUnit* unit, std::set<i32>* plots)
{
    const DomainTypes domain = unit->getDomainType();
    bool found = false;
    const i32 own = unit->plot()->GetPlotIndex();
    if (InSearchArea(own, domain))
    {
        if (plots == 0) return true;
        plots->insert(own);
        found = true;
    }
    if (MOD_VOX_TACTICAL_AIR_SEARCH && domain == DOMAIN_AIR)
        return found || TacticalAIHelpers::GetCargoLaunchPlots(unit, gTargetPlot).size() > 1U;
    const int walks[2] = { CvUnit::MOVEFLAG_IGNORE_STACKING_SELF | CvUnit::MOVEFLAG_IGNORE_DANGER,
        CvUnit::MOVEFLAG_IGNORE_ENEMIES | CvUnit::MOVEFLAG_IGNORE_ZOC };
    for (int walk = 0; walk < 2; ++walk)
    {
        const ReachablePlots reach = TacticalAIHelpers::GetAllPlotsInReachThisTurn(unit, unit->plot(),
            walks[walk] | STacticalStopScope::MoveFlags(*unit), 0,
            unit->getMoves());
        for (ReachablePlots::const_iterator plot = reach.begin(); plot != reach.end(); ++plot)
            if (InSearchArea(plot->iPlotIndex, domain) && STacticalStopScope::Allows(unit->GetID(), plot->iPlotIndex))
            {
                if (plots == 0) return true;
                plots->insert(plot->iPlotIndex);
                found = true;
            }
    }
    return found;
}
