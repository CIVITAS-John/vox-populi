// Installed from simulator/include/replica/node_walk.h. Edit that source, then reinstall.

#pragma once

#include <functional>

// One participant of a node walk: an admitted unit and the plot it starts the decision on.
struct SimulatorWalkParticipant
{
    // The owner-qualified unit.
    UnitRef unit;
    // The unit's plot at the root, where return-to-start requires it to finalize.
    i32 startPlotIndex;
};

class VoxTacticalCommandAdapter;

// Read a successful legal trial before the next candidate reuses its native child slot.
using LegalTrial = std::function<void(const PolicyCommand&, const CvTacticalPosition&)>;

#ifdef VOX_SIMULATOR_GENERATED_HEADER
using PolicySession = SimulatorDecisionSession;
#else
using PolicySession = const LiveEngagement;
#endif

// Replay a supplied plan after checking root sight, then check all assignments including support.
DecisionStatus CheckSuppliedCommands(PolicySession& session, const PolicyCommandList& commands,
    ExpansionResult* expansion, DecisionFailure* failure, const char** stageReason, u32* refusedCommand = nullptr,
    uint64_t* expansionNs = nullptr, uint64_t* validationNs = nullptr);

// Walks one decision's native search nodes on a simulator session or a live VP64 engagement.
// Begin builds the native root exactly as ExpandCommands does; Apply runs the same validation
// and transition as one ExpandCommands step; LegalCommands lists every command Apply would
// accept at the current node, through the same checks and non-committing native trials.
// The walk points into native arenas. VP64 callers must finish before another search or
// execution. Simulator sessions detect arena reuse and report DECISION_MISSING_SEARCH_CONTEXT.
class SimulatorNodeWalk
{
public:
    // Creates an unstarted walk.
    SimulatorNodeWalk();
    // Direct steps and fog moves can leave a valid walk without a reusable root.
    bool HasReplayRoot() const { return Valid() && (commandCount_ == 0 || !prefixes_.empty()); }
    // Restore the longest saved ancestor and apply the suffix. On failure start a fresh walk.
    bool TryReplay(const std::vector<PolicyCommand>& commands, u32* reused);
    // Releases the walk; the native globals are already restored after every call.
    ~SimulatorNodeWalk();
    // Resolves and admits the request's participants, resets the engagement, prepares target
    // distances and risk thresholds, and builds the native root.
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    DecisionStatus Begin(SimulatorDecisionSession& session, DecisionFailure* failure);
#else
    // Keep the board and native arenas unchanged until this walk is destroyed.
    DecisionStatus Begin(const LiveEngagement& request, DecisionFailure* failure);
#endif
    // Build a fresh root and expand commands with native support under the caller's bindings.
    DecisionStatus Expand(PolicySession& session, const PolicyCommandList& commands,
        ExpansionResult* result, DecisionFailure* failure, u32* refusedCommand);
    // Validates one command at the current node and advances to its child. A rejected command
    // leaves the node unchanged; failure names the command's index in the walk.
    DecisionStatus Apply(const PolicyCommand& command, DecisionFailure* failure);
    // Lists every command Apply would accept at the current node, in participant order, and
    // whether the plan may end here. Fails only when the walk is invalid or an arena is full.
    // An optional observer sees each legal command with its temporary child.
    DecisionStatus LegalCommands(std::vector<PolicyCommand>* commands, bool* endOfPlanLegal, DecisionFailure* failure = 0,
        const LegalTrial* observe = nullptr);
    // Lists the commands of LegalCommands that one unit acts in, in the same order, trying only
    // that unit's candidates. Fails only when the walk is invalid or an arena is full.
    DecisionStatus LegalCommandsOf(const UnitRef& actor, std::vector<PolicyCommand>* commands, DecisionFailure* failure = 0);
    // Answers whether the plan may end at the current node: while the walk is valid and no restart
    // marker is pending. Commands check the caller constraints when they finalize an actor, and
    // unfinished actors return to the caller, as in native blocked and early-finish plans. A plan
    // stopped by a restart stays open, so its record says it did not end.
    bool EndOfPlanLegal() const;
    // Returns the current native node. Valid only while the walk is valid.
    const CvTacticalPosition& Node() const;
    // Returns the policy participants in native admission order with their start plots: the
    // admitted units that can reach the search area or act from their root plot.
    const std::vector<SimulatorWalkParticipant>& Participants() const { return participants_; }
    // Returns the admitted units handed back to native, in admission order. They stay in the
    // native root, so support placement sees them, but no command or legal row names them, and
    // an expansion ends with an A_BLOCKED row for each, as native search gives a unit with no
    // other option. Filled by Begin even when it returns DECISION_ALL_HANDED_BACK.
    const std::vector<UnitRef>& HandedBack() const { return handedBack_; }
    // Returns the requested units the native first-pass gate (NativeEligible) leaves out, in request
    // order, such as a unit with no moves left. They are not in the native root. Filled by Begin even
    // when it returns DECISION_NO_ACTING_UNIT.
    const std::vector<UnitRef>& Ineligible() const { return ineligible_; }
    // Answers whether the last command added a restart marker; no further command and no
    // end-of-plan is legal.
    bool RestartPending() const;
    // Answers whether the walk started and its arenas are still current.
    bool Valid() const;
#ifndef VOX_SIMULATOR_GENERATED_HEADER
    // Borrow the exact request and movement gate used to start this walk.
    const LiveEngagement& Engagement() const { return engagement_; }
#endif

private:
    SimulatorNodeWalk(const SimulatorNodeWalk&);
    SimulatorNodeWalk& operator=(const SimulatorNodeWalk&);
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    // ExpandCommands drives the walk and then runs support placement on its final node.
    friend class SimulatorDecisionSession;
    // Node readers bind the native state of the walk's session.
    friend class ScopedNodeRead;

    // The session whose staged context and arenas the walk uses.
    SimulatorDecisionSession* session_ = nullptr;
    // The session engagement generation the walk started under.
    u32 generation_ = 0;
#else
    LiveEngagement engagement_;
    RootMoveChecks rootMoveChecks_;
    struct ScopedNodeRead
    {
        // The board is already live. Only the caller's stop rules need binding.
        explicit ScopedNodeRead(const SimulatorNodeWalk& walk) : stops(walk.engagement_.movement) {}
        STacticalStopScope stops;
    };
#endif
    // The admitted participant facades in request order, which the adapter references. They make
    // up the native root, handed-back units included.
    std::vector<const CvUnit*> nativeEligibleUnits_;
    // The policy participants with their start plots.
    std::vector<SimulatorWalkParticipant> participants_;
    // The admitted units handed back to native.
    std::vector<UnitRef> handedBack_;
    // The requested units the native first-pass gate left out.
    std::vector<UnitRef> ineligible_;
    // The native command adapter driving the node chain.
    std::unique_ptr<VoxTacticalCommandAdapter> adapter_;
    // The number of applied commands.
    u32 commandCount_;
    // Cursor copies share native positions and the request's route checks until the next Begin.
    struct Prefix
    {
        std::vector<PolicyCommand> commands;
        std::unique_ptr<VoxTacticalCommandAdapter> cursor;
    };
    std::vector<Prefix> prefixes_;
};
