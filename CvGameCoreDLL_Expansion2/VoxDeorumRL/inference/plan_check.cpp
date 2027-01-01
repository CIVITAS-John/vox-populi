// Installed from simulator/src/replica/commands/plan_check.cpp. Edit that source, then reinstall.

#include "CvGameCoreDLLPCH.h"
#include "command_adapter.h"
#include "command_internal.h"

#include <algorithm>
#include <chrono>
#include <climits>

using namespace simulatorCommands;

namespace {

// Match the command history once, before adding handbacks. Native can insert support groups
// before several attacks and before the last assignment. Initialization belongs to neither.
bool BuildExpansionResult(const CvTacticalPosition& position, const VoxTacticalCommandAdapter& adapter, ExpansionResult* result)
{
    const auto& combined = position.getAssignments();
    const auto& produced = adapter.produced();
    const auto& commandFirst = adapter.commandProducedFirst();
    size_t matched = 0;
    size_t command = 0;
    for (u32 index = 0; index < combined.size(); ++index)
    {
        const auto& row = combined[index];
        // Automatic completions belong to neither policy commands nor support.
        if (row.eAssignmentType == A_INITIAL ||
            ((row.eAssignmentType == A_FINISH || row.eAssignmentType == A_AIRPATROL) &&
                row.eMoveType != MS_SUPPORT && row.iRemainingMoves == 0)) continue;
        if (matched == produced.size() || !SameCommandEntry(combined[index], produced[matched]))
        {
            result->supportAssignmentIndices.push_back(index);
            continue;
        }
        if (command + 1 < commandFirst.size() && matched == commandFirst[command + 1]) ++command;
        // Support can even separate the two halves of a swap. A failure on a support row
        // must never be attributed to the supplied command.
        if (matched == commandFirst[command] ||
            result->provenance.back().assignmentFirst + result->provenance.back().assignmentCount != index)
            result->provenance.push_back({ static_cast<u32>(command), index, 0U });
        ++result->provenance.back().assignmentCount;
        ++matched;
    }
    if (matched != produced.size())
    {
        result->supportAssignmentIndices.clear();
        result->provenance.clear();
        return false;
    }
    result->assignments = combined;
    return true;
}

// Appends one A_BLOCKED row per handed-back unit, as native search gives a unit with no other
// option. No command names a handed-back unit, so the final position still lists each as available
// at its root plot.
void AppendHandedBackRows(const CvTacticalPosition& position, const std::vector<UnitRef>& handedBack,
    std::vector<STacticalAssignment>* assignments)
{
    for (size_t index = 0; index < handedBack.size(); ++index)
    {
        const SUnitStats* stats = position.getAvailableUnitStats(handedBack[index].id);
        if (stats == 0) continue;
        STacticalAssignment blocked;
        blocked.init(stats->iPlotIndex, stats->iPlotIndex, stats->iUnitID, stats->iMovesLeft, stats->eMoveStrategy,
            A_BLOCKED, 0);
        assignments->push_back(blocked);
    }
}

} // namespace

// Replay under the session binding or the live caller's movement gate.
DecisionStatus SimulatorNodeWalk::Expand(PolicySession& session, const PolicyCommandList& commands,
    ExpansionResult* result, DecisionFailure* failure, u32* refusedCommand)
{
#ifndef VOX_SIMULATOR_GENERATED_HEADER
    STacticalStopScope bind(session.movement);
#endif
    if (commands.grammarVersion != kPolicyCommandGrammarVersion)
    {
        Fail(DECISION_MALFORMED_COMMAND, 0, UnitRef(), kReasonGrammarVersion, failure);
        return DECISION_MALFORMED_COMMAND;
    }
    DecisionStatus status = Begin(session, failure);
    result->handedBack = HandedBack();
    if (status != DECISION_OK) return status;
    for (size_t index = 0; index < commands.commands.size(); ++index)
    {
        status = Apply(commands.commands[index], failure);
        if (status != DECISION_OK)
        {
            if (refusedCommand && status != DECISION_MALFORMED_COMMAND && status != DECISION_MISSING_SEARCH_CONTEXT)
                *refusedCommand = static_cast<u32>(index);
            return status;
        }
    }
    VoxTacticalCommandAdapter& adapter = *adapter_;
    ScopedPolicyExpansion policy;
    status = adapter.FinishExhausted(static_cast<u32>(commands.commands.size()), failure);
    if (status != DECISION_OK) return status;
    result->predictedDead = adapter.deadActors();
    CvTacticalPosition* finalPosition = adapter.position();
    // An attack can count a support move that a later command leaves no time for. Placement cannot
    // repair that, so the whole list fails, without blaming a command.
    if (!TacticalAIHelpers::CheckSupportTiming(finalPosition->getAssignments()))
    {
        Fail(DECISION_SUPPORT_FAILURE, static_cast<u32>(commands.commands.size()), UnitRef(), kReasonSupportTiming, failure);
        return DECISION_SUPPORT_FAILURE;
    }
    // Shared support placement runs on the complete speculative history like the native
    // teacher's closing step, interleaving support assignments around attacks. As in native, a
    // placement that finds no sequence leaves the plan without support moves.
    if (finalPosition->HasSupport(DOMAIN_LAND) || finalPosition->HasSupport(DOMAIN_SEA) || finalPosition->HasCitySupport())
    {
        std::vector<const CvUnit*> supportUnits;
        bool livingCombatUnit = false;
        for (size_t index = 0; index < nativeEligibleUnits_.size(); ++index)
        {
            const CvUnit* unit = nativeEligibleUnits_[index];
            const UnitRef ref = { static_cast<i8>(unit->getOwner()), unit->GetID() };
            if (std::find(adapter.deadActors().begin(), adapter.deadActors().end(), ref) != adapter.deadActors().end()) continue;
            supportUnits.push_back(unit);
            if (unit->IsCombatUnit() && !unit->IsGreatGeneral() && !unit->IsGreatAdmiral() && !unit->IsSapper())
                livingCombatUnit = true;
        }
        // Native support scoring centers on the combat units' final plots and has no center when every
        // one is predicted dead; support units then have nothing to stand by and keep their plots.
        if (livingCombatUnit) TacticalAIHelpers::AddSupportMoves(*finalPosition, supportUnits, false);
    }
    if (!BuildExpansionResult(*finalPosition, adapter, result))
    {
        Fail(DECISION_SUPPORT_FAILURE, static_cast<u32>(commands.commands.size()), UnitRef(), kReasonSupportOrder, failure);
        return DECISION_SUPPORT_FAILURE;
    }
    // Handed-back units end with the A_BLOCKED row native search gives a unit with no other option,
    // so execution holds them with MISSION_SKIP and leaves them to the caller as native does.
    AppendHandedBackRows(*finalPosition, HandedBack(), &result->assignments);
    result->restartRequired = adapter.restartPending();
    return DECISION_OK;
}

// Validates participant authority and supported families before native assignments reach effects.
// An empty plan is malformed; the per-row gates cover only the first rowLimit rows.
DecisionStatus ValidateAssignmentAuthority(const std::vector<STacticalAssignment>& assignments,
    i8 owner, u32 families, const std::vector<UnitRef>& participants, DecisionFailure* failure, size_t rowLimit)
{
    if (assignments.empty())
    {
        if (failure != 0)
        {
            failure->status = DECISION_MALFORMED_COMMAND;
            failure->reason = "a proposal response contains no assignments";
        }
        return DECISION_MALFORMED_COMMAND;
    }
    for (size_t index = 0; index < assignments.size() && index < rowLimit; ++index)
    {
        const STacticalAssignment& assignment = assignments[index];
        const u32 family = AssignmentActionFamily(assignment.eAssignmentType);
        if (family == UINT_MAX || (family != 0U && (families & family) == 0U))
        {
            if (failure != 0)
            {
                failure->status = DECISION_ILLEGAL_COMMAND;
                failure->commandIndex = static_cast<u32>(index);
                failure->unit = UnitRef{ owner, assignment.iUnitID };
                failure->reason = "the runtime caller does not support this native assignment family";
            }
            return DECISION_ILLEGAL_COMMAND;
        }
        if (family == 0U) continue;
        const UnitRef actor = { owner, assignment.iUnitID };
        if (std::find(participants.begin(), participants.end(), actor) == participants.end())
        {
            if (failure != 0)
            {
                failure->status = DECISION_MISSING_PARTICIPANT;
                failure->commandIndex = static_cast<u32>(index);
                failure->unit = actor;
                failure->reason = "a native assignment actor is outside participant authority";
            }
            return DECISION_MISSING_PARTICIPANT;
        }
    }
    return DECISION_OK;
}

// Finds the command that produced the failed assignment, if any.
u32 RejectedCommandIndex(const ExpansionResult& expansion, u32 assignment)
{
    for (const CommandProvenance& span : expansion.provenance)
        if (assignment >= span.assignmentFirst && assignment - span.assignmentFirst < span.assignmentCount)
            return span.commandIndex;
    return UINT_MAX;
}

// Reject unseen operands before replay, and check native support as well as the supplied rows.
DecisionStatus CheckSuppliedCommands(PolicySession& session, const PolicyCommandList& commands,
    ExpansionResult* expansion, DecisionFailure* failure, const char** stageReason, u32* refusedCommand,
    uint64_t* expansionNs, uint64_t* validationNs)
{
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    if (refusedCommand) *refusedCommand = UINT_MAX;
    *failure = DecisionFailure();
    *expansion = ExpansionResult();
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    if (!session.StagedContext())
    {
        *stageReason = kReasonNoSearchContext;
        Fail(DECISION_MISSING_SEARCH_CONTEXT, 0, UnitRef(), kReasonNoSearchContext, failure);
        return DECISION_MISSING_SEARCH_CONTEXT;
    }
    const auto& context = *session.StagedContext();
    const auto families = session.SupportedActionFamilies();
#else
    const auto& context = session;
    const auto families = session.families;
#endif
    // Reject hidden attack targets before speculative expansion can query their state. A pillage
    // command acts on the actor's own plot, which the actor always sees.
    for (size_t index = 0; index < commands.commands.size(); ++index)
    {
        const PolicyCommand& command = commands.commands[index];
        const bool attack = command.kind == POLICY_COMMAND_MELEE_ATTACK || command.kind == POLICY_COMMAND_RANGED_ATTACK ||
            command.kind == POLICY_COMMAND_AIR_SWEEP;
        if (attack && !simulatorObservation::IsCurrentlyVisible(context, command.targetPlot))
        {
            Fail(DECISION_ILLEGAL_COMMAND, static_cast<u32>(index), command.actor,
                "the proposal names an unobserved action operand", failure);
            if (refusedCommand && commands.grammarVersion == kPolicyCommandGrammarVersion)
                *refusedCommand = static_cast<u32>(index);
            break;
        }
    }
    DecisionStatus status = failure->status;
    if (status == DECISION_OK)
    {
#ifdef VOX_SIMULATOR_GENERATED_HEADER
        status = session.ExpandCommands(commands, expansion, failure, refusedCommand);
#else
        SimulatorNodeWalk walk;
        status = walk.Expand(session, commands, expansion, failure, refusedCommand);
#endif
    }
    const auto validation = Clock::now();
    if (expansionNs) *expansionNs = std::chrono::duration_cast<std::chrono::nanoseconds>(validation - start).count();
    *stageReason = "the supplied proposal is invalid";
    if (status != DECISION_OK) return status;
    const auto& rows = expansion->assignments;
    status = ValidateAssignmentAuthority(rows, static_cast<i8>(context.Player()), families,
        context.RequestParticipants(), failure, rows.size());
    if (refusedCommand && status != DECISION_OK)
        *refusedCommand = RejectedCommandIndex(*expansion, failure->commandIndex);
    if (validationNs) *validationNs = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - validation).count();
    *stageReason = "the expanded proposal violates participant authority";
    return status;
}
