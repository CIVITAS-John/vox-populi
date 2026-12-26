// Installed from simulator/src/execution/campaign/node_access.cpp. Edit that source, then reinstall.

#include "CvGameCoreDLLPCH.h"
#ifdef VOX_SIMULATOR_GENERATED_HEADER
#include "execution/campaign/node_access.h"

#include "execution/names.h"
#include "execution/policy/advance_profile.h"
#include "execution/rollout/diagnostics.h"
#include "isolation.h"
#include "timing.h"
#else
#include "node_access.h"
#endif

#include <algorithm>
#include <stdexcept>
#include <utility>

using namespace localTokens;

// Returns the index of a legal row in a state, or the row count when absent.
size_t FindLegalRow(const localTokens::TokenState& state, const localTokens::LegalRow& wanted)
{
    for (size_t index = 0; index < state.legal.size(); ++index)
    {
        const localTokens::LegalRow& row = state.legal[index];
        if (row.kind == wanted.kind && row.actor == wanted.actor && row.tile == wanted.tile && row.partner == wanted.partner)
            return index;
    }
    return state.legal.size();
}

namespace {

#ifdef VOX_SIMULATOR_GENERATED_HEADER
// Formats one decision failure as a reason.
std::string FailureText(DecisionStatus status, const DecisionFailure& failure)
{
    return std::string(DecisionStatusName(status)) + (failure.reason != 0 && failure.reason[0] != 0
        ? std::string(": ") + failure.reason : std::string());
}
#else
// Report native replay failures with the actor encoder's diagnostics.
std::string FailureText(DecisionStatus status, const DecisionFailure& failure)
{
    return WalkFailureText(status, failure);
}
#endif

// Returns the index of the end-of-plan row in a state's legal rows, or the row count when absent.
size_t EndOfPlanRow(const TokenState& state)
{
    for (size_t index = 0; index < state.legal.size(); ++index)
        if (state.legal[index].kind == kLegalEndOfPlan) return index;
    return state.legal.size();
}

} // namespace

#ifdef VOX_SIMULATOR_GENERATED_HEADER
// Wraps a begun session with no walk yet.
ProviderNodeAccess::ProviderNodeAccess(SimulatorDecisionSession& session, const ProviderNodeHost& host, bool capture,
    const RequestMarkers* markers)
    : session_(session), host_(host), isolation_(0), capture_(capture), markers_(markers), begun_(false), restartPending_(false),
    finalized_(false), stale_(false), expansionKept_(false)
{
    commands_.grammarVersion = kPolicyCommandGrammarVersion;
}
#else
// Bind checked expansion to the same live request used for the walk.
ProviderNodeAccess::ProviderNodeAccess(const LiveEngagement& session, ProviderNodeHost host)
    : session_(session), host_(std::move(host)), begun_(false), restartPending_(false),
      finalized_(false), stale_(false), expansionKept_(false)
{
    host_.finalize = [&session](const PolicyCommandList& plan, std::string* reason, ExpansionResult* expansion)
    {
        DecisionFailure failure;
        const char* stage;
        if (CheckSuppliedCommands(session, plan, expansion, &failure, &stage) == DECISION_OK) return true;
        *reason = failure.reason && *failure.reason ? failure.reason : stage;
        return false;
    };
}
#endif

// Releases the walk.
ProviderNodeAccess::~ProviderNodeAccess()
{
    Release();
}

// Begins the walk and the adapter on the session's root and encodes state 0.
bool ProviderNodeAccess::Begin(std::string* reason, DecisionStatus* status)
{
    if (begun_) return Rewind(reason);
    expansionKept_ = finalized_ = stale_ = restartPending_ = false;
    commands_.commands.clear();
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    // Rewinds within this decision keep the current advance and do not start another setup interval.
    if (auto* profile = PlanAdvanceScope::Current(); profile && !canRewind_)
        profile->Begin(PlanAdvanceProfile::Clock::now(), true);
    ProviderIsolationGap gap(isolation_);
#endif
    walk_.reset(new SimulatorNodeWalk());
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    simulatorTiming::ElapsedSpan span(&counters_.encodeNs);
    if (!BeginTokenWalk(session_, walk_.get(), &adapter_, reason, &record_.timing, status, markers_) || !EncodeNode(reason))
#else
    DecisionFailure failure;
    const auto started = walk_->Begin(session_, &failure);
    if (status) *status = started;
    if (started != DECISION_OK) *reason = FailureText(started, failure);
    if (started != DECISION_OK || !adapter_.BeginWalk(*walk_, reason) || !EncodeNode(reason))
#endif
    {
        walk_.reset();
        return false;
    }
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    record_.root = Kept();
    if (!marchFixed_)
    {
        ScopedNodeRead read(*walk_);
        std::vector<UnitRef> participants;
        for (const auto& participant : walk_->Participants()) participants.push_back(participant.unit);
        march_ = BuildMarchDiagnosticRoot(*session_.StagedContext(), walk_->Node(), participants);
        marchFixed_ = true;
    }
    if (RewardView())
        actorSides_.assign(adapter_.Sides().begin(),
            adapter_.Sides().begin() + std::min<size_t>(adapter_.Decision().actor_sides, adapter_.Sides().size()));
    if (capture_)
    {
        record_.decision = adapter_.Decision();
        record_.sides = adapter_.Sides();
        // The stored root is the full one on a reward view root, so its annex covers the reward view tokens too.
        ScopedNodeRead read(*walk_);
        BuildDemonstrationDisplay(adapter_, record_.root, &record_.display);
        record_.accepted = true;
    }
#else
    root_ = state_;
#endif
    begun_ = true;
    canRewind_ = true;
    return true;
}

// Fills the root encoding from the adapter and the root as shown.
void ProviderNodeAccess::FillRoot(localTokens::RootEncoding* encoding) const
{
    *encoding = localTokens::RootEncoding();
    if (!begun_) return;
    encoding->decision = adapter_.Decision();
    encoding->sides = Sides(NodeView::Actor);
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    encoding->state = record_.root;
    encoding->map = adapter_.Map();
    // The provider sees only the actor's tokens, so its map names no identity the actor does not observe.
    if (RewardView())
    {
        ActorView(adapter_.Decision(), &encoding->state);
        ActorMap(adapter_.Decision(), &encoding->map);
    }
}
#else
    encoding->state = root_;
    encoding->map = adapter_.Map();
}
#endif

// Keeps the walk's participants that the search position holds.
std::vector<i32> ProviderNodeAccess::TrackedParticipants() const
{
    std::vector<i32> tracked;
    if (!begun_) return tracked;
    for (const auto& participant : walk_->Participants())
        if (walk_->Node().GetUnitStats(participant.unit.id)) tracked.push_back(participant.unit.id);
    return tracked;
}

#ifdef VOX_SIMULATOR_GENERATED_HEADER
// Returns the actor's sides or the full sides of a reward root.
const std::vector<SideRow>& ProviderNodeAccess::Sides(NodeView view) const
{
    if (view == NodeView::Reward && !RewardView()) throw std::logic_error("reward view requires a reward root");
    return view == NodeView::Actor && RewardView() ? actorSides_ : adapter_.Sides();
}

// Builds the reward view on demand, leaving the recorded truth rows intact.
const TokenState& ProviderNodeAccess::State(NodeView view) const
{
    if (view == NodeView::Actor) return state_;
    if (!RewardView()) throw std::logic_error("reward view requires a reward root");
    if (!reward_)
    {
        reward_ = full_;
        ApplyTruth(&*reward_);
    }
    return *reward_;
}

// Encodes the walk's current node, keeps its full encoding on a reward view root, and shows its actor view.
bool ProviderNodeAccess::EncodeNode(std::string* reason, TokenState* before)
{
    auto* profile = PlanAdvanceScope::Current();
    simulatorTiming::ElapsedSpan span(profile ? &profile->encodeNs : nullptr);
    TokenState next;
    if (!EncodeWalkState(*walk_, adapter_, &next, reason, &record_.timing,
        profile ? &profile->sections : nullptr)) return false;
    reward_.reset();
    ++counters_.nodes;
    if (before != 0) *before = std::move(RewardView() ? full_ : state_);
    if (!RewardView())
    {
        state_ = std::move(next);
        return true;
    }
    full_ = std::move(next);
    state_ = full_;
    ActorView(adapter_.Decision(), &state_);
    return true;
}
#else
// Live decoding reads only the acting player's sides.
const std::vector<SideRow>& ProviderNodeAccess::Sides(NodeView) const { return adapter_.Sides(); }

// Live decoding reads only the actor encoding.
const TokenState& ProviderNodeAccess::State(NodeView) const { return state_; }

// Encode the shown node without simulator diagnostics.
bool ProviderNodeAccess::EncodeNode(std::string* reason, TokenState*)
{
    ++counters_.nodes;
    return adapter_.EncodeCurrent(*walk_, &state_, reason);
}
#endif

// Round-trip the mask row because a swap row alone omits both destinations.
size_t ProviderNodeAccess::CommandRowIndex(const PolicyCommand& command)
{
    const size_t missing = state_.legal.size();
    LegalRow row;
    if (!begun_ || !adapter_.CommandToLegal(command, &row)) return missing;
    const size_t index = FindLegalRow(state_, row);
    if (index == missing) return missing;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    ProviderIsolationGap gap(isolation_);
#endif
    std::string reason;
    if (!Refresh(&reason)) return missing;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    ScopedNodeRead read(*walk_);
#endif
    PolicyCommand resolved;
    return adapter_.RowToCommand(walk_->Node(), row, &resolved) && resolved == command ? index : missing;
}

// Applies one legal row and encodes the child node.
NodeAccessStatus ProviderNodeAccess::Apply(size_t row, std::string* reason)
{
    if (!begun_ || row >= state_.legal.size())
    {
        *reason = begun_ ? "the row is not a legal row of the current node" : "the node walk is released";
        return NODE_ACCESS_FAILED;
    }
    const LegalRow legal = state_.legal[row];
    if (legal.kind == kLegalEndOfPlan)
    {
        *reason = "end-of-plan is checked with Finalize";
        return NODE_ACCESS_FAILED;
    }
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    ProviderIsolationGap gap(isolation_);
#endif
    if (!Refresh(reason)) return NODE_ACCESS_FAILED;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    ScopedNodeRead read(*walk_);
#endif
    PolicyCommand command;
    CommandRow commandRow;
    const auto status = StepRow(legal, static_cast<u16>(Step()), command, commandRow, reason);
    if (status != NODE_ACCESS_OK) return status;
    return Accept(command, commandRow, reason) ? NODE_ACCESS_OK : NODE_ACCESS_FAILED;
}

// Resolve swaps at the actual parent and run the same native checks for shown and speculative rows.
NodeAccessStatus ProviderNodeAccess::StepRow(const LegalRow& legal, u16 step, PolicyCommand& command,
    CommandRow& commandRow, std::string* reason)
{
    ++counters_.trials;
    if (!adapter_.RowToCommand(walk_->Node(), legal, &command) || !adapter_.CommandToRow(command, step, &commandRow))
    {
        *reason = "the row maps to no command";
        return NODE_ACCESS_FAILED;
    }
    DecisionFailure failure;
    DecisionStatus status;
    {
#ifdef VOX_SIMULATOR_GENERATED_HEADER
        simulatorTiming::ElapsedSpan span(&counters_.applyNs);
#endif
        status = walk_->Apply(command, &failure);
    }
    if (status != DECISION_OK)
    {
        *reason = FailureText(status, failure);
        if (!walk_->Valid())
        {
            Invalidate();
            return NODE_ACCESS_FAILED;
        }
        ++counters_.rejections;
        return NODE_ACCESS_REJECTED;
    }
    return NODE_ACCESS_OK;
}

// Borrow the arenas for one trial. Keep the shown state and commands intact for the next refresh.
NodeAccessStatus ProviderNodeAccess::Probe(PolicyCommandList* prefix, const LegalRow& row,
    TokenState* projection, std::string* reason)
{
    if (!begun_ && !Rewind(reason)) return NODE_ACCESS_FAILED;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    ProviderIsolationGap gap(isolation_);
#endif
    stale_ = true;
    {
#ifdef VOX_SIMULATOR_GENERATED_HEADER
        simulatorTiming::ElapsedSpan span(&counters_.applyNs);
#endif
        if (!Replay(prefix->commands, reason)) return NODE_ACCESS_FAILED;
    }
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    ScopedNodeRead read(*walk_);
#else
    STacticalStopScope stops(walk_->Engagement().movement);
#endif
    PolicyCommand command;
    CommandRow commandRow;
    const auto status = StepRow(row, static_cast<u16>(prefix->commands.size()), command, commandRow, reason);
    if (status != NODE_ACCESS_OK) return status;
    prefix->commands.push_back(command);
    *projection = TokenState();
    if (walk_->RestartPending()) return NODE_ACCESS_OK;

#ifdef VOX_SIMULATOR_GENERATED_HEADER
    simulatorTiming::ElapsedSpan span(&counters_.encodeNs);
#endif
    // A forced end must compete before pruning. One actor-visible continuation proves the child is live.
    std::vector<PolicyCommand> legal;
    bool end;
    DecisionFailure failure;
    const auto check = walk_->LegalCommands(&legal, &end, &failure, true);
    if (check != DECISION_OK)
    {
        *reason = "legal commands: " + WalkFailureText(check, failure);
        return NODE_ACCESS_FAILED;
    }
    if (legal.empty())
    {
        if (end) projection->legal.push_back({kLegalEndOfPlan, -1, -1, -1});
        return NODE_ACCESS_OK;
    }
    LegalRow first;
    if (!adapter_.CommandToLegal(legal.front(), &first))
    {
        *reason = "local-tokens-legal-operand-outside-tokens";
        return NODE_ACCESS_FAILED;
    }
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    // ActorView can remove a reward-only operand. Resolve that uncommon mask in full.
    if (RewardView() && (first.actor >= Decision().actor_units || first.partner >= Decision().actor_units ||
        first.tile >= Decision().actor_tiles))
    {
        TokenState full;
        if (!EncodeWalkState(*walk_, adapter_, &full, reason, &record_.timing)) return NODE_ACCESS_FAILED;
        ++counters_.nodes;
        ActorView(Decision(), &full);
        projection->legal = std::move(full.legal);
    }
    else
#endif
        projection->legal.push_back(first);
    return adapter_.ProjectActors(walk_->Node(), projection, reason) ? NODE_ACCESS_OK : NODE_ACCESS_FAILED;
}

// The host replays the whole plan itself. Only the eventual winner needs a kept expansion.
NodeAccessStatus ProviderNodeAccess::ProbeEnd(const PolicyCommandList& prefix, std::string* reason)
{
    if (!host_.finalize)
    {
        *reason = "the host has no end-of-plan checks";
        return NODE_ACCESS_FAILED;
    }
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    ProviderIsolationGap gap(isolation_);
    simulatorTiming::ElapsedSpan span(&counters_.finalizeNs);
#endif
    ++counters_.finalizations;
    stale_ = true;
    ExpansionResult expansion{};
    if (host_.finalize(prefix, reason, &expansion)) return NODE_ACCESS_OK;
    ++counters_.rejections;
    return NODE_ACCESS_REJECTED;
}

// Encodes the node the walk just reached and makes it current; the caller has bound the walk.
bool ProviderNodeAccess::Accept(const PolicyCommand& command, const CommandRow& commandRow, std::string* reason)
{
    TokenState before;
    {
#ifdef VOX_SIMULATOR_GENERATED_HEADER
        simulatorTiming::ElapsedSpan span(&counters_.encodeNs);
#endif
        if (!EncodeNode(reason, capture_ ? &before : 0))
        {
            // The walk moved past the shown node, so nothing further matches what the provider saw.
            Invalidate();
            return false;
        }
    }
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    if (capture_)
    {
        DiffStates(before, Kept(), 0, static_cast<u16>(commands_.commands.size()), &record_);
        record_.commandRows.push_back(commandRow);
    }
#endif
    commands_.commands.push_back(command);
    restartPending_ = walk_->RestartPending();
    finalized_ = false;
    expansionKept_ = false;
    expansion_ = ExpansionResult();
    return true;
}

// Runs the host's end-of-plan checks on the accepted commands. A pass keeps the host's expansion and
// leaves the walk stale; a rejection restores the walk at once, since the walk goes on from here.
NodeAccessStatus ProviderNodeAccess::Finalize(std::string* reason)
{
    if (!begun_ || !host_.finalize)
    {
        *reason = begun_ ? "the host has no end-of-plan checks" : "the node walk is released";
        return NODE_ACCESS_FAILED;
    }
    const size_t endOfPlan = EndOfPlanRow(state_);
    if (endOfPlan == state_.legal.size())
    {
        *reason = "end-of-plan is not legal at the current node";
        return NODE_ACCESS_REJECTED;
    }
    expansionKept_ = finalized_ = false;
    ++counters_.finalizations;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    simulatorTiming::ElapsedSpan span(&counters_.finalizeNs);
#endif
    std::string why;
    ExpansionResult expansion{};
    bool passed;
    {
#ifdef VOX_SIMULATOR_GENERATED_HEADER
        ProviderIsolationGap gap(isolation_);
#endif
        passed = host_.finalize(commands_, &why, &expansion);
        // The host's expansion reset the arenas the walk pointed into.
        stale_ = true;
        if (!passed && !Refresh(reason)) return NODE_ACCESS_FAILED;
    }
    if (passed)
    {
        finalized_ = true;
        expansion_ = std::move(expansion);
        expansionKept_ = true;
        return NODE_ACCESS_OK;
    }
    *reason = why;
    ++counters_.rejections;
    return NODE_ACCESS_REJECTED;
}

// Runs the host's teacher and maps its plan to legal rows through the token map, leaving the walk stale.
NodeAccessStatus ProviderNodeAccess::Teacher(std::vector<LegalRow>* rows, std::string* reason,
    std::vector<UnitRef>* unusableUnits)
{
    rows->clear();
    if (unusableUnits != nullptr) unusableUnits->clear();
    if (!begun_ || !host_.teacher)
    {
        *reason = begun_ ? "the host has no teacher" : "the node walk is released";
        return NODE_ACCESS_FAILED;
    }
    ++counters_.teacherQueries;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    simulatorTiming::ElapsedSpan span(&counters_.teacherNs);
#endif
    PolicyCommandList plan;
    std::string why;
    bool planned;
    {
#ifdef VOX_SIMULATOR_GENERATED_HEADER
        ProviderIsolationGap gap(isolation_);
#endif
        planned = host_.teacher(&plan, &why, unusableUnits);
        // The teacher's search and replay reset the arenas the walk pointed into.
        stale_ = true;
    }
    if (!planned)
    {
        *reason = why;
        return NODE_ACCESS_REJECTED;
    }
    for (size_t index = 0; index < plan.commands.size(); ++index)
    {
        LegalRow legal;
        if (!adapter_.CommandToLegal(plan.commands[index], &legal))
        {
            rows->clear();
            *reason = "tokens-command-unmapped";
            return NODE_ACCESS_REJECTED;
        }
        rows->push_back(legal);
    }
    return NODE_ACCESS_OK;
}

// Runs the host's teacher draw and returns every ranked plan, leaving the walk usable.
std::vector<NativePlanDraw> ProviderNodeAccess::DrawTeacher(u32 maxPlans)
{
    std::vector<NativePlanDraw> draws;
    if (!begun_ || !host_.teacherDraw)
    {
        NativePlanDraw failed;
        failed.rank = 1U;
        failed.reason = begun_ ? "the host has no teacher draw" : "the node walk is released";
        draws.push_back(failed);
        return draws;
    }
    ++counters_.teacherQueries;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    simulatorTiming::ElapsedSpan span(&counters_.teacherNs);
#endif
    std::string why;
    bool drawn;
    {
#ifdef VOX_SIMULATOR_GENERATED_HEADER
        ProviderIsolationGap gap(isolation_);
#endif
        drawn = host_.teacherDraw(maxPlans, &draws, &why);
        // The search and its candidate conversions reset the arenas the walk pointed into.
        stale_ = true;
    }
    if (!drawn)
    {
        NativePlanDraw failed;
        failed.rank = 1U;
        failed.reason = why;
        draws.clear();
        draws.push_back(failed);
    }
    return draws;
}

// Clears everything the walk accepted since Begin and begins it again, keeping the counters and timings.
bool ProviderNodeAccess::Rewind(std::string* reason)
{
    if (!canRewind_)
    {
        *reason = "the node walk is released";
        return false;
    }
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    const DemonstrationTiming timing = record_.timing;
    record_ = DemonstrationRecord();
    record_.timing = timing;
#endif

    expansion_ = ExpansionResult();
    begun_ = false;
    return Begin(reason);
}

// Moves the walk to the node the commands reach, encoding only that node, or every step with capture.
bool ProviderNodeAccess::Goto(const std::vector<PolicyCommand>& commands, std::string* reason)
{
    // The commands may be the accepted ones, which Rewind clears.
    const std::vector<PolicyCommand> kept = commands;
    const bool visitPath = kept.empty() || capture_;
    if ((visitPath || !begun_) && !Rewind(reason)) return false;
    if (visitPath)
    {
        // Applying each command again through the walk records every state, as the visited record needs.
        for (size_t index = 0; index < kept.size(); ++index)
        {
#ifdef VOX_SIMULATOR_GENERATED_HEADER
            ProviderIsolationGap gap(isolation_);
            ScopedNodeRead read(*walk_);
#endif
            CommandRow commandRow;
            DecisionFailure failure;
            DecisionStatus status = DECISION_OK;
            if (!adapter_.CommandToRow(kept[index], static_cast<u16>(index), &commandRow))
            {
                *reason = "the walk could not replay its commands: a command maps to no row";
                Invalidate();
                return false;
            }
            {
#ifdef VOX_SIMULATOR_GENERATED_HEADER
                simulatorTiming::ElapsedSpan span(&counters_.applyNs);
#endif
                status = walk_->Apply(kept[index], &failure);
            }
            if (status != DECISION_OK)
            {
                *reason = "the walk could not replay its commands: " + FailureText(status, failure);
                Invalidate();
                return false;
            }
            if (!Accept(kept[index], commandRow, reason)) return false;
        }
        return true;
    }
    commands_.commands = kept;
    finalized_ = false;
    expansionKept_ = false;
    expansion_ = ExpansionResult();
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    ProviderIsolationGap gap(isolation_);
#endif
    {
#ifdef VOX_SIMULATOR_GENERATED_HEADER
        simulatorTiming::ElapsedSpan span(&counters_.applyNs);
#endif
        if (!Replay(commands_.commands, reason))
        {
            Invalidate();
            return false;
        }
    }
    stale_ = false;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    simulatorTiming::ElapsedSpan span(&counters_.encodeNs);
#endif
    if (!EncodeNode(reason))
    {
        Invalidate();
        return false;
    }
    restartPending_ = walk_->RestartPending();
    return true;
}

// Ends the walk.
void ProviderNodeAccess::Release()
{
    canRewind_ = false;
    walk_.reset();
    adapter_ = LocalTokenAdapter();
    begun_ = false;
}

// Drops unusable arenas without closing access to the session root.
void ProviderNodeAccess::Invalidate()
{
    expansionKept_ = false;
    walk_.reset();
    begun_ = false;
}

#ifdef VOX_SIMULATOR_GENERATED_HEADER
// An open restart has no legal end row. Use the same host validation as a proposal.
bool ProviderNodeAccess::CheckOpenExpansion(ExpansionResult* expansion, std::string* reason)
{
    if (!begun_ || !host_.finalize)
    {
        *reason = "open proposal has no expansion check";
        return false;
    }
    ProviderIsolationGap gap(isolation_);
    stale_ = true;
    return host_.finalize(commands_, reason, expansion);
}

// Reads the current node's progress without copying the demonstration or its token tables.
double ProviderNodeAccess::PlanEndProgress()
{
    if (march_.members.empty() || !begun_) return 0.0;
    ProviderIsolationGap gap(isolation_);
    std::string reason;
    if (!Refresh(&reason)) return 0.0;
    ScopedNodeRead read(*walk_);
    return MarchProgress(*session_.StagedContext(), march_, &walk_->Node());
}

// Snapshots the accepted commands and their settled march node, ending the plan only after a passed finalization.
DemonstrationRecord ProviderNodeAccess::Visited()
{
    DemonstrationRecord visited = capture_ ? record_ : DemonstrationRecord();
    visited.timing = record_.timing;
    // The same fixed cohort is used at plan end and at the scoring boundaries.
    visited.marchRoot = march_;
    visited.marchRootFixed = marchFixed_;
    if (march_.march && begun_)
    {
        ProviderIsolationGap gap(isolation_);
        std::string reason;
        // Finalization and teacher queries can invalidate arenas without changing the accepted commands.
        if (Refresh(&reason))
        {
            ScopedNodeRead read(*walk_);
            visited.marchPlans.assign(1U, MarchReadingJson(*session_.StagedContext(), march_, &walk_->Node()));
        }
    }
    if (!capture_) return visited;
    visited.commands = commands_;
    const PlanRow plan = { PLAN_ACTOR, 1, static_cast<u8>(finalized_ ? 1 : 0) };
    visited.plans.assign(1, plan);
    visited.examples = static_cast<u32>(visited.commandRows.size()) + (finalized_ && state_.legal.size() > 1U ? 1U : 0U);
    return visited;
}

#endif
// Moves out the kept expansion of the last passed finalization.
bool ProviderNodeAccess::TakeFinalExpansion(const PolicyCommandList& response, ExpansionResult* expansion)
{
    if (!expansionKept_ || response.grammarVersion != commands_.grammarVersion || response.commands != commands_.commands) return false;
    *expansion = std::move(expansion_);
    expansion_ = ExpansionResult();
    expansionKept_ = false;
    return true;
}

// Replays a stale walk, releasing it when the replay fails.
bool ProviderNodeAccess::Refresh(std::string* reason)
{
    if (!stale_) return true;
    if (!Replay(commands_.commands, reason))
    {
        Invalidate();
        return false;
    }
    stale_ = false;
    return true;
}

// Begins the walk again and replays the accepted commands; the caller has bound the session.
bool ProviderNodeAccess::Replay(const std::vector<PolicyCommand>& commands, std::string* reason)
{
    walk_.reset(new SimulatorNodeWalk());
    DecisionFailure failure;
    DecisionStatus status = walk_->Begin(session_, &failure);
    for (size_t index = 0; status == DECISION_OK && index < commands.size(); ++index)
        status = walk_->Apply(commands[index], &failure);
    if (status == DECISION_OK) return true;
    *reason = "the walk could not replay its commands: " + FailureText(status, failure);
    return false;
}

// Replay a selected prefix and repeat its end check when it chose end.
bool RestorePlan(ProviderNodeAccess* nodes, const std::vector<PolicyCommand>& commands,
    u32 grammarVersion, bool endsPlan, std::string* reason)
{
    if (nodes == 0)
    {
        if (commands.empty() && !endsPlan) return true;
        *reason = "the saved plan needs a walkable request";
        return false;
    }
    if (grammarVersion != kPolicyCommandGrammarVersion)
    {
        *reason = "the saved plan uses a different command grammar";
        return false;
    }
    return nodes->Goto(commands, reason) &&
        (!endsPlan || nodes->Finalize(reason) == NODE_ACCESS_OK);
}
