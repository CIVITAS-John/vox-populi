// Installed from simulator/include/execution/policy/forward.h. Edit that source, then reinstall.

#pragma once

#ifdef VOX_SIMULATOR_GENERATED_HEADER
#include "replica/local_tokens.h"
#else
#include "local_tokens.h"
#endif

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>


// The auxiliary outcome head's cells per state: three intervals times six grade components.
const std::uint32_t FORWARD_OUTCOME_CELLS = 18U;
// Extra row cells are discounted destination progress and plan receipts, in that order.
using RowPrediction = std::array<double, FORWARD_OUTCOME_CELLS + 2U>;
constexpr std::uint32_t FORWARD_ROW_STRIDE = 1U + FORWARD_OUTCOME_CELLS + 2U;

// One state to score: its decision row, its side rows, its node tables, and the accepted commands
// before it as token kind, actor and operand. An outcome query asks for the outcome head's cells
// instead of command scores. A rows query asks for both command scores and per-row predictions.
// planComplete is the model's plan-complete input for that state.
struct ForwardExample
{
    localTokens::DecisionRow decision;
    std::vector<localTokens::SideRow> sides;
    localTokens::TokenState state;
    std::vector<std::int64_t> prefixKind;
    std::vector<std::int64_t> prefixActor;
    std::vector<std::int64_t> prefixOperand;
    bool outcome = false;
    bool rows = false;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    bool planComplete = false;
    // True for a command request from a sequential plan walk.
    bool serialAdvance = false;
#endif
};

// One scored frontier: each example's log-probabilities over its legal rows in node order, each
// outcome query's cells (empty for a command state), and the batch each example ran in.
struct ForwardResult
{
    std::vector<std::vector<double> > scores;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    std::vector<std::vector<double> > outcomes;
#endif
    std::vector<std::vector<RowPrediction>> rowPredictions;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    std::vector<std::uint64_t> batches;
    // Optional profiling: frontier mutex acquisition and summed state queue delays.
    std::uint64_t mutexWaitNs = 0U;
    std::uint64_t queueWaitNs = 0U;
    bool profiled = false;
#endif
};

// Scores one frontier of states, as ForwardQueue::Score does.
typedef std::function<bool(std::vector<ForwardExample> examples, ForwardResult* result, std::string* reason)>
    DecoderScorer;
