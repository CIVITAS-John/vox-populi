// Installed from simulator/src/replica/tactical/local_combat.cpp. Edit that source, then reinstall.

#include "CvGameCoreDLLPCH.h"
#ifdef VOX_SIMULATOR_GENERATED_HEADER
#include "replica/local_tokens.h"
#include "replica/local_values.h"
#include "replica/damage_rolls.h"
#include "local_actor.h"
#include "replica/observation.h"
#include "../commands/simulator_native_helpers.h"
#else
#include "local_tokens.h"
#include "simulator_native_helpers.h"
#include "CvUnitCombat.h"
#include "local_values.h"
#include "local_actor.h"
#endif

#include <algorithm>
#include <climits>
#include <cstring>
#include <map>

// The combat half of the local token adapter: attack options with their native kill and death
// probabilities, and per-source exposure. Every damage value comes from extracted native code:
// ScoreAttackDamage for attacks (with the search's own damage adjustments) and
// CvDangerPlotContents::GetDanger for exposure. The adapter audit records the call parity, the
// roll hook, and the remaining approximations.

namespace localTokens {

namespace {

// Returns the gold a kill pays the attacker's owner. Native pays the victory yield at the attacker's origin city, or
// its capital without one, and only while the owner holds that city, so an owner without a city receives nothing.
double KillGold(const CvUnit& attacker, const CvUnit& defender)
{
    const CvCity* city = attacker.getOriginCity();
    if (city == 0) city = GET_PLAYER(attacker.getOwner()).getCapitalCity();
    if (city == 0 || city->getOwner() != attacker.getOwner() || !defender.IsCombatUnit()) return 0.0;
    return KillYield(attacker, defender, YIELD_GOLD);
}

// Returns the kill gold of the enemies one adjacent damage effect finishes, as native DoAdjacentPlotDamage pays it:
// each visible enemy unit next to the target, outside a fortification, whose damage on the position plus value
// reaches its hit points. Unless the attacker stands on the target, it reaches only plots it could strike from origin.
double CollateralGold(const CvTacticalPosition& position, const CvUnit& attacker,
    const CvPlot& origin, const CvPlot& target, int value, bool onTarget)
{
    if (value < 1) return 0.0;
    double gold = 0.0;
    for (int direction = 0; direction < NUM_DIRECTION_TYPES; ++direction)
    {
        const CvPlot* plot = plotDirection(target.getX(), target.getY(), static_cast<DirectionTypes>(direction));
        if (plot == 0 || (!onTarget && !attacker.canEverRangeStrikeAt(plot->getX(), plot->getY(), &origin, false))) continue;
        for (int index = 0; index < plot->getNumUnits(); ++index)
        {
            const CvUnit* victim = plot->getUnitByIndex(index);
            if (victim == 0 || !victim->isEnemy(attacker.getTeam()) || victim->isTrade() ||
                plot->isFortification(victim->getTeam()) || !VisibleUnit(*victim, attacker.getTeam())) continue;
            const int hp = victim->GetCurrHitPoints() - position.GetUnitDamage(victim->GetID());
            if (hp > 0 && value >= hp)
                gold += KillGold(attacker, *victim);
        }
    }
    return gold;
}

// Returns the chance a melee kill advances onto the target, as native combat requires before area-on-kill damage:
// the origin must be outside a fortification, no other defender may remain, and the victim must not be captured.
double AdvanceAfterKillChance(const CvTacticalPosition& position, const CvUnit& attacker, const CvPlot& origin,
    const CvPlot& target, const CvUnit& defender)
{
    if (origin.isFortification(attacker.getTeam())) return 0.0;
    for (int index = 0; index < target.getNumUnits(); ++index)
    {
        const CvUnit* unit = target.getUnitByIndex(index);
        if (unit != 0 && unit != &defender && unit->isEnemy(attacker.getTeam()) && unit->IsCanDefend() &&
            unit->GetCurrHitPoints() > position.GetUnitDamage(unit->GetID())) return 0.0;
    }
    // Native's chance reader has a non-const interface but changes neither unit.
    const int capture = const_cast<CvUnit&>(attacker).GetCaptureChance(const_cast<CvUnit*>(&defender));
    return 1.0 - std::max(0, std::min(100, capture)) / 100.0;
}

// One hypothetical attack: the position it is evaluated on, the attacker standing on its origin
// with its arrival moves, the target plot, and the attack's neighborhood record on that position.
struct AttackSetup
{
    // Creates a setup for an attacker in the given state, with no position or plots yet.
    explicit AttackSetup(const SUnitStats& attacker) : position(0), unit(0), stats(attacker), origin(0), target(0), ranged(false) {}
    const CvTacticalPosition* position;
    const CvUnit* unit;
    SUnitStats stats;
    const CvTacticalPlot* origin;
    const CvTacticalPlot* target;
    bool ranged;
    // Built once by BuildNeighborhood and passed to every native evaluation of the attack, so the
    // probability reruns share one record.
    SCombatNeighborhood neighborhood;
    // Answers whether the attack takes damage back: a melee attack's retaliation, or an air strike's
    // air strike defense.
    bool TakesDamage() const { return !ranged || unit->getDomainType() == DOMAIN_AIR; }
    // Returns the record the damage helpers read: none for an air strike, which keeps the plain
    // estimate, as in ScoreAttackDamage.
    const SCombatNeighborhood* Neighborhood() const
    {
        return MOD_VOX_TACTICAL_AIR_SEARCH && unit->getDomainType() == DOMAIN_AIR ? 0 : &neighborhood;
    }
    // Builds the record ScoreAttackDamage builds for this attack once position, unit and plots are
    // set: the defender is the target's enemy unit, or none for a city. Native builds records only for a
    // held position, so the adapter holds its own position for the build unless a hold is already active.
    void BuildNeighborhood()
    {
        if (Neighborhood() == 0) return;
        const CvUnit* defender = target->isEnemyCity() || !target->isEnemyCombatUnit() ? 0 : target->getEnemyUnit();
        ScopedPlacementHold hold(*position);
        TacticalAIHelpers::BuildCombatNeighborhood(*position, unit, origin->getPlot(), defender, target->getPlot(),
            neighborhood);
    }
};

// The values one native evaluation of an attack gives.
struct AttackOutcome
{
    int dealt;
    int taken;
    bool kill;
    bool death;
    // True when the scorer refuses the attack before classifying a kill, as the run configuration's validator reads it.
    bool rejected;
    // True for an air strike an interceptor may stop; dealt is then its expected damage, and native
    // never classifies it as a kill.
    bool uncertain;
    // For an uncertain strike, the chance in 1/10000 that it kills the target.
    int uncertainKillChance;
};

// Runs native ScoreAttackDamage for one attack, as ScorePlotForMeleeAttack and
// ScorePlotForRangedAttack call it, with a private attack cache and a stack assignment so no arena
// slot or shared attack cache entry is used. Reads the target's damage, the attacker's damage, the
// native kill classification, and whether the scorer refused the attack.
AttackOutcome ScoreAttack(const AttackSetup& setup)
{
    STacticalAssignment result(setup.origin->getPlotIndex(), setup.target->getPlotIndex(), setup.stats.iUnitID,
        setup.stats.iMovesLeft, setup.stats.eMoveStrategy, setup.ranged ? A_RANGEATTACK : A_MELEEATTACK, 0);
    CAttackCache cache;
    ScoreAttackDamage(setup.target, setup.unit, setup.origin, *setup.position, cache, &result, setup.stats.iSelfDamage,
        &setup.neighborhood);
    AttackOutcome outcome;
    const bool city = setup.target->isEnemyCity();
    const CvUnit* enemy = setup.target->getEnemyUnit();
    outcome.dealt = city ? result.iCityDamage : (enemy != 0 ? result.unitDamage.GetValue(enemy->GetID()) : 0);
    outcome.taken = setup.TakesDamage() ? result.iSelfDamage : 0;
    const eUnitAssignmentType type = result.eAssignmentType;
    outcome.kill = city ? type == A_MELEEKILL : (type == A_MELEEKILL || type == A_MELEEKILL_NO_ADVANCE || type == A_RANGEKILL);
    outcome.death = setup.TakesDamage() && setup.stats.iSelfDamage + result.iSelfDamage >= setup.unit->GetCurrHitPoints();
    // The validator's rule: a refusal on an unclassified attack rejects it; a classified kill stays legal.
    outcome.rejected = !result.IsAcceptable() && (type == A_MELEEATTACK || type == A_RANGEATTACK);
    outcome.uncertain = result.bUncertain;
    outcome.uncertainKillChance = result.iUncertainKillChance;
    return outcome;
}

// Runs the native damage helper ScoreAttackDamage starts with, under the same conditions and with
// its exact arguments, so a roll override installed by the caller sees the helper's DoDamageMath
// calls and nothing after them.
void RunDamageHelper(const AttackSetup& setup)
{
    const CvPlot* unitPlot = setup.origin->getPlot();
    const CvPlot* testPlot = setup.target->getPlot();
    int received = 0;
    if (setup.target->isEnemyCity())
    {
        const CvCity* city = testPlot->getPlotCity();
        if (city == 0) return;
        const CvUnit* garrison = setup.target->getEnemyUnit();
        int garrisonDamage = 0;
        TacticalAIHelpers::GetSimulatedDamageFromAttackOnCity(city, setup.unit, unitPlot, received, garrisonDamage, true,
            setup.stats.iSelfDamage, setup.position->GetCityDamage(city->GetID()),
            garrison != 0 ? setup.position->GetUnitDamage(garrison->GetID()) : 0, true, true, garrison,
            setup.Neighborhood());
        return;
    }
    const CvUnit* enemy = setup.target->getEnemyUnit();
    if (!setup.target->isEnemyCombatUnit() || enemy == 0) return;
    TacticalAIHelpers::GetSimulatedDamageFromAttackOnUnit(enemy, setup.unit, testPlot, unitPlot, received, true,
        setup.stats.iSelfDamage, setup.position->GetUnitDamage(enemy->GetID()), true, setup.Neighborhood());
}

// Returns the index of the first of a melee attack's two damage calls on a unit, or -1 when the
// probe did not record both. Native getMeleeCombatDamage makes the call for the attacker's damage,
// then the one for the defender's, and skips the first for an embarked defender or forced damage on
// the attacker and the second for forced damage on the defender. Without those, the pair is the
// helper's last two calls, after any ranged support fire, once the probe reaches them.
int MeleePair(const AttackSetup& setup, const DamageProbe& probe)
{
    const CvUnit* defender = setup.target->getEnemyUnit();
    if (setup.ranged || setup.target->isEnemyCity() || defender == 0 || defender->isEmbarked() ||
        setup.unit->getForcedDamageValue() != 0 || defender->getForcedDamageValue() != 0) return -1;
    const int calls = std::min(probe.nCalls, static_cast<int>(DamageProbe::MAX_CALLS));
    return calls >= 2 ? calls - 2 : -1;
}

// Answers whether a melee pair's two recorded calls draw one roll. Native seeds the attacker's damage
// roll with its plot, its ID and the two strengths, and the defender's with the strengths in the
// opposite order, so the seeds match when the strengths are equal, and the rolls then match when both
// calls roll over the same positive range.
bool SharesRoll(const DamageProbe& probe, int first)
{
    const int* taken = probe.aaiArgs[first];
    const int* dealt = probe.aaiArgs[first + 1];
    return taken[DamageProbe::ARG_ATTACKER] == taken[DamageProbe::ARG_DEFENDER] &&
        taken[DamageProbe::ARG_RANGE] > 0 && taken[DamageProbe::ARG_RANGE] == dealt[DamageProbe::ARG_RANGE];
}

// Counts the roll vectors of one attack under which a native outcome holds, over the uniform rolls
// of the damage helper's DoDamageMath calls, without consuming random draws.
//
// Each roll vector is evaluated by the full native pipeline: the helper runs first to find how
// many of its calls this vector reaches (a ranged support fire that kills skips the melee calls),
// then ScoreAttackDamage runs with exactly those calls overridden, so the score-only calls after
// the helper (the city counterattack estimate and the danger reads) keep their expected rolls and
// the shared danger cache only ever stores native values.
//
// Every caller of DoDamageMath reads its result divided by 100, so rolls that give one call the
// same whole hit points give the whole pipeline the same result. The counter splits each call's
// roll range into such classes by calling native DoDamageMath directly with the call's recorded
// arguments, and evaluates the pipeline at one roll per class.
//
// The classes of a call depend only on its arguments, so they come from a memo the token adapter
// keeps for the whole decision.
//
// Independent rolls rely on monotone outcomes: a kill grows with the attacker's own rolls and
// shrinks with the defender's retaliation roll, and death the other way, under native resolution
// including the simultaneous-lethal rule. The count over later rolls is then monotone along each
// earlier roll, so equal counts at both ends of a class interval fix every count inside it, and
// the last roll reduces to a binary search over its classes. A melee attack costs a few probes
// and a handful of evaluations when the outcome does not depend on both rolls, and tens when the
// simultaneous-lethal region spans several hit point levels.
//
// A melee pair that draws one roll (MeleePair, SharesRoll) raises both sides' damage together, so its
// outcome is not monotone in the roll. The counter merges the class starts of both calls and
// evaluates every merged class with one roll for both, weighted once. Ranged support fire before
// the pair changes the strengths the pair compares, so when any support class leaves the pair
// sharing, every support class is counted on its own instead of by bisection.
class OutcomeCounter
{
public:
    // Records the helper's calls and their roll ranges with every roll at zero, the vector under
    // which a support fire least often kills, so every reachable call is seen. Damage classes go to
    // and come from the given memo.
    OutcomeCounter(const AttackSetup& setup, DamageClassMemo& classes) : setup_(setup), classes_(classes)
    {
        const DamageProbe& probe = Probe(std::vector<int>(DamageProbe::MAX_CALLS, 0));
        const int calls = std::min(probe.nCalls, static_cast<int>(DamageProbe::MAX_CALLS));
        for (int index = 0; index < calls; ++index)
            sizes_.push_back(std::max(1, probe.aaiArgs[index][DamageProbe::ARG_RANGE]));
    }

    // Returns the share of roll vectors under which the target is killed (death false) or the
    // attacker dies (death true).
    double Probability(bool death)
    {
        return CountFrom(0, std::vector<int>(sizes_.size(), 0), death) / Weight(0);
    }

private:
    // Returns the number of roll vectors of the calls from one index on.
    double Weight(size_t dimension) const
    {
        double total = 1.0;
        for (size_t index = dimension; index < sizes_.size(); ++index) total *= sizes_[index];
        return total;
    }

    // Runs the damage helper once with the given rolls and remembers the override record, which
    // holds the number of calls the vector reaches and each call's arguments.
    const DamageProbe& Probe(const std::vector<int>& rolls)
    {
        std::map<std::vector<int>, DamageProbe>::const_iterator found = probes_.find(rolls);
        if (found != probes_.end()) return found->second;
        DamageProbe probe = MakeDamageRolls(rolls, rolls.size());
        {
            DamageRollScope scope(&probe);
            RunDamageHelper(setup_);
        }
        return probes_[rolls] = probe;
    }

    // Returns the first roll of each class of one call, plus the end of its range: rolls in one
    // class give the call the same whole hit points under native DoDamageMath.
    const std::vector<int>& Classes(const int* args, int size) { return DamageClasses(classes_, args, size); }

    // Evaluates one roll vector once and remembers it.
    const AttackOutcome& Evaluate(const std::vector<int>& rolls)
    {
        std::map<std::vector<int>, AttackOutcome>::const_iterator found = outcomes_.find(rolls);
        if (found != outcomes_.end()) return found->second;
        const int reached = std::min(Probe(rolls).nCalls, static_cast<int>(rolls.size()));
        DamageProbe scored = MakeDamageRolls(rolls, static_cast<size_t>(std::max(0, reached)));
        AttackOutcome outcome;
        {
            DamageRollScope scope(&scored);
            outcome = ScoreAttack(setup_);
        }
        return outcomes_[rolls] = outcome;
    }

    // Answers whether the outcome holds for one roll vector.
    bool Holds(const std::vector<int>& rolls, bool death)
    {
        const AttackOutcome& outcome = Evaluate(rolls);
        return death ? outcome.death : outcome.kill;
    }

    // Counts the vectors of the calls from one index on that agree with the rolls fixed before it.
    double CountFrom(size_t dimension, std::vector<int> rolls, bool death)
    {
        for (size_t later = dimension; later < rolls.size(); ++later) rolls[later] = 0;
        if (dimension == sizes_.size()) return Holds(rolls, death) ? 1.0 : 0.0;
        const DamageProbe& probe = Probe(rolls);
        // This prefix never reaches the call, so the later rolls change nothing.
        if (probe.nCalls <= static_cast<int>(dimension)) return (Holds(rolls, death) ? 1.0 : 0.0) * Weight(dimension);
        const int pair = MeleePair(setup_, probe);
        if (pair == static_cast<int>(dimension) && dimension + 1 < sizes_.size() && SharesRoll(probe, pair))
            return CountShared(dimension, probe, rolls, death);
        const std::vector<int>& starts = Classes(probe.aaiArgs[dimension], sizes_[dimension]);
        const int last = static_cast<int>(starts.size()) - 2;
        if (pair > static_cast<int>(dimension) && SharedLater(dimension, starts, rolls))
        {
            double count = 0.0;
            for (int index = 0; index <= last; ++index)
                count += Slice(dimension, starts, index, rolls, death) * (starts[index + 1] - starts[index]);
            return count;
        }
        const double atFirst = Slice(dimension, starts, 0, rolls, death);
        const double atLast = last == 0 ? atFirst : Slice(dimension, starts, last, rolls, death);
        return Fill(dimension, starts, 0, last, atFirst, atLast, rolls, death);
    }

    // Counts the vectors of a melee pair that draws one roll, from its first call on: each merged
    // class of the two calls is evaluated with that roll for both and weighted once, then scaled by
    // the second call's range so the total matches the pair's vector count.
    double CountShared(size_t first, const DamageProbe& probe, std::vector<int> rolls, bool death)
    {
        const std::vector<int> starts = MergeDamageClasses(Classes(probe.aaiArgs[first], sizes_[first]),
            Classes(probe.aaiArgs[first + 1], sizes_[first + 1]));
        double count = 0.0;
        for (size_t index = 0; index + 1 < starts.size(); ++index)
        {
            rolls[first] = rolls[first + 1] = starts[index];
            count += CountFrom(first + 2, rolls, death) * (starts[index + 1] - starts[index]);
        }
        return count * sizes_[first + 1];
    }

    // Answers whether any class of one call before a melee pair leaves the pair drawing one roll.
    bool SharedLater(size_t dimension, const std::vector<int>& starts, std::vector<int> rolls)
    {
        for (size_t index = 0; index + 1 < starts.size(); ++index)
        {
            rolls[dimension] = starts[index];
            const DamageProbe& probe = Probe(rolls);
            const int pair = MeleePair(setup_, probe);
            if (pair > static_cast<int>(dimension) && SharesRoll(probe, pair)) return true;
        }
        return false;
    }

    // Counts the later calls with this call's roll at the first roll of one class.
    double Slice(size_t dimension, const std::vector<int>& starts, int index, std::vector<int> rolls, bool death)
    {
        rolls[dimension] = starts[index];
        return CountFrom(dimension + 1, rolls, death);
    }

    // Sums class size times slice count over an inclusive class interval whose end counts are known.
    double Fill(size_t dimension, const std::vector<int>& starts, int low, int high, double atLow, double atHigh,
        const std::vector<int>& rolls, bool death)
    {
        const double lowSize = starts[low + 1] - starts[low];
        if (low == high) return atLow * lowSize;
        if (atLow == atHigh) return atLow * (starts[high + 1] - starts[low]);
        if (high == low + 1) return atLow * lowSize + atHigh * (starts[high + 1] - starts[high]);
        const int middle = low + (high - low) / 2;
        const double atMiddle = Slice(dimension, starts, middle, rolls, death);
        return Fill(dimension, starts, low, middle, atLow, atMiddle, rolls, death) +
            Fill(dimension, starts, middle, high, atMiddle, atHigh, rolls, death) -
            atMiddle * (starts[middle + 1] - starts[middle]);
    }

    AttackSetup setup_;
    std::vector<int> sizes_;
    std::map<std::vector<int>, DamageProbe> probes_;
    DamageClassMemo& classes_;
    std::map<std::vector<int>, AttackOutcome> outcomes_;
};


// Sets the chance that the best visible interceptor stops an air strike and the damage it then deals,
// as native AdjustAirAttackDamageForInterception weighs them: the interceptor's interceptions left at
// the decision state, the damage capped at the attacker's remaining hit points, and no chance when the
// interception would deal no damage, since execution then continues the strike. With the air search
// both come from the position, as the search scores the strike: the interceptor it expects after the
// plan's sweeps, strikes and spent interceptions, at the hit points the plan leaves it. Other attacks
// get 0.
void Interception(const AttackSetup& setup, f32* chance, int* damage)
{
    *chance = 0.0f;
    *damage = 0;
    if (setup.unit->getDomainType() != DOMAIN_AIR) return;
    const CvPlot* target = setup.target->getPlot();
    if (MOD_VOX_TACTICAL_AIR_SEARCH)
    {
        const CvUnit* expected = TacticalAIHelpers::GetBestInterceptorInPosition(target, setup.unit, *setup.position);
        if (expected == 0) return;
        int attackerDamage = 0;
        const int lands = TacticalAIHelpers::GetAirStrikeChanceInPosition(setup.unit, target, *setup.position, attackerDamage,
            setup.stats.iSelfDamage);
        if (lands >= 10000) return;
        const int left = std::max(0, setup.unit->GetCurrHitPoints() - setup.stats.iSelfDamage);
        *damage = std::min(expected->GetInterceptionDamage(setup.unit, false, target,
            setup.position->GetUnitDamage(expected->GetID()), setup.stats.iSelfDamage), left);
        *chance = static_cast<f32>((10000 - lands) / 10000.0);
        return;
    }
    const CvUnit* interceptor = target->GetBestInterceptor(setup.unit->getOwner(), setup.unit, false, true);
    if (interceptor == 0) return;
    const int remaining = std::max(0, setup.unit->GetCurrHitPoints() - setup.stats.iSelfDamage);
    const int dealt = std::min(interceptor->GetInterceptionDamage(setup.unit, false, target), remaining);
    if (dealt <= 0) return;
    const int stopped = std::max(0, std::min(100, interceptor->interceptionProbability())) *
        (100 - std::max(0, std::min(100, setup.unit->evasionProbability())));
    *chance = static_cast<f32>(stopped / 10000.0);
    *damage = dealt;
}

// Clamps a native damage value into an unsigned sixteen-bit column; native MAX_INT danger becomes 65535.
u16 ClampDamage(long long value)
{
    return static_cast<u16>(std::max(0LL, std::min(65535LL, value)));
}

// Returns how a danger source unit attacks.
u8 SourceMode(const CvUnit& source)
{
    if (source.getDomainType() == DOMAIN_AIR) return EXPOSURE_AIR;
    if (source.IsCanAttackRanged()) return EXPOSURE_RANGED;
    if (source.isRangedSupportFire()) return EXPOSURE_MELEE_SUPPORT_FIRE;
    return EXPOSURE_MELEE;
}

// Answers whether a unit reference appears in a native danger source list.
bool Lists(const DangerUnitVector& sources, const DangerUnitVector::value_type& unit)
{
    return std::find(sources.begin(), sources.end(), unit) != sources.end();
}

// Returns a copy of one plot's danger contents with no sources, fog count, improvement damage, or
// flat plot damage, for the caller to give one source at a time.
CvDangerPlotContents SingleSource(const CvDangerPlotContents& contents)
{
    CvDangerPlotContents single = contents;
    single.m_apUnits.clear();
    single.m_apCaptureUnits.clear();
    single.m_apCities.clear();
    single.m_iFogCount = 0;
    single.m_iImprovementDamage = 0;
    single.m_bFlatPlotDamage = false;
    return single;
}

// One owned entity whose exposure rows are encoded: a unit or a city, its token, and the damage the
// node already expects it to have taken.
struct ExposureEntity
{
    u8 kind;
    i16 token;
    const CvUnit* unit;
    const CvCity* city;
    int selfDamage;
};

// Appends one entity's exposure rows on one plot: one row per native danger source of the plot that
// native danger counts against this entity, evaluated alone through native GetDanger with the node's
// damage to the sources. A killed target, when given, counts as killed.
bool AppendExposure(const PolicyContext& context, const TokenMap& map, i8 player, const ExposureEntity& entity,
    i32 plot, const CvTacticalPlot* killedTarget, const SUnitIDValueContainer& nodeDamage,
    const std::set<i32>& capturedCities, std::vector<ExposureRow>* rows, std::string* reason)
{
    const CvDangerPlotContents* contents = ActorDanger(context, static_cast<PlayerTypes>(player), plot);
    if (contents == 0) return true;
    const i16 tile = map.TileOf(plot);
    if (tile < 0)
    {
        if (reason != 0) *reason = "local-tokens-exposure-outside-tiles";
        return false;
    }
    SUnitIDValueContainer extra = nodeDamage;
    // The kill adds the target's remaining hit points to the node damage, as the native next position
    // adds an attack's damage; adding never lowers another entry that shares the key (native keys a
    // city by its negated id, so city 0 and unit 0 share one entry).
    if (killedTarget != 0)
    {
        const CvUnit* enemy = killedTarget->getEnemyUnit();
        const int unitLeft = enemy != 0 ? enemy->GetCurrHitPoints() - extra.GetValue(enemy->GetID()) : 0;
        if (unitLeft > 0) extra.ChangeValue(enemy->GetID(), unitLeft);
        const CvCity* city = killedTarget->isEnemyCity() ? killedTarget->getPlot()->getPlotCity() : 0;
        const int cityLeft = city != 0 ? city->GetMaxHitPoints() - city->getDamage() - extra.GetValue(-city->GetID()) : 0;
        if (cityLeft > 0) extra.ChangeValue(-city->GetID(), cityLeft);
    }
    const bool civilian = entity.unit != 0 && entity.unit->IsCivilianUnit();
    // GetDanger keeps no state in the contents, so one copy serves every source in turn.
    CvDangerPlotContents single = SingleSource(*contents);

    // Unit sources: the attackers native danger reads, and for civilians the units that can capture.
    DangerUnitVector sources = contents->m_apUnits;
    if (civilian)
        for (const auto& capturer : contents->m_apCaptureUnits)
            if (!Lists(sources, capturer)) sources.push_back(capturer);
    for (const auto& attacker : sources)
    {
        const CvUnit* source = GET_PLAYER(attacker.first).getUnit(attacker.second);
        if (source == 0 || source->isDelayedDeath() || source->IsDead()) continue;
        const UnitRef ref = { static_cast<i8>(attacker.first), attacker.second };
        const i16 token = map.UnitOf(ref);
        if (token < 0)
        {
            if (reason != 0) *reason = "local-tokens-danger-source-without-token";
            return false;
        }
        // A source the node has killed has no rows. Native combat-unit danger skips it the same way;
        // native civilian danger does not read node damage, so a civilian's rows drop it here only.
        if (extra.GetValue(source->GetID()) >= source->GetCurrHitPoints()) continue;
        const bool capture = civilian && Lists(contents->m_apCaptureUnits, attacker);
        if (Lists(contents->m_apUnits, attacker)) single.m_apUnits.push_back(attacker);
        if (capture) single.m_apCaptureUnits.push_back(attacker);
        const int damage = entity.kind == ENTITY_UNIT
            ? single.GetDanger(entity.unit, extra, entity.selfDamage, AIR_ACTION_ATTACK)
            : single.GetDanger(entity.city, 0, extra, entity.selfDamage);
        single.m_apUnits.clear();
        single.m_apCaptureUnits.clear();
        ExposureRow row;
        std::memset(&row, 0, sizeof(row));
        row.entity_kind = entity.kind;
        row.entity = entity.token;
        row.tile = tile;
        row.source_kind = ENTITY_UNIT;
        row.source = token;
        row.damage = ClampDamage(damage);
        row.mode = SourceMode(*source);
        row.flags = capture ? EXPOSURE_CAPTURE : 0;
        rows->push_back(row);
    }

    // City sources: native unit danger reads them; city danger does not.
    if (entity.kind != ENTITY_UNIT) return true;
    for (const auto& attacker : contents->m_apCities)
    {
        const CvCity* source = GET_PLAYER(attacker.first).getCity(attacker.second);
        if (source == 0 || source->getTeam() == entity.unit->getTeam()) continue;
        const CityRef ref = { static_cast<i8>(attacker.first), attacker.second };
        const i16 token = map.CityOf(ref);
        if (token < 0)
        {
            if (reason != 0) *reason = "local-tokens-danger-source-without-token";
            return false;
        }
        // A captured city, or one the node has brought down, has no rows.
        if (capturedCities.count(source->plot()->GetPlotIndex()) != 0 ||
            extra.GetValue(-source->GetID()) >= source->GetMaxHitPoints() - source->getDamage()) continue;
        single.m_apCities.push_back(attacker);
        ExposureRow row;
        std::memset(&row, 0, sizeof(row));
        row.entity_kind = entity.kind;
        row.entity = entity.token;
        row.tile = tile;
        row.source_kind = ENTITY_CITY;
        row.source = token;
        row.damage = ClampDamage(single.GetDanger(entity.unit, extra, entity.selfDamage, AIR_ACTION_ATTACK));
        single.m_apCities.clear();
        row.mode = EXPOSURE_CITY_BOMBARD;
        row.flags = 0;
        rows->push_back(row);
    }
    return true;
}

} // namespace

// Answers whether one unit token's sorted reach range holds one tile.
bool LocalTokenAdapter::InReach(const std::vector<ReachRow>& reach, const ReachSpan& span, i16 tile)
{
    if (tile < 0) return false;
    size_t low = span.first;
    size_t high = span.last;
    while (low < high)
    {
        const size_t middle = low + (high - low) / 2;
        if (reach[middle].tile < tile) low = middle + 1;
        else high = middle;
    }
    return low < span.last && reach[low].tile == tile;
}

// Appends one row per available participant, reach origin, and enemy tile it could attack from
// there, following native candidate generation and the run configuration's validator: the arrival moves must
// leave the unit available (more than zero) with attacks left for them (NumAttacksForUnit); the
// target is an enemy tactical plot with a visible token; melee needs a combat unit and an adjacent
// target in the unit's reach, which from the current plot is the node's native reach and from
// another origin is approximated by native canMoveOrAttackInto; ranged needs the origin in the
// unit's native domain and uses the native ranged target list from the origin (range and line of
// sight). A row is dropped when the scorer refuses an unclassified attack, as the validator does. Values come from native ScoreAttackDamage
// on the node, or for another origin on a stack child of the node in which the participant has
// moved there through the native plot bookkeeping, so the flanking and blockade counts see it at
// the origin and not at its current plot. The child reveals nothing and uses no arena slot. Encode
// calls this with the policy-expansion gates off, as the walk's validator runs.
void LocalTokenAdapter::EncodeAttackOptions(const CvTacticalPosition& node, const std::vector<ReachSpan>& reachSpans,
    TokenState* state, i16 only) const
{
    for (size_t participant = 0; participant < map_.participants.size(); ++participant)
    {
        const i16 token = map_.participants[participant];
        if (only >= 0 && token != only) continue;
        const UnitFacts& facts = units_[token];
        if (!facts.rootStats) continue;
        const SUnitStats* stats = node.getAvailableUnitStats(facts.ref.id);
        const CvUnit* unit = ActorUnit(facts.ref);
        if (stats == 0 || unit == 0 || unit->GetCurrHitPoints() - stats->iSelfDamage <= 0) continue;
        if (MOD_VOX_TACTICAL_AIR_SEARCH && stats->eMoveStrategy == MS_AIR)
        {
            EncodeAirOptions(node, token, *stats, *unit, state);
            continue;
        }
        // A hypothetical move cannot leave a plot absent from the tactical position.
        if (node.getTactPlot(stats->iPlotIndex) == 0) continue;
        const bool ranged = unit->IsCanAttackRanged();
        if (!ranged && !IsCombatUnit(*stats)) continue;
        const ReachSpan& span = reachSpans[static_cast<size_t>(token)];
        for (size_t reach = span.first; reach < span.last; ++reach)
        {
            const ReachRow& origin = state->reach[reach];
            if (origin.moves_left == 0) continue;
            const i32 originPlotIndex = map_.tilePlots[origin.tile];
            const CvTacticalPlot* originTact = node.getTactPlot(originPlotIndex);
            if (originTact == 0 || originTact->isEnemy()) continue;
            if (NumAttacksForUnit(origin.moves_left, stats->iAttacksLeft, unit->IsFreeAttackMoves()) == 0) continue;
            const bool moved = originPlotIndex != stats->iPlotIndex;
            const CvPlot* originPlot = originTact->getPlot();

            // Candidate targets under the attack rules.
            std::vector<int> candidates;
            if (ranged)
            {
                if (!unit->isNativeDomain(originPlot)) continue;
                candidates = TacticalAIHelpers::GetPlotsUnderRangedAttackFrom(unit, originPlot, true, true);
            }
            else
            {
                for (int direction = 0; direction < NUM_DIRECTION_TYPES; ++direction)
                {
                    const CvPlot* neighbor = plotDirection(originPlot->getX(), originPlot->getY(), static_cast<DirectionTypes>(direction));
                    if (neighbor == 0) continue;
                    const bool enterable = moved ? unit->canMoveOrAttackInto(*neighbor)
                        : InReach(state->reach, span, map_.TileOf(neighbor->GetPlotIndex()));
                    if (enterable) candidates.push_back(neighbor->GetPlotIndex());
                }
            }
            std::vector<std::pair<i32, i16> > targets;
            for (size_t index = 0; index < candidates.size(); ++index)
            {
                const CvTacticalPlot* targetTact = node.getTactPlot(candidates[index]);
                const i16 tile = ActorTileOf(candidates[index]);
                if (targetTact == 0 || !targetTact->isEnemy() || tile < 0) continue;
                // The validator's target rule: an enemy the acting team saw at the root, which always
                // has a visible token.
                if (simulatorObservation::HasVisibleEnemy(*context_, candidates[index]))
                    targets.push_back(std::make_pair(static_cast<i32>(candidates[index]), tile));
            }
            if (targets.empty()) continue;

            // The evaluation position: the node, or a child with the participant moved to the origin.
            CvTacticalPosition movedPosition;
            const CvTacticalPosition* position = &node;
            if (moved)
            {
                movedPosition.initFromParent(node);
                const STacticalAssignment move(stats->iPlotIndex, originPlotIndex, stats->iUnitID, origin.moves_left,
                    stats->eMoveStrategy, A_MOVE, 0);
                movedPosition.getTactPlotMutable(stats->iPlotIndex)->friendlyUnitMovingOut(movedPosition, move);
                movedPosition.getTactPlotMutable(originPlotIndex)->friendlyUnitMovingIn(movedPosition, move);
                position = &movedPosition;
            }
            for (size_t index = 0; index < targets.size(); ++index)
            {
                AttackSetup setup(*stats);
                setup.position = position;
                setup.unit = unit;
                setup.stats.iPlotIndex = originPlotIndex;
                setup.stats.iMovesLeft = origin.moves_left;
                setup.origin = position->getTactPlot(originPlotIndex);
                setup.target = position->getTactPlot(targets[index].first);
                setup.ranged = ranged;
                setup.BuildNeighborhood();
                const AttackOutcome expected = ScoreAttack(setup);
                if (expected.rejected) continue;
                OutcomeCounter counter(setup, damageClasses_);
                AttackOptionRow row;
                std::memset(&row, 0, sizeof(row));
                row.unit = token;
                row.origin = origin.tile;
                row.target = targets[index].second;
                row.damage_dealt = ClampDamage(expected.dealt);
                row.damage_taken = ClampDamage(expected.taken);
                row.kill_prob = static_cast<f32>(counter.Probability(false));
                row.death_prob = setup.TakesDamage() ? static_cast<f32>(counter.Probability(true)) : 0.0f;
                f32 interceptChance = 0.0f;
                int interception = 0;
                Interception(setup, &interceptChance, &interception);
                row.intercept_prob = interceptChance;
                row.interception = ClampDamage(interception);
                row.gold = AttackGold(*position, *unit, *setup.origin->getPlot(), *setup.target->getPlot(),
                    setup.target->getEnemyUnit(), expected.dealt, row.kill_prob);
                row.flags = ranged ? ATTACK_RANGED : 0;
                state->attackOptions.push_back(row);
            }
        }
    }
    std::sort(state->attackOptions.begin(), state->attackOptions.end(), [](const AttackOptionRow& left, const AttackOptionRow& right)
    {
        if (left.unit != right.unit) return left.unit < right.unit;
        if (left.origin != right.origin) return left.origin < right.origin;
        if (left.target != right.target) return left.target < right.target;
        return left.flags < right.flags;
    });
}

// Prices one attack as the branch pays it, over the gold scale. Any hit on a city pays native's plunder at the
// expected damage (ApplyPostCityCombatEffects), and a melee unit that can capture adds the city's capture gold at the
// kill probability. A unit kill pays the A4 kill gold at the kill probability, and a melee kill that advances onto
// a barbarian camp or a goody hut its attacker can claim pays that plot's entry gold. Adjacent enemies pay their kill gold when a land or sea ranged
// attack's splash finishes them, or when a melee kill advances and its area damage does.
f32 LocalTokenAdapter::AttackGold(const CvTacticalPosition& position, const CvUnit& attacker, const CvPlot& origin,
    const CvPlot& target, const CvUnit* defender, int dealt, double kill) const
{
    if (goldScale_ <= 0.0) return 0.0f;
    const bool air = attacker.getDomainType() == DOMAIN_AIR;
    const bool ranged = attacker.IsCanAttackRanged();
    double gold = 0.0;
    if (ranged && !air)
        gold += CollateralGold(position, attacker, origin, target, std::min(dealt, attacker.getSplashDamage()), false);
    if (const CvCity* city = target.getPlotCity())
    {
        const int modifier = attacker.GetCityAttackPlunderModifier();
        int plunder = modifier > 0 ? dealt * modifier / 100 : 0;
        if (plunder > 0)
        {
            plunder = plunder * GC.getGame().getGameSpeedInfo().getInstantYieldPercent() / 100;
            plunder = std::min(plunder, (city->getStrengthValue() / 100) * 10);
            gold += std::max(0, plunder);
        }
        const i16 token = map_.CityOf(CityRef{ static_cast<i8>(city->getOwner()), city->GetID() });
        if (token >= 0 && !ranged && !air && !attacker.isNoCapture())
            gold += kill * cities_[static_cast<size_t>(token)].captureGold;
    }
    else if (defender != 0)
    {
        gold += kill * KillGold(attacker, *defender);
        if (!ranged && !air)
        {
            const double entry = ExpectedGoodyGold(attacker, target) + ExpectedCampGold(attacker, target);
            const double collateral = attacker.getAOEDamageOnKill() > 0
                ? CollateralGold(position, attacker, origin, target, attacker.getAOEDamageOnKill(), true) : 0.0;
            if (entry > 0.0 || collateral > 0.0)
                gold += kill * AdvanceAfterKillChance(position, attacker, origin, target, *defender) * (entry + collateral);
        }
    }
    return static_cast<f32>(gold / goldScale_);
}

// Appends an aircraft group leader's rows from its base, as native air search scores its options:
// a strike on each visible air target, with the interception the position expects, and one sweep per
// interceptor over the plot native picks, trading the damage of the sweep with that interceptor. An
// uncertain strike's kill chance is native's chance that the target is dead once the strike is
// weighed, since native never classifies it as a kill.
void LocalTokenAdapter::EncodeAirOptions(const CvTacticalPosition& node, i16 token, const SUnitStats& stats,
    const CvUnit& unit, TokenState* state) const
{
    if (!node.isAirGroupLeader(stats.iUnitID) || stats.iAttacksLeft <= 0 || stats.iMovesLeft <= 0) return;
    const i16 origin = map_.TileOf(stats.iPlotIndex);
    const CvTacticalPlot* base = node.getTactPlot(stats.iPlotIndex);
    if (origin < 0 || base == 0) return;
    if (unit.IsCanAttackRanged())
    {
        const std::vector<int> targets = TacticalAIHelpers::GetAirTargetPlots(&unit, base->getPlot(), node);
        for (size_t index = 0; index < targets.size(); ++index)
        {
            const CvTacticalPlot* target = node.getTactPlot(targets[index]);
            const i16 tile = ActorTileOf(targets[index]);
            if (target == 0 || !target->isEnemy() || tile < 0 || !simulatorObservation::HasVisibleEnemy(*context_, targets[index]))
                continue;
            // A missile needs a unit to hit, as the native strike scorer requires.
            if (unit.AI_getUnitAIType() == UNITAI_MISSILE_AIR && target->getEnemyUnit() == 0) continue;
            AttackSetup setup(stats);
            setup.position = &node;
            setup.unit = &unit;
            setup.origin = base;
            setup.target = target;
            setup.ranged = true;
            setup.BuildNeighborhood();
            const AttackOutcome expected = ScoreAttack(setup);
            if (expected.rejected) continue;
            OutcomeCounter counter(setup, damageClasses_);
            AttackOptionRow row;
            std::memset(&row, 0, sizeof(row));
            row.unit = token;
            row.origin = origin;
            row.target = tile;
            row.damage_dealt = ClampDamage(expected.dealt);
            row.damage_taken = ClampDamage(expected.taken);
            row.kill_prob = expected.uncertain ? static_cast<f32>(expected.uncertainKillChance / 10000.0)
                : static_cast<f32>(counter.Probability(false));
            row.death_prob = static_cast<f32>(counter.Probability(true));
            int interception = 0;
            Interception(setup, &row.intercept_prob, &interception);
            row.interception = ClampDamage(interception);
            row.gold = AttackGold(node, unit, *base->getPlot(), *target->getPlot(), target->getEnemyUnit(), expected.dealt,
                row.kill_prob);
            row.flags = ATTACK_RANGED | (expected.uncertain ? ATTACK_UNCERTAIN : 0);
            state->attackOptions.push_back(row);
        }
    }
    if (!unit.canAirSweep()) return;
    const std::vector<std::pair<int, const CvUnit*> > sweeps = TacticalAIHelpers::GetAirSweepPlots(&unit, base->getPlot(), node);
    for (size_t index = 0; index < sweeps.size(); ++index)
    {
        const i16 tile = ActorTileOf(sweeps[index].first);
        if (tile < 0 || !simulatorObservation::HasVisibleEnemy(*context_, sweeps[index].first)) continue;
        const CvUnit* interceptor = sweeps[index].second;
        const int interceptorDamage = node.GetUnitDamage(interceptor->GetID());
        int toInterceptor = 0;
        int toAttacker = 0;
        TacticalAIHelpers::GetSimulatedAirSweepDamage(&unit, interceptor, base->getPlot(), GC.getMap().plotByIndex(sweeps[index].first),
            stats.iSelfDamage, interceptorDamage, toInterceptor, toAttacker);
        AttackOptionRow row;
        std::memset(&row, 0, sizeof(row));
        row.unit = token;
        row.origin = origin;
        row.target = tile;
        row.damage_dealt = ClampDamage(toInterceptor);
        row.damage_taken = ClampDamage(toAttacker);
        row.kill_prob = toInterceptor > 0 && toInterceptor >= interceptor->GetCurrHitPoints() - interceptorDamage ? 1.0f : 0.0f;
        row.death_prob = toAttacker > 0 && stats.iSelfDamage + toAttacker >= unit.GetCurrHitPoints() ? 1.0f : 0.0f;
        // A sweep fights only the interceptor, so it pays kill gold even over a city.
        row.gold = goldScale_ > 0.0 ? static_cast<f32>(row.kill_prob * KillGold(unit, *interceptor) / goldScale_) : 0.0f;
        row.flags = ATTACK_SWEEP;
        state->attackOptions.push_back(row);
    }
}

// Appends one row for each aircraft option's target tile and the interceptor the position expects
// over it, the first aircraft in token order picking it: the interceptor's hit points after the
// plan's damage, its interceptions left this turn after the plan's, its interception chance at those
// hit points, and its interception range.
void LocalTokenAdapter::EncodeInterceptors(const CvTacticalPosition& node, TokenState* state) const
{
    if (!MOD_VOX_TACTICAL_AIR_SEARCH) return;
    std::map<std::pair<i16, i16>, InterceptorRow> rows;
    std::set<i16> covered;
    for (size_t index = 0; index < state->attackOptions.size(); ++index)
    {
        const AttackOptionRow& option = state->attackOptions[index];
        const CvUnit* attacker = ActorUnit(units_[option.unit].ref);
        if (attacker == 0 || attacker->getDomainType() != DOMAIN_AIR || !covered.insert(option.target).second) continue;
        const CvUnit* interceptor = TacticalAIHelpers::GetBestInterceptorInPosition(
            GC.getMap().plotByIndex(map_.tilePlots[option.target]), attacker, node);
        if (interceptor == 0) continue;
        const i16 token = map_.UnitOf(UnitRef{ static_cast<i8>(interceptor->getOwner()), interceptor->GetID() });
        if (token < 0) continue;
        const int hp = std::max(0, interceptor->GetCurrHitPoints() - node.GetUnitDamage(interceptor->GetID()));
        const int left = interceptor->GetNumInterceptions() - interceptor->getMadeInterceptionCount() -
            node.getInterceptionsUsed(interceptor->GetID());
        const int chance = std::max(0, std::min(100, interceptor->getInterceptChance() * hp / std::max(1, interceptor->GetMaxHitPoints())));
        InterceptorRow row;
        std::memset(&row, 0, sizeof(row));
        row.interceptor = token;
        row.tile = option.target;
        row.hp = ClampDamage(hp);
        row.interceptions_left = static_cast<u8>(std::max(0, std::min(255, left)));
        row.chance = static_cast<f32>(chance / 100.0);
        row.range = static_cast<u8>(std::max(0, std::min(255, interceptor->GetAirInterceptRange())));
        rows[std::make_pair(row.interceptor, row.tile)] = row;
    }
    for (std::map<std::pair<i16, i16>, InterceptorRow>::const_iterator row = rows.begin(); row != rows.end(); ++row)
        state->interceptors.push_back(row->second);
}

// Appends the exposure rows of every owned unit and city: living participants at each reach tile
// and at each melee attack option's target tile (target counted as killed), every other owned unit
// and every owned city at its plot, and our caravans' plunder rows at their next trade steps. Air
// units have no rows: their native danger is interception at the plot, not the plot's source lists.
// The rows of one entity on one plot depend on the node only through its damage and captured cities,
// so they come from the memo while both stay as the last encoding left them.
bool LocalTokenAdapter::EncodeExposure(const CvTacticalPosition& node, const std::set<i32>& capturedCities,
    const std::vector<ReachSpan>& reachSpans, TokenState* state, std::string* reason) const
{
    const SUnitIDValueContainer& nodeDamage = node.GetUnitDamageDealt();
    std::vector<std::pair<int, int> > damage;
    for (SUnitIDValueContainer::const_iterator entry = nodeDamage.begin(); entry != nodeDamage.end(); ++entry)
        damage.push_back(*entry);
    std::sort(damage.begin(), damage.end());
    if (damage != exposureDamage_ || capturedCities != exposureCaptured_)
    {
        exposureRows_.clear();
        exposureDamage_.swap(damage);
        exposureCaptured_ = capturedCities;
    }
    // Appends one entity's rows on one plot from the memo, computing them on a miss.
    const auto append = [&](const ExposureEntity& entity, i32 plot, const CvTacticalPlot* killed) -> bool
    {
        const CvUnit* enemy = killed != 0 ? killed->getEnemyUnit() : 0;
        const ExposureKey key = {{ entity.kind, entity.token, plot, killed != 0 ? killed->getPlotIndex() : -1,
            enemy != 0 ? static_cast<int>(enemy->getOwner()) : -1, enemy != 0 ? enemy->GetID() : -1, entity.selfDamage }};
        std::map<ExposureKey, std::vector<ExposureRow> >::const_iterator found = exposureRows_.find(key);
        if (found == exposureRows_.end())
        {
            std::vector<ExposureRow> rows;
            if (!AppendExposure(*context_, map_, player_, entity, plot, killed, nodeDamage, capturedCities, &rows, reason))
                return false;
            found = exposureRows_.insert(std::make_pair(key, rows)).first;
        }
        state->exposure.insert(state->exposure.end(), found->second.begin(), found->second.end());
        return true;
    };
    for (size_t token = 0; token < units_.size(); ++token)
    {
        const UnitFacts& facts = units_[token];
        if (!facts.owned) continue;
        const CvUnit* unit = ActorUnit(facts.ref);
        if (unit == 0 || unit->getDomainType() == DOMAIN_AIR) continue;
        ExposureEntity entity = { ENTITY_UNIT, static_cast<i16>(token), unit, 0, 0 };
        // Plot to the tactical plot of a melee target counted as killed there, or null.
        std::map<i32, const CvTacticalPlot*> plots;
        if (facts.rootStats)
        {
            const SUnitStats* stats = node.GetUnitStats(facts.ref.id);
            if (stats == 0 || unit->GetCurrHitPoints() - stats->iSelfDamage <= 0) continue;
            entity.selfDamage = stats->iSelfDamage;
            const ReachSpan& span = reachSpans[token];
            for (size_t row = span.first; row < span.last; ++row)
                plots[map_.tilePlots[state->reach[row].tile]] = 0;
            for (size_t row = 0; row < state->attackOptions.size(); ++row)
            {
                const AttackOptionRow& option = state->attackOptions[row];
                if (option.unit != static_cast<i16>(token) || (option.flags & ATTACK_RANGED) != 0) continue;
                const i32 plot = map_.tilePlots[option.target];
                plots[plot] = node.getTactPlot(plot);
            }
        }
        // Our caravan off the crop is a token for its route alone; its own plot's danger sources are not tokens.
        else if (tiles_[map_.TileOf(facts.rootPlot)].crop) plots[facts.rootPlot] = 0;
        for (std::map<i32, const CvTacticalPlot*>::const_iterator plot = plots.begin(); plot != plots.end(); ++plot)
            if (!append(entity, plot->first, plot->second)) return false;
    }
    // Our caravans at the plots of their next trade steps: the unit sources that can move onto the step and would take
    // the route there (PlundersTradeStep), each a plunder row. Native danger lists every unit that can enter the plot,
    // ranged ones included, as a capture source of the civilian caravan, so the capture flag decides movement and the
    // attack mode does not. The plunder key's killed plot is -2. A route whose origin or destination city the node
    // captures is cancelled and has none.
    for (const RouteFacts& route : routes_)
    {
        const CvUnit* caravan = route.own ? ActorUnit(units_[route.trader].ref) : 0;
        if (caravan == 0 || route.Cut(capturedCities)) continue;
        const ExposureEntity entity = { ENTITY_UNIT, route.trader, caravan, 0, 0 };
        std::set<i16> tiles(route.tiles.begin(), route.tiles.end());
        tiles.erase(-1);
        for (std::set<i16>::const_iterator tile = tiles.begin(); tile != tiles.end(); ++tile)
        {
            const i32 plot = map_.tilePlots[*tile];
            const ExposureKey key = {{ ENTITY_UNIT, route.trader, plot, -2, -1, -1, 0 }};
            std::map<ExposureKey, std::vector<ExposureRow> >::const_iterator found = exposureRows_.find(key);
            if (found == exposureRows_.end())
            {
                std::vector<ExposureRow> rows;
                if (!AppendExposure(*context_, map_, player_, entity, plot, 0, nodeDamage, capturedCities, &rows, reason))
                    return false;
                const CvPlot& at = *GC.getMap().plotByIndex(plot);
                std::vector<ExposureRow> plunder;
                for (ExposureRow row : rows)
                {
                    const CvUnit* source = row.source_kind == ENTITY_UNIT ? ActorUnit(map_.units[row.source]) : 0;
                    if (source == 0 || (row.flags & EXPOSURE_CAPTURE) == 0 || !PlundersTradeStep(*source, at, route.team))
                        continue;
                    row.flags |= EXPOSURE_PLUNDER;
                    plunder.push_back(row);
                }
                found = exposureRows_.insert(std::make_pair(key, plunder)).first;
            }
            state->exposure.insert(state->exposure.end(), found->second.begin(), found->second.end());
        }
    }
    for (size_t token = 0; token < cities_.size(); ++token)
    {
        const CityFacts& facts = cities_[token];
        if (!facts.owned) continue;
        const CvCity* city = GET_PLAYER(static_cast<PlayerTypes>(facts.ref.owner)).getCity(facts.ref.id);
        if (city == 0) continue;
        const ExposureEntity entity = { ENTITY_CITY, static_cast<i16>(token), 0, city, 0 };
        if (!append(entity, facts.plot, 0)) return false;
    }
    std::sort(state->exposure.begin(), state->exposure.end(), [](const ExposureRow& left, const ExposureRow& right)
    {
        if (left.entity_kind != right.entity_kind) return left.entity_kind < right.entity_kind;
        if (left.entity != right.entity) return left.entity < right.entity;
        if (left.tile != right.tile) return left.tile < right.tile;
        if (left.source_kind != right.source_kind) return left.source_kind < right.source_kind;
        return left.source < right.source;
    });
    // A turnaround can make a caravan's next step its own plot; that plot's row keeps both rows' flags.
    size_t kept = 0;
    for (size_t index = 0; index < state->exposure.size(); ++index)
    {
        const ExposureRow& row = state->exposure[index];
        ExposureRow* last = kept > 0 ? &state->exposure[kept - 1] : 0;
        if (last != 0 && last->entity_kind == row.entity_kind && last->entity == row.entity && last->tile == row.tile &&
            last->source_kind == row.source_kind && last->source == row.source) last->flags |= row.flags;
        else state->exposure[kept++] = row;
    }
    state->exposure.resize(kept);
    return true;
}

} // namespace localTokens
