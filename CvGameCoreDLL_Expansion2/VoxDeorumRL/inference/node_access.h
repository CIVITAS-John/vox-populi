// Installed from simulator/include/execution/campaign/node_access.h. Edit that source, then reinstall.

#ifndef VOX_SIMULATOR_NODE_ACCESS_H
#define VOX_SIMULATOR_NODE_ACCESS_H

#ifdef VOX_SIMULATOR_GENERATED_HEADER
#include "recording/demonstration.h"
#include "execution/rollout/diagnostics.h"
#include "replica/commands.h"
#include "replica/local_tokens.h"
#else
#include "local_tokens.h"
#endif

#include <cstdint>
#include <functional>
#include <memory>
#ifdef VOX_SIMULATOR_GENERATED_HEADER
#include <optional>
#endif
#include <string>
#include <vector>

class ScopedProviderBindings;

// Locate a legal mask entry, returning the row count when absent.
size_t FindLegalRow(const localTokens::TokenState& state, const localTokens::LegalRow& wanted);

// One ranked native search plan as a provider draw: its one-based search rank and search score, the
// commands its conversion produced, and the reason a conversion or plan check rejected it. The
// reason is empty on success. A valid empty plan has rank 1, no commands, and an empty reason.
struct NativePlanDraw
{
    u32 rank = 0U;
    i32 score = 0;
    PolicyCommandList commands;
    std::string reason;
    // Whether there are original rows that can execute directly, even if conversion fails.
    bool nativePlayable = true;
    // Units an empty native search marked unusable.
    std::vector<UnitRef> unusableUnits;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    // Checked command replay, when available for comparing native walk endpoints.
    std::optional<ExpansionResult> replay;
    // Direct native turn paths execute the original rows, even if conversion failed.
    std::shared_ptr<const struct NativeTurnPlan> original;
#endif
};

// What node access needs from the host that opened the decision: its checks for ending a plan, and
// the native teacher's plans. All run native code on the decision's session.
struct ProviderNodeHost
{
    // Runs the host's checks for a plan that ends after commands, the same ones the host runs on a
    // response, and fills expansion, which is never null, with the plan's expansion. Returns false
    // with a reason when the host would reject the plan.
    std::function<bool(const PolicyCommandList& commands, std::string* reason, ExpansionResult* expansion)> finalize;
    // Runs the native teacher on the decision and returns its plan as commands from the root, or
    // false with the reason it failed, as demonstration capture names it. An empty search can
    // report unusable units through the optional output. The plan is checked without walking it.
    std::function<bool(PolicyCommandList* commands, std::string* reason, std::vector<UnitRef>* unusableUnits)> teacher;
    // Runs the native teacher search for up to maxPlans complete plans and returns every ranked
    // candidate's converted commands, with each candidate's own rejection reason. The accepted
    // commands of the walk stay unchanged. Returns false only when the search itself fails.
    std::function<bool(u32 maxPlans, std::vector<NativePlanDraw>* draws, std::string* reason)> teacherDraw;
};

// The outcome of one node operation.
enum NodeAccessStatus
{
    // The command applied, or the plan may end here.
    NODE_ACCESS_OK = 0,
    // The host rejected the row; the node is unchanged.
    NODE_ACCESS_REJECTED = 1,
    // The operation could not run: an unknown row, a released walk, or a native failure.
    NODE_ACCESS_FAILED = 2
};

// The state and side rows a model can read at a node.
enum class NodeView { Actor, Reward };

// What node access did for one response, and where its time went. demonstration.timing holds the
// legality and encoding times of the visited record.
struct NodeAccessCounters
{
    // Command rows tried directly or read from the native mask trials, accepted or not.
    u32 trials = 0U;
    // Nodes encoded, the root included.
    u32 nodes = 0U;
    // Ordered commands skipped by restoring a saved native prefix.
    u32 reusedCommands = 0U;
    u32 finalizations = 0U;
    u32 teacherQueries = 0U;
    // Rows the host rejected, end-of-plan included.
    u32 rejections = 0U;
    uint64_t applyNs = 0U;
    uint64_t encodeNs = 0U;
    uint64_t finalizeNs = 0U;
    uint64_t teacherNs = 0U;
};

// Lets a supplied provider walk one decision's tree: read the current node as token rows, apply a
// legal row, ask whether the plan may end, and, as an oracle, read the teacher's plan. The node
// changes only through Apply. A row the host rejects leaves the node and its legal rows unchanged,
// and the provider keeps track of the rows it has seen rejected there. Every operation binds the
// session's native state, stepping out of the provider isolation scope when one is set.
//
// The accepted rows become the response's commands, and the visited record holds the root, the
// chosen command rows, and one update set per command, in the token interchange layout.
//
// With reward view markers, the visited record keeps each state's full encoding under an open scoring
// label. FillRoot exposes the actor view. State and Sides can also supply the reward view on these roots.
//
// Host work resets the arenas the walk points into. After a passed finalization or a teacher query
// the walk is left stale and replayed only when the next Apply needs it, since reading the shown
// node, the commands, or the record needs no arenas. A passed finalization keeps the host's
// expansion, so the host can execute a response that equals the accepted commands without
// expanding it again.
class ProviderNodeAccess
{
public:
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    // Wraps a begun session; the session, host, and markers must outlive the access. Without capture, keeps
    // the root and current node but skips visited-state history. The scoring log's markers reach the tokens,
    // and markers that say so make the root a reward view root.
    ProviderNodeAccess(SimulatorDecisionSession& session, const ProviderNodeHost& host, bool capture = true,
        const localTokens::RequestMarkers* markers = 0);
#else
    // Borrow the live engagement until Release. Search callbacks may reset its arenas.
    explicit ProviderNodeAccess(const LiveEngagement& session, ProviderNodeHost host = {});
#endif
    // Releases the walk.
    ~ProviderNodeAccess();
    // Begins the walk and encodes the root. Returns false with a reason when the root cannot be
    // walked, as when no participant can act. A non-null status gets the walk's begin status.
    bool Begin(std::string* reason, DecisionStatus* status = 0);
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    // Fixes the root's march cohort before Begin, as the scoring label admitted it, so plan-end readings share the
    // label's denominator. Without it, Begin fixes the cohort from its own root walk. Rewind keeps it either way.
    void FixMarchRoot(const MarchDiagnosticRoot& root) { march_ = root; marchFixed_ = true; }
    // Sets the isolation scope to step out of around native calls, or null for none.
    void Isolate(ScopedProviderBindings* isolation) { isolation_ = isolation; }
    // Suppresses history during speculative draws. Returns the previous capture setting.
    bool SetCapture(bool capture) { const bool previous = capture_; capture_ = capture; return previous; }
#endif
    // Fills the root encoding: decision and side rows, state 0 as first encoded and as the provider sees
    // it, and the token map.
    void FillRoot(localTokens::RootEncoding* encoding) const;
    // Returns the ids of the participants the search tracks at the current node, which at the root are the
    // ones march progress can average. A participant outside the position, such as a Great General, is left out.
    std::vector<i32> TrackedParticipants() const;
    // Returns the decision row, which is fixed throughout the walk.
    const localTokens::DecisionRow& Decision() const { return adapter_.Decision(); }
    // Returns the sides in the requested view. Reward requires a reward root.
    const std::vector<localTokens::SideRow>& Sides(NodeView view) const;
    // Returns the current node in the requested view. Reward requires a reward root and applies truth rows.
    const localTokens::TokenState& State(NodeView view) const;
    // Finds the row naming a complete command at this node, or the row count.
    size_t CommandRowIndex(const PolicyCommand& command);
    // Returns how many commands lead to the current node.
    u32 Step() const { return static_cast<u32>(commands_.commands.size()); }
    // Answers whether the last command needs a restart, after which no command is legal.
    bool RestartPending() const { return restartPending_; }
    // Applies legal row `row` of the current node and encodes the child.
    NodeAccessStatus Apply(size_t row, std::string* reason);
    // The root was encoded before the decoder was chosen. Collect its trials once for a diverse beam.
    bool CollectTrials(localTokens::CommandTrials* trials, std::string* reason);
    // Charge a scored row and append the command saved by the parent's mask sweep.
    NodeAccessStatus ReadTrial(const localTokens::CommandTrials& trials, PolicyCommandList* prefix,
        const localTokens::LegalRow& row, localTokens::TokenState* projection, std::string* reason);
    // Check a speculative prefix with a legal end row without retaining its expansion.
    NodeAccessStatus ProbeEnd(const PolicyCommandList& prefix, std::string* reason);
    // Asks the host whether the plan may end at the current node. The node stays unchanged either
    // way, and the walk may go on after a pass.
    NodeAccessStatus Finalize(std::string* reason);
    // Returns the teacher's plan from the root as legal rows, or REJECTED with the failure reason.
    // An empty search can report unusable units through the optional output. The node stays unchanged.
    NodeAccessStatus Teacher(std::vector<localTokens::LegalRow>* rows, std::string* reason,
        std::vector<UnitRef>* unusableUnits = nullptr);
    // Returns up to maxPlans native search plans as provider draws, ranked by search score, without
    // settling the walk. The shown node and commands stay unchanged. An operation that needs the
    // arenas restores them on demand. A search failure is one rank-1 draw whose reason names it;
    // a candidate's conversion failure stays on that candidate.
    std::vector<NativePlanDraw> DrawTeacher(u32 maxPlans);
    // Returns the walk to the root as Begin leaves it: no accepted commands, no finalization or kept
    // expansion, and with capture a record holding only the root. The counters and encoding timings
    // stay cumulative. Returns false with a reason when the walk is released or the root cannot be
    // walked again.
    bool Rewind(std::string* reason);
    // Moves the walk to the node that commands reach from the root, as Rewind and applying them
    // would. Without capture it replays them through the walk and encodes only that node, so a
    // provider moving between the nodes of a drawn tree pays one encode for each node it reads. With
    // capture it encodes every step, so the record holds each state. The commands must be ones the
    // walk accepted from this root, such as a kept leaf. Returns false with a reason, releasing the
    // walk, when they no longer replay.
    // A speculative beam can collect the destination's trials during its ordinary mask sweep.
    bool Goto(const std::vector<PolicyCommand>& commands, std::string* reason, localTokens::CommandTrials* trials = nullptr);
    // Ends the walk; later operations fail.
    void Release();
    // Returns the accepted commands, the response a provider gives for the current node.
    const PolicyCommandList& Commands() const { return commands_; }
    // Moves out the expansion of the last passed finalization when it covers the accepted commands,
    // and answers whether there was one. Works after Release.
    bool TakeFinalExpansion(ExpansionResult* expansion) { return TakeFinalExpansion(commands_, expansion); }
    // Transfer once, only for this root and the complete checked response.
    bool TakeFinalExpansion(const PolicyCommandList& response, ExpansionResult* expansion);
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    // Check an open proposal through the host without accepting a stop row.
    bool CheckOpenExpansion(ExpansionResult* expansion, std::string* reason);
    // Measures the accepted commands' current node on the fixed march cohort without capturing its states.
    double PlanEndProgress();
    // Returns the visited states as a demonstration record. It is admitted once Begin succeeds; its
    // decision row ends the plan only when Finalize passed at the current node, so an interrupted walk
    // keeps its prefix without an end-of-plan label. Without capture, returns an excluded empty record
    // with the encoding timings. Before Release, measures march progress at the accepted commands' node,
    // replaying stale arenas once after host work while retaining the finalization and its kept expansion.
    DemonstrationRecord Visited();
#endif
    // Returns the operation counts and times.
    const NodeAccessCounters& Counters() const { return counters_; }

private:
    // Drops unusable arenas while leaving the session root available to other draws.
    void Invalidate();
    ProviderNodeAccess(const ProviderNodeAccess&);
    ProviderNodeAccess& operator=(const ProviderNodeAccess&);
    // Restore a saved prefix if possible or replay from a fresh root after host work.
    bool Replay(const std::vector<PolicyCommand>& commands, std::string* reason);
    // Replays a stale walk; on failure releases it and returns false.
    bool Refresh(std::string* reason);
    // Encodes the node a walk command just reached and makes it current, recording the step with
    // capture. On failure releases the walk and returns false.
    bool Accept(const PolicyCommand& command, const localTokens::CommandRow& commandRow, std::string* reason);
    // Encodes the walk's current node and makes it current, counting the node. A non-null before gets the
    // previous node as the record keeps it. On failure the current node stays and it returns false.
    bool EncodeNode(std::string* reason, localTokens::TokenState* before = 0, localTokens::CommandTrials* trials = nullptr);
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    // Returns the current node as the visited record keeps it.
    const localTokens::TokenState& Kept() const { return RewardView() ? full_ : state_; }

    SimulatorDecisionSession& session_;
#else
    const LiveEngagement& session_;
#endif
    ProviderNodeHost host_;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    ScopedProviderBindings* isolation_;
    bool capture_;
    const localTokens::RequestMarkers* markers_;
    // Answers whether the root is a reward view root.
    bool RewardView() const { return markers_ != 0 && markers_->rewardView; }
#else
    static constexpr bool capture_ = false;
#endif
    std::unique_ptr<SimulatorNodeWalk> walk_;
    localTokens::LocalTokenAdapter adapter_;
    bool begun_;
    bool canRewind_ = false;
    bool restartPending_;
    // Whether Finalize passed at the current node.
    bool finalized_;
    // Whether host work reset the arenas since the walk last replayed.
    bool stale_;
    // The host's expansion of the accepted commands from the passed finalization, while kept.
    bool expansionKept_;
    ExpansionResult expansion_;
    // The current node as shown, and on a reward view root its full encoding, which the record keeps.
    localTokens::TokenState state_;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    localTokens::TokenState full_;
    // Materialized only when an outcome query reads the reward view of this node.
    mutable std::optional<localTokens::TokenState> reward_;
    // On a reward view root, the side rows of the actor's view, the prefix the decision row names.
    std::vector<localTokens::SideRow> actorSides_;
#else
    localTokens::TokenState root_;
#endif
    PolicyCommandList commands_;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    DemonstrationRecord record_;
    MarchDiagnosticRoot march_;
    bool marchFixed_ = false;
#endif
    NodeAccessCounters counters_;
};


// Replay a selected prefix and repeat its end check when it chose end.
bool RestorePlan(ProviderNodeAccess* nodes, const std::vector<PolicyCommand>& commands,
    u32 grammarVersion, bool endsPlan, std::string* reason);

#endif
