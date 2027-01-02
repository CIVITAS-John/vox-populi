// Installed from simulator/src/execution/campaign/recovery.cpp. Edit that source, then reinstall.

#include "CvGameCoreDLLPCH.h"
#ifdef VOX_SIMULATOR_GENERATED_HEADER
#include "execution/campaign/recovery.h"
#else
#include "recovery.h"
#endif

#include <cstring>

namespace policyRecovery {

// Charge failed proposals only. A genuine restart has no limit under the live rules.
Decision Decide(const Attempt& a, const Budget& b)
{
    if (a.outcome == Outcome::NoActor) return {Next::Resolved};
    if (a.yielded || a.outcome == Outcome::MissingContext) return {Next::Yield};
    if (a.outcome == Outcome::Done) return {a.retryEmpty ? Next::RetryEmpty : Next::Complete};
    if (a.outcome == Outcome::Fatal || (b.inFallback && !b.abandon)) return {Next::Stop};
    const bool committed = a.outcome == Outcome::Refused &&
        (a.restart || (a.rowFailure && (b.directNative || a.progress)));
    const bool charge = !committed && a.outcome != Outcome::ProviderFailure;
    const bool exhausted = charge && b.failed + 1 >= b.limit;
    if (!b.inFallback && b.attemptsRemain && !exhausted && (charge || committed))
        return {charge ? Next::Repair : Next::Continue, charge};
    if (!b.inFallback && b.fallbackAvailable)
        return {Next::Fallback, charge, exhausted, exhausted ? "failed proposal limit" :
            a.failureReason ? a.failureReason : "provider unavailable"};
    return {b.abandon && (charge || committed) ? Next::Abandon : Next::Stop, charge, exhausted};
}

// Save only a refused supplied prefix. Native support rows have no command index.
void UpdateExclusions(RepairExclusions& exclusions, Next next, const Attempt& attempt,
    const PolicyCommandList& proposal, u32 refused)
{
    if (next != Next::Repair || attempt.progress || attempt.restart)
    {
        exclusions.clear();
        return;
    }
    if (refused >= proposal.commands.size() || proposal.grammarVersion != kPolicyCommandGrammarVersion) return;
    std::vector<PolicyCommand> path(proposal.commands.begin(), proposal.commands.begin() + refused + 1);
    if (std::find(exclusions.begin(), exclusions.end(), path) == exclusions.end())
        exclusions.push_back(std::move(path));
}

// Retry only with a nonempty proper subset of the authorized units.
bool CanRetryEmptyPlan(bool attemptsRemain, const std::vector<UnitRef>& participants,
    const std::vector<UnitRef>& unusable, bool yielded)
{
    if (!attemptsRemain || yielded || unusable.empty() || unusable.size() >= participants.size()) return false;
    for (auto it = unusable.begin(); it != unusable.end(); ++it)
        if (std::find(participants.begin(), participants.end(), *it) == participants.end() ||
            std::find(unusable.begin(), it, *it) != it) return false;
    return true;
}

// Compare only the visible root and its host map, ignoring changing feedback and request IDs.
bool SameRepairRoot(const std::vector<UnitRef>& before, const localTokens::RootEncoding& a,
    const std::vector<UnitRef>& after, const localTokens::RootEncoding& b)
{
    const auto& x = a.map;
    const auto& y = b.map;
    // Token tables use packed rows. References and danger sources can have padding.
    const auto same = [](const auto& lhs, const auto& rhs)
    {
        return lhs.size() == rhs.size() && (lhs.empty() ||
            std::memcmp(lhs.data(), rhs.data(), lhs.size() * sizeof(lhs.front())) == 0);
    };
    // Compare the actor's visible and remembered sources in token order.
    const auto source = [](const auto& l, const auto& r)
    {
        return l.kind == r.kind && l.token == r.token && l.remembered == r.remembered;
    };
    const auto& s = a.state;
    const auto& t = b.state;
    return before == after &&
        x.tilePlots == y.tilePlots && x.cropTileCount == y.cropTileCount && x.unplacedTiles == y.unplacedTiles &&
        x.anchorPlot == y.anchorPlot && x.units == y.units && x.cities == y.cities &&
        x.sidePlayers == y.sidePlayers && x.participants == y.participants &&
        std::equal(x.dangerSources.begin(), x.dangerSources.end(), y.dangerSources.begin(), y.dangerSources.end(), source) &&
        std::memcmp(&a.decision, &b.decision, sizeof(a.decision)) == 0 && same(a.sides, b.sides) &&
        same(s.tiles, t.tiles) && same(s.units, t.units) && same(s.cities, t.cities) && same(s.reach, t.reach) &&
        same(s.attackOptions, t.attackOptions) && same(s.exposure, t.exposure) &&
        same(s.optionVictims, t.optionVictims) && same(s.tradeSteps, t.tradeSteps) &&
        same(s.adjacencyModifiers, t.adjacencyModifiers) && same(s.legal, t.legal);
}

} // namespace policyRecovery
