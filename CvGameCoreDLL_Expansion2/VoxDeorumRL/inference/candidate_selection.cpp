// Installed from simulator/src/execution/policy/candidate_selection.cpp. Edit that source, then reinstall.

#include "CvGameCoreDLLPCH.h"
#ifdef VOX_SIMULATOR_GENERATED_HEADER
#include "execution/policy/candidate_selection.h"
#include "execution/policy/walk_state.h"
#include "simulator.h"

#include <string_view>
#include <unordered_set>
#else
#include "candidate_selection.h"
#endif

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <stdexcept>
#include <utility>

namespace candidateSelection {

// Keep the scales from the root even when the unit heals or a city changes hands.
Descriptor Describe(const localTokens::TokenState& root, const localTokens::TokenState& state)
{
    if (root.units.size() != state.units.size() || root.cities.size() != state.cities.size())
        throw std::invalid_argument("candidate roster differs from its walk root");

    Descriptor result;
    result.units.reserve(state.units.size());
    result.cities.reserve(state.cities.size());
    for (size_t i = 0; i < state.units.size(); ++i)
    {
        const auto& initial = root.units[i];
        const auto& unit = state.units[i];
        // The walk's tile numbering and geometry are fixed, including for a projected child.
        const auto& tile = root.tiles.at(unit.tile);
        const u16 maxMoves = (initial.flags & localTokens::UNIT_BUDGETS_KNOWN) ? initial.max_moves : 0;
        result.units.push_back({unit.hp, initial.hp, unit.moves, maxMoves, unit.tile, tile.q, tile.r,
            (tile.flags & localTokens::TILE_PLACED) != 0, (unit.flags & localTokens::UNIT_KILLED) != 0});
    }
    for (size_t i = 0; i < state.cities.size(); ++i)
        result.cities.push_back({state.cities[i].hp, root.cities[i].hp, state.cities[i].side});
    return result;
}

// Skip unknown scales and cap the contribution even when healing exceeds initial HP.
static double Fraction(int a, int b, int scale)
{
    return scale > 0 ? std::min(1.0, static_cast<double>(std::abs(a - b)) / scale) : 0.0;
}

// Turn-scale comparisons use each actor once. Zero means this path has no scale for that actor.
static double SharedScale(double a, double b)
{
    return a && b ? (a + b) * 0.5 : a + b;
}

// A kill or capture replaces the entity's ordinary contributions rather than adding to them.
double Distance(const Descriptor& left, const Descriptor& right, const SimulatorContext* map)
{
    if (left.units.size() != right.units.size() || left.cities.size() != right.cities.size())
        throw std::invalid_argument("candidate rosters differ");

    double distance = 0.0;
    for (size_t i = 0; i < left.units.size(); ++i)
    {
        const auto& a = left.units[i];
        const auto& b = right.units[i];
        const double scale = SharedScale(a.scale, b.scale);
        if (!scale) continue;
        if (a.killed || b.killed)
        {
            if (a.killed != b.killed) distance += scale * 3.0;
            continue;
        }
        distance += scale * Fraction(a.hp, b.hp, a.initialHp);
        distance += scale * Fraction(a.moves, b.moves, a.maxMoves);
        // Unplaced tiles have no usable geometry, but distinct token IDs still mean different plots.
        if (a.tile != b.tile)
        {
#ifdef VOX_SIMULATOR_GENERATED_HEADER
            // A world plot ID also handles two crops straddling the map seam.
            if (map)
            {
                const auto* plot = map->FindPlot(a.tile);
                distance += scale * (plot && plot->isAdjacent(map->FindPlot(b.tile)) ? 0.5 : 1.0);
            }
            else
#endif
            distance += scale * (a.placed && b.placed ?
                std::min(1.0, hexDistance(a.q - b.q, a.r - b.r) * 0.5) : 1.0);
        }
    }
    for (size_t i = 0; i < left.cities.size(); ++i)
    {
        const auto& a = left.cities[i];
        const auto& b = right.cities[i];
        distance += SharedScale(a.scale, b.scale) * 3.0 * (a.side != b.side ? 1.0 : Fraction(a.hp, b.hp, a.initialHp));
    }
    return distance;
}

// Include ties and zero distances in the median, then apply the floor in the input's units.
static double HalfLife(std::vector<double>& values, double floor = 0.001)
{
    std::sort(values.begin(), values.end());
    const size_t middle = values.size() / 2;
    const double median = values.size() % 2 ? values[middle] : (values[middle - 1] + values[middle]) / 2.0;
    return std::max(floor, median);
}

// A singleton has no local spread and supplies no weight to the turn.
double NoveltyHalfLife(std::vector<double> distances)
{
    return distances.empty() ? 0.0 : HalfLife(distances);
}

// Share native sampling's adaptive half-life. The lower bound is in the generator's score units.
std::vector<double> QualityLosses(std::vector<double> scores, Score source)
{
    if (scores.empty()) return {};
    const double best = *std::max_element(scores.begin(), scores.end());
    std::vector<double> gaps;
    for (double score : scores) gaps.push_back(best - score);
    const double halfLife = source == Score::Native ? HalfLife(gaps, 20.0) : HalfLife(gaps);
    for (double& score : scores) score = (best - score) / halfLife;
    return scores;
}

// A common shift preserves the odds and keeps one weight at 1 even after all leaders are gone.
std::vector<double> QualityWeights(std::vector<double> losses)
{
    if (losses.empty()) return {};
    const double best = *std::min_element(losses.begin(), losses.end());
    for (double& loss : losses) loss = std::exp2(best - loss);
    return losses;
}

// Update each remaining state's nearest neighbor only against the latest pick.
std::vector<size_t> SelectDiverse(const std::vector<ScoredState>& pool, size_t limit, Score source,
    const SimulatorContext* map)
{
    limit = std::min(limit, pool.size());
    if (!limit) return {};
    std::vector<size_t> selected{0};
    std::vector<size_t> remaining(pool.size() - 1);
    std::iota(remaining.begin(), remaining.end(), size_t{1});
    std::vector<double> scores;
    for (const auto& state : pool) scores.push_back(state.fitness);
    const auto losses = QualityLosses(std::move(scores), source);

    std::vector<double> nearest(pool.size(), std::numeric_limits<double>::infinity());
    std::vector<double> distances;
    while (selected.size() < limit)
    {
        const auto& latest = pool[selected.back()].descriptor;
        distances.clear();
        for (size_t i : remaining)
        {
            nearest[i] = std::min(nearest[i], Distance(pool[i].descriptor, latest, map));
            distances.push_back(nearest[i]);
        }
        const double halfLife = HalfLife(distances);
        // At zero spread all priorities tie. Prefer higher fitness, then earlier input.
        auto winner = remaining.begin();
        double best = -std::numeric_limits<double>::infinity();
        for (auto it = remaining.begin(); it != remaining.end(); ++it)
        {
            const size_t i = *it;
            // Compare log2(quality * novelty) so a distant quality tail still has an ordering.
            const double novelty = -std::expm1(-std::log(2.0) * nearest[i] / halfLife);
            const double priority = novelty > 0 ? std::log2(novelty) - losses[i] :
                -std::numeric_limits<double>::infinity();
            if (priority > best || (priority == best && pool[i].fitness > pool[*winner].fitness))
            {
                winner = it;
                best = priority;
            }
        }
        selected.push_back(*winner);
        remaining.erase(winner);
    }
    return selected;
}

#ifdef VOX_SIMULATOR_GENERATED_HEADER
// Keep exact equality separate from the unit/city projection used for distance.
Candidate::Candidate(double score, const localTokens::TokenState& root, const localTokens::TokenState& state,
    bool endsPlan, const ExpansionResult& expansion)
    : fitness(score), endpoint(walkState::EndpointKey(state, endsPlan, expansion)), descriptor(Describe(root, state))
{
    if (!std::isfinite(score)) throw std::invalid_argument("candidate fitness must be finite");
}

// Preserve the preferred path on a collision, otherwise take the best score in generator order.
std::vector<size_t> Rank(const std::vector<Candidate>& plans, Mode mode, Score source, bool preferFirst)
{
    if (plans.empty()) return {};
    std::vector<size_t> order(plans.size());
    std::iota(order.begin(), order.end(), size_t{0});
    std::stable_sort(order.begin() + (preferFirst ? 1 : 0), order.end(), [&](size_t a, size_t b)
    {
        return plans[a].fitness > plans[b].fitness;
    });
    std::unordered_set<std::string_view> seen;
    size_t count = 0;
    for (size_t i : order)
        if (seen.insert(plans[i].endpoint).second) order[count++] = i;
    order.resize(count);
    if (mode == Mode::Quality) return order;

    // Discarded paths must not affect either half-life.
    std::vector<ScoredState> pool;
    for (size_t i : order) pool.push_back({plans[i].fitness, plans[i].descriptor});
    auto selected = SelectDiverse(pool, pool.size(), source);
    for (size_t& i : selected) i = order[i];
    return selected;
}

#endif
} // namespace candidateSelection
