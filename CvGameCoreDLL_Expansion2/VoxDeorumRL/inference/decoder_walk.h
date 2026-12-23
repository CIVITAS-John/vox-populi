// Installed from simulator/include/execution/policy/decoder_walk.h. Edit that source, then reinstall.

#pragma once

#ifdef VOX_SIMULATOR_GENERATED_HEADER
#include "execution/campaign/node_access.h"
#include "execution/prediction.h"
#else
#include "node_access.h"
#include "prediction.h"
#endif
#include "forward.h"
#include "plan_rows.h"

// Decoders: they walk one supplied request's tree through node access and choose its response,
// asking the model for scores through a scorer. See docs/execution/policy/decoders.md#decoders.
//
// Greedy picks the most likely row. Sampled draws a row from the tempered model distribution with a
// splitmix stream seeded per response, so thread order never changes a draw, and sums the chosen rows'
// tempered log-probabilities, end-of-plan included, as the behavior log-probability. Null draws legal
// rows uniformly and needs no model. Teacher replays the native teacher's plan.
//
// When the host rejects a row, the draw picks again from the same scores without that row, with no new
// forward, and the behavior log-probability becomes unknown, since the rows the draw chose from changed.
// Each draw keeps its sampled rows in order, with the rows rejected at the nodes on its path, so its
// log-probability can be recomputed from the record.
//
// A request for several draws walks them side by side, one depth at a time. Each draw has its own stream,
// and the first draw's is the one a one-draw request uses. Draws at the same node share its forward, each
// depth's forwards go to the queue together, and the host is asked about a row at a node only once. Each
// draw still spends its own budgets as it would alone, so a draw past a budget ends by itself with
// reason budget, and the first draw's plan does not depend on the others.

// The decoders a supplied variant can name.
enum DecoderKind { DECODER_GREEDY, DECODER_SAMPLED, DECODER_NULL, DECODER_TEACHER, DECODER_OUTCOME_RANKED,
    DECODER_ROW_OUTCOME, DECODER_OUTCOME_BEAM };
constexpr double kDefaultPlausibleShare = 0.9;

// Returns the decoder a template names, or false for an unknown name.
bool ParseDecoderKind(const std::string& name, DecoderKind* kind);
// Returns a decoder's template name.
const char* DecoderKindName(DecoderKind kind);
// Answers whether a decoder scores nodes with a model.
bool DecoderNeedsModel(DecoderKind kind);

// Limits on one draw: applied command trials, nodes visited, and model calls along its path. A trial
// past its limit is kept as the draw's cut choice. Past `deadline` wall seconds a response is marked late;
// a request for several draws scales the deadline by its draw count.
struct DecoderBudgets
{
    std::uint32_t trials = 256U;
    std::uint32_t nodes = 512U;
    std::uint32_t modelCalls = 256U;
    double deadline = 30.0;
};

// The tree a decoder walks: the current node, the host's verdicts, the native teacher's plan, and the
// accepted commands. ProviderWalk serves it from node access; tests serve it from fakes.
class DecoderWalk
{
public:
    // Releases a walk through its interface.
    virtual ~DecoderWalk() {}
    // Returns the decision shared by the nodes.
    virtual const localTokens::DecisionRow& Decision() const = 0;
    // Returns the sides in the requested view.
    virtual const std::vector<localTokens::SideRow>& Sides(NodeView view) const = 0;
    // Returns the current state in the requested view.
    virtual const localTokens::TokenState& State(NodeView view) const = 0;
    // Finds the row for a repair exclusion at the current node.
    virtual size_t CommandRowIndex(const PolicyCommand& command) = 0;
    // Tries a legal row and moves to the child on success.
    virtual NodeAccessStatus Apply(size_t row, std::string* reason) = 0;
    // Asks whether the plan can end at the current node.
    virtual NodeAccessStatus Finalize(std::string* reason) = 0;
    // Returns the teacher's rows and any units an empty search marked unusable.
    virtual NodeAccessStatus Teacher(std::vector<localTokens::LegalRow>* rows, std::string* reason,
        std::vector<UnitRef>* unusableUnits) = 0;
    // Returns the accepted commands that lead to the current node.
    virtual const PolicyCommandList& Commands() const = 0;
};

// Serves a decoder walk from a request's node access.
class ProviderWalk : public DecoderWalk
{
public:
    // Borrows the request's node access for the walk.
    explicit ProviderWalk(ProviderNodeAccess* nodes) : nodes_(nodes) {}
    // Returns the decision shared by the nodes.
    const localTokens::DecisionRow& Decision() const override { return nodes_->Decision(); }
    // Returns the sides in the requested view.
    const std::vector<localTokens::SideRow>& Sides(NodeView view) const override { return nodes_->Sides(view); }
    // Returns the current state in the requested view.
    const localTokens::TokenState& State(NodeView view) const override { return nodes_->State(view); }
    // Resolves command operands against the current node.
    size_t CommandRowIndex(const PolicyCommand& command) override { return nodes_->CommandRowIndex(command); }
    // Tries a legal row through the request's node access.
    NodeAccessStatus Apply(size_t row, std::string* reason) override { return nodes_->Apply(row, reason); }
    // Checks plan completion through the request's node access.
    NodeAccessStatus Finalize(std::string* reason) override { return nodes_->Finalize(reason); }
    // Reads the teacher's result through the decision's node access.
    NodeAccessStatus Teacher(std::vector<localTokens::LegalRow>* rows, std::string* reason,
        std::vector<UnitRef>* unusableUnits) override
    {
        return nodes_->Teacher(rows, reason, unusableUnits);
    }
    // Returns the accepted commands to the current node.
    const PolicyCommandList& Commands() const override { return nodes_->Commands(); }

private:
    ProviderNodeAccess* nodes_;
};

// What one response asks of its decoder. With readOutcome, a frontier walk of a model decoder also
// reads each finished plan's final state with the model's outcome head.
#ifdef VOX_SIMULATOR_GENERATED_HEADER
struct DecoderObservation;
#endif
struct DecoderSettings
{
    DecoderKind kind = DECODER_GREEDY;
    RepairExclusions exclusions;
    double temperature = 1.0;
    DecoderBudgets budgets;
    std::uint64_t seed = 0U;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    DecoderObservation* observation = nullptr;
    bool readOutcome = false;
    NodeView outcomeView = NodeView::Actor;
#endif
    bool rows = false;
    double plausibleShare = kDefaultPlausibleShare;
    GradeCoefficients coefficients;
    std::vector<double> intervalWeights;
    bool prefixIndependent = false;
};


// Presence marker for the decoder's small, default-constructible diagnostics.
template<class T> struct DecoderValue
{
    bool present = false;
    T value{};
    // Store the reading.
    DecoderValue& operator=(const T& reading) { present = true; value = reading; return *this; }
    // Start a fresh reading.
    T& emplace() { present = true; value = T{}; return value; }
    // Check whether a reading exists.
    explicit operator bool() const { return present; }
    // Read a present value.
    const T& operator*() const { return value; }
    // Inspect a reading.
    const T* operator->() const { return &value; }
    // Update a reading.
    T* operator->() { return &value; }
};

// Both model picks at a visited node, before the host tries either row.
struct RowPicks
{
    std::uint32_t step;
    localTokens::LegalRow probability;
    localTokens::LegalRow outcome;
    bool differed;
    bool retryDiffered = false;
    DecoderValue<double> bestPlausibleGrade;
    DecoderValue<bool> bestOutsidePlausible;
    DecoderValue<double> chosenOutcomeGrade;
};

// The untempered distribution at the root and the rank of the first attempt, before retries.
struct FirstDecision
{
    size_t legalRows;
    size_t plausibleRows;
    size_t rank;
    double entropy;
    double topProbability;
};

// A decoder's result and the choices and rejections recorded along its single plan.
struct DecoderOutcome
{
    bool failed = false;
    std::string reason;
    bool hasLogProb = false;
    double logProb = 0.0;
    bool supportChanged = false;
    std::uint32_t modelCalls = 0U;
    std::uint32_t trials = 0U;
    std::uint32_t nodes = 0U;
    std::uint32_t frontiers = 0U;
    std::uint32_t forwards = 0U;
    std::uint32_t batches = 0U;
    std::uint32_t teacherCommands = 0U;
    // Units an empty teacher search marked unusable.
    std::vector<UnitRef> unusableUnits;
    bool pastDeadline = false;
    bool endsPlan = false;
    // Whether the walk failed because a forward failed, which fails the game rather than the response.
    bool inferenceFailed = false;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    // Index into accepted choices, unchanged by a subsequent unscored end.
    DecoderValue<size_t> scoredChoice;
    bool forcedEnd = false;
    std::uint64_t forwardNs = 0U;
    // Optional queue measurements, nested within forwardNs.
    std::uint64_t queueMutexWaitNs = 0U;
    std::uint64_t stateQueueWaitNs = 0U;
    bool phaseProfiled = false;
#endif
    std::vector<PlanChoice> choices;
    std::vector<PlanRejection> rejections;
    std::vector<PlanRejection> skipped;
    std::vector<RowPicks> picks;
    DecoderValue<FirstDecision> firstDecision;
    DecoderValue<RowPrediction> lastRow;
    DecoderValue<double> rowGrade;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    // The head's cells and the deterministic readings at the same plan-end state: roster gold on the label
    // gold scale and path progress before the own-loss discount.
    bool hasOutcome = false;
    std::array<double, FORWARD_OUTCOME_CELLS> outcome = {};
    double receipts = 0.0;
    double planEndProgress = 0.0;
#endif
};

// Runs one decoder over a walk, scoring through `scorer` when it needs a model.
DecoderOutcome RunDecoder(DecoderWalk* walk, const DecoderSettings& settings, const DecoderScorer& scorer);

// One of the sampled plans in a frontier walk, in the order its seed was supplied.
struct DecoderDraw
{
    DecoderOutcome outcome;
    PolicyCommandList commands;
};

#ifdef VOX_SIMULATOR_GENERATED_HEADER
// Occurrences stay in draw or settlement order even when commands coincide.
struct DecoderObservation
{
    std::vector<DecoderDraw> paths;
    DecoderValue<size_t> winner;
    std::vector<double> rankedGrades;
    NodeAccessCounters work;
    std::uint64_t retentionNs = 0;
};
#endif

// Search plausible prefixes together and leave the provider at the winning plan.
DecoderDraw RunOutcomeBeam(ProviderNodeAccess* nodes, DecoderSettings settings,
    const DecoderScorer& scorer, size_t width);

// Walks draws side by side, sharing scores and row verdicts at each common node. With
// settings.readOutcome, sends one state per distinct final node to outcomeScorer in the requested view.
std::vector<DecoderDraw> RunDecoderDraws(ProviderNodeAccess* nodes, const DecoderSettings& settings,
    const DecoderScorer& scorer,
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    const DecoderScorer& outcomeScorer,
#endif
    const std::vector<std::uint64_t>& seeds);

// Score one distinct actor node at a time, in frontier order.
using NodeScorer = std::function<bool(const ForwardExample&, std::vector<double>*,
    std::vector<RowPrediction>*, std::string*)>;
DecoderScorer SynchronousScorer(NodeScorer score);

// Derive private draw streams, leaving the first seed unchanged.
std::vector<std::uint64_t> CandidateSeeds(std::uint64_t seed, size_t count);

// Return the winning index or draws.size() when every candidate failed.
size_t SelectRanked(const std::vector<DecoderDraw>& draws, const localTokens::DecisionRow& decision,
    const DecoderSettings& settings, std::vector<double>* grades = nullptr);

// Mix one identifier into a response or candidate seed.
std::uint64_t MixDecoderSeed(std::uint64_t seed, std::uint64_t value);
