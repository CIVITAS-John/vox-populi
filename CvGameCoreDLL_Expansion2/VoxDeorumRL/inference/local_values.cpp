// Installed from simulator/src/replica/tactical/local_values.cpp. Edit that source, then reinstall.

#include "CvGameCoreDLLPCH.h"
#ifdef VOX_SIMULATOR_GENERATED_HEADER
#include "replica/local_values.h"
#include "execution/tuning.h"
#include "MilitaryFlavors.h"
#else
#include "local_values.h"
#include "actor_tuning.h"
#endif

#include <algorithm>
#include <cmath>
#include <set>

// Protects both grades and the city token against temporarily depressed native economic values.
double GradeCityValue(int economicValue, int population, int oneBasedEra)
{
    return std::max(static_cast<double>(economicValue),
        population * gradeCityPopulationWeight * std::pow(static_cast<double>(oneBasedEra), gradeCityEraExponent));
}

// Use actual city count here. The three-city floor belongs to whole-turn normalization.
double TacticalCityUnits(double armyValue, double typicalWorth, int cityCount)
{
    return typicalWorth > 0.0 ? std::max(tacticalCityFloorUnits, armyValue / typicalWorth / std::max(1, cityCount))
        : tacticalCityFloorUnits;
}

namespace {
// Reads a unit entry's civilian facts, leaving the Great Person and founder cost facts to the caller.
UnitPriceFacts EntryPriceFacts(const CvUnitEntry& type)
{
    UnitPriceFacts facts;
    facts.combat = type.GetCombat();
    facts.rangedCombat = type.GetRangedCombat();
    facts.nukeDamageLevel = type.GetNukeDamageLevel();
    facts.power = type.GetPower();
    facts.productionCost = type.GetProductionCost();
    facts.trade = type.IsTrade();
    facts.spaceshipPart = type.GetSpaceshipProject() >= 0;
    facts.greatPerson = false;
    facts.founder = type.IsFound() || type.IsFoundAbroad() || type.IsFoundMid() || type.IsFoundLate();
    facts.founderExtraCost = 0.0;
    return facts;
}
}

// Use the same classifier for live protection and pricing.
bool IsPricedCivilian(const CvUnitEntry& type)
{
    return IsPricedCivilian(EntryPriceFacts(type));
}

// Combat, ranged, nuclear, and powered types keep the military formula.
bool IsPricedCivilian(const UnitPriceFacts& facts)
{
    return facts.combat <= 0 && facts.rangedCombat <= 0 && facts.nukeDamageLevel <= 0 && facts.power <= 0;
}

// Applies the civilian rows of the pricing rule in order: nothing, Great Person, founder, then raw cost.
double CivilianWorth(const UnitPriceFacts& facts, double typicalWorth, double workerCost)
{
    if (!IsPricedCivilian(facts) || facts.trade || facts.spaceshipPart) return 0.0;
    if (facts.greatPerson) return gradeGreatPersonValueMultiple * (typicalWorth > 0.0 ? typicalWorth : workerCost);
    if (facts.founder)
    {
        if (facts.founderExtraCost > 0.0) return facts.founderExtraCost;
        if (facts.productionCost > 0) return facts.productionCost;
        return workerCost;
    }
    return facts.productionCost > 0 ? facts.productionCost : 0.0;
}

// Uses the Atomic Bomb's revised power for valuation while preserving captured power for every other unit.
double ValuationBaseWorth(int power, int productionCost, int nukeDamageLevel)
{
    return UnitBaseWorth(nukeDamageLevel == 1 ? 3000 : power, productionCost);
}

// Prices a civilian by its facts, and a military unit by its level and current upgrade readiness.
double CurrentUnitWorth(const CvUnit& unit, i8 actingPlayer, double typicalWorth, double workerCost)
{
    const CvUnitEntry& type = unit.getUnitInfo();
    UnitPriceFacts facts = EntryPriceFacts(type);
    if (IsPricedCivilian(facts))
    {
        facts.greatPerson = unit.IsGreatPerson();
        if (facts.founder)
            facts.founderExtraCost = GET_PLAYER(static_cast<PlayerTypes>(actingPlayer)).getUnitExtraCost(
                static_cast<UnitClassTypes>(type.GetUnitClassType()));
        return CivilianWorth(facts, typicalWorth, workerCost);
    }
    const double base = ValuationBaseWorth(facts.power, facts.productionCost, facts.nukeDamageLevel);
    double worth = UnitWorth(base, unit.getLevel(), gradeSeniorityPerLevel);
    if (unit.getOwner() != actingPlayer) return worth;
    const UnitTypes target = unit.GetUpgradeUnitType();
    if (target != NO_UNIT && unit.CanUpgradeRightNow(true))
    {
        const CvUnitEntry& next = *GC.getUnitInfo(target);
        worth += UpgradePremium(base,
            ValuationBaseWorth(next.GetPower(), next.GetProductionCost(), next.GetNukeDamageLevel()),
            gradeUpgradeDiscount);
    }
    return worth;
}

// Takes the cheapest positive raw cost among class defaults that name a land civilian with the Worker AI role.
double CurrentWorkerCost()
{
    double cost = 0.0;
    for (int unitClass = 0; unitClass < GC.getNumUnitClassInfos(); ++unitClass)
    {
        const CvUnitClassInfo* info = GC.getUnitClassInfo(static_cast<UnitClassTypes>(unitClass));
        const int unitType = info != 0 ? info->getDefaultUnitIndex() : -1;
        const CvUnitEntry* type = unitType < 0 ? 0 : GC.getUnitInfo(static_cast<UnitTypes>(unitType));
        if (type == 0 || !IsPricedCivilian(*type)) continue;
        if (type->GetDomainType() != DOMAIN_LAND || type->GetDefaultUnitAIType() != UNITAI_WORKER ||
            type->GetProductionCost() <= 0) continue;
        if (cost == 0.0 || type->GetProductionCost() < cost) cost = type->GetProductionCost();
    }
    return cost;
}

// Sums current value at health in stable roster order, leaving civilians out.
double CurrentUnitBase(i8 player, const std::set<UnitRef>& roster, std::map<UnitRef, double>* prices)
{
    const CvPlayerAI& acting = GET_PLAYER(static_cast<PlayerTypes>(player));
    double total = 0.0;
    for (const UnitRef& ref : roster)
    {
        if (ref.owner != player) continue;
        const CvUnit* unit = acting.getUnit(ref.id);
        if (!unit || unit->isDelayedDeath() || IsPricedCivilian(unit->getUnitInfo())) continue;
        const double worth = CurrentUnitWorth(*unit, player, 0.0, 0.0);
        if (prices) (*prices)[ref] = worth;
        total += ValueAtDamage(worth, unit->getDamage(), unit->GetMaxHitPoints());
    }
    return total;
}

// Prices the current army at the current exchange rate.
double CurrentGoldScale(i8 player, const std::set<UnitRef>& roster)
{
    double typical = 0.0, goldPerValue = 0.0;
    ReferenceUnitScales(GET_PLAYER(static_cast<PlayerTypes>(player)), typical, goldPerValue);
    return goldPerValue <= 0.0 ? 0.0 : CurrentUnitBase(player, roster) * goldPerValue;
}

// Maps a native personality flavor onto the 0 to 100 grading scale, clamped to 0 to 10 like the
// RISK baseline that comes from FLAVOR_OFFENSE.
u8 GradeFlavorFromPersonality(int value)
{
    return static_cast<u8>(kMilitaryFlavorMaximum / gradePersonalityFlavorMaximum *
        std::min(gradePersonalityFlavorMaximum, std::max(0, value)));
}

namespace {
// Returns the STATIC usage of the resource the team has revealed on a plot, or -1 without one.
int GroundResourceUsage(const PolicyContext& rules, const CvPlot& plot, TeamTypes team)
{
    const ResourceTypes resource = plot.getResourceType(team);
    if (resource == NO_RESOURCE) return -1;
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    const VoxRlBlockView& view = rules.StaticView();
    const VoxRlSectionDirectoryEntry* section = view.FindSection(VOX_RL_SECTION_STATIC_RESOURCE_INFOS);
    if (section == 0 || resource < 0 || static_cast<u32>(resource) >= section->count) return -1;
    return reinterpret_cast<const ResourceInfoRecord*>(view.SectionBytes(VOX_RL_SECTION_STATIC_RESOURCE_INFOS))[resource]
        .resourceUsage;
#else
    return GC.getResourceInfo(resource)->getResourceUsage();
#endif
}
}

// Returns whether a plot holds a strategic or luxury resource that the team has revealed, reading the native
// team-aware resource and the STATIC resource usage.
bool IsGroundResource(const PolicyContext& rules, const CvPlot& plot, TeamTypes team)
{
    const int usage = GroundResourceUsage(rules, plot, team);
    return usage == RESOURCEUSAGE_STRATEGIC || usage == RESOURCEUSAGE_LUXURY;
}

// Returns whether a plot holds a bonus resource that the team has revealed.
bool IsGroundBonus(const PolicyContext& rules, const CvPlot& plot, TeamTypes team)
{
    return GroundResourceUsage(rules, plot, team) == RESOURCEUSAGE_BONUS;
}

// Weighs each military unit at groundUnitWeight and adds the watched land weight.
double GradeGroundBase(u32 units, double land)
{
    return groundUnitWeight * units + land;
}

// Native acquireCity plunder for given rolls: base and population gold plus twice each roll, scaled down when
// the city changed hands recently, then by the city and trait plunder modifiers, in native's integer steps.
int CaptureGold(const CaptureTerms& lost, int captorPlunderModifier, int roll1, int roll2)
{
    int captureGold = GD_INT_GET(BASE_CAPTURE_GOLD) + lost.population * GD_INT_GET(CAPTURE_GOLD_PER_POPULATION);
    captureGold += roll1 * 2 + roll2 * 2;
    if (GD_INT_GET(CAPTURE_GOLD_MAX_TURNS) > 0)
    {
        captureGold *= range(GC.getGame().getGameTurn() - lost.gameTurnAcquired, 0, GD_INT_GET(CAPTURE_GOLD_MAX_TURNS));
        captureGold /= GD_INT_GET(CAPTURE_GOLD_MAX_TURNS);
    }
    captureGold *= 100 + lost.capturePlunderModifier;
    captureGold /= 100;
    captureGold *= 100 + captorPlunderModifier;
    captureGold /= 100;
    return captureGold;
}

// Averages the paid capture gold over every pair of rolls, which native draws uniformly; a negative amount
// pays nothing.
double ExpectedCaptureGold(const CaptureTerms& lost, int captorPlunderModifier)
{
    const int high1 = std::max(0, static_cast<int>(GD_INT_GET(CAPTURE_GOLD_RAND1)));
    const int high2 = std::max(0, static_cast<int>(GD_INT_GET(CAPTURE_GOLD_RAND2)));
    double total = 0.0;
    for (int roll1 = 0; roll1 <= high1; ++roll1)
        for (int roll2 = 0; roll2 <= high2; ++roll2)
            total += std::max(0, CaptureGold(lost, captorPlunderModifier, roll1, roll2));
    return total / (static_cast<double>(high1 + 1) * (high2 + 1));
}

namespace {
struct GoodyRules { int gold, rolls, range, speed; };

// Read the same GOODY_GOLD row captured into the simulator's static rules.
GoodyRules GoldRules()
{
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    return { GD_INT_GET(GOODY_GOLD_AMOUNT), GD_INT_GET(GOODY_GOLD_NUM_RAND_ROLLS),
        GD_INT_GET(GOODY_GOLD_RAND_AMOUNT), GD_INT_GET(GAME_SPEED_GOLD_PERCENT) };
#else
    Database::Results row;
    if (!DB.SelectAt(row, "GoodyHuts", "Type", "GOODY_GOLD") || !row.Step()) return {};
    return { row.GetInt("Gold"), row.GetInt("NumGoldRandRolls"), row.GetInt("GoldRandAmount"),
        GC.getGame().getGameSpeedInfo().getGoldPercent() };
#endif
}

// Returns native receiveGoody's GOODY_GOLD reward for one draw of GOODY_GOLD_RAND_AMOUNT, which native multiplies by
// GOODY_GOLD_NUM_RAND_ROLLS, with its game-speed, unit goody modifier, and era scaling; zero when not positive.
int GoodyGold(const CvPlayerAI& player, const CvUnit* unit, int draw, GoodyRules rules)
{
    int gold = rules.gold;
    if (rules.rolls > 0 && rules.range > 0)
        gold += rules.rolls * draw;
    if (gold <= 0) return 0;
    gold = gold * rules.speed / 100;
    const int modifier = unit != 0 ? unit->getUnitInfo().GetGoodyModifier() + unit->GetGoodyHutYieldBonus() : 0;
    gold = gold * (100 + modifier) / 100;
    gold *= std::max(1, static_cast<int>(player.GetCurrentEra()));
    return std::max(0, gold);
}

}

// Price one simulator draw.
int GoodyGold(const CvPlayerAI& player, const CvUnit* unit, int draw)
{
    return GoodyGold(player, unit, draw, GoldRules());
}

// Uses the native promotion gate to check whether a major's unit can claim ruins.
bool CanClaimGoody(const CvUnit& unit)
{
    return GET_PLAYER(unit.getOwner()).isMajorCiv() && unit.CanClaimGoody();
}

// Returns the gold a unit expects from popping a goody hut on a plot, as the branch pays it (A18): native doGoody's
// claim checks, then an even pick among the handicap's entries where the first is the upgrade when the unit can take
// it and every other pick pays GoodyGold, averaged over the draw. A plot without a revealed goody pays nothing.
double ExpectedGoodyGold(const CvUnit& unit, const CvPlot& plot)
{
    const CvPlayerAI& player = GET_PLAYER(unit.getOwner());
    if (!plot.isRevealedGoody(unit.getTeam()) || !CanClaimGoody(unit)) return 0.0;
    // A goody hut picker of a player who chooses through the event popup receives no automatic reward.
    if (unit.isHasPromotion(static_cast<PromotionTypes>(GD_INT_GET(PROMOTION_GOODY_HUT_PICKER))) &&
        player.isHuman(ISHUMAN_AI_EVENT_CHOICE))
        return 0.0;
    const int entries = player.getHandicapInfo().getNumGoodies();
    if (entries <= 0) return 0.0;
    const int upgradeClass = unit.getUnitInfo().GetGoodyHutUpgradeUnitClass();
    const bool upgrades = !unit.IsHasBeenPromotedFromGoody() && upgradeClass >= 0 &&
        player.GetSpecificUnitType(static_cast<UnitClassTypes>(upgradeClass)) != NO_UNIT;
    const double paid = upgrades ? static_cast<double>(entries - 1) / entries : 1.0;
    const GoodyRules rules = GoldRules();
    const int draws = rules.rolls > 0 ? std::max(1, rules.range) : 1;
    double total = 0.0;
    for (int draw = 0; draw < draws; ++draw) total += GoodyGold(player, &unit, draw, rules);
    return paid * total / draws;
}

// Returns the gold native CvUnit::pillage pays for an improvement at an era and a pillage change percent, averaged
// over its roll and scaled by the game-speed instant yield percent.
double AveragePillageGold(const CvImprovementEntry& improvement, int era, int pillageChange)
{
    const int low = MOD_BALANCE_VP ? 85 : 0;
    const int high = MOD_BALANCE_VP ? 100 : improvement.GetPillageGold();
    double total = 0.0;
    for (int roll = low; roll <= high; ++roll)
    {
        int gold = MOD_BALANCE_VP ? improvement.GetPillageGold() * era * roll / 100 : roll;
        gold += pillageChange * gold / 100;
        if (gold > 0) gold = gold * GC.getGame().getGameSpeedInfo().getInstantYieldPercent() / 100;
        total += gold;
    }
    return total / static_cast<double>(high - low + 1);
}

// Returns the gold an owner loses when its improvement is pillaged, valued from the owner's side so it does not
// depend on the raider: the native pillage average at the owner's era with no pillage change, ignoring gainless
// pillage because the owner loses the improvement either way.
double PillageLossGold(PlayerTypes owner, const CvImprovementEntry& improvement)
{
    const int era = owner != NO_PLAYER ? static_cast<int>(GET_PLAYER(owner).GetCurrentEra()) : 1;
    return AveragePillageGold(improvement, std::max(1, era), 0);
}

// Returns the yield one kill pays the attacker under approximation A4: only the attacking unit-entry and per-unit
// kill yields, plus their barbarian variants against a barbarian, times the defender's base strength over 100.
// Native excludes victory yields from era scaling, so only the game-speed percent applies.
int KillYield(const CvUnit& attacker, const CvUnit& defender, YieldTypes yield)
{
    const int strength = std::max(defender.GetBaseCombatStrength(), defender.GetBaseRangedCombatStrength());
    CvUnitEntry* entry = GC.getUnitInfo(attacker.getUnitType());
    if (strength <= 0 || entry == 0) return 0;
    int killYield = entry->GetYieldFromKills(yield) + attacker.getYieldFromKills(yield);
    if (defender.getOwner() == BARBARIAN_PLAYER)
        killYield += entry->GetYieldFromBarbarianKills(yield) + attacker.getYieldFromBarbarianKills(yield);
    killYield = killYield * strength / 100;
    if (killYield <= 0) return 0;
    if (yield != YIELD_POPULATION && yield != YIELD_TOURISM)
        killYield = killYield * GC.getGame().getGameSpeedInfo().getInstantYieldPercent() / 100;
    return killYield;
}

// Forecasts the ordinary bounty for a revealed camp.
double ExpectedCampGold(const CvUnit& unit, const CvPlot& plot)
{
    if (plot.getRevealedImprovementType(unit.getTeam()) != GD_INT_GET(BARBARIAN_CAMP_IMPROVEMENT))
        return 0.0;
    return CampBounty(GET_PLAYER(unit.getOwner()));
}

// Runs the plunder gold arithmetic extracted from CvPlayerTrade::PlunderTradeRoute, with the route domain's modifier that
// native reads through GetTradeConnectionDomainValueModifierTimes100.
int TradeRoutePlunderGold(DomainTypes routeDomain, int plundererEra, bool highSeaRaider)
{
    return VoxPlunderTradeRouteGold(GC.getGame().GetGameTrade()->GetDomainModifierTimes100(routeDomain), plundererEra,
        highSeaRaider);
}
