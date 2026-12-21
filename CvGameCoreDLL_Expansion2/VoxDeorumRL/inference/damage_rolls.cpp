// Installed from simulator/src/replica/tactical/damage_rolls.cpp. Edit that source, then reinstall.

#include "CvGameCoreDLLPCH.h"
#ifdef VOX_SIMULATOR_GENERATED_HEADER
#include "replica/damage_rolls.h"
#include "../commands/simulator_native_helpers.h"
#else
#include "damage_rolls.h"
#include "simulator_native_helpers.h"
#include "CvUnitCombat.h"
#endif

#include <algorithm>
#include <cstring>
#include <iterator>

#ifdef VOX_SIMULATOR_GENERATED_HEADER
// CvUnitCombat.cpp's default expected roll. Operational scopes restore it after each estimate;
// each simulator thread owns its roll so concurrent branches cannot change each other's damage.
thread_local __attribute__((require_constant_initialization)) int operationalExpectedRollPer200 = 100;
#endif

// Lists the first count rolls, zero past the given ones, capped at the override's call limit.
DamageProbe MakeDamageRolls(const std::vector<int>& rolls, size_t count)
{
    DamageProbe result{};
    result.nRolls = static_cast<int>(std::min(count, static_cast<size_t>(DamageProbe::MAX_CALLS)));
    for (int index = 0; index < result.nRolls; ++index)
        result.aiRoll[index] = static_cast<size_t>(index) < rolls.size() ? rolls[index] : 0;
    return result;
}

// Calls native DoDamageMath once per roll with the call's recorded arguments and starts a class
// wherever the whole hit points change.
const std::vector<int>& DamageClasses(DamageClassMemo& memo, const int* args, int size)
{
    std::vector<int> key(args, args + DamageProbe::NUM_ARGS);
    key.push_back(size);
    DamageClassMemo::const_iterator found = memo.find(key);
    if (found != memo.end()) return found->second;
    std::vector<int> starts(1, 0);
    if (args[DamageProbe::ARG_RANGE] > 0)
    {
        CvSeeder seed;
        DamageProbe single = MakeDamageRolls(std::vector<int>(1, 0), 1);
        DamageRollScope scope(&single);
        int previous = 0;
        for (int roll = 0; roll < size; ++roll)
        {
            single.aiRoll[0] = roll;
            single.nCalls = 0;
            const int hitPoints = CvUnitCombat::DoDamageMath(args[DamageProbe::ARG_ATTACKER],
                args[DamageProbe::ARG_DEFENDER], args[DamageProbe::ARG_DEFAULT], args[DamageProbe::ARG_RANGE],
                false, seed, args[DamageProbe::ARG_MODIFIER]) / 100;
            if (roll > 0 && hitPoints != previous) starts.push_back(roll);
            previous = hitPoints;
        }
    }
    starts.push_back(size);
    return memo[key] = starts;
}

// Takes the sorted union of both calls' class starts.
std::vector<int> MergeDamageClasses(const std::vector<int>& first, const std::vector<int>& second)
{
    std::vector<int> merged;
    std::set_union(first.begin(), first.end(), second.begin(), second.end(), std::back_inserter(merged));
    return merged;
}
