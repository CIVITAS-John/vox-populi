// Installed from simulator/include/execution/campaign/recovery.h. Edit that source, then reinstall.

#pragma once

#ifdef VOX_SIMULATOR_GENERATED_HEADER
#include "replica/local_tokens.h"
#else
#include "local_tokens.h"
#endif
#include <algorithm>

namespace policyRecovery {

enum class Outcome { Done, NoActor, MissingContext, Invalid, Stale, Refused, ProviderFailure, Fatal };
enum class Next { Complete, Resolved, Yield, RetryEmpty, Continue, Repair, Fallback, Abandon, Stop };

// Effects observed by the host, independent of row count or mission queue changes.
struct Attempt
{
    Outcome outcome = Outcome::Done;
    bool progress = false;
    bool restart = false;
    bool rowFailure = false;
    bool yielded = false;
    bool retryEmpty = false;
    const char* failureReason = nullptr;

    // Fold one confirmed effect. Either swap participant can spend moves or change plot.
    void Confirm(eUnitAssignmentType kind, bool plotChanged, int spent, int partnerSpent,
        bool requiresRestart, bool partnerMoved = false)
    {
        const bool move = kind == A_MOVE || kind == A_MOVE_FORCED || kind == A_CAPTURE ||
            kind == A_MOVE_SWAP || kind == A_MOVE_SWAP_REVERSE || kind == A_MOVE_DOUBLE;
        progress |= !move || plotChanged || partnerMoved || spent > 0 || partnerSpent > 0;
        restart |= requiresRestart;
    }
};

// Defaults are VP64's per-engagement rules. The caller owns the counters and native allowance.
struct Budget
{
    u32 failed = 0;
    u32 limit = 4;
    bool attemptsRemain = true;
    bool directNative = false;
    bool fallbackAvailable = true;
    bool inFallback = false;
    bool abandon = false;
};

struct Decision
{
    Next next;
    bool charge = false;
    bool exhausted = false;
    const char* reason = nullptr;
};

// Choose one transition. A fallback hands control to native with its allowance untouched.
Decision Decide(const Attempt& attempt, const Budget& budget);

// Check an empty teacher result against the remaining authority and allowance.
bool CanRetryEmptyPlan(bool attemptsRemain, const std::vector<UnitRef>& participants,
    const std::vector<UnitRef>& unusable, bool yielded);

// Retain only unique paths through the refused command on unchanged repairs.
void UpdateExclusions(RepairExclusions& exclusions, Next next, const Attempt& attempt,
    const PolicyCommandList& proposal, u32 refused);

// Compare ordered participants, packed actor rows and their complete token maps.
bool SameRepairRoot(const std::vector<UnitRef>& before, const localTokens::RootEncoding& a,
    const std::vector<UnitRef>& after, const localTokens::RootEncoding& b);

// Retain authority in caller order, dropping unavailable units and completed support work.
template<class Actions, class Available>
void FilterParticipants(std::vector<UnitRef>& participants, const Actions& actions, Available available)
{
    participants.erase(std::remove_if(participants.begin(), participants.end(), [&](UnitRef unit)
    {
        return !available(unit) || std::any_of(actions.begin(), actions.end(), [&](const auto& action)
        {
            return action.actor == unit && (action.supportMove || action.unitProcessed);
        });
    }), participants.end());
}

} // namespace policyRecovery
