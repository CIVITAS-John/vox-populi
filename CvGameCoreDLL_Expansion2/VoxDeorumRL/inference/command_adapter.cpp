// Installed from simulator/src/replica/commands/command_adapter.cpp. Edit that source, then reinstall.

#include "CvGameCoreDLLPCH.h"
#include "command_adapter.h"
#include "command_internal.h"
#ifdef VOX_SIMULATOR_GENERATED_HEADER
#include "execution/move_route.h"
#else
#include "move_route.h"
#endif

#include <algorithm>

using namespace simulatorCommands;

namespace {

// Finds one unit's stats in the position's available or ended lists.
const SUnitStats* FindPositionStats(const CvTacticalPosition& position, int unitId)
{
    const SUnitStats* stats = position.getAvailableUnitStats(unitId);
    if (stats != 0) return stats;
    const std::vector<SUnitStats>& ended = position.getFinishedUnits();
    for (size_t index = 0; index < ended.size(); ++index)
        if (ended[index].iUnitID == unitId) return &ended[index];
    return 0;
}

// Lets the native sweep scorer skip the ranking bonus for one scope of trials and restores the
// previous setting. A trial keeps only legality, which the bonus never changes.
struct TrialSweepScope
{
    int previous;
    // Turns the bonus off.
    TrialSweepScope() : previous(gVoxSkipSweepRankBonus) { gVoxSkipSweepRankBonus = 1; }
    // Restores the previous setting.
    ~TrialSweepScope() { gVoxSkipSweepRankBonus = previous; }
};

} // namespace

// Binds the adapter to one staged session context, its admitted participant set, and the
// runtime caller's allowed command families.
VoxTacticalCommandAdapter::VoxTacticalCommandAdapter(PolicyContext& context, const std::vector<const CvUnit*>& participants,
    u32 supportedFamilies, RootMoveChecks& rootMoveChecks,
    const STacticalMovementGate* movement)
    : context_(context), participants_(participants), supportedFamilies_(supportedFamilies), position_(0), target_(0),
      saveMovement_(0), returnToStart_(false), rootMoveChecks_(rootMoveChecks), movement_(movement)
{
}

// Initializes the root position through the shared native setup sequence and records the
// caller constraints and start plots. Returns the root or null when an arena slot is unavailable.
CvTacticalPosition* VoxTacticalCommandAdapter::InitializeRoot(eAggressionLevel aggression, CvPlot* target, bool targetDistanceRelevant,
    bool returnToStart, i32 saveMovement, DecisionFailure* failure)
{
    target_ = target;
    saveMovement_ = saveMovement;
    returnToStart_ = returnToStart;
    startPlots_.clear();
    for (size_t index = 0; index < participants_.size(); ++index)
        startPlots_.push_back(participants_[index]->plot()->GetPlotIndex());
    CvTacticalPosition* root = InitializeNativeRoot(context_, participants_, aggression, target,
        targetDistanceRelevant, returnToStart, saveMovement, failure);
    position_ = root;
    return root;
}

// Validates one command against the current chain position and advances the chain.
DecisionStatus VoxTacticalCommandAdapter::ExpandCommand(const PolicyCommand& command, u32 commandIndex, DecisionFailure* failure)
{
    position_->updateMovePlotsIfRequired();
    return RunCommand(command, commandIndex, true, failure);
}

// Runs one command's checks and native child trial, keeping the child only when commit is set.
// The caller first runs the native lazy reach refresh on the current position. A trial only
// changes its own child, so the parent stays refreshed across the trials of one mask.
DecisionStatus VoxTacticalCommandAdapter::RunCommand(const PolicyCommand& command, u32 commandIndex, bool commit,
    DecisionFailure* failure, const LegalTrial* observe)
{
    CvTacticalPosition* parent = position_;
    if (command.kind == POLICY_COMMAND_MOVE)
    {
        // Native ground assignments require the current plot. Check it before temporarily
        // adding a fog destination, which must not turn an absent origin into a valid one.
        const SUnitStats* stats = parent->getAvailableUnitStats(command.actor.id);
        if (stats != 0 && stats->eMoveStrategy != MS_AIR && parent->getTactPlot(stats->iPlotIndex) == 0)
        {
            Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonActorPlotOutside, failure);
            return DECISION_ILLEGAL_COMMAND;
        }
    }
    // Policy movement may deliberately enter explored fog beyond the native participant ring. The
    // named destination joins the position's tactical plots for the check, and stays only when
    // the move commits; the saved storage puts the parent back otherwise.
    const bool fog = ChangesParent(command);
    SCoWField<std::vector<std::pair<unsigned short, unsigned char> > > savedLookup;
    SCoWField<std::vector<CvTacticalPlot> > savedPlots;
    bool fogAdded = false;
    if (fog)
    {
        savedLookup = parent->tactPlotLookup;
        savedPlots = parent->tactPlots;
        fogAdded = parent->addTacticalPlot(context_.FindPlot(command.destinationPlot), participants_);
    }
    Transition transition;
    DecisionStatus status = BuildTransition(command, commandIndex, &transition, failure);
    if (status == DECISION_OK) status = CheckFamilies(transition, commandIndex, command.actor, failure);
    CvTacticalPosition* child = 0;
    bool restart = false;
    std::vector<int> deaths;
    if (status == DECISION_OK) status = TryTransition(transition, commandIndex, &child, &restart, &deaths, failure);
    if (status == DECISION_OK)
    {
        if (commit) status = Commit(transition, child, restart, deaths, commandIndex, failure);
        else
        {
            if (observe) (*observe)(command, *child);
            parent->removeChild(child);
        }
    }
    if (fogAdded && (status != DECISION_OK || !commit))
    {
        parent->tactPlotLookup = savedLookup;
        parent->tactPlots = savedPlots;
    }
    return status;
}

// Builds the transition for one command from side-effect-free checks and native scoring.
DecisionStatus VoxTacticalCommandAdapter::BuildTransition(const PolicyCommand& command, u32 commandIndex,
    Transition* transition, DecisionFailure* failure)
{
    // The native scorers write into the assignment arena's next slot without consuming it.
    if (gAssignmentStorage.peekNext() == 0)
    {
        Fail(DECISION_CAPACITY, commandIndex, command.actor, kReasonAssignmentArena, failure);
        return DECISION_CAPACITY;
    }
    switch (command.kind)
    {
    case POLICY_COMMAND_MOVE:
        return BuildMove(command, commandIndex, transition, failure);
    case POLICY_COMMAND_SWAP:
        return BuildSwap(command, commandIndex, transition, failure);
    case POLICY_COMMAND_MELEE_ATTACK:
        return BuildMeleeAttack(command, commandIndex, transition, failure);
    case POLICY_COMMAND_RANGED_ATTACK:
        return BuildRangedAttack(command, commandIndex, transition, failure);
    case POLICY_COMMAND_PILLAGE:
        return BuildPillage(command, commandIndex, transition, failure);
    case POLICY_COMMAND_FINISH:
        return BuildFinish(command, commandIndex, transition, failure);
    case POLICY_COMMAND_AIR_SWEEP:
        return BuildAirSweep(command, commandIndex, transition, failure);
    case POLICY_COMMAND_PATROL:
        return BuildPatrol(command, commandIndex, transition, failure);
    default:
        Fail(DECISION_MALFORMED_COMMAND, commandIndex, command.actor, kReasonUnknownKind, failure);
        return DECISION_MALFORMED_COMMAND;
    }
}

// Answers whether a move names an explored or adjacent destination outside the tactical plots.
bool VoxTacticalCommandAdapter::IsFogDestination(const PolicyCommand& command) const
{
    if (position_->getTactPlot(command.destinationPlot) != 0) return false;
    const CvPlot* destination = context_.FindPlot(command.destinationPlot);
    const CvPlayerAI* actor = context_.FindPlayer(static_cast<PlayerTypes>(context_.Player()));
    const CvUnit* movingUnit = context_.FindUnit(command.actor);
    const bool adjacentUnknown = destination != 0 && movingUnit != 0 && movingUnit->plot() != 0 &&
        destination->isAdjacent(movingUnit->plot());
    return destination != 0 && actor != 0 && (destination->isRevealed(actor->getTeam()) || adjacentUnknown);
}

// Resolves the acting unit's stats in the current position and rejects dead or ended
// actors with distinct stable reasons.
DecisionStatus VoxTacticalCommandAdapter::ResolveActor(const PolicyCommand& command, u32 commandIndex, const SUnitStats** stats, DecisionFailure* failure)
{
    *stats = position_->getAvailableUnitStats(command.actor.id);
    if (*stats == 0)
    {
        if (IsPredictedDead(command.actor))
            Fail(DECISION_UNIT_UNUSABLE, commandIndex, command.actor, kReasonPredictedDead, failure);
        else if (HasEndedActions(command.actor.id))
            Fail(DECISION_UNIT_UNUSABLE, commandIndex, command.actor, kReasonNoActionsLeft, failure);
        else
            Fail(DECISION_UNIT_UNUSABLE, commandIndex, command.actor, kReasonNotInPosition, failure);
        return DECISION_UNIT_UNUSABLE;
    }
    return DECISION_OK;
}

// Answers whether the actor already ended its simulated actions.
bool VoxTacticalCommandAdapter::HasEndedActions(int unitId) const
{
    const std::vector<SUnitStats>& ended = position_->getFinishedUnits();
    for (size_t index = 0; index < ended.size(); ++index)
        if (ended[index].iUnitID == unitId) return true;
    return false;
}

// Rejects a transition whose assignments the runtime caller does not allow.
DecisionStatus VoxTacticalCommandAdapter::CheckFamilies(const Transition& transition, u32 commandIndex, const UnitRef& actor,
    DecisionFailure* failure) const
{
    for (size_t index = 0; index < transition.count; ++index)
    {
        const u32 family = AssignmentActionFamily(transition.assignments[index].eAssignmentType);
        if (family == UINT_MAX || (family != 0U && (supportedFamilies_ & family) == 0U))
        {
            Fail(DECISION_ILLEGAL_COMMAND, commandIndex, actor, kReasonFamilyUnsupported, failure);
            return DECISION_ILLEGAL_COMMAND;
        }
    }
    return DECISION_OK;
}

// Applies the transition to a fresh arena child of the current position and checks the
// caller constraints on it. The arena slot is peeked, not consumed, so a removed child leaves
// the slot for the next one, exactly as native candidate expansion reuses rejected children.
DecisionStatus VoxTacticalCommandAdapter::TryTransition(const Transition& transition, u32 commandIndex, CvTacticalPosition** child,
    bool* restart, std::vector<int>* deaths, DecisionFailure* failure)
{
    CvTacticalPosition* next = gTactPosStorage.peekNext();
    if (next == 0)
    {
        Fail(DECISION_CAPACITY, commandIndex, transition.units[0], kReasonPositionArena, failure);
        return DECISION_CAPACITY;
    }
    position_->addChild(next);
    *restart = false;
    if (transition.mode != TRANSITION_APPLY)
    {
        // A unit with actions remaining ends its simulated turn through the native A_FINISH_TEMP
        // transition, which books it as not-quite-finished. The recorded entry keeps the A_FINISH or
        // A_AIRPATROL label of its construction.
        // An aircraft group leader's finish stands the rest of its group down with it, in unit ID
        // order, through the same native helper as search. Their rows are finishes too. A patrol
        // ends only its own fighter, so the next group member leads.
        const size_t entry = next->getAssignmentsMutable().size();
        STacticalAssignment temporary = transition.assignments[0];
        temporary.eAssignmentType = A_FINISH_TEMP;
        CvTacticalPosition::AddAssignmentResult result = CvTacticalPosition::RESULT_NOT_ADDED;
        CvTacticalPosition::AddAssignmentResult unused = CvTacticalPosition::RESULT_NOOP;
        if (transition.mode == TRANSITION_PATROL) result = next->addAssignment(temporary);
        else next->addAssignmentsWithAirGroups(temporary, 0, result, unused);
        if (result == CvTacticalPosition::RESULT_NOT_ADDED)
        {
            position_->removeChild(next);
            Fail(DECISION_ILLEGAL_COMMAND, commandIndex, transition.units[0], kReasonTransitionRejected, failure);
            return DECISION_ILLEGAL_COMMAND;
        }
        *restart = result == CvTacticalPosition::RESULT_ADDED_W_VIS_CHANGE;
        for (size_t row = entry; row < next->getAssignments().size(); ++row)
            next->getAssignmentsMutable()[row].eAssignmentType = transition.assignments[0].eAssignmentType;
    }
    else
    {
        // A swap's coupled pair shares one child; either rejection undoes the whole command.
        for (size_t index = 0; index < transition.count; ++index)
        {
            const CvTacticalPosition::AddAssignmentResult result = next->addAssignment(transition.assignments[index]);
            if (result == CvTacticalPosition::RESULT_NOT_ADDED)
            {
                position_->removeChild(next);
                Fail(DECISION_ILLEGAL_COMMAND, commandIndex, transition.units[index], kReasonTransitionRejected, failure);
                return DECISION_ILLEGAL_COMMAND;
            }
            if (result == CvTacticalPosition::RESULT_ADDED_W_VIS_CHANGE) *restart = true;
        }
        for (size_t index = 0; index < transition.count; ++index)
            if (TrackPredictedDeath(next, transition.assignments[index]))
                deaths->push_back(transition.assignments[index].iUnitID);
    }
    const DecisionStatus status = CheckCallerConstraints(transition, next, *deaths, commandIndex, failure);
    if (status != DECISION_OK)
    {
        position_->removeChild(next);
        return status;
    }
    *child = next;
    return DECISION_OK;
}

// Checks native completion constraints when a living actor finalizes or exhausts its actions.
// Available actors can keep acting or return to the caller, as native blocked and early finishes do.
// Every actor finalizes through a transition it takes, so this check also covers the end of a plan.
DecisionStatus VoxTacticalCommandAdapter::CheckCallerConstraints(const Transition& transition, CvTacticalPosition* child,
    const std::vector<int>& deaths, u32 commandIndex, DecisionFailure* failure) const
{
    for (size_t index = 0; index < transition.count; ++index)
    {
        const int unitId = transition.assignments[index].iUnitID;
        // A predicted-dead unit cannot hold movement obligations.
        if (std::find(deaths.begin(), deaths.end(), unitId) != deaths.end()) continue;
        const SUnitStats* stats = FindPositionStats(*child, unitId);
        if (stats == 0) continue;
        // Aircraft act from their base and may sail along with their carrier, so native holds
        // them to neither the movement reserve nor the start plot.
        if (stats->eMoveStrategy == MS_AIR) continue;
        const bool explicitFinish = transition.assignments[index].eAssignmentType == A_FINISH;
        if (!explicitFinish && (child->getAvailableUnitStats(unitId) != 0 ||
                (stats->eLastAssignment == A_BLOCKED && stats->iMovesLeft > 0))) continue;
        if (stats->iMovesLeft < saveMovement_)
        {
            Fail(DECISION_COMPLETION_RESERVE, commandIndex, transition.units[index], kReasonReserveViolation, failure);
            return DECISION_COMPLETION_RESERVE;
        }
        const i32 start = StartPlot(unitId);
        if (!returnToStart_ || start < 0 || stats->iPlotIndex == start) continue;
        Fail(DECISION_COMPLETION_POSITION, commandIndex, transition.units[index], kReasonFinalizedAwayFromStart, failure);
        return DECISION_COMPLETION_POSITION;
    }
    return DECISION_OK;
}

// Consumes the arena slots of an accepted transition and advances the chain to its child.
DecisionStatus VoxTacticalCommandAdapter::Commit(const Transition& transition, CvTacticalPosition* child, bool restart,
    const std::vector<int>& deaths, u32 commandIndex, DecisionFailure* failure)
{
    for (u32 slot = 0; slot < transition.scoredSlots; ++slot)
    {
        if (gAssignmentStorage.peekNext() == 0)
        {
            position_->removeChild(child);
            Fail(DECISION_CAPACITY, commandIndex, transition.units[slot < transition.count ? slot : 0], kReasonAssignmentArena, failure);
            return DECISION_CAPACITY;
        }
        gAssignmentStorage.consumeOne();
    }
    gTactPosStorage.consumeOne();
    position_ = child;
    if (transition.mode == TRANSITION_APPLY) useRootRoutes_ = false;
    commandProducedFirst_.push_back(produced_.size());
    for (size_t index = 0; index < transition.count; ++index) produced_.push_back(transition.assignments[index]);
    // The group members a leader's finish stood down follow its row in the child's history, and
    // are finished with it.
    if (transition.mode == TRANSITION_FINISH_TEMP && child->getParent() != 0)
    {
        const std::vector<STacticalAssignment>& history = child->getAssignments();
        for (size_t entry = child->getParent()->getAssignments().size() + 1; entry < history.size(); ++entry)
        {
            produced_.push_back(history[entry]);
            finishedActors_.push_back(OwnUnit(static_cast<i8>(context_.Player()), history[entry].iUnitID));
            groupStoodDown_.push_back(OwnUnit(static_cast<i8>(context_.Player()), history[entry].iUnitID));
        }
    }
    if (restart)
    {
        // The native combo-move pattern appends the restart marker after the command's assignments.
        STacticalAssignment marker;
        marker.init(-1, -1, transition.assignments[0].iUnitID, 0, transition.assignments[0].eMoveType, A_RESTART,
            PreviousPlotScore(transition.assignments[0].iUnitID, *child));
        marker.SetScore(0, 0, 0);
        child->getAssignmentsMutable().push_back(marker);
        produced_.push_back(marker);
        restartPending_ = true;
    }
    for (size_t index = 0; index < deaths.size(); ++index)
    {
        const UnitRef dead = OwnUnit(static_cast<i8>(context_.Player()), deaths[index]);
        if (std::find(deadActors_.begin(), deadActors_.end(), dead) == deadActors_.end()) deadActors_.push_back(dead);
    }
    if (transition.mode != TRANSITION_APPLY) finishedActors_.push_back(transition.units[0]);
    return DECISION_OK;
}

// Removes an attacker the forecast kills from the child's lists, returning true when it dies.
bool VoxTacticalCommandAdapter::TrackPredictedDeath(CvTacticalPosition* child, const STacticalAssignment& assignment) const
{
    if (assignment.eAssignmentType != A_MELEEATTACK && assignment.eAssignmentType != A_MELEEKILL &&
        assignment.eAssignmentType != A_MELEEKILL_NO_ADVANCE && assignment.eAssignmentType != A_RANGEATTACK &&
        assignment.eAssignmentType != A_RANGEKILL && assignment.eAssignmentType != A_AIRSWEEP) return false;
    const CvUnit* unit = context_.FindUnit(OwnUnit(static_cast<i8>(context_.Player()), assignment.iUnitID));
    if (unit == 0) return false;
    // Native removes an aircraft from the position once the plan's damage to it reaches its hit
    // points, as it removes a fired missile, which does not die.
    if (assignment.eMoveType == MS_AIR)
    {
        const SUnitStats* before = position_->getAvailableUnitStats(assignment.iUnitID);
        const int planned = (before != 0 ? before->iSelfDamage : 0) + assignment.iSelfDamage;
        return !unit->isSuicide() && unit->GetCurrHitPoints() - planned <= 0;
    }
    // The last attack can move the actor to the pending list. Keep earlier damage and
    // pillage healing when deciding whether that actor lives to receive a closing row.
    const SUnitStats* stats = FindPositionStats(*child, assignment.iUnitID);
    const int selfDamage = stats != 0 ? stats->iSelfDamage : assignment.iSelfDamage;
    if (unit->GetCurrHitPoints() - selfDamage > 0) return false;
    // The native position keeps a predicted-dead attacker on its lists. The adapter
    // removes it so later commands and support placement cannot reuse or shelter
    // behind a unit the forecast says will not survive the counterattack.
    RemoveFromAvailable(child, assignment.iUnitID);
    RemoveFromNotQuiteFinished(child, assignment.iUnitID);
    return true;
}

// Erases one unit from a child's available list through the friend hook.
void VoxTacticalCommandAdapter::RemoveFromAvailable(CvTacticalPosition* child, int unitId)
{
    std::vector<SUnitStats>& units = child->availableUnits.write();
    for (size_t index = 0; index < units.size(); ++index)
        if (units[index].iUnitID == unitId)
        {
            units.erase(units.begin() + static_cast<std::ptrdiff_t>(index));
            return;
        }
}

// Erases one unit from a child's not-quite-finished list through the friend hook.
void VoxTacticalCommandAdapter::RemoveFromNotQuiteFinished(CvTacticalPosition* child, int unitId)
{
    std::vector<SUnitStats>& units = child->notQuiteFinishedUnits.write();
    for (size_t index = 0; index < units.size(); ++index)
        if (units[index].iUnitID == unitId)
        {
            units.erase(units.begin() + static_cast<std::ptrdiff_t>(index));
            return;
        }
}

// Answers whether the actor was already recorded as predicted dead.
bool VoxTacticalCommandAdapter::IsPredictedDead(const UnitRef& actor) const
{
    return std::find(deadActors_.begin(), deadActors_.end(), actor) != deadActors_.end();
}

// Returns one participant's start plot, or -1 for a unit outside the participant set.
i32 VoxTacticalCommandAdapter::StartPlot(int unitId) const
{
    for (size_t index = 0; index < participants_.size(); ++index)
        if (participants_[index]->GetID() == unitId) return startPlots_[index];
    return -1;
}

// Builds the move transition through the native move scorer.
DecisionStatus VoxTacticalCommandAdapter::BuildMove(const PolicyCommand& command, u32 commandIndex,
    Transition* transition, DecisionFailure* failure)
{
    const SUnitStats* stats = 0;
    DecisionStatus status = ResolveActor(command, commandIndex, &stats, failure);
    if (status != DECISION_OK) return status;
    if (command.destinationPlot == stats->iPlotIndex)
    {
        Fail(DECISION_MALFORMED_COMMAND, commandIndex, command.actor, kReasonMoveToCurrentPlot, failure);
        return DECISION_MALFORMED_COMMAND;
    }
    // The cache includes fog. RunCommand has added the destination if this move may enter it.
    const ReachablePlots& reach = position_->getReachablePlotsForUnit(*stats);
    const ReachablePlots::const_iterator entry = std::find(reach.begin(), reach.end(), SMovePlot(command.destinationPlot));
    const CvTacticalPlot* destination = position_->getTactPlotForMove(command.destinationPlot, stats->pUnit);
    if (entry == reach.end() || !destination || !STacticalStopScope::Allows(stats->iUnitID, command.destinationPlot))
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonUnreachableDestination, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    if (destination->isEnemy())
    {
        // Native candidate generation never moves into an enemy plot; that is an attack.
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonEnemyDestination, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    // Native search can move a blocker first or pair the moves as a swap. An ordinary
    // policy move must be executable now, even when the occupant still has moves left.
    if ((IsCombatUnit(*stats) && destination->IsSimUnitBlocking(DomainForUnit(stats->pUnit))) ||
        position_->countBlockingUnitsAtPlot(command.destinationPlot, stats->eMoveStrategy, BlockingDomainForUnit(stats->pUnit)) != 0)
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonBlockedDestination, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    // Until the first non-finish command, the bound board still describes every mover's route.
    // After that, simulated occupancy and movement can differ from the bound board.
    if (useRootRoutes_)
    {
        const auto key = std::make_pair(stats->iUnitID, command.destinationPlot);
        auto check = rootMoveChecks_.lower_bound(key);
        if (check == rootMoveChecks_.end() || check->first != key)
            check = rootMoveChecks_.emplace_hint(check, key, OfferedMoveRoute(*context_.FindUnit(command.actor),
                context_.FindPlot(command.destinationPlot), movement_));
        if (check->second)
        {
            Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, check->second, failure);
            return DECISION_ILLEGAL_COMMAND;
        }
    }
    // The native scorer derives the path cost, capture classification, healing, and
    // zone-of-control effects from the post-move movement value. A unit moving again after its
    // swap keeps the scorer's move kind, as native's chain combo relabels such a double move to
    // A_MOVE before the position applies it.
    SUnitStats tempUnit = *stats;
    tempUnit.iMovesLeft = entry->iMovesLeft;
    transition->assignments[0] = *ScorePlotForMove(tempUnit, destination, *position_, EM_INTERMEDIATE);
    transition->units[0] = command.actor;
    transition->count = 1;
    transition->scoredSlots = 1;
    return DECISION_OK;
}

// Builds the swap transition as the native coupled pair.
DecisionStatus VoxTacticalCommandAdapter::BuildSwap(const PolicyCommand& command, u32 commandIndex, Transition* transition, DecisionFailure* failure)
{
    const SUnitStats* actorStats = 0;
    DecisionStatus status = ResolveActor(command, commandIndex, &actorStats, failure);
    if (status != DECISION_OK) return status;
    if (command.swapPartner == command.actor)
    {
        Fail(DECISION_MALFORMED_COMMAND, commandIndex, command.actor, kReasonSwapSelf, failure);
        return DECISION_MALFORMED_COMMAND;
    }
    const SUnitStats* partnerStats = position_->getAvailableUnitStats(command.swapPartner.id);
    if (partnerStats == 0)
    {
        Fail(DECISION_MISSING_PARTICIPANT, commandIndex, command.swapPartner, kReasonNoParticipant, failure);
        return DECISION_MISSING_PARTICIPANT;
    }
    if (command.destinationPlot != partnerStats->iPlotIndex || command.swapPartnerDestination != actorStats->iPlotIndex)
    {
        Fail(DECISION_MALFORMED_COMMAND, commandIndex, command.actor, kReasonSwapExchange, failure);
        return DECISION_MALFORMED_COMMAND;
    }
    const CvUnit* actorUnit = context_.FindUnit(command.actor);
    const CvUnit* partnerUnit = context_.FindUnit(command.swapPartner);
    if (actorUnit == 0 || partnerUnit == 0)
    {
        Fail(DECISION_MISSING_PARTICIPANT, commandIndex, command.actor, kReasonNoParticipant, failure);
        return DECISION_MISSING_PARTICIPANT;
    }
    // Native swap preconditions: exactly one blocker, the partner, of the actor's domain,
    // that is ready to swap and was not just swapped in itself.
    const DomainTypes domain = BlockingDomainForUnit(actorUnit);
    int blockingUnitId = -1;
    if (position_->countBlockingUnitsAtPlot(command.destinationPlot, actorStats->eMoveStrategy, domain, &blockingUnitId) != 1 ||
        blockingUnitId != command.swapPartner.id ||
        partnerUnit->getDomainType() != actorUnit->getDomainType() ||
        !partnerUnit->ReadyToSwap())
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonSwapPreconditions, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    const STacticalAssignment* partnerLatest = position_->getLatestAssignment(command.swapPartner.id);
    if (partnerLatest != 0 && partnerLatest->eAssignmentType == A_MOVE_SWAP)
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.swapPartner, kReasonSwapJustSwapped, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    const ReachablePlots& partnerReach = position_->getReachablePlotsForUnit(*partnerStats);
    const ReachablePlots::const_iterator partnerEntry = std::find(partnerReach.begin(), partnerReach.end(), SMovePlot(command.swapPartnerDestination));
    const CvTacticalPlot* partnerDestination = position_->getTactPlotForMove(command.swapPartnerDestination, partnerUnit);
    if (partnerEntry == partnerReach.end() || partnerDestination == 0 ||
        !STacticalStopScope::Allows(partnerStats->iUnitID, command.swapPartnerDestination))
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.swapPartner, kReasonSwapPartnerUnreachable, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    const CvTacticalPlot* actorDestination = position_->getTactPlotForMove(command.destinationPlot, actorUnit);
    const ReachablePlots& actorReach = position_->getReachablePlotsForUnit(*actorStats);
    const ReachablePlots::const_iterator actorEntry = std::find(actorReach.begin(), actorReach.end(), SMovePlot(command.destinationPlot));
    if (actorEntry == actorReach.end() || !actorDestination || !STacticalStopScope::Allows(actorStats->iUnitID, command.destinationPlot))
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonUnreachableDestination, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    // Both moves are constructed by the native scorer, then relabeled to the native coupled swap
    // assignments in the native order. Each result is copied before the next scorer call reuses
    // the arena slot.
    SUnitStats tempActor = *actorStats;
    tempActor.iMovesLeft = actorEntry->iMovesLeft;
    transition->assignments[0] = *ScorePlotForMove(tempActor, actorDestination, *position_, EM_INTERMEDIATE);
    transition->assignments[0].eAssignmentType = A_MOVE_SWAP;
    SUnitStats tempPartner = *partnerStats;
    tempPartner.iMovesLeft = partnerEntry->iMovesLeft;
    transition->assignments[1] = *ScorePlotForMove(tempPartner, partnerDestination, *position_, EM_INTERMEDIATE);
    transition->assignments[1].eAssignmentType = A_MOVE_SWAP_REVERSE;
    transition->units[0] = command.actor;
    transition->units[1] = command.swapPartner;
    transition->count = 2;
    transition->scoredSlots = 2;
    return DECISION_OK;
}

// Builds the melee attack transition through the native melee scorer.
DecisionStatus VoxTacticalCommandAdapter::BuildMeleeAttack(const PolicyCommand& command, u32 commandIndex, Transition* transition, DecisionFailure* failure)
{
    const SUnitStats* stats = 0;
    DecisionStatus status = ResolveActor(command, commandIndex, &stats, failure);
    if (status != DECISION_OK) return status;
    const CvUnit* unit = context_.FindUnit(command.actor);
    if (unit == 0)
    {
        Fail(DECISION_MISSING_PARTICIPANT, commandIndex, command.actor, kReasonNoParticipant, failure);
        return DECISION_MISSING_PARTICIPANT;
    }
    if (unit->IsCanAttackRanged() || !IsCombatUnit(*stats))
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonWrongAttackMode, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    if (NumAttacksForUnit(stats->iMovesLeft, stats->iAttacksLeft, unit->IsFreeAttackMoves()) == 0)
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonNoAttacksLeft, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    const CvTacticalPlot* target = position_->getTactPlotForMove(command.targetPlot, unit);
    if (target == 0 || !target->isEnemy())
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonNoEnemyAtTarget, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    // The policy may attack only an enemy the acting team saw at the root, where the token set is
    // fixed, or a defender the plan's certain escapes moved; native search also marks fogged plots
    // and invisible units as enemies.
    if (!simulatorObservation::HasVisibleEnemy(context_, command.targetPlot) &&
        !position_->hasPlannedEnemyAt(command.targetPlot))
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonTargetHiddenAtRoot, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    // Score the attack with the moves the unit would have left on arrival.
    const ReachablePlots& reach = position_->getReachablePlotsForUnit(*stats);
    const ReachablePlots::const_iterator entry = std::find(reach.begin(), reach.end(), SMovePlot(command.targetPlot));
    if (entry == reach.end() || !STacticalStopScope::Allows(stats->iUnitID, command.targetPlot))
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonTargetUnreachable, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    const CvTacticalPlot* assumedUnitPlot = position_->getTactPlot(stats->iPlotIndex);
    if (assumedUnitPlot == 0)
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonActorPlotOutside, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    if (!assumedUnitPlot->getPlot()->isAdjacent(target->getPlot()))
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonNotAdjacent, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    const STacticalAssignment* scored;
    {
        ScopedPlacementHold hold(*position_);
        scored = ScorePlotForMeleeAttack(*stats, assumedUnitPlot, target, entry->iMovesLeft, *position_);
    }
    // A sentinel on an unclassified attack means the scorer returned before effect
    // construction; a sentinel on a classified kill is the native formation preference,
    // whose complete effects the policy path keeps.
    if (!scored->IsAcceptable() && scored->eAssignmentType == A_MELEEATTACK)
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonAttackRejected, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    transition->assignments[0] = *scored;
    transition->units[0] = command.actor;
    transition->count = 1;
    transition->scoredSlots = 1;
    return DECISION_OK;
}

// Builds the ranged attack transition through the native ranged scorer.
DecisionStatus VoxTacticalCommandAdapter::BuildRangedAttack(const PolicyCommand& command, u32 commandIndex, Transition* transition, DecisionFailure* failure)
{
    const SUnitStats* stats = 0;
    DecisionStatus status = ResolveActor(command, commandIndex, &stats, failure);
    if (status != DECISION_OK) return status;
    const CvUnit* unit = context_.FindUnit(command.actor);
    if (unit == 0)
    {
        Fail(DECISION_MISSING_PARTICIPANT, commandIndex, command.actor, kReasonNoParticipant, failure);
        return DECISION_MISSING_PARTICIPANT;
    }
    if (!unit->IsCanAttackRanged())
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonWrongAttackMode, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    if (stats->eMoveStrategy == MS_AIR) return BuildAirStrike(command, commandIndex, *stats, *unit, transition, failure);
    // Native ranged candidates need attacks and moves left, free attack moves or not.
    if (stats->iAttacksLeft <= 0)
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonNoAttacksLeft, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    if (stats->iMovesLeft <= 0)
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonNoMovesToFire, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    const CvTacticalPlot* target = position_->getTactPlot(command.targetPlot);
    if (target == 0)
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonNoTacticalPlot, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    // Native ranged candidates need only an enemy on the tactical plot, including one revealed
    // during the engagement or an invisible unit. The policy may attack only an enemy unit or city
    // the acting team saw at the root, which always has a visible token.
    if (!target->isEnemy())
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonNoEnemyAtTarget, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    if (!simulatorObservation::HasVisibleEnemy(context_, command.targetPlot) &&
        !position_->hasPlannedEnemyAt(command.targetPlot))
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonTargetHiddenAtRoot, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    // A plan that moved a defender by a certain escape invalidates the root-cached ranged target list.
    std::vector<int> plannedTargets;
    const bool hasPlanned = !position_->getPlannedEnemies().empty();
    if (hasPlanned)
        plannedTargets = TacticalAIHelpers::GetPlotsUnderRangedAttackFrom(unit,
            GC.getMap().plotByIndex(stats->iPlotIndex), false, true);
    const std::vector<int>& rangePlots = hasPlanned ? plannedTargets : position_->getRangeAttackPlotsForUnit(*stats);
    if (std::find(rangePlots.begin(), rangePlots.end(), command.targetPlot) == rangePlots.end())
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonNotUnderRangedAttack, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    const CvTacticalPlot* assumedUnitPlot = position_->getTactPlot(stats->iPlotIndex);
    if (assumedUnitPlot == 0)
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonActorPlotOutside, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    // Native range strikes need the unit in its native domain, so embarked units and ships in a
    // city cannot fire, as the native ranged target search from reachable plots skips such plots.
    if (!unit->isNativeDomain(assumedUnitPlot->getPlot()))
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonOutsideNativeDomain, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    const STacticalAssignment* scored;
    {
        ScopedPlacementHold hold(*position_);
        scored = ScorePlotForRangedAttack(*stats, assumedUnitPlot, target, *position_);
    }
    if (!scored->IsAcceptable() && scored->eAssignmentType == A_RANGEATTACK)
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonAttackRejected, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    transition->assignments[0] = *scored;
    transition->units[0] = command.actor;
    transition->count = 1;
    transition->scoredSlots = 1;
    return DECISION_OK;
}

// Builds an air strike transition as native getPreferredAssignmentsForAirUnit scores one: the group
// leader strikes an enemy among its air targets from its base.
DecisionStatus VoxTacticalCommandAdapter::BuildAirStrike(const PolicyCommand& command, u32 commandIndex,
    const SUnitStats& stats, const CvUnit& unit, Transition* transition, DecisionFailure* failure)
{
    if (!position_->isAirGroupLeader(stats.iUnitID))
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonAirGroupLeader, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    if (stats.iAttacksLeft <= 0 || stats.iMovesLeft <= 0)
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonNoAttacksLeft, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    const CvTacticalPlot* base = position_->getTactPlot(stats.iPlotIndex);
    if (base == 0)
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonActorPlotOutside, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    const CvTacticalPlot* target = position_->getTactPlot(command.targetPlot);
    if (target == 0 || !target->isEnemy())
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonNoEnemyAtTarget, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    if (!simulatorObservation::HasVisibleEnemy(context_, command.targetPlot) &&
        !position_->hasPlannedEnemyAt(command.targetPlot))
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonTargetHiddenAtRoot, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    const std::vector<int> targets = TacticalAIHelpers::GetAirTargetPlots(&unit, base->getPlot(), *position_);
    const bool plannedTarget = position_->hasPlannedEnemyAt(command.targetPlot) &&
        unit.IsCanAttackRanged() && unit.canRangeStrike() &&
        plotDistance(*base->getPlot(), *target->getPlot()) <= unit.GetRange() &&
        unit.canEverRangeStrikeAt(target->getPlot()->getX(), target->getPlot()->getY(), base->getPlot(), false);
    if (std::find(targets.begin(), targets.end(), command.targetPlot) == targets.end() && !plannedTarget)
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonNotAirTarget, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    STacticalAssignment scored;
    ScorePlotForAirStrike(stats, base, target, *position_, scored);
    if (!scored.IsAcceptable() && scored.eAssignmentType == A_RANGEATTACK)
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonAttackRejected, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    transition->assignments[0] = scored;
    transition->units[0] = command.actor;
    transition->count = 1;
    transition->scoredSlots = 1;
    return DECISION_OK;
}

// Builds an air sweep transition as native getPreferredAssignmentsForAirUnit scores one: the group
// leader sweeps an enemy plot it can reach from its base, once per interceptor and once per set of ground
// victims without one, over the plot nearest the engagement target. Native search also keeps a wounded
// aircraft from sweeps without an interceptor, which is its preference and not a rule here.
DecisionStatus VoxTacticalCommandAdapter::BuildAirSweep(const PolicyCommand& command, u32 commandIndex,
    Transition* transition, DecisionFailure* failure)
{
    const SUnitStats* stats = 0;
    DecisionStatus status = ResolveActor(command, commandIndex, &stats, failure);
    if (status != DECISION_OK) return status;
    const CvUnit* unit = context_.FindUnit(command.actor);
    if (unit == 0)
    {
        Fail(DECISION_MISSING_PARTICIPANT, commandIndex, command.actor, kReasonNoParticipant, failure);
        return DECISION_MISSING_PARTICIPANT;
    }
    if (stats->eMoveStrategy != MS_AIR || !unit->canAirSweep())
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonWrongAttackMode, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    if (!position_->isAirGroupLeader(stats->iUnitID))
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonAirGroupLeader, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    if (stats->iAttacksLeft <= 0 || stats->iMovesLeft <= 0)
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonNoAttacksLeft, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    const CvTacticalPlot* base = position_->getTactPlot(stats->iPlotIndex);
    if (base == 0)
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonActorPlotOutside, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    const CvTacticalPlot* target = position_->getTactPlot(command.targetPlot);
    if (target == 0 || !target->isEnemy())
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonNoEnemyAtTarget, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    if (!simulatorObservation::HasVisibleEnemy(context_, command.targetPlot) &&
        !position_->hasPlannedEnemyAt(command.targetPlot))
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonTargetHiddenAtRoot, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    const CvPlot* basePlot = base->getPlot();
    if (!unit->canAirSweepAt(target->getPlot()->getX(), target->getPlot()->getY(), basePlot))
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonTargetUnreachable, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    ScopedPlacementHold hold(*position_);
    const CvUnit* interceptor = TacticalAIHelpers::GetBestInterceptorInPosition(target->getPlot(), unit, *position_);
    std::vector<std::pair<int, const CvUnit*> > sweeps;
    std::vector<int> unopposed;
    TacticalAIHelpers::GetAirSweepPlotLists(unit, basePlot, *position_, sweeps, unopposed);
    if (interceptor == 0 && std::find(unopposed.begin(), unopposed.end(), static_cast<int>(command.targetPlot)) == unopposed.end())
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonNoInterceptor, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    if (interceptor != 0 && std::find(sweeps.begin(), sweeps.end(), std::make_pair(static_cast<int>(command.targetPlot), interceptor)) == sweeps.end())
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonSweepPlot, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    STacticalAssignment scored;
    ScorePlotForAirSweep(*stats, base, target, *position_, scored);
    if (!scored.IsAcceptable() || scored.eAssignmentType != A_AIRSWEEP)
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonAttackRejected, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    transition->assignments[0] = scored;
    transition->units[0] = command.actor;
    transition->count = 1;
    transition->scoredSlots = 1;
    return DECISION_OK;
}

// Builds the pillage transition at the actor's current speculative plot.
DecisionStatus VoxTacticalCommandAdapter::BuildPillage(const PolicyCommand& command, u32 commandIndex, Transition* transition, DecisionFailure* failure)
{
    const SUnitStats* stats = 0;
    DecisionStatus status = ResolveActor(command, commandIndex, &stats, failure);
    if (status != DECISION_OK) return status;
    const CvUnit* unit = context_.FindUnit(command.actor);
    if (unit == 0)
    {
        Fail(DECISION_MISSING_PARTICIPANT, commandIndex, command.actor, kReasonNoParticipant, failure);
        return DECISION_MISSING_PARTICIPANT;
    }
    const CvTacticalPlot* plot = position_->getTactPlot(stats->iPlotIndex);
    if (plot == 0)
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonActorPlotOutside, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    if (!unit->canPillage(plot->getPlot()))
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonNothingToPillage, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    if (position_->plotHasAssignmentOfType(stats->iPlotIndex, A_PILLAGE))
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonAlreadyPillaged, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    transition->assignments[0] = *ScorePlotForPillageMove(*stats, plot, stats->iMovesLeft, *position_);
    transition->units[0] = command.actor;
    transition->count = 1;
    transition->scoredSlots = 1;
    return DECISION_OK;
}

// Scores a final plot as native does. The caller copies the row before scoring the next unit.
DecisionStatus VoxTacticalCommandAdapter::ScoreFinish(const SUnitStats& stats, u32 commandIndex,
    STacticalAssignment* row, DecisionFailure* failure, const std::vector<int>* patrols)
{
    const UnitRef actor = OwnUnit(static_cast<i8>(context_.Player()), stats.iUnitID);
    const CvTacticalPlot* plot = position_->getTactPlot(stats.iPlotIndex);
    if (plot == 0)
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, actor, kReasonActorPlotOutside, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    if (gAssignmentStorage.peekNext() == 0)
    {
        Fail(DECISION_CAPACITY, commandIndex, actor, kReasonAssignmentArena, failure);
        return DECISION_CAPACITY;
    }
    *row = *ScorePlotForMove(stats, plot, *position_, EM_FINAL, nullptr, patrols);
    row->eAssignmentType = A_FINISH;
    row->iRemainingMoves = static_cast<short>(stats.iMovesLeft);
    return DECISION_OK;
}

// Normal completion gives living, exhausted units their native skip or aircraft processing.
// Dead actors leave the pending list. Holds and group stand-downs already have finish rows.
// Only the explicit patrols that survive count as air cover for the closing holds.
DecisionStatus VoxTacticalCommandAdapter::FinishExhausted(u32 commandIndex, DecisionFailure* failure)
{
    if (restartPending_ || !(supportedFamilies_ & POLICY_ACTION_FINISH)) return DECISION_OK;
    for (const SUnitStats& unit : position_->getFinishedUnits())
    {
        if (unit.iMovesLeft != 0 || unit.eLastAssignment == A_BLOCKED || unit.eLastAssignment == A_FINISH_TEMP) continue;
        STacticalAssignment row;
        const DecisionStatus status = ScoreFinish(unit, commandIndex, &row, failure);
        if (status != DECISION_OK) return status;
        position_->getAssignmentsMutable().push_back(row);
    }
    // A fighter lost with its carrier has left the position's lists.
    std::vector<int> patrols;
    for (const STacticalAssignment& row : position_->getAssignments())
        if (row.eAssignmentType == A_AIRPATROL && FindPositionStats(*position_, row.iUnitID) != 0)
            patrols.push_back(row.iUnitID);
    if (patrols.empty()) return DECISION_OK;
    // A carrier can move after its fighter's patrol, which executes from the final base. Rewrite
    // both records, since support placement matches the history against the produced rows.
    for (auto* rows : { &position_->getAssignmentsMutable(), &produced_ })
        for (STacticalAssignment& row : *rows)
        {
            if (row.eAssignmentType != A_AIRPATROL) continue;
            const SUnitStats* stats = FindPositionStats(*position_, row.iUnitID);
            if (stats != 0) row.iFromPlotIndex = row.iToPlotIndex = stats->iPlotIndex;
        }
    // Refresh the finish evidence for ground and naval actors with the same
    // final cover as native. Policy does not apply search's progress gates.
    for (STacticalAssignment& row : position_->getAssignmentsMutable())
    {
        if (row.eAssignmentType != A_FINISH || row.eMoveType == MS_AIR) continue;
        const SUnitStats* stats = FindPositionStats(*position_, row.iUnitID);
        if (!stats) continue;
        const DecisionStatus status = ScoreFinish(*stats, commandIndex, &row, failure, &patrols);
        if (status != DECISION_OK) return status;
    }
    return DECISION_OK;
}

// Rejects a finish or patrol for a unit that an earlier command already closed.
DecisionStatus VoxTacticalCommandAdapter::CheckNotClosed(const PolicyCommand& command, u32 commandIndex, DecisionFailure* failure) const
{
    const char* reason = nullptr;
    if (std::find(groupStoodDown_.begin(), groupStoodDown_.end(), command.actor) != groupStoodDown_.end())
        reason = kReasonStoodDownWithGroup;
    else if (std::find(finishedActors_.begin(), finishedActors_.end(), command.actor) != finishedActors_.end())
        reason = kReasonAlreadyFinished;
    if (reason == nullptr) return DECISION_OK;
    Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, reason, failure);
    return DECISION_ILLEGAL_COMMAND;
}

// Builds a fighter's patrol at its planned base. It ends only this fighter's actions and keeps the
// finish evidence of its base, since a patrol targets nothing.
DecisionStatus VoxTacticalCommandAdapter::BuildPatrol(const PolicyCommand& command, u32 commandIndex, Transition* transition, DecisionFailure* failure)
{
    const DecisionStatus open = CheckNotClosed(command, commandIndex, failure);
    if (open != DECISION_OK) return open;
    const SUnitStats* stats = 0;
    DecisionStatus status = ResolveActor(command, commandIndex, &stats, failure);
    if (status != DECISION_OK) return status;
    if (stats->iMovesLeft <= 0)
    {
        Fail(DECISION_UNIT_UNUSABLE, commandIndex, command.actor, kReasonNoActionsLeft, failure);
        return DECISION_UNIT_UNUSABLE;
    }
    const CvUnit* unit = context_.FindUnit(command.actor);
    if (unit == 0)
    {
        Fail(DECISION_MISSING_PARTICIPANT, commandIndex, command.actor, kReasonNoParticipant, failure);
        return DECISION_MISSING_PARTICIPANT;
    }
    const CvTacticalPlot* base = position_->getTactPlot(stats->iPlotIndex);
    if (base == 0)
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonActorPlotOutside, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    if (!MOD_VOX_TACTICAL_AIR_SEARCH || stats->eMoveStrategy != MS_AIR || !unit->canAirPatrol(base->getPlot()))
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonCannotPatrol, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    if (!position_->isAirGroupLeader(stats->iUnitID))
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonAirGroupLeader, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    transition->units[0] = command.actor;
    transition->count = 1;
    transition->scoredSlots = 1;
    transition->mode = TRANSITION_PATROL;
    status = ScoreFinish(*stats, commandIndex, &transition->assignments[0], failure);
    transition->assignments[0].eAssignmentType = A_AIRPATROL;
    return status;
}

// Builds the explicit finish transition for a unit with movement left.
DecisionStatus VoxTacticalCommandAdapter::BuildFinish(const PolicyCommand& command, u32 commandIndex, Transition* transition, DecisionFailure* failure)
{
    const DecisionStatus open = CheckNotClosed(command, commandIndex, failure);
    if (open != DECISION_OK) return open;
    const SUnitStats* stats = 0;
    const DecisionStatus status = ResolveActor(command, commandIndex, &stats, failure);
    if (status != DECISION_OK) return status;
    if (stats->iMovesLeft <= 0)
    {
        Fail(DECISION_UNIT_UNUSABLE, commandIndex, command.actor, kReasonNoActionsLeft, failure);
        return DECISION_UNIT_UNUSABLE;
    }
    // A group member stands down with its leader, so it has no finish of its own.
    if (stats->eMoveStrategy == MS_AIR && !position_->isAirGroupLeader(stats->iUnitID))
    {
        Fail(DECISION_ILLEGAL_COMMAND, commandIndex, command.actor, kReasonAirGroupLeader, failure);
        return DECISION_ILLEGAL_COMMAND;
    }
    transition->units[0] = command.actor;
    transition->count = 1;
    transition->scoredSlots = 1;
    transition->mode = TRANSITION_FINISH_TEMP;
    return ScoreFinish(*stats, commandIndex, &transition->assignments[0], failure);
}

// Collects the candidate commands for one participant at the current position: moves to every
// cached destination including fog, swaps with every other available participant,
// melee attacks on adjacent enemy plots, ranged attacks on every plot in range, pillage, and
// finish. The command check decides which of them are legal.
void VoxTacticalCommandAdapter::CandidateCommands(const CvUnit* unit, std::vector<PolicyCommand>* candidates)
{
    PolicyCommand command;
    command.actor = OwnUnit(static_cast<i8>(context_.Player()), unit->GetID());
    if (IsPredictedDead(command.actor)) return;
    const SUnitStats* stats = position_->getAvailableUnitStats(unit->GetID());
    if (stats != 0 && stats->eMoveStrategy == MS_AIR)
        ActionCandidates(*stats, command, candidates);
    else if (stats != 0 && position_->getTactPlot(stats->iPlotIndex) != 0)
    {
        std::vector<int> destinations;
        const ReachablePlots& reach = position_->getReachablePlotsForUnit(*stats);
        for (ReachablePlots::const_iterator entry = reach.begin(); entry != reach.end(); ++entry)
            if (entry->iPlotIndex != stats->iPlotIndex) destinations.push_back(entry->iPlotIndex);
        std::sort(destinations.begin(), destinations.end());
        command.kind = POLICY_COMMAND_MOVE;
        for (size_t index = 0; index < destinations.size(); ++index)
        {
            command.destinationPlot = destinations[index];
            candidates->push_back(command);
        }
        command.destinationPlot = -1;

        command.kind = POLICY_COMMAND_SWAP;
        for (size_t index = 0; index < participants_.size(); ++index)
        {
            if (handedBack_.count(participants_[index]->GetID()) != 0) continue;
            const SUnitStats* partner = participants_[index] != unit ? position_->getAvailableUnitStats(participants_[index]->GetID()) : 0;
            if (partner == 0) continue;
            command.swapPartner = OwnUnit(static_cast<i8>(context_.Player()), partner->iUnitID);
            command.destinationPlot = partner->iPlotIndex;
            command.swapPartnerDestination = stats->iPlotIndex;
            candidates->push_back(command);
        }
        command.swapPartner = UnitRef();
        command.destinationPlot = -1;
        command.swapPartnerDestination = -1;
        ActionCandidates(*stats, command, candidates);
    }
    if (stats == 0) return;
    command.kind = POLICY_COMMAND_FINISH;
    command.targetPlot = -1;
    candidates->push_back(command);
}

// Collects the melee attack, ranged attack, pillage, and patrol candidates of one available
// participant: an attack on each adjacent enemy plot and each plot in ranged reach, and a pillage
// where it stands. An aircraft has its strikes, sweeps, and patrol instead.
void VoxTacticalCommandAdapter::ActionCandidates(const SUnitStats& stats, PolicyCommand command,
    std::vector<PolicyCommand>* candidates)
{
    const CvPlot* plot = GC.getMap().plotByIndexUnchecked(stats.iPlotIndex);
    std::vector<int> targets;
    if (stats.eMoveStrategy == MS_AIR)
    {
        // An aircraft strikes its air targets (including defenders moved by certain escapes) and sweeps enemy plots,
        // both from its base.
        command.kind = POLICY_COMMAND_RANGED_ATTACK;
        targets = TacticalAIHelpers::GetAirTargetPlots(stats.pUnit, plot, *position_);
        const PlannedEnemyContainer& moved = position_->getPlannedEnemies();
        if (!moved.empty() && stats.pUnit->IsCanAttackRanged() && stats.pUnit->canRangeStrike())
        {
            for (size_t index = 0; index < moved.size(); ++index)
            {
                const int destIndex = moved[index].iPlotIndex;
                const CvPlot* dest = GC.getMap().plotByIndexUnchecked(destIndex);
                if (dest != 0 && plotDistance(*plot, *dest) <= stats.pUnit->GetRange() &&
                    stats.pUnit->canEverRangeStrikeAt(dest->getX(), dest->getY(), plot, false))
                    targets.push_back(destIndex);
            }
        }
        std::sort(targets.begin(), targets.end());
        targets.erase(std::unique(targets.begin(), targets.end()), targets.end());
        for (size_t index = 0; index < targets.size(); ++index)
        {
            command.targetPlot = targets[index];
            candidates->push_back(command);
        }
        // Only a group leader sweeps, and only at the plot native picks for each interceptor or set of ground
        // victims, so the candidates are those plots.
        if (stats.pUnit->canAirSweep() && position_->isAirGroupLeader(stats.iUnitID))
        {
            command.kind = POLICY_COMMAND_AIR_SWEEP;
            ScopedPlacementHold hold(*position_);
            std::vector<std::pair<int, const CvUnit*> > sweeps;
            targets.clear();
            TacticalAIHelpers::GetAirSweepPlotLists(stats.pUnit, plot, *position_, sweeps, targets);
            for (size_t index = 0; index < sweeps.size(); ++index)
                targets.push_back(sweeps[index].first);
            std::sort(targets.begin(), targets.end());
            targets.erase(std::unique(targets.begin(), targets.end()), targets.end());
            for (size_t index = 0; index < targets.size(); ++index)
            {
                command.targetPlot = targets[index];
                candidates->push_back(command);
            }
        }
        command.targetPlot = -1;
        command.kind = POLICY_COMMAND_PATROL;
        candidates->push_back(command);
        return;
    }
    command.kind = POLICY_COMMAND_MELEE_ATTACK;
    for (int ring = kRing0Plots; ring < kRing1Plots; ++ring)
    {
        const CvPlot* neighbor = iterateRingPlots(plot, ring);
        const CvTacticalPlot* tactical = neighbor != 0 ? position_->getTactPlot(neighbor->GetPlotIndex()) : 0;
        if (tactical != 0 && tactical->isEnemy()) targets.push_back(neighbor->GetPlotIndex());
    }
    std::sort(targets.begin(), targets.end());
    for (size_t index = 0; index < targets.size(); ++index)
    {
        command.targetPlot = targets[index];
        candidates->push_back(command);
    }

    command.kind = POLICY_COMMAND_RANGED_ATTACK;
    if (!position_->getPlannedEnemies().empty())
    {
        targets.clear();
        if (stats.pUnit->IsCanAttackRanged())
        {
            const std::vector<int> all = TacticalAIHelpers::GetPlotsUnderRangedAttackFrom(stats.pUnit, plot, false, true);
            for (size_t index = 0; index < all.size(); ++index)
            {
                const CvTacticalPlot* tactical = position_->getTactPlot(all[index]);
                if (tactical != 0 && tactical->isEnemy()) targets.push_back(all[index]);
            }
        }
    }
    else
        targets = position_->getRangeAttackPlotsForUnit(stats);
    std::sort(targets.begin(), targets.end());
    for (size_t index = 0; index < targets.size(); ++index)
    {
        command.targetPlot = targets[index];
        candidates->push_back(command);
    }
    command.targetPlot = -1;

    command.kind = POLICY_COMMAND_PILLAGE;
    candidates->push_back(command);
}

// Lists every command ExpandCommand would accept at the current position, in participant
// order. Each candidate runs the full command check with a removed trial child, so the parent
// position, the arenas, and the shared lookups stay as they were. A trial sweep skips the native
// ranking bonus, which orders search options but never decides legality.
DecisionStatus VoxTacticalCommandAdapter::LegalCommands(std::vector<PolicyCommand>* commands, u32 commandIndex,
    DecisionFailure* failure, const LegalTrial* observe)
{
    commands->clear();
    // A restart marker ends the executable prefix; no further command applies.
    if (restartPending_) return DECISION_OK;
    position_->updateMovePlotsIfRequired();
    TrialSweepScope trialSweeps;
    for (size_t participant = 0; participant < participants_.size(); ++participant)
    {
        if (handedBack_.count(participants_[participant]->GetID()) != 0) continue;
        const DecisionStatus status = AppendLegalCommands(participants_[participant], commands, commandIndex, failure, observe);
        if (status != DECISION_OK) return status;
    }
    return DECISION_OK;
}

// Lists the commands one participant acts in, as LegalCommands lists them.
DecisionStatus VoxTacticalCommandAdapter::LegalCommandsOf(i32 unitId, std::vector<PolicyCommand>* commands, u32 commandIndex,
    DecisionFailure* failure)
{
    commands->clear();
    if (restartPending_ || handedBack_.count(unitId) != 0) return DECISION_OK;
    for (size_t participant = 0; participant < participants_.size(); ++participant)
    {
        if (participants_[participant]->GetID() != unitId) continue;
        position_->updateMovePlotsIfRequired();
        TrialSweepScope trialSweeps;
        return AppendLegalCommands(participants_[participant], commands, commandIndex, failure);
    }
    return DECISION_OK;
}

// Appends one participant's legal commands. On a full arena the list is emptied.
DecisionStatus VoxTacticalCommandAdapter::AppendLegalCommands(const CvUnit* unit, std::vector<PolicyCommand>* commands,
    u32 commandIndex, DecisionFailure* failure, const LegalTrial* observe)
{
    std::vector<PolicyCommand> candidates;
    CandidateCommands(unit, &candidates);
    for (size_t index = 0; index < candidates.size(); ++index)
    {
        DecisionFailure trial;
        const DecisionStatus status = RunCommand(candidates[index], commandIndex, false, &trial, observe);
        if (status == DECISION_OK) commands->push_back(candidates[index]);
        else if (status == DECISION_CAPACITY)
        {
            if (failure != 0) *failure = trial;
            commands->clear();
            return DECISION_CAPACITY;
        }
    }
    return DECISION_OK;
}

// Answers whether one participant has a legal melee attack, ranged attack, pillage, or patrol at the
// root.
// Each candidate runs the command check with a removed trial child, as the legal mask does.
bool VoxTacticalCommandAdapter::HasLegalAction(const CvUnit* unit)
{
    const SUnitStats* stats = position_->getAvailableUnitStats(unit->GetID());
    PolicyCommand command;
    command.actor = OwnUnit(static_cast<i8>(context_.Player()), unit->GetID());
    if (stats == 0 || IsPredictedDead(command.actor)) return false;
    position_->updateMovePlotsIfRequired();
    TrialSweepScope trialSweeps;
    std::vector<PolicyCommand> candidates;
    ActionCandidates(*stats, command, &candidates);
    for (size_t index = 0; index < candidates.size(); ++index)
    {
        DecisionFailure trial;
        if (RunCommand(candidates[index], 0, false, &trial) == DECISION_OK) return true;
    }
    return false;
}

