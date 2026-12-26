// Installed from simulator/src/execution/policy/decoder_walk.cpp. Edit that source, then reinstall.

#include "CvGameCoreDLLPCH.h"
#ifdef VOX_SIMULATOR_GENERATED_HEADER
#include "execution/policy/decoder_walk.h"
#include "execution/policy/walk_state.h"
#else
#include "decoder_walk.h"
#include "walk_state.h"
#endif
#ifdef VOX_SIMULATOR_GENERATED_HEADER
#include "timing.h"
#endif

#include <map>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <numeric>
#include <set>
#include <stdexcept>
#include <utility>

using namespace localTokens;

namespace {

typedef std::chrono::steady_clock Clock;
// Shared reasons for a walk that cannot read its scores or reach the decision root.
const char* const kMissingScoresReason = "forward: a score per legal row is missing";

// Reports a failed walk with the reason the outcome keeps.
struct WalkFailure : std::runtime_error
{
    explicit WalkFailure(const std::string& reason) : std::runtime_error(reason) {}
};

// Reports what one scorer call produced.
enum ForwardStatus
{
    FORWARD_SCORED,
    FORWARD_FAILED,
    FORWARD_NO_MODEL
};

// Collects the model work one walk or one batch spends, so both walks account it the same way.
struct ForwardWork
{
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    std::uint64_t forwardNs = 0U;
#endif
    std::uint32_t frontiers = 0U;
    std::uint32_t forwards = 0U;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    std::uint64_t queueMutexWaitNs = 0U;
    std::uint64_t stateQueueWaitNs = 0U;
    bool phaseProfiled = false;
    std::set<std::uint64_t> batches;
    // The batches that answered outcome queries, which may come from a separate queue.
    std::set<std::uint64_t> outcomeBatches;
#endif

    // Calls the scorer once for a whole frontier and records the work it reports.
    ForwardStatus Score(const DecoderScorer& scorer, std::vector<ForwardExample> examples,
        ForwardResult* result, std::string* reason)
    {
        if (!scorer)
        {
            *reason = "this decoder has no model";
            return FORWARD_NO_MODEL;
        }
        const std::uint32_t count = static_cast<std::uint32_t>(examples.size());
#ifdef VOX_SIMULATOR_GENERATED_HEADER
        auto& ids = !examples.empty() && examples.front().outcome ? outcomeBatches : batches;
        const auto started = Clock::now();
#endif
        const bool scored = scorer(std::move(examples), result, reason);
#ifdef VOX_SIMULATOR_GENERATED_HEADER
        forwardNs += simulatorTiming::NanosecondsSince(started);
#endif
        ++frontiers;
        forwards += count;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
        phaseProfiled |= result->profiled;
        queueMutexWaitNs += result->mutexWaitNs;
        stateQueueWaitNs += result->queueWaitNs;
        ids.insert(result->batches.begin(), result->batches.end());
#endif
        if (!scored)
        {
            *reason = "forward: " + *reason;
            return FORWARD_FAILED;
        }
        return FORWARD_SCORED;
    }

    // Copies the measured work onto a draw's outcome.
    void ApplyTo(DecoderOutcome* outcome) const
    {
        outcome->frontiers = frontiers;
        outcome->forwards = forwards;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
        outcome->batches = static_cast<std::uint32_t>(batches.size() + outcomeBatches.size());
        outcome->forwardNs = forwardNs;
        outcome->phaseProfiled = phaseProfiled;
        outcome->queueMutexWaitNs = queueMutexWaitNs;
        outcome->stateQueueWaitNs = stateQueueWaitNs;
#endif
    }
};

// Draws the next value of a splitmix64 sequence.
std::uint64_t NextSplitMix(std::uint64_t* state)
{
    std::uint64_t value = (*state += 0x9E3779B97F4A7C15ULL);
    value = (value ^ (value >> 30)) * 0xBF58476D1CE4E5B9ULL;
    value = (value ^ (value >> 27)) * 0x94D049BB133111EBULL;
    return value ^ (value >> 31);
}

// Returns a uniform double in [0, 1) from a stream.
double Uniform(std::uint64_t* stream)
{
    return static_cast<double>(NextSplitMix(stream) >> 11) * (1.0 / 9007199254740992.0);
}

// Returns the command row's token operand, or -1 when it has none.
std::int64_t RowOperand(const LegalRow& row)
{
    switch (row.kind)
    {
    case POLICY_COMMAND_MOVE:
    case POLICY_COMMAND_MELEE_ATTACK:
    case POLICY_COMMAND_RANGED_ATTACK:
    case POLICY_COMMAND_AIR_SWEEP:
        return row.tile;
    case POLICY_COMMAND_SWAP:
        return row.partner;
    default:
        return -1;
    }
}

// Returns the log-probabilities of scores divided by temperature, with a stable log-sum-exp.
std::vector<double> Tempered(const std::vector<double>& scores, double temperature)
{
    std::vector<double> z(scores.size());
    for (size_t index = 0; index < scores.size(); ++index) z[index] = scores[index] / temperature;
    const double maximum = *std::max_element(z.begin(), z.end());
    double total = 0.0;
    for (const double value : z) total += std::exp(value - maximum);
    const double norm = maximum + std::log(total);
    for (double& value : z) value -= norm;
    return z;
}

#ifdef VOX_SIMULATOR_GENERATED_HEADER
// Sums the roster units' plan and interception gold at a plan's final state, the plan's own receipts
// on the label gold scale, as the offline grade reading adds them (plan_receipts in
// learning/collection/collection_scoring.py).
double PlanReceipts(const TokenState& state)
{
    double total = 0.0;
    for (const UnitRow& row : state.units)
        if ((row.flags & UNIT_ROSTER) != 0U)
            total += static_cast<double>(row.plan_gold) + static_cast<double>(row.intercept_gold);
    return total;
}

#endif
// Picks a row from log-probabilities: the most likely one, one in proportion to its probability, or
// any with equal chance.
size_t Pick(DecoderKind kind, const std::vector<double>& scores, std::uint64_t* stream)
{
    if (kind == DECODER_GREEDY || kind == DECODER_ROW_OUTCOME)
        return static_cast<size_t>(std::max_element(scores.begin(), scores.end()) - scores.begin());
    if (kind == DECODER_NULL) return std::min(static_cast<size_t>(Uniform(stream) * scores.size()), scores.size() - 1U);
    const double maximum = *std::max_element(scores.begin(), scores.end());
    std::vector<double> cumulative(scores.size());
    double total = 0.0;
    for (size_t index = 0; index < scores.size(); ++index) cumulative[index] = total += std::exp(scores[index] - maximum);
    const double target = Uniform(stream) * total;
    const size_t row = static_cast<size_t>(std::upper_bound(cumulative.begin(), cumulative.end(), target) - cumulative.begin());
    return std::min(row, scores.size() - 1U);
}

// With the rows head, score even a lone command so each played command has a prediction.
// A lone end-of-plan row finalizes locally and leaves the last command's prediction in place.
bool NeedsForward(const std::vector<LegalRow>& rows, const DecoderSettings& settings)
{
    return DecoderNeedsModel(settings.kind) && (rows.size() > 1U ||
        (settings.rows && rows.size() == 1U && rows.front().kind != kLegalEndOfPlan));
}

// Reads the predicted grade with progress already on the target's discounted scale.
double RowGrade(const RowPrediction& row, const DecisionRow& decision, const DecoderSettings& settings)
{
    const std::vector<double> cells(row.begin(), row.begin() + FORWARD_OUTCOME_CELLS);
    return PredictedGrade(decision, cells, row.back(), row[FORWARD_OUTCOME_CELLS],
        settings.coefficients, settings.intervalWeights, true);
}

// Takes the smallest descending-probability prefix covering the share. At the root also keep
// the original ranks, since temperature can change which row a draw attempts first.
std::vector<size_t> PlausibleRows(const std::vector<double>& scores, double share, double temperature,
    FirstDecision* first, std::vector<size_t>& ranks)
{
    std::vector<size_t> order(scores.size());
    std::iota(order.begin(), order.end(), 0U);
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return scores[a] > scores[b]; });
    if (share == 1.0 && !first) return order;
    const double maximum = scores[order.front()];
    const auto mass = [&](size_t row) { return std::exp((scores[row] - maximum) / temperature); };
    double total = 0.0;
    for (const size_t row : order) total += mass(row);
    if (first)
    {
        ranks.resize(order.size());
        first->legalRows = order.size();
        // Report the model's confidence even when outcome changes the cutoff.
        double rawTotal = total;
        if (temperature != 1.0)
        {
            rawTotal = 0.0;
            for (const size_t row : order) rawTotal += std::exp(scores[row] - maximum);
        }
        first->topProbability = 1.0 / rawTotal;
        first->entropy = 0.0;
        for (size_t i = 0; i < order.size(); ++i)
        {
            ranks[order[i]] = i + 1U;
            const double p = std::exp(scores[order[i]] - maximum) / rawTotal;
            if (p > 0.0) first->entropy -= p * std::log(p);
        }
    }
    double covered = 0.0;
    size_t count = 0U;
    for (const size_t row : order)
    {
        covered += mass(row);
        ++count;
        if (share < 1.0 && covered >= share * total) break;
    }
    if (first) first->plausibleRows = count;
    order.resize(count);
    return order;
}

// Picks the highest finite grade, breaking ties by probability and then original row order.
template <typename GradeRow>
size_t BestOutcome(const std::vector<size_t>& plausible, GradeRow gradeRow)
{
    size_t outcome = plausible.front();
    double best = -std::numeric_limits<double>::infinity();
    for (const size_t row : plausible)
    {
        const double grade = gradeRow(row);
        if (std::isfinite(grade) && grade > best)
        {
            outcome = row;
            best = grade;
        }
    }
    return outcome;
}

// Checks that every legal row received a probability and, when requested, an outcome prediction.
bool HasScores(const ForwardResult& result, size_t count, size_t index, size_t rows, const DecoderSettings& settings)
{
    return result.scores.size() == count && result.scores[index].size() == rows &&
        (!settings.rows || (result.rowPredictions.size() == count && result.rowPredictions[index].size() == rows));
}

// Resolve exclusions while the live walk still stands at this node of the frontier.
std::vector<size_t> SkippedRows(DecoderWalk& walk, const RepairExclusions& exclusions)
{
    std::vector<size_t> skipped;
    const auto& prefix = walk.Commands().commands;
    for (const auto& path : exclusions)
    {
        if (path.size() != prefix.size() + 1 || !std::equal(prefix.begin(), prefix.end(), path.begin())) continue;
        const auto index = walk.CommandRowIndex(path.back());
        if (index < walk.State(NodeView::Actor).legal.size()) skipped.push_back(index);
    }
    return skipped;
}

// Walks one plan until it ends, runs out of legal rows, or hits a budget.
class PlanWalk
{
public:
    // Starts the response with its own sampling stream.
    PlanWalk(const DecoderSettings& settings, std::uint64_t seed) : settings_(settings), stream_(seed) {}

    // Runs a single walk, asking its scorer for one node at a time.
    DecoderOutcome Run(DecoderWalk* walk, const DecoderScorer& scorer)
    {
        try
        {
            for (;;)
            {
                const std::vector<LegalRow> rows = walk->State(NodeView::Actor).legal;
                bool needsModel;
                if (!Prepare(rows, &needsModel)) break;
                std::vector<double> scores;
                ForwardResult result;
                if (needsModel)
                {
                    std::vector<ForwardExample> examples;
                    examples.push_back(Example(*walk, NodeView::Actor));
#ifdef VOX_SIMULATOR_GENERATED_HEADER
                    examples.back().serialAdvance = true;
#endif
                    std::string reason;
                    const ForwardStatus status = work_.Score(scorer, std::move(examples), &result, &reason);
                    if (status == FORWARD_NO_MODEL) throw WalkFailure(reason);
                    if (status == FORWARD_FAILED)
                    {
                        outcome_.inferenceFailed = true;
                        throw WalkFailure(reason);
                    }
                    ModelNode();
                    if (!HasScores(result, 1U, 0U, rows.size(), settings_))
                    {
                        outcome_.inferenceFailed = true;
                        throw WalkFailure(kMissingScoresReason);
                    }
                    scores = std::move(result.scores.front());
                }
                const auto* predictions = needsModel && settings_.rows ? &result.rowPredictions.front() : nullptr;
                if (!Advance(rows, std::move(scores), predictions, walk->Decision(),
                    SkippedRows(*walk, settings_.exclusions), [walk, &rows](size_t row, std::string* reason)
                    {
                        return rows[row].kind == kLegalEndOfPlan ? walk->Finalize(reason) : walk->Apply(row, reason);
                    })) break;
            }
        }
        catch (const WalkFailure& failure)
        {
            Fail(failure.what());
        }
        return Finish();
    }

    // Charges one node to this draw and checks whether it can continue or needs a model score.
    bool Prepare(const std::vector<LegalRow>& rows, bool* needsModel)
    {
        ++outcome_.nodes;
        if (rows.empty()) return false;
        if (outcome_.nodes > settings_.budgets.nodes) return Budget();
        *needsModel = NeedsForward(rows, settings_);
        if (*needsModel && outcome_.modelCalls >= settings_.budgets.modelCalls) return Budget();
        return true;
    }

    // Copies the requested model input and the token rows of the accepted command prefix.
    ForwardExample Example(const DecoderWalk& walk, NodeView view, const LegalRow* next = 0) const
    {
        ForwardExample example;
        example.decision = walk.Decision();
        example.sides = walk.Sides(view);
        example.state = walk.State(view);
        example.rows = settings_.rows;
        // Appends one accepted row to the model's command prefix.
        const auto append = [&example](const LegalRow& row)
        {
            example.prefixKind.push_back(row.kind);
            example.prefixActor.push_back(row.actor);
            example.prefixOperand.push_back(RowOperand(row));
        };
        for (const LegalRow& row : prefix_) append(row);
        if (next != 0) append(*next);
        return example;
    }

    // Answers whether the draw failed before finding a usable plan.
    bool Failed() const { return outcome_.failed; }

    // Charges one model node to this draw, even if another draw used the same scores.
    void ModelNode() { ++outcome_.modelCalls; }

    // Marks an unusable path, independent of any other draw at the same response.
    void Fail(const std::string& reason, bool inferenceFailed = false)
    {
        outcome_.failed = broken_ = true;
        outcome_.reason = reason;
        outcome_.inferenceFailed |= inferenceFailed;
    }

    // Keeps the trace and its forward work, with no behavior probability when a verdict changed the
    // sampling support.
    DecoderOutcome Finish()
    {
        outcome_.supportChanged = !outcome_.rejections.empty() || !outcome_.skipped.empty();
        outcome_.hasLogProb = !broken_ && !outcome_.supportChanged;
        if (!outcome_.hasLogProb) outcome_.logProb = 0.0;
        work_.ApplyTo(&outcome_);
        return std::move(outcome_);
    }

    // Record the unmodified distribution before a draw or the beam filters any rows.
    template <typename GradeRow>
    size_t Evaluate(const std::vector<LegalRow>& rows, const std::vector<double>& scores,
        std::vector<size_t>& plausible, std::vector<size_t>& ranks, GradeRow gradeRow)
    {
        const auto step = static_cast<std::uint32_t>(prefix_.size());
        if (step == 0U && settings_.rows && rows.size() == 1U && rows.front().kind == kLegalEndOfPlan)
            outcome_.firstDecision = FirstDecision{1U, 1U, 1U, 0.0, 1.0}; // A forced end needs no forward.
        if (scores.empty()) return 0U;
        const double cutoffTemperature = settings_.kind == DECODER_ROW_OUTCOME ? settings_.temperature : 1.0;
        plausible = PlausibleRows(scores, settings_.plausibleShare, cutoffTemperature,
            step == 0U ? &outcome_.firstDecision.emplace() : nullptr, ranks);
        const size_t probabilityPick = plausible.front();
        const size_t outcomePick = BestOutcome(plausible, gradeRow);
        outcome_.picks.push_back({step, rows[probabilityPick], rows[outcomePick], probabilityPick != outcomePick});
        RowPicks& picks = outcome_.picks.back();
        const double best = gradeRow(outcomePick);
        if (std::isfinite(best)) picks.bestPlausibleGrade = best;
        // The plausible set is a probability prefix, so an outside row must strictly beat its best grade.
        for (size_t row = 0; row < rows.size(); ++row)
        {
            const double grade = gradeRow(row);
            if (std::isfinite(grade) && (!picks.bestPlausibleGrade || grade > best))
            {
                picks.bestOutsidePlausible = true;
                break;
            }
        }
        if (!picks.bestOutsidePlausible && picks.bestPlausibleGrade) picks.bestOutsidePlausible = false;
        return outcomePick;
    }

    // Keep the prediction of the latest accepted row, including a scored stop.
    void Accept(const LegalRow& row, double score, const RowPrediction* prediction, double grade, bool best)
    {
        Choose(static_cast<u32>(prefix_.size()), row, score, false);
        if (prediction)
        {
#ifdef VOX_SIMULATOR_GENERATED_HEADER
            outcome_.scoredChoice = outcome_.choices.size() - 1;
#endif
            outcome_.lastRow = *prediction;
            outcome_.rowGrade = grade;
            if (best && std::isfinite(grade)) outcome_.picks.back().chosenOutcomeGrade = grade;
        }
        if (row.kind == kLegalEndOfPlan) outcome_.endsPlan = true;
        else prefix_.push_back(row);
    }

    // Check the trial budget before submitting a command to the host.
    bool Trial(const LegalRow& row, double score)
    {
        if (row.kind == kLegalEndOfPlan) return true;
        if (outcome_.trials >= settings_.budgets.trials)
        {
            Choose(static_cast<u32>(prefix_.size()), row, score, true);
            return Budget();
        }
        ++outcome_.trials;
        return true;
    }

    // Access this prefix's diagnostics while branching the walk.
    DecoderOutcome& Trace() { return outcome_; }

    // Picks and tries rows until this draw accepts one, reaches a budget, or runs out of rows.
    template <typename TryRow>
    bool Advance(const std::vector<LegalRow>& rows, std::vector<double> scores,
        const std::vector<RowPrediction>* predictions, const DecisionRow& decision,
        const std::vector<size_t>& skipped, TryRow tryRow)
    {
        std::vector<size_t> left(rows.size());
        std::iota(left.begin(), left.end(), 0U);
        const auto step = static_cast<std::uint32_t>(prefix_.size());
        std::vector<DecoderValue<double>> grades(predictions != nullptr ? rows.size() : 0U);
        // Grade each row at most once, for the plausible pick and the unrestricted diagnostic.
        const auto gradeRow = [&](size_t row)
        {
            auto& grade = grades[row];
            if (!grade) grade = RowGrade((*predictions)[row], decision, settings_);
            return *grade;
        };
        std::vector<size_t> plausible, ranks;
        size_t outcomePick = 0U;
        if (predictions || (settings_.rows && scores.empty()))
            outcomePick = Evaluate(rows, scores, plausible, ranks, gradeRow);
        // Deterministic picks retain the original policy log-probabilities.
        if (scores.empty())
            scores.assign(rows.size(), rows.size() == 1U ? 0.0 : -std::log(static_cast<double>(rows.size())));
        else if (settings_.kind == DECODER_SAMPLED && settings_.temperature != 1.0)
            scores = Tempered(scores, settings_.temperature);
        // Remove a skipped or refused row without changing the original plausible cutoff.
        const auto removeRow = [&](size_t row)
        {
            left.erase(std::remove(left.begin(), left.end(), row), left.end());
            const auto found = std::find(plausible.begin(), plausible.end(), row);
            if (found == plausible.end()) return;
            plausible.erase(found);
            if (!plausible.empty()) outcomePick = BestOutcome(plausible, gradeRow);
        };
        for (const auto row : skipped)
        {
            outcome_.skipped.push_back({step, rows[row]});
            removeRow(row);
        }
        bool firstAttempt = true;
        while (!left.empty())
        {
            size_t row;
            const bool pickByOutcome = settings_.kind == DECODER_ROW_OUTCOME && !plausible.empty();
            if (pickByOutcome) row = outcomePick;
            else if (left.size() == rows.size()) row = Pick(settings_.kind, scores, &stream_);
            else
            {
                std::vector<double> subset;
                for (size_t index : left) subset.push_back(scores[index]);
                row = left[Pick(settings_.kind, subset, &stream_)];
            }
            if (!ranks.empty() && firstAttempt) outcome_.firstDecision->rank = ranks[row];
            firstAttempt = false;
            if (left.size() != rows.size() && !plausible.empty())
            {
                // Compare the two arms on the remaining rows, independent of the walk's draw.
                const auto mostProbable = std::max_element(left.begin(), left.end(),
                    [&](size_t a, size_t b) { return scores[a] < scores[b]; });
                outcome_.picks.back().retryDiffered |= *mostProbable != outcomePick;
            }
            const bool end = rows[row].kind == kLegalEndOfPlan;
            if (!Trial(rows[row], scores[row])) return false;
            std::string reason;
            const NodeAccessStatus status = tryRow(row, &reason);
            if (status == NODE_ACCESS_REJECTED)
            {
                outcome_.rejections.push_back({step, rows[row]});
                removeRow(row);
                continue;
            }
            if (status != NODE_ACCESS_OK) throw WalkFailure(reason);
#ifdef VOX_SIMULATOR_GENERATED_HEADER
            outcome_.forcedEnd = end && rows.size() == 1;
#endif
            Accept(rows[row], scores[row], predictions ? &(*predictions)[row] : nullptr,
                predictions ? gradeRow(row) : 0.0, !plausible.empty() && row == outcomePick);
            return !end;
        }
        return false;
    }

private:
    // Marks a plan that ran past one of its budgets.
    bool Budget()
    {
        outcome_.failed = true;
        outcome_.reason = "budget";
        return false;
    }

    // Records a sampled row and adds its log-probability.
    void Choose(std::uint32_t step, const LegalRow& row, double logProb, bool cut)
    {
        PlanChoice choice;
        choice.step = step;
        choice.row = row;
        choice.logProb = logProb;
        choice.cut = cut;
        outcome_.choices.push_back(choice);
        outcome_.logProb += logProb;
    }

    const DecoderSettings& settings_;
    bool broken_ = false;
    std::uint64_t stream_;
    std::vector<LegalRow> prefix_;
    ForwardWork work_;
    DecoderOutcome outcome_;
};

// Replays the native teacher in its original order. Only demonstration capture interleaves holds.
// After a restart no row is legal and the plan stays open.
DecoderOutcome ReplayTeacherPlan(DecoderWalk* walk)
{
    DecoderOutcome outcome;
    std::vector<LegalRow> rows;
    std::string reason;
    if (walk->Teacher(&rows, &reason, &outcome.unusableUnits) != NODE_ACCESS_OK)
    {
        outcome.failed = true;
        outcome.reason = "teacher: " + reason;
        return outcome;
    }
    for (const LegalRow& wanted : rows)
    {
        const size_t row = FindLegalRow(walk->State(NodeView::Actor), wanted);
        if (row == walk->State(NodeView::Actor).legal.size() || walk->Apply(row, &reason) != NODE_ACCESS_OK)
        {
            outcome.failed = true;
            outcome.reason = "the teacher's command is not legal at its node";
            return outcome;
        }
    }
    const std::vector<LegalRow>& legal = walk->State(NodeView::Actor).legal;
    const bool canEnd = std::any_of(legal.begin(), legal.end(),
        [](const LegalRow& row) { return row.kind == kLegalEndOfPlan; });
    if (canEnd && walk->Finalize(&reason) != NODE_ACCESS_OK)
    {
        outcome.failed = true;
        outcome.reason = "teacher: " + reason;
        return outcome;
    }
    outcome.teacherCommands = static_cast<std::uint32_t>(rows.size());
    return outcome;
}

} // namespace

// Mixes one more value into a seed.
std::uint64_t MixDecoderSeed(std::uint64_t seed, std::uint64_t value)
{
    std::uint64_t state = seed ^ (value * 0xD1B54A32D192ED03ULL);
    return NextSplitMix(&state);
}

// Runs teacher replay or the shared plan walk, and marks a response past its deadline.
DecoderOutcome RunDecoder(DecoderWalk* walk, const DecoderSettings& settings, const DecoderScorer& scorer)
{
    const Clock::time_point started = Clock::now();
    DecoderOutcome outcome = settings.kind == DECODER_TEACHER ? ReplayTeacherPlan(walk)
        : PlanWalk(settings, settings.seed).Run(walk, scorer);
    const double elapsed = std::chrono::duration<double>(Clock::now() - started).count();
    outcome.pastDeadline = elapsed > settings.budgets.deadline;
    return outcome;
}

#ifdef VOX_SIMULATOR_GENERATED_HEADER
// Only the selected path needs history. The caller restores that path once this scope ends.
struct SpeculativeWalk
{
    ProviderNodeAccess* nodes;
    bool capture;
    // Saves the capture setting while the walk tries speculative paths.
    explicit SpeculativeWalk(ProviderNodeAccess* access) : nodes(access), capture(nodes->SetCapture(false)) {}
    // Reinstates capture before the caller settles on a plan.
    ~SpeculativeWalk() { nodes->SetCapture(capture); }
};
#endif

// Search all surviving prefixes at one depth in a single submission. The path owns its
// budgets and trace, while ForwardWork counts the actual submissions for the response.
DecoderDraw RunOutcomeBeam(ProviderNodeAccess* nodes, DecoderSettings settings,
    const DecoderScorer& scorer, size_t width)
{
    settings.kind = DECODER_ROW_OUTCOME;
    settings.rows = true;
    ProviderWalk walk(nodes);
    if (width == 1U)
    {
        DecoderOutcome outcome = RunDecoder(&walk, settings, scorer);
        return {std::move(outcome), walk.Commands()};
    }
    const auto started = Clock::now();
    ForwardWork work;
    DecoderDraw winner;
    std::string inferenceError;
    bool finished = false;
    const double lowest = -std::numeric_limits<double>::infinity();
    double best = lowest;
    // A stop or exhausted path competes only on its latest prediction. Preserve a failed
    // prefix for repair when no terminal path succeeds.
    const auto settle = [&](PlanWalk& path, const PolicyCommandList& commands)
    {
#ifdef VOX_SIMULATOR_GENERATED_HEADER
        if (settings.observation)
        {
            simulatorTiming::ElapsedSpan retention(&settings.observation->retentionNs);
            auto copy = path;
            settings.observation->paths.push_back({copy.Finish(), commands});
        }
#endif
        const auto& grade = path.Trace().rowGrade;
        const double value = grade && std::isfinite(*grade) ? *grade : lowest;
        if (path.Failed())
        {
            if (finished || (winner.outcome.failed && !path.Trace().inferenceFailed)) return;
        }
        else
        {
            if (finished && value <= best) return;
            finished = true;
            best = value;
        }
#ifdef VOX_SIMULATOR_GENERATED_HEADER
        if (settings.observation && finished)
            settings.observation->winner = settings.observation->paths.size() - 1;
#endif
        winner = {path.Finish(), commands};
    };
    struct Prefix
    {
        PlanWalk path;
        PolicyCommandList commands;
        std::vector<LegalRow> rows;
        std::vector<size_t> skipped;
        size_t score = 0;
        std::vector<size_t> choices, ranks;
        std::vector<double> grades;
        size_t cursor = 0;
        size_t outcomePick = 0;
        bool accepted = false;
        bool retry = false;
        candidateSelection::Descriptor descriptor;
        CommandTrials trials;
        std::unique_ptr<ForwardExample> prepared;
    };
    std::vector<Prefix> frontier;
    const bool diverse = settings.beamSelection == candidateSelection::Mode::QualityDiversity;
    TokenState root;
    if (diverse) root = walk.State(NodeView::Actor);
    std::set<std::string> liveStates;
    std::vector<ForwardExample> inputs;
    // Only an expanded node has a mask. Settle restarts and forced ends without a forward.
    const auto needsScore = [&](PlanWalk& path, const PolicyCommandList& commands, const std::vector<LegalRow>& rows)
    {
        bool needsModel;
        if (!path.Prepare(rows, &needsModel))
        {
            settle(path, commands);
            return false;
        }
        if (!needsModel)
        {
            // Let the ordinary walk handle a forced stop, including a refused end.
            try
            {
                // Repair exclusions name commands, so they cannot remove a lone end row.
                path.Advance(rows, {}, nullptr, walk.Decision(), {},
                    [&](size_t, std::string* reason) { return nodes->ProbeEnd(commands, reason); });
            }
            catch (const WalkFailure& failure)
            {
                path.Fail(failure.what());
            }
            settle(path, commands);
            return false;
        }
        return true;
    };
    // The root and quality-only children already have their full mask.
    const auto enqueue = [&](PlanWalk path, const PolicyCommandList& commands, std::vector<Prefix>& pending)
    {
        const auto& rows = walk.State(NodeView::Actor).legal;
        if (!needsScore(path, commands, rows)) return;
        // The parent already accepted this row. Only the first live path in grade order
        // claims a slot, so a duplicate neither triggers a retry nor widens the cutoff.
        const auto& prefix = commands.commands;
        if (settings.prefixIndependent && !prefix.empty() &&
            !liveStates.insert(walkState::FrontierKey(walk.State(NodeView::Actor),
                nodes->RestartPending(), prefix, settings.exclusions)).second) return;
        pending.push_back({std::move(path), commands, rows, SkippedRows(walk, settings.exclusions), inputs.size()});
        inputs.push_back(pending.back().path.Example(walk, NodeView::Actor));
    };
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    {
        SpeculativeWalk speculative(nodes);
#endif
    enqueue(PlanWalk(settings, settings.seed), walk.Commands(), frontier);
    if (diverse && !frontier.empty())
    {
        std::string reason;
        if (!nodes->CollectTrials(&frontier.front().trials, &reason))
        {
            frontier.front().path.Fail(reason);
            settle(frontier.front().path, frontier.front().commands);
            frontier.clear();
        }
    }
    while (!frontier.empty())
    {
        const size_t count = inputs.size();
        ForwardResult result;
        std::string error;
        const auto status = work.Score(scorer, std::move(inputs), &result, &error);
        inputs.clear();
        // Recompare the remaining plausible rows after exclusions or a refused outcome pick.
        // Grade order differs from probability order, so restore legal order on score ties.
        const auto compareRetry = [&](Prefix& node)
        {
            if (node.outcomePick == node.choices.size()) return;
            const auto& scores = result.scores[node.score];
            const auto first = node.choices.begin() + node.outcomePick;
            const auto probable = std::max_element(first, node.choices.end(), [&](size_t a, size_t b)
            {
                return scores[a] == scores[b] ? a > b : scores[a] < scores[b];
            });
            node.path.Trace().picks.back().retryDiffered |= probable != first;
        };
        // Retry outside the cutoff only after every plausible row was removed or refused.
        const auto retry = [&](Prefix& node)
        {
            if (node.accepted) return;
            const auto& scores = result.scores[node.score];
            node.retry = true;
            node.cursor = node.choices.size();
            std::vector<bool> tried(scores.size());
            for (size_t row : node.skipped) tried[row] = true;
            for (size_t row : node.choices) tried[row] = true;
            for (size_t i = 0; i < scores.size(); ++i)
                if (!tried[i]) node.choices.push_back(i);
            std::stable_sort(node.choices.begin() + node.cursor, node.choices.end(),
                [&](size_t a, size_t b) { return scores[a] > scores[b]; });
            if (node.cursor == node.choices.size()) settle(node.path, node.commands);
        };
        for (auto& node : frontier)
        {
            if (status != FORWARD_SCORED || !HasScores(result, count, node.score, node.rows.size(), settings))
            {
                node.path.Fail(status == FORWARD_SCORED ? kMissingScoresReason : error, status != FORWARD_NO_MODEL);
                if (node.path.Trace().inferenceFailed && inferenceError.empty())
                    inferenceError = node.path.Trace().reason;
                settle(node.path, node.commands);
                continue;
            }
            node.path.ModelNode();
            for (const auto& prediction : result.rowPredictions[node.score])
            {
                const double grade = RowGrade(prediction, nodes->Decision(), settings);
                node.grades.push_back(std::isfinite(grade) ? grade : lowest);
            }
            node.path.Evaluate(node.rows, result.scores[node.score], node.choices, node.ranks,
                [&](size_t row) { return node.grades[row]; });
            for (size_t row : node.skipped)
            {
                node.path.Trace().skipped.push_back({static_cast<u32>(node.commands.commands.size()), node.rows[row]});
                node.choices.erase(std::remove(node.choices.begin(), node.choices.end(), row), node.choices.end());
            }
            std::stable_sort(node.choices.begin(), node.choices.end(),
                [&](size_t a, size_t b) { return node.grades[a] > node.grades[b]; });
            if (!node.skipped.empty()) compareRetry(node);
            if (node.choices.empty()) retry(node);
        }
        std::vector<Prefix> next;
        // Merge the probability-stable lists by grade. Equal grades keep frontier order.
        for (;;)
        {
            Prefix* parent = nullptr;
            double highest = lowest;
            for (auto& node : frontier)
            {
                while (!diverse && next.size() >= width && node.cursor < node.choices.size() &&
                    node.rows[node.choices[node.cursor]].kind != kLegalEndOfPlan)
                {
                    if (node.retry) node.cursor = node.choices.size();
                    else ++node.cursor;
                }
                if (node.cursor == node.choices.size()) continue;
                const double grade = node.grades[node.choices[node.cursor]];
                if (!parent || grade > highest)
                {
                    parent = &node;
                    highest = grade;
                }
            }
            if (!parent) break;
            auto& node = *parent;
            // Passing over a sibling when the beam fills does not remove it from the outcome comparison.
            const bool followsOutcome = !node.retry && node.cursor == node.outcomePick;
            const size_t index = node.choices[node.cursor++];
            const auto& row = node.rows[index];
            const double score = result.scores[node.score][index];
            const bool end = row.kind == kLegalEndOfPlan;
            PlanWalk child = node.path;
            if (!node.ranks.empty()) child.Trace().firstDecision->rank = node.ranks[index];
            if (!child.Trial(row, score))
            {
                settle(child, node.commands);
                continue;
            }
            std::string reason;
            TokenState projection;
            PolicyCommandList commands;
            NodeAccessStatus verdict;
            if (end) verdict = nodes->ProbeEnd(node.commands, &reason);
            else if (diverse)
            {
                commands = node.commands;
                verdict = nodes->ReadTrial(node.trials, &commands, row, &projection, &reason);
            }
            else verdict = nodes->Goto(node.commands.commands, &reason) ? walk.Apply(index, &reason) : NODE_ACCESS_FAILED;
            if (verdict == NODE_ACCESS_REJECTED)
            {
                auto& trace = node.path.Trace();
                trace.trials = child.Trace().trials;
                trace.rejections.push_back({static_cast<u32>(node.commands.commands.size()), row});
                if (followsOutcome)
                {
                    ++node.outcomePick;
                    compareRetry(node);
                }
                if (node.cursor == node.choices.size())
                {
                    if (!node.retry) retry(node);
                    else settle(node.path, node.commands);
                }
                continue;
            }
            if (verdict != NODE_ACCESS_OK)
            {
                child.Fail(reason);
                settle(child, node.commands);
                continue;
            }
            node.accepted = true;
            child.Accept(row, score, &result.rowPredictions[node.score][index], highest, followsOutcome);
            if (node.retry) node.cursor = node.choices.size();
            if (end) settle(child, node.commands);
            else if (diverse)
            {
                next.push_back({std::move(child), std::move(commands)});
                next.back().descriptor = candidateSelection::Describe(root, projection);
            }
            else enqueue(std::move(child), walk.Commands(), next);
        }
        if (!diverse)
        {
            liveStates.clear();
            frontier.swap(next);
            continue;
        }
        frontier.clear();
        // Expand a selected child at most once, even if another child frees a slot.
        const auto prepare = [&](Prefix& node)
        {
            if (node.prepared) return true;
            std::string reason;
            if (!nodes->Goto(node.commands.commands, &reason, &node.trials))
            {
                node.path.Fail(reason);
                // As with a failed Apply, only the parent is known to be usable for repair.
                node.commands.commands.pop_back();
                settle(node.path, node.commands);
                return false;
            }
            const auto& state = walk.State(NodeView::Actor);
            if (!needsScore(node.path, node.commands, state.legal)) return false;
            node.rows = state.legal;
            node.skipped = SkippedRows(walk, settings.exclusions);
            node.prepared.reset(new ForwardExample(node.path.Example(walk, NodeView::Actor)));
            return true;
        };
        std::vector<size_t> eligible(next.size());
        std::iota(eligible.begin(), eligible.end(), size_t{0});
        // Return surviving indices in merge order, even when novelty picked them out of order.
        const auto select = [&]()
        {
            if (eligible.size() <= width) return eligible;
            // Ungraded paths can fill spare slots but must not affect either half-life.
            std::vector<candidateSelection::ScoredState> pool;
            std::vector<size_t> graded, fallback;
            for (size_t i : eligible)
            {
                const auto& grade = next[i].path.Trace().rowGrade;
                (grade && std::isfinite(*grade) ? graded : fallback).push_back(i);
            }
            // The selector always keeps its first entry. Retry rows follow probability, so put the best grade first.
            std::stable_sort(graded.begin(), graded.end(), [&](size_t a, size_t b)
            {
                return *next[a].path.Trace().rowGrade > *next[b].path.Trace().rowGrade;
            });
            for (size_t i : graded) pool.push_back({*next[i].path.Trace().rowGrade, next[i].descriptor});
            auto kept = candidateSelection::SelectDiverse(pool, width, candidateSelection::Score::Policy);
            for (auto& index : kept) index = graded[index];
            kept.insert(kept.end(), fallback.begin(), fallback.begin() + (width - kept.size()));
            std::sort(kept.begin(), kept.end());
            return kept;
        };
        for (;;)
        {
            const auto kept = select();
            // Remove every selected stop, failure and exact repeat before recalculating novelty.
            // Unselected commands never consume an expansion just to discover a forced end.
            liveStates.clear();
            std::vector<size_t> removed;
            for (size_t i : kept)
            {
                auto& node = next[i];
                if (!prepare(node) || (settings.prefixIndependent &&
                    !liveStates.insert(walkState::FrontierKey(node.prepared->state, false,
                        node.commands.commands, settings.exclusions)).second))
                    removed.push_back(i);
            }
            if (!removed.empty())
            {
                eligible.erase(std::remove_if(eligible.begin(), eligible.end(), [&](size_t i)
                {
                    return std::binary_search(removed.begin(), removed.end(), i);
                }), eligible.end());
                continue;
            }
            for (size_t i : kept)
            {
                next[i].score = inputs.size();
                inputs.push_back(std::move(*next[i].prepared));
                frontier.push_back(std::move(next[i]));
            }
            break;
        }
    }
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    }
#endif
    std::string reason;
    if (!RestorePlan(nodes, winner.commands.commands, winner.commands.grammarVersion, winner.outcome.endsPlan, &reason))
    {
        winner.outcome.failed = true;
        winner.outcome.reason = reason;
    }
    // A completed plan can win even when a later frontier failed to score.
    if (!inferenceError.empty())
    {
        winner.outcome.inferenceFailed = true;
        winner.outcome.reason = inferenceError;
    }
    work.ApplyTo(&winner.outcome);
    double elapsed = std::chrono::duration<double>(Clock::now() - started).count();
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    if (settings.observation) elapsed -= settings.observation->retentionNs * 1e-9;
#endif
    winner.outcome.pastDeadline = elapsed > settings.budgets.deadline * width;
    return winner;
}

// Walks one frontier per command depth and shares every explored row's verdict at its node.
std::vector<DecoderDraw> RunDecoderDraws(ProviderNodeAccess* nodes, const DecoderSettings& settings,
    const DecoderScorer& scorer,
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    const DecoderScorer& outcomeScorer,
#endif
    const std::vector<std::uint64_t>& seeds)
{
    std::vector<DecoderDraw> result(seeds.size());
    if (nodes == nullptr || seeds.empty()) return result;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    // A request with no reward root, such as one that opened no scoring label, gives a reward-view outcome model
    // nothing to read, so its draws stay unrated like draws whose outcome reading failed.
    const bool readOutcome = settings.readOutcome && DecoderNeedsModel(settings.kind) &&
        (settings.outcomeView != NodeView::Reward || nodes->Decision().reward_view != 0);
    SpeculativeWalk speculative(nodes);
#endif
    constexpr size_t none = std::numeric_limits<size_t>::max();
    // One node of the shared frontier: its commands, the policy input its draws score, its legal rows,
    // and the draws that still stand there.
    struct Node
    {
        PolicyCommandList commands;
        ForwardExample input;
        std::vector<LegalRow> rows;
        std::vector<size_t> skipped;
        std::vector<size_t> draws;
        size_t score = none;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
        // The node's final state for outcome reading, when it is a restart with no legal rows.
        size_t final = none;
#endif
    };
    // One host verdict for a row at a node, shared by every draw that tries the row.
    struct Verdict
    {
        NodeAccessStatus status = NODE_ACCESS_FAILED;
        std::string reason;
        size_t child = none;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
        // The final state an accepted end-of-plan row leaves for outcome reading.
        size_t final = none;
#endif
    };
    const auto started = Clock::now();
    ProviderWalk walk(nodes);
    std::vector<PlanWalk> plans;
    for (const auto seed : seeds) plans.emplace_back(settings, seed);
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    // Final states for the outcome head, their deterministic readings, and the final each draw ended at.
    struct PlanEndReading { double receipts; double progress; };
    std::vector<ForwardExample> finals;
    std::vector<PlanEndReading> finalReadings;
    std::vector<size_t> finalOf(plans.size(), none);
    // Keeps one final state as an outcome query with its plan-complete input and returns its index.
    const auto keepFinal = [&](ForwardExample example, bool planComplete, double progress)
    {
        example.outcome = true;
        example.rows = false;
        example.planComplete = planComplete;
        const double receipts = PlanReceipts(walk.State(NodeView::Actor));
        finalReadings.push_back({receipts, progress});
        finals.push_back(std::move(example));
        return finals.size() - 1U;
    };
#endif
    std::vector<Node> frontier(1U);
    frontier.front().skipped = SkippedRows(walk, settings.exclusions);
    frontier.front().rows = walk.State(NodeView::Actor).legal;
    if (NeedsForward(frontier.front().rows, settings))
        frontier.front().input = plans.front().Example(walk, NodeView::Actor);
    frontier.front().draws.resize(plans.size());
    std::iota(frontier.front().draws.begin(), frontier.front().draws.end(), 0U);
    bool atKnownNode = true;
    // Moves the live walk to a node the batch has reached, or confirms it already stands there.
    const auto moveTo = [&](const PolicyCommandList& commands, std::string* reason)
    {
        return (atKnownNode && walk.Commands().commands == commands.commands) ||
            nodes->Goto(commands.commands, reason);
    };
    ForwardWork work;
    while (!frontier.empty())
    {
        std::vector<ForwardExample> inputs;
        for (Node& node : frontier)
        {
            bool needsModel = false;
            node.draws.erase(std::remove_if(node.draws.begin(), node.draws.end(), [&](size_t draw)
            {
                return !plans[draw].Prepare(node.rows, &needsModel);
            }), node.draws.end());
            if (needsModel && !node.draws.empty())
            {
                node.score = inputs.size();
                inputs.push_back(std::move(node.input));
            }
        }
        ForwardResult forward;
        std::string forwardReason;
        const u32 forwards = static_cast<u32>(inputs.size());
        const ForwardStatus status = forwards ? work.Score(scorer, std::move(inputs), &forward, &forwardReason)
            : FORWARD_SCORED;
        std::vector<Node> next;
        for (const Node& node : frontier)
        {
            std::map<size_t, Verdict> tried;
            for (size_t draw : node.draws)
            {
                const bool readsScore = node.score != none;
                if (readsScore && (status != FORWARD_SCORED ||
                    !HasScores(forward, forwards, node.score, node.rows.size(), settings)))
                {
                    plans[draw].Fail(status == FORWARD_SCORED ? kMissingScoresReason : forwardReason,
                        status != FORWARD_NO_MODEL);
                    continue;
                }
                if (readsScore) plans[draw].ModelNode();
                size_t child = none;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
                size_t ended = none;
#endif
                try
                {
                    // Reuses a node's verdict; only the first draw trying a row moves the live walk.
                    const bool advances = plans[draw].Advance(node.rows,
                        readsScore ? forward.scores[node.score] : std::vector<double>{},
                        readsScore && settings.rows ? &forward.rowPredictions[node.score] : nullptr, nodes->Decision(), node.skipped,
                        [&](size_t row, std::string* reason)
                    {
                        auto trial = tried.emplace(row, Verdict{});
                        Verdict& verdict = trial.first->second;
                        if (trial.second)
                        {
                            if (moveTo(node.commands, &verdict.reason))
                            {
                                const bool end = node.rows[row].kind == kLegalEndOfPlan;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
                                // Read the current node before finalization invalidates the walk's arenas.
                                const double progress = end && readOutcome ? nodes->PlanEndProgress() : 0.0;
#endif
                                verdict.status = end ? walk.Finalize(&verdict.reason) : walk.Apply(row, &verdict.reason);
#ifdef VOX_SIMULATOR_GENERATED_HEADER
                                // An accepted end keeps the token state and the reading from that same node.
                                if (end && verdict.status == NODE_ACCESS_OK && readOutcome)
                                    verdict.final = keepFinal(plans[draw].Example(walk, settings.outcomeView), true,
                                        progress);
#endif
                                if (!end && verdict.status == NODE_ACCESS_OK)
                                {
                                    verdict.child = next.size();
                                    Node reached;
                                    reached.commands = walk.Commands();
                                    reached.skipped = SkippedRows(walk, settings.exclusions);
                                    reached.rows = walk.State(NodeView::Actor).legal;
                                    if (NeedsForward(reached.rows, settings))
                                        reached.input = plans[draw].Example(walk, NodeView::Actor, &node.rows[row]);
#ifdef VOX_SIMULATOR_GENERATED_HEADER
                                    // A restart leaves no legal row, so its state is the plan's last one.
                                    if (readOutcome && reached.rows.empty())
                                        reached.final = keepFinal(plans[draw].Example(walk, settings.outcomeView, &node.rows[row]),
                                            false, nodes->PlanEndProgress());
#endif
                                    next.push_back(std::move(reached));
                                }
                            }
                            atKnownNode = verdict.status != NODE_ACCESS_FAILED;
                        }
                        child = verdict.child;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
                        ended = verdict.status == NODE_ACCESS_OK ? verdict.final : none;
#endif
                        *reason = verdict.reason;
                        return verdict.status;
                    });
                    if (advances)
                    {
                        next[child].draws.push_back(draw);
                        result[draw].commands = next[child].commands;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
                        finalOf[draw] = next[child].final;
#endif
                    }
#ifdef VOX_SIMULATOR_GENERATED_HEADER
                    else finalOf[draw] = ended;
#endif
                }
                catch (const WalkFailure& failure)
                {
                    plans[draw].Fail(failure.what());
#ifdef VOX_SIMULATOR_GENERATED_HEADER
                    finalOf[draw] = none;
#endif
                }
            }
        }
        frontier.swap(next);
    }
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    // Every distinct final state goes out in one outcome query. A failed or short answer leaves the
    // draws without a reading and does not fail them.
    std::vector<std::vector<double> > readings;
    if (!finals.empty())
    {
        ForwardResult read;
        std::string reason;
        const size_t count = finals.size();
        if (work.Score(outcomeScorer, std::move(finals), &read, &reason) == FORWARD_SCORED && read.outcomes.size() == count)
            readings = std::move(read.outcomes);
    }
#endif
    const double elapsed = std::chrono::duration<double>(Clock::now() - started).count();
    for (size_t draw = 0; draw < plans.size(); ++draw)
    {
        DecoderOutcome& outcome = result[draw].outcome;
        outcome = plans[draw].Finish();
#ifdef VOX_SIMULATOR_GENERATED_HEADER
        const size_t final = finalOf[draw];
        if (!outcome.failed && final != none && final < readings.size() &&
            readings[final].size() == FORWARD_OUTCOME_CELLS)
        {
            outcome.hasOutcome = true;
            std::copy(readings[final].begin(), readings[final].end(), outcome.outcome.begin());
            outcome.receipts = finalReadings[final].receipts;
            outcome.planEndProgress = finalReadings[final].progress;
        }
#endif
        outcome.pastDeadline = elapsed > settings.budgets.deadline * seeds.size();
        // Keep the batch's physical work on whichever draw the collector selects.
        work.ApplyTo(&outcome);
    }
    return result;
}

// Adapt the synchronous host to the same legal-order frontier contract as the queue.
DecoderScorer SynchronousScorer(NodeScorer score)
{
    if (!score) return {};
    return [score](std::vector<ForwardExample> examples, ForwardResult* result, std::string* reason)
    {
        for (const auto& example : examples)
        {
            result->scores.emplace_back();
            if (example.rows) result->rowPredictions.emplace_back();
            auto* rows = example.rows ? &result->rowPredictions.back() : nullptr;
            if (!score(example, &result->scores.back(), rows, reason)) return false;
            if (result->scores.back().size() != example.state.legal.size() ||
                (rows && rows->size() != example.state.legal.size()))
            {
                *reason = "a score per legal row is missing";
                return false;
            }
        }
        return true;
    };
}

// Keep candidate zero identical to an ordinary sampled response.
std::vector<std::uint64_t> CandidateSeeds(std::uint64_t seed, size_t count)
{
    std::vector<std::uint64_t> seeds(count, seed);
    for (size_t index = 1; index < count; ++index) seeds[index] = MixDecoderSeed(seed, index);
    return seeds;
}

