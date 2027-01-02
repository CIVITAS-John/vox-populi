// Installed from simulator/include/replica/token_rows.h. Edit that source, then reinstall.

#ifndef VOX_SIMULATOR_TOKEN_ROWS_H
#define VOX_SIMULATOR_TOKEN_ROWS_H

// The packed rows of the local token format (docs/data/inputs/local-tokens.md), their flag and code
// enums, and one encoded state. This header includes no simulator code, so the plan-set library and
// other tools outside the simulator can read token rows with the simulator's own definitions.

#ifdef CVGAMECOREDLL_EXPORTS
#include "../schema/VoxRlTypes.h"
#else
#include "VoxRlTypes.h"
#endif

#include <vector>

// Column lists, one per table, in the published packed order. Each entry is X(type, name), and the
// row structs and the runtime schema both expand from these lists, so they cannot drift apart.
#define VOX_LT_DECISION_COLUMNS(X) X(u8, flavor_risk) X(u8, flavor_occupation) X(u8, flavor_attrition) \
    X(u8, flavor_hold_city) X(u8, flavor_hold_ground) X(u8, flavor_gold) X(i16, target_tile) X(u8, march) X(u8, return_to_start) X(u8, parent_kind) \
    X(f32, ground_base) X(f32, unit_base) X(u16, move_denominator) X(u8, action_families) X(u8, actor_sides) X(u16, actor_tiles) \
    X(u16, actor_units) X(u16, actor_cities) X(u8, reward_view) X(f32, city_units)
#define VOX_LT_SIDE_COLUMNS(X) X(u8, rel)
#define VOX_LT_TILE_MODEL_COLUMNS(X) X(i16, q) X(i16, r) X(u8, topology) X(u8, river_edges) X(u8, our_defense) \
    X(u8, enemy_defense) X(u8, move_cost) X(u8, owner_rel) X(i16, fixed_damage) X(u16, flags) X(f32, ground_weight) \
    X(f32, ground_stake) X(f32, pillage_loss)
#define VOX_LT_TILE_COLUMNS(X) VOX_LT_TILE_MODEL_COLUMNS(X) X(u8, core)
#define VOX_LT_UNIT_STATE_COLUMNS(X) X(i16, tile) X(i16, start_tile) X(i8, side) X(u8, combat_class) X(u8, domain) \
    X(u16, hp) X(u16, max_hp) X(u8, range) X(u8, sight_range) X(u8, sight_range_embarked) X(u8, combat) \
    X(u8, ranged_combat) X(u8, level) X(f32, value) X(u16, moves) X(u16, max_moves) X(u8, pillage_cost) \
    X(u8, attacks) X(u8, max_attacks) X(i8, same_tile_heal) X(i8, adjacent_tile_heal) X(i8, heal_on_kill) \
    X(u16, abilities) X(u8, withdraw_prob) X(u8, unit_capture) X(u32, flags) X(i16, carrier) X(u8, base_distance) \
    X(u8, group_size) X(f32, plan_gold) X(f32, intercept_gold) \
    /* Flanking rate and contribution. */ \
    X(i8, flank_modifier) X(u8, flank_power) \
    /* Strength modifiers with or without adjacent friends. */ \
    X(i8, adjacent_modifier) X(i8, no_adjacent_modifier) \
    /* Active give auras and their receiving domain. */ \
    X(i8, give_combat) X(i8, give_defense) X(i8, give_outside_lands) X(u8, aura_range) X(u8, aura_domain) \
    /* Active enemy reverse-general aura. */ \
    X(i8, reverse_general) X(u8, reverse_general_range) \
    /* Interception: percent chance at the current health, reach, budgets and extra strength. */ \
    X(u8, intercept_chance) X(u8, intercept_range) X(u8, interceptions_left) X(u8, interceptions_per_turn) \
    X(i16, intercept_strength_bonus) \
    /* Damage to an aircraft that bombs this unit, before the aircraft's own promotions. */ \
    X(u8, base_air_defense_damage) \
    /* An aircraft's protection from anti-air: percent evasion and percent change in the damage it takes. */ \
    X(u8, intercept_evasion_chance) X(i16, anti_air_damage_taken_modifier)
#define VOX_LT_CITY_STATE_COLUMNS(X) X(i16, tile) X(i8, side) X(u16, hp) X(u16, max_hp) X(u16, strength) \
    X(u16, ranged_strength) X(u8, range) X(f32, value) X(f32, capture_gold) X(u8, flags)
// Root baselines stay fixed throughout a plan and are omitted from update rows.
#define VOX_LT_UNIT_COLUMNS(X) VOX_LT_UNIT_STATE_COLUMNS(X) X(u16, root_hp)
#define VOX_LT_CITY_COLUMNS(X) VOX_LT_CITY_STATE_COLUMNS(X) X(u16, root_hp) X(i8, root_side)
#define VOX_LT_REACH_COLUMNS(X) X(i16, unit) X(i16, tile) X(u16, moves_left) X(f32, pillage_gold) X(u8, pillage_heal) \
    X(f32, entry_gold) X(u8, heal) X(u8, flags)
// defender and interceptor are the option's tokens, -1 where it has none; defender_kind says whether defender is a unit
// or a city.
#define VOX_LT_ATTACK_OPTION_COLUMNS(X) X(i16, unit) X(i16, origin) X(i16, target) X(u16, damage_dealt) \
    X(i16, damage_taken) X(u16, kill_prob) X(u16, death_prob) X(u16, intercept_prob) X(u16, withdraw_prob) \
    X(u16, interception) X(f32, gold) X(u8, flags) X(u8, defender_kind) X(i16, defender) X(i16, interceptor)
#define VOX_LT_EXPOSURE_COLUMNS(X) X(u8, entity_kind) X(i16, entity) X(i16, tile) X(u8, source_kind) \
    X(i16, source) X(u16, damage) X(u8, flags) \
    /* What our side does to an air source over the tile, zero for other sources: the chance our best interceptor */ \
    /* stops it in hundredths of a percent, the damage of that stop, and the damage from the entity it strikes. */ \
    X(u16, our_intercept_prob) X(u16, our_intercept_damage) X(u16, our_air_defense_damage)
// One ground unit an unopposed sweep hits, keyed by the sweeping aircraft and its target tile, which name the option.
#define VOX_LT_OPTION_VICTIM_COLUMNS(X) X(i16, unit) X(i16, target) X(i16, victim)
// A trade_steps row's order is its step in the caravan's next trade movement; the update tables already name their
// command step "step".
#define VOX_LT_TRADE_STEP_COLUMNS(X) X(i16, trader) X(i16, tile) X(u8, order) X(f32, gold) X(u8, flags)
// Fixed combat-class adjacency rates of root units whose stats the actor knows.
#define VOX_LT_ADJACENCY_MODIFIER_COLUMNS(X) X(i16, unit) X(u8, combat_class) X(i8, generic) X(i8, attack) X(i8, defense)
#define VOX_LT_LEGAL_COLUMNS(X) X(u8, kind) X(i16, actor) X(i16, tile) X(i16, partner)
#define VOX_LT_PLAN_COLUMNS(X) X(u8, producer) X(u16, multiplicity) X(u8, ends_plan)
#define VOX_LT_COMMAND_COLUMNS(X) X(u16, plan) X(u16, step) X(u8, kind) X(i16, actor) X(i16, destination) X(i16, partner) \
    X(i16, partner_destination) X(i16, target)
#define VOX_LT_TILE_UPDATE_COLUMNS(X) X(u16, plan) X(u16, step) X(i16, tile) VOX_LT_TILE_MODEL_COLUMNS(X)
#define VOX_LT_UNIT_UPDATE_COLUMNS(X) X(u16, plan) X(u16, step) X(i16, unit) VOX_LT_UNIT_STATE_COLUMNS(X)
#define VOX_LT_CITY_UPDATE_COLUMNS(X) X(u16, plan) X(u16, step) X(i16, city) VOX_LT_CITY_STATE_COLUMNS(X)
#define VOX_LT_REACH_UPDATE_COLUMNS(X) X(u16, plan) X(u16, step) VOX_LT_REACH_COLUMNS(X) X(u8, present)
#define VOX_LT_ATTACK_OPTION_UPDATE_COLUMNS(X) X(u16, plan) X(u16, step) VOX_LT_ATTACK_OPTION_COLUMNS(X) X(u8, present)
#define VOX_LT_EXPOSURE_UPDATE_COLUMNS(X) X(u16, plan) X(u16, step) VOX_LT_EXPOSURE_COLUMNS(X) X(u8, present)
#define VOX_LT_OPTION_VICTIM_UPDATE_COLUMNS(X) X(u16, plan) X(u16, step) VOX_LT_OPTION_VICTIM_COLUMNS(X) X(u8, present)
#define VOX_LT_TRADE_STEP_UPDATE_COLUMNS(X) X(u16, plan) X(u16, step) VOX_LT_TRADE_STEP_COLUMNS(X) X(u8, present)
#define VOX_LT_LEGAL_UPDATE_COLUMNS(X) X(u16, plan) X(u16, step) VOX_LT_LEGAL_COLUMNS(X) X(u8, present)
#define VOX_LT_TILE_TRUTH_COLUMNS(X) X(i16, tile) VOX_LT_TILE_MODEL_COLUMNS(X)
#define VOX_LT_UNIT_TRUTH_STATE_COLUMNS(X) X(i16, unit) VOX_LT_UNIT_STATE_COLUMNS(X)
#define VOX_LT_UNIT_TRUTH_COLUMNS(X) VOX_LT_UNIT_TRUTH_STATE_COLUMNS(X) X(u16, root_hp)
#define VOX_LT_CITY_TRUTH_STATE_COLUMNS(X) X(i16, city) VOX_LT_CITY_STATE_COLUMNS(X)
#define VOX_LT_CITY_TRUTH_COLUMNS(X) VOX_LT_CITY_TRUTH_STATE_COLUMNS(X) X(u16, root_hp) X(i8, root_side)
#define VOX_LT_TILE_TRUTH_UPDATE_COLUMNS(X) X(u16, plan) X(u16, step) VOX_LT_TILE_TRUTH_COLUMNS(X) X(u8, present)
#define VOX_LT_UNIT_TRUTH_UPDATE_COLUMNS(X) X(u16, plan) X(u16, step) VOX_LT_UNIT_TRUTH_STATE_COLUMNS(X) X(u8, present)
#define VOX_LT_CITY_TRUTH_UPDATE_COLUMNS(X) X(u16, plan) X(u16, step) VOX_LT_CITY_TRUTH_STATE_COLUMNS(X) X(u8, present)
// The display-only type annex: native type IDs of each root token for viewers, -1 where the acting team does not
// know them. No model input reads them.
#define VOX_LT_SIDE_TYPE_COLUMNS(X) X(i8, civ)
#define VOX_LT_TILE_TYPE_COLUMNS(X) X(i8, terrain) X(i8, feature) X(i8, improvement) X(i8, resource) X(i8, route)
#define VOX_LT_UNIT_TYPE_COLUMNS(X) X(i16, unit_type)

// The tables in CONTRACT order: T(row struct, table name, column list). The three type tables at the
// end are display-only.
#define VOX_LT_TABLES(T) \
    T(DecisionRow, decisions, VOX_LT_DECISION_COLUMNS) \
    T(SideRow, sides, VOX_LT_SIDE_COLUMNS) \
    T(TileRow, tiles, VOX_LT_TILE_COLUMNS) \
    T(UnitRow, units, VOX_LT_UNIT_COLUMNS) \
    T(CityRow, cities, VOX_LT_CITY_COLUMNS) \
    T(ReachRow, reach, VOX_LT_REACH_COLUMNS) \
    T(AttackOptionRow, attack_options, VOX_LT_ATTACK_OPTION_COLUMNS) \
    T(ExposureRow, exposure, VOX_LT_EXPOSURE_COLUMNS) \
    T(OptionVictimRow, option_victims, VOX_LT_OPTION_VICTIM_COLUMNS) \
    T(TradeStepRow, trade_steps, VOX_LT_TRADE_STEP_COLUMNS) \
    T(AdjacencyModifierRow, adjacency_modifiers, VOX_LT_ADJACENCY_MODIFIER_COLUMNS) \
    T(LegalRow, legal, VOX_LT_LEGAL_COLUMNS) \
    T(PlanRow, plans, VOX_LT_PLAN_COLUMNS) \
    T(CommandRow, commands, VOX_LT_COMMAND_COLUMNS) \
    T(TileUpdateRow, tile_updates, VOX_LT_TILE_UPDATE_COLUMNS) \
    T(UnitUpdateRow, unit_updates, VOX_LT_UNIT_UPDATE_COLUMNS) \
    T(CityUpdateRow, city_updates, VOX_LT_CITY_UPDATE_COLUMNS) \
    T(ReachUpdateRow, reach_updates, VOX_LT_REACH_UPDATE_COLUMNS) \
    T(AttackOptionUpdateRow, attack_option_updates, VOX_LT_ATTACK_OPTION_UPDATE_COLUMNS) \
    T(ExposureUpdateRow, exposure_updates, VOX_LT_EXPOSURE_UPDATE_COLUMNS) \
    T(OptionVictimUpdateRow, option_victim_updates, VOX_LT_OPTION_VICTIM_UPDATE_COLUMNS) \
    T(TradeStepUpdateRow, trade_step_updates, VOX_LT_TRADE_STEP_UPDATE_COLUMNS) \
    T(LegalUpdateRow, legal_updates, VOX_LT_LEGAL_UPDATE_COLUMNS) \
    T(TileTruthRow, tile_truth, VOX_LT_TILE_TRUTH_COLUMNS) \
    T(UnitTruthRow, unit_truth, VOX_LT_UNIT_TRUTH_COLUMNS) \
    T(CityTruthRow, city_truth, VOX_LT_CITY_TRUTH_COLUMNS) \
    T(TileTruthUpdateRow, tile_truth_updates, VOX_LT_TILE_TRUTH_UPDATE_COLUMNS) \
    T(UnitTruthUpdateRow, unit_truth_updates, VOX_LT_UNIT_TRUTH_UPDATE_COLUMNS) \
    T(CityTruthUpdateRow, city_truth_updates, VOX_LT_CITY_TRUTH_UPDATE_COLUMNS)     T(SideTypeRow, side_types, VOX_LT_SIDE_TYPE_COLUMNS)     T(TileTypeRow, tile_types, VOX_LT_TILE_TYPE_COLUMNS)     T(UnitTypeRow, unit_types, VOX_LT_UNIT_TYPE_COLUMNS)

#define VOX_LT_FIELD(type, name) type name;
#define VOX_LT_DECLARE_ROW(Row, table, COLUMNS) struct Row { COLUMNS(VOX_LT_FIELD) };
#define VOX_LT_TABLE_ID(Row, table, COLUMNS) kTable_##table,

namespace localTokens {

// Packed rows, little-endian, no padding, exactly as the token file stores them.
#pragma pack(push, 1)
VOX_LT_TABLES(VOX_LT_DECLARE_ROW)
#pragma pack(pop)

// Indexes CONTRACT.tables and TABLE chunks.
enum TableId { VOX_LT_TABLES(VOX_LT_TABLE_ID) kTableCount };
// The first display-only table: it and every table after it hold type IDs for viewers, outside every model input.
const TableId kFirstDisplayTable = kTable_side_types;

// tiles.topology bits.
enum TopologyBit
{
    TOPOLOGY_HILLS = 1U << 0, TOPOLOGY_MOUNTAIN = 1U << 1, TOPOLOGY_WATER = 1U << 2, TOPOLOGY_DEEP_WATER = 1U << 3,
    TOPOLOGY_LAKE = 1U << 4, TOPOLOGY_COASTAL_LAND = 1U << 5, TOPOLOGY_FRESH_WATER = 1U << 6, TOPOLOGY_IMPASSABLE = 1U << 7
};
// tiles.flags bits.
enum TileFlag
{
    TILE_REVEALED = 1U << 0, TILE_VISIBLE = 1U << 1, TILE_PILLAGED = 1U << 2, TILE_CROP = 1U << 3,
    TILE_IMPROVEMENT = 1U << 4, TILE_ROUTE = 1U << 5, TILE_PLACED = 1U << 6, TILE_REGION = 1U << 7,
    TILE_RESOURCE = 1U << 8
};
// units.flags bits.
enum UnitFlag
{
    UNIT_VISIBLE = 1U << 0, UNIT_REMEMBERED = 1U << 1, UNIT_STATS_KNOWN = 1U << 2, UNIT_BUDGETS_KNOWN = 1U << 3,
    UNIT_EMBARKED = 1U << 4, UNIT_GARRISONED = 1U << 5, UNIT_SET_UP_RANGED = 1U << 6, UNIT_PARTICIPANT = 1U << 7,
    UNIT_FINISHED = 1U << 8, UNIT_KILLED = 1U << 9, UNIT_FORTIFIED = 1U << 10, UNIT_VALUE_KNOWN = 1U << 11,
    UNIT_LEVEL_KNOWN = 1U << 12, UNIT_AIR_LEADER = 1U << 13, UNIT_BASE_OFF_BOARD = 1U << 14, UNIT_ARMY = 1U << 15,
    UNIT_ROSTER = 1U << 16, UNIT_TRADE = 1U << 17, UNIT_PROTECTED_CIVILIAN = 1U << 18, UNIT_INTERCEPT_ON_DUTY = 1U << 19
};
// units.abilities bits: capabilities of one unit that change an outcome and no other column shows. Bits 0 and 3 are
// reserved as zero; units.withdraw_prob and units.unit_capture show withdrawal and capture.
enum AbilityBit
{
    ABILITY_INFLICTS_PLAGUE = 1U << 1, ABILITY_PLUNDERS_CITIES = 1U << 2,
    ABILITY_DAMAGES_ADJACENT_ON_KILL = 1U << 4,
    ABILITY_DESTROYS_FORTIFICATIONS_ON_KILL = 1U << 5, ABILITY_YIELDS_ON_KILL = 1U << 6,
    ABILITY_DAMAGES_ADJACENT_ON_PILLAGE = 1U << 7, ABILITY_DAMAGES_ADJACENT_WHILE_FORTIFIED = 1U << 8,
    ABILITY_RANGED_FLANK = 1U << 9
};
// attack_options.flags bits. An uncertain strike is one an interceptor may stop; its damage_dealt is
// the expected damage. A sweep row's target is the swept plot, and its damage is traded with the
// interceptor that covers it. Without one it is the total damage to the units on and around the plot.
enum AttackOptionFlag { ATTACK_RANGED = 1U << 0, ATTACK_UNCERTAIN = 1U << 1, ATTACK_SWEEP = 1U << 2 };
// exposure.flags bits. A plunder row is one of our caravan's next trade steps whose source could end its turn there
// and take the route.
enum ExposureFlag { EXPOSURE_CAPTURE = 1U << 0, EXPOSURE_PLUNDER = 1U << 1 };
// trade_steps.flags bits: the route is the acting player's own; the step's plot holds the first unit in step order
// that would plunder the route; an earlier step already holds one.
enum TradeStepFlag { TRADE_STEP_OWN = 1U << 0, TRADE_STEP_CLAIMS = 1U << 1, TRADE_STEP_SHADOWED = 1U << 2 };
// exposure.mode codes: how a danger source attacks.
enum ExposureMode
{
    EXPOSURE_MELEE = 0, EXPOSURE_RANGED = 1, EXPOSURE_AIR = 2, EXPOSURE_CITY_BOMBARD = 3, EXPOSURE_MELEE_SUPPORT_FIRE = 4
};
// cities.flags bits.
enum CityFlag
{
    CITY_VISIBLE = 1U << 0, CITY_REMEMBERED = 1U << 1, CITY_STATS_KNOWN = 1U << 2, CITY_VALUE_KNOWN = 1U << 3
};
// decisions.parent_kind codes: the request's parent, a zone split by domain and by whether it has a city.
enum TokenParentKind
{
    TOKEN_PARENT_NONE = 0, TOKEN_PARENT_LAND_ZONE = 1, TOKEN_PARENT_WATER_ZONE = 2, TOKEN_PARENT_OPERATION = 3,
    TOKEN_PARENT_FIELD = 4
};
// plans.producer codes: who made a plan at a root. An order plan holds the native plan's commands in the teacher's
// original order when capture measured an interleaved order; it supplies imitation labels only.
enum PlanProducer { PLAN_NATIVE = 0, PLAN_ACTOR = 1, PLAN_GIVEN = 2, PLAN_ORDER = 3 };
// reach.flags bits.
enum ReachFlag { REACH_PILLAGE_KNOWN = 1U << 0, REACH_EMBARKED = 1U << 1 };
// sides.rel and tiles.owner_rel codes, from the acting player's view. A friend is a player the tactical grade counts
// on our side that is not a teammate: a master or vassal team's player, or a city-state allied with one of ours.
enum Relation
{
    REL_UNKNOWN = 0, REL_NONE = 1, REL_SELF = 2, REL_TEAMMATE = 3, REL_WAR_MAJOR = 4, REL_WAR_MINOR = 5,
    REL_BARBARIAN = 6, REL_PEACE_MAJOR = 7, REL_PEACE_MINOR = 8, REL_FRIEND = 9, REL_PRESUMED = 10
};
// legal.kind values beyond the command kinds.
const u8 kLegalEndOfPlan = 7;
// Entity and source kinds of exposure rows.
enum EntityKind { ENTITY_UNIT = 0, ENTITY_CITY = 1 };
// units.domain code of an aircraft: the categorical code of DOMAIN_AIR.
const u8 kAirDomainCode = 3;

// One encoded state: every token, edge, and mask row of one node.
struct TokenState
{
    std::vector<TileRow> tiles;
    std::vector<UnitRow> units;
    std::vector<CityRow> cities;
    std::vector<ReachRow> reach;
    // Filled by the combat half of the adapter (src/replica/tactical/local_combat.cpp).
    std::vector<AttackOptionRow> attackOptions;
    // Filled by the combat half of the adapter (src/replica/tactical/local_combat.cpp).
    std::vector<ExposureRow> exposure;
    // The ground units each unopposed sweep option hits, filled with the attack options.
    std::vector<OptionVictimRow> optionVictims;
    // The next steps of the trade routes the tokens show, with their claims.
    std::vector<TradeStepRow> tradeSteps;
    // Root-only rates, fixed throughout every plan and shared by both views.
    std::vector<AdjacencyModifierRow> adjacencyModifiers;
    std::vector<LegalRow> legal;
    // The true rows of actor tokens whose reward view differs from the actor's knowledge, by token.
    std::vector<TileTruthRow> tileTruth;
    std::vector<UnitTruthRow> unitTruth;
    std::vector<CityTruthRow> cityTruth;
};

} // namespace localTokens

#endif
