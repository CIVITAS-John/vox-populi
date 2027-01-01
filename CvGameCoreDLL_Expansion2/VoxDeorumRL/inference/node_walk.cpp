// Installed from simulator/src/replica/commands/node_walk.cpp. Edit that source, then reinstall.

#include "CvGameCoreDLLPCH.h"
#include "command_adapter.h"
#include "command_internal.h"

#include <algorithm>

using namespace simulatorCommands;

namespace {

// Answers whether one reference names a policy participant.
bool IsParticipant(const std::vector<SimulatorWalkParticipant>& participants, const UnitRef& ref)
{
    for (size_t index = 0; index < participants.size(); ++index)
        if (participants[index].unit == ref) return true;
    return false;
}

} // namespace

// Creates an unstarted walk.
SimulatorNodeWalk::SimulatorNodeWalk() : commandCount_(0)
{
}

// Releases the walk; the native globals are already restored after every call.
SimulatorNodeWalk::~SimulatorNodeWalk() = default;

// Resolves and admits the request's participants, resets the engagement, prepares target
// distances and risk thresholds, builds the native root, and hands back to native the units that
// can neither reach the search area nor act from their root plot. The capacity check counts the
// remaining policy participants.
#ifdef VOX_SIMULATOR_GENERATED_HEADER
DecisionStatus SimulatorNodeWalk::Begin(SimulatorDecisionSession& session, DecisionFailure* failure)
{
    ScopedNodeRead bind(session);
#else
DecisionStatus SimulatorNodeWalk::Begin(const LiveEngagement& request, DecisionFailure* failure)
{
    engagement_ = request;
    rootMoveChecks_.clear();
    STacticalStopScope bind(request.movement);
#endif
    prefixes_.clear();
    adapter_.reset();
    nativeEligibleUnits_.clear();
    participants_.clear();
    handedBack_.clear();
    ineligible_.clear();
    commandCount_ = 0;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    session_ = 0;
    if (!session.begun_ || !session.staged_->HasDecisionRequest())
    {
        Fail(DECISION_MISSING_SEARCH_CONTEXT, 0, UnitRef(), kReasonNoSearchContext, failure);
        return DECISION_MISSING_SEARCH_CONTEXT;
    }
    SimulatorContext& staged = *session.staged_;
    auto& checks = session.rootMoveChecks_;
    const auto families = session.supportedActionFamilies_;
    const auto movement = session.movement_;
#else
    LiveEngagement& staged = engagement_;
    auto& checks = rootMoveChecks_;
    const auto families = staged.families;
    const auto movement = staged.movement;
#endif
    std::vector<const CvUnit*> participants;
    DecisionStatus status = ResolveParticipants(staged, &participants, failure);
    if (status != DECISION_OK) return status;
    CvPlot* target = staged.FindPlot(staged.RequestTargetPlotIndex());
    if (target == 0)
    {
        Fail(DECISION_MISSING_SEARCH_CONTEXT, 0, UnitRef(), kReasonNoSearchContext, failure);
        return DECISION_MISSING_SEARCH_CONTEXT;
    }
    // Rule-valid admission keeps the native first-pass gate; no danger threshold or
    // candidate ranking may silently remove a requested actor.
    for (size_t index = 0; index < participants.size(); ++index)
    {
        if (NativeEligible(participants[index])) nativeEligibleUnits_.push_back(participants[index]);
        else ineligible_.push_back(OwnUnit(static_cast<i8>(staged.Player()), participants[index]->GetID()));
    }
    // Requested units that all resolve but none passes the gate, such as a lone unit with no moves
    // left, leave native search nothing to move: that is no decision, not a missing participant.
    if (nativeEligibleUnits_.empty())
    {
        if (!participants.empty())
        {
            Fail(DECISION_NO_ACTING_UNIT, 0, UnitRef(), kReasonNoActingUnit, failure);
            return DECISION_NO_ACTING_UNIT;
        }
        Fail(DECISION_MISSING_PARTICIPANT, 0, UnitRef(), kReasonNoParticipant, failure);
        return DECISION_MISSING_PARTICIPANT;
    }
    // Reset the search state at the boundary native search uses; any earlier walk ends here.
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    ++session.engagementGeneration_;
#endif
    ResetEngagementState(static_cast<PlayerTypes>(staged.Player()));
    // The enclosing caller's distance preparation belongs to the request: the full caller
    // floods the target distances, and every caller keeps the fallback target pointer set. A Withdraw
    // turns the target-distance rules off, yet its retreat scoring still reads the flooded distances.
    if (staged.RequestTargetDistanceRelevant() || staged.RequestSearchPurpose() == kSearchIntentWithdraw)
#ifdef VOX_SIMULATOR_GENERATED_HEADER
        session.PrepareTargetDistances();
#else
        TacticalAIHelpers::UpdatePlotDistanceToTarget(static_cast<PlayerTypes>(staged.Player()), target);
#endif
    else
        gTargetPlot = target;
    ApplyRequestPersonalityGlobals(staged, participants.size(), participants);
    adapter_.reset(new VoxTacticalCommandAdapter(staged, nativeEligibleUnits_, families, checks, movement));
    ScopedPolicyExpansion policy;
    CvTacticalPosition* root = adapter_->InitializeRoot(static_cast<eAggressionLevel>(staged.RequestAggressionLevel()), target,
        staged.RequestTargetDistanceRelevant(), staged.RequestReturnToStartPositions(), staged.RequestSaveMovement(), failure);
    if (root == 0)
    {
        adapter_.reset();
        return DECISION_CAPACITY;
    }
    // Native search admits support units but never places them in the root, so a root with no
    // available unit has no move to choose and no initial rows for support placement.
    if (root->GetNumAvailableUnits() == 0)
    {
        adapter_.reset();
        Fail(DECISION_NO_ACTING_UNIT, 0, UnitRef(), kReasonNoActingUnit, failure);
        return DECISION_NO_ACTING_UNIT;
    }
    // Admission: a unit available to the search that can neither reach the search area nor act from
    // its root plot has no native option but A_BLOCKED, so it is handed back to native and the policy
    // never sees it. It stays in the root, where support placement counts it as native's does.
    // Support units are never available; support placement moves them, so they always stay.
    {
        // Only the leader of a group of interchangeable aircraft acts, and the next member leads once
        // it has, so a group stays whole when its leader stays.
        std::set<int> keptAirGroups;
        std::vector<bool> keep(nativeEligibleUnits_.size(), false);
        for (size_t index = 0; index < nativeEligibleUnits_.size(); ++index)
        {
            const CvUnit* unit = nativeEligibleUnits_[index];
            const SUnitStats* stats = root->getAvailableUnitStats(unit->GetID());
            keep[index] = stats == 0 || SearchAreaReach(unit, 0) || adapter_->HasLegalAction(unit);
            // A fighter can defend the engagement without reaching the objective itself.
            if (!keep[index] && MOD_VOX_TACTICAL_AIR_SEARCH && stats->eMoveStrategy == MS_AIR &&
                root->isAirGroupLeader(stats->iUnitID) && unit->canAirPatrol(NULL))
            {
                std::vector<int> selected;
                TacticalAIHelpers::ScoreAirPatrols(root->getPlayer(), root, {stats->iUnitID}, selected);
                keep[index] = !selected.empty();
            }
            if (keep[index] && stats != 0 && stats->eMoveStrategy == MS_AIR && stats->iAirGroup >= 0)
                keptAirGroups.insert(stats->iAirGroup);
        }
        std::vector<int> handedBack;
        for (size_t index = 0; index < nativeEligibleUnits_.size(); ++index)
        {
            const CvUnit* unit = nativeEligibleUnits_[index];
            const UnitRef ref = OwnUnit(static_cast<i8>(staged.Player()), unit->GetID());
            const SUnitStats* stats = root->getAvailableUnitStats(unit->GetID());
            if (keep[index] || (stats != 0 && stats->eMoveStrategy == MS_AIR && keptAirGroups.count(stats->iAirGroup) != 0))
            {
                SimulatorWalkParticipant participant;
                participant.unit = ref;
                participant.startPlotIndex = unit->plot()->GetPlotIndex();
                participants_.push_back(participant);
            }
            else
            {
                handedBack.push_back(unit->GetID());
                handedBack_.push_back(ref);
            }
        }
        adapter_->HandBack(handedBack);
    }
    if (participants_.empty())
    {
        adapter_.reset();
        Fail(DECISION_ALL_HANDED_BACK, 0, UnitRef(), kReasonAllHandedBack, failure);
        return DECISION_ALL_HANDED_BACK;
    }
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    session_ = &session;
    generation_ = session.engagementGeneration_;
#endif
    return DECISION_OK;
}

// Answers whether the walk started and its arenas are still current.
bool SimulatorNodeWalk::Valid() const
{
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    return session_ != 0 && adapter_ && session_->begun_ && session_->engagementGeneration_ == generation_;
#else
    return adapter_ != nullptr;
#endif
}

// The native arena keeps every committed child. Save the adapter too, since it owns the
// assignment history, dead actors and restart flag for that particular command order.
bool SimulatorNodeWalk::TryReplay(const std::vector<PolicyCommand>& commands, u32* reused)
{
    if (!HasReplayRoot()) return false;
    ScopedNodeRead bind(*this);
    if (prefixes_.empty())
        prefixes_.push_back({{}, std::make_unique<VoxTacticalCommandAdapter>(*adapter_)});
    const Prefix* best = &prefixes_.front();
    for (const auto& prefix : prefixes_)
        if (prefix.commands.size() > best->commands.size() && prefix.commands.size() <= commands.size() &&
            std::equal(prefix.commands.begin(), prefix.commands.end(), commands.begin()))
            best = &prefix;

    // Bound history copies and leave arena space for subsequent legal trials and direct steps.
    const size_t maxPrefixes = 256;
    if (prefixes_.size() + (commands.size() - best->commands.size()) > maxPrefixes) return false;
    adapter_ = std::make_unique<VoxTacticalCommandAdapter>(*best->cursor);
    commandCount_ = static_cast<u32>(best->commands.size());
    *reused = commandCount_;
    DecisionFailure failure;
    while (commandCount_ < commands.size())
    {
        if (Apply(commands[commandCount_], &failure) != DECISION_OK) return false;
        // A fog commit invalidates the saved parent, but its child is still valid.
        if (prefixes_.empty()) continue;
        prefixes_.push_back({std::vector<PolicyCommand>(commands.begin(), commands.begin() + commandCount_),
            std::make_unique<VoxTacticalCommandAdapter>(*adapter_)});
    }
    return gTactPosStorage.peekNext() && gAssignmentStorage.getSize() < gAssignmentStorage.getSizeLimit() / 2;
}

// Validates one command at the current node and advances to its child.
DecisionStatus SimulatorNodeWalk::Apply(const PolicyCommand& command, DecisionFailure* failure)
{
    ScopedNodeRead bind(*this);
    if (!Valid())
    {
        Fail(DECISION_MISSING_SEARCH_CONTEXT, commandCount_, command.actor, kReasonNoSearchContext, failure);
        return DECISION_MISSING_SEARCH_CONTEXT;
    }
    // A restart ends the executable prefix; remaining commands need a refreshed decision.
    if (adapter_->restartPending())
    {
        Fail(DECISION_RESTART_REQUIRED, commandCount_, command.actor, kReasonRestartRemaining, failure);
        return DECISION_RESTART_REQUIRED;
    }
    // Every actor and swap partner must be a policy participant of the acting player.
    if (!IsParticipant(participants_, command.actor) ||
        (command.kind == POLICY_COMMAND_SWAP && !IsParticipant(participants_, command.swapPartner)))
    {
        Fail(DECISION_MISSING_PARTICIPANT, commandCount_, command.actor, kReasonNoParticipant, failure);
        return DECISION_MISSING_PARTICIPANT;
    }
    ScopedPolicyExpansion policy;
    if (!prefixes_.empty() && adapter_->ChangesParent(command)) prefixes_.clear();
    const DecisionStatus status = adapter_->ExpandCommand(command, commandCount_, failure);
    if (status == DECISION_OK) ++commandCount_;
    return status;
}

// Lists every command Apply would accept at the current node, and whether the plan may end here.
// After a restart marker no command is legal and the plan may not end, so the plan stays open.
DecisionStatus SimulatorNodeWalk::LegalCommands(std::vector<PolicyCommand>* commands, bool* endOfPlanLegal,
    DecisionFailure* failure, const LegalTrial* observe)
{
    ScopedNodeRead bind(*this);
    commands->clear();
    *endOfPlanLegal = false;
    if (!Valid())
    {
        Fail(DECISION_MISSING_SEARCH_CONTEXT, commandCount_, UnitRef(), kReasonNoSearchContext, failure);
        return DECISION_MISSING_SEARCH_CONTEXT;
    }
    ScopedPolicyExpansion policy;
    const DecisionStatus status = adapter_->LegalCommands(commands, commandCount_, failure, observe);
    if (status != DECISION_OK) return status;
    *endOfPlanLegal = !adapter_->restartPending();
    return DECISION_OK;
}

// Lists the commands of LegalCommands that one unit acts in. A unit that is no participant, by
// owner and id, acts in none.
DecisionStatus SimulatorNodeWalk::LegalCommandsOf(const UnitRef& actor, std::vector<PolicyCommand>* commands, DecisionFailure* failure)
{
    ScopedNodeRead bind(*this);
    commands->clear();
    if (!Valid())
    {
        Fail(DECISION_MISSING_SEARCH_CONTEXT, commandCount_, actor, kReasonNoSearchContext, failure);
        return DECISION_MISSING_SEARCH_CONTEXT;
    }
    if (!IsParticipant(participants_, actor)) return DECISION_OK;
    ScopedPolicyExpansion policy;
    return adapter_->LegalCommandsOf(actor.id, commands, commandCount_, failure);
}

// Answers whether the plan may end at the current node. Commands already checked every actor
// they finalized, so a valid walk may end unless a restart marker is pending.
bool SimulatorNodeWalk::EndOfPlanLegal() const
{
    ScopedNodeRead bind(*this);
    return Valid() && !RestartPending();
}

// Returns the current native node.
const CvTacticalPosition& SimulatorNodeWalk::Node() const
{
    return *adapter_->position();
}

// Answers whether the last command added a restart marker.
bool SimulatorNodeWalk::RestartPending() const
{
    return adapter_ && adapter_->restartPending();
}
