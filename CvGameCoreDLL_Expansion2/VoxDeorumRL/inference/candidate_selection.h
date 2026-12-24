// Installed from simulator/include/execution/policy/candidate_selection.h. Edit that source, then reinstall.

#pragma once

#ifdef VOX_SIMULATOR_GENERATED_HEADER
#include "replica/local_tokens.h"
#else
#include "local_tokens.h"
#endif

#include <string>
#include <vector>

class SimulatorContext;

// Compare states with aligned actors, shared distance scales and a common fitness scale.
namespace candidateSelection {

enum class Mode { Quality, QualityDiversity };
enum class Score { Native, Policy, Turn };

// Compact actor observations in fixed order, owned across walk rewinds.
struct Descriptor
{
    struct Unit
    {
        u16 hp, initialHp, moves, maxMoves;
        i32 tile;
        i16 q, r;
        bool placed, killed;
        double scale = 1.0;
    };
    struct City
    {
        u16 hp, initialHp;
        i8 side;
        double scale = 1.0;
    };
    std::vector<Unit> units;
    std::vector<City> cities;
};

// Describe a live or completed walk relative to its actor root.
Descriptor Describe(const localTokens::TokenState& root, const localTokens::TokenState& state);

// Sum tactical differences, up to three points per unit or city. Tile IDs must also agree across states.
double Distance(const Descriptor& left, const Descriptor& right, const SimulatorContext* map = nullptr);

// Freeze the local median distance from the preferred plan, including zero-distance siblings.
double NoveltyHalfLife(std::vector<double> distances);

// Convert scores to nonnegative losses in local half-lives before pooling across requests.
std::vector<double> QualityLosses(std::vector<double> scores, Score source);

// Recenter frozen losses at the best remaining candidate before a draw without replacement.
std::vector<double> QualityWeights(std::vector<double> losses);

// Borrow an already aligned descriptor for the duration of selection.
struct ScoredState
{
    double fitness;
    const Descriptor& descriptor;
};

// Keep index zero first, then greedily select up to limit total indices. No endpoint merging here.
std::vector<size_t> SelectDiverse(const std::vector<ScoredState>& pool, size_t limit, Score source,
    const SimulatorContext* map = nullptr);

#ifdef VOX_SIMULATOR_GENERATED_HEADER
// The generator retains the corresponding executable plan, score provenance and replay data.
struct Candidate
{
    // Capture the checked endpoint and its smaller diversity descriptor before rewinding.
    Candidate(double fitness, const localTokens::TokenState& root, const localTokens::TokenState& state,
        bool endsPlan, const ExpansionResult& expansion);

    double fitness;
    std::string endpoint;
    Descriptor descriptor;
};

// Prefer index zero only when the ordinary winner has a checked endpoint. Otherwise rank all by score.
std::vector<size_t> Rank(const std::vector<Candidate>& plans, Mode mode, Score source, bool preferFirst = true);

#endif
} // namespace candidateSelection
