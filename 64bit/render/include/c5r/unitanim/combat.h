// c5r/unitanim/combat.h - the combat choreography core (epic 0042, issue 4775; research/05-graphics-composition/
// combat-choreography.md (0321) sections 2-7, written from that text only (D83: no decompiler output, no EXE bytes);
// as built: unit-combat-server.md "Choreography as built (4775)").
//
// One visualised combat in, a schedule out. The input is the server's combat record (SrvFeed::CombatRecord's fields,
// unit-server-scene.md 2.3 and 11) plus, for each side that is a unit, the unit's figures as the controller holds them
// (members, the figures standing, each member's EnableActions words and weapons). The output is, per figure, the
// sequence of choreography states (0321 5.2) with the action code each requests, the target figure and the approach
// intent; the controller events those requests make (action attack / charge / attack_charge / attack_city / bombard /
// bombard_defend / run / combat_ready / idle / victory, kill), each at its time in seconds from the combat's start;
// the hit moments (the Action trigger, or the Transfer trigger plus the flight for a projectile); and the end time:
// the choreography's own end, or the limit (12 s; 20 s with an air figure, 0321 4.2 and 13.2).
//
// Route independent: the core runs the whole combat at once from the clip timings a CombatClips gives (the member's
// clip durations and trigger times), with its own seeded random source, so a given (input, seed) always gives the same
// schedule (0321 P7: the EXE's own random choices are not reproduced). Where the figures stand and move is 4776's: the
// core names the target figure and whether the figure approaches (run or run charge); it moves nothing. The aircraft,
// city-attacker, nuclear, area and interception cases are 4777's (unit-combat-server.md "Special cases (4777)"): played
// since 4777, no longer refused (their CombatCode values stay for the callers' texts). Nothing throws.
#pragma once
#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "c5models/art.h"
#include "c5r/unitanim/timeline.h"

namespace c5r { namespace unitanim {

// ---------------------------------------------------------------------------------------------- the input
// SrvFeed::CombatRecord::flags (unit-server-scene.md 11), the same bits.
enum CombatFlagBits : uint16_t {
    kCombatAttackerAdvances = 1u << 0,
    kCombatDefenderRetaliates = 1u << 1,
    kCombatRanged = 1u << 2,
    kCombatBombing = 1u << 3,
    kCombatAirSweep = 1u << 4,
    kCombatDefenderCaptured = 1u << 5,
    kCombatVisualize = 1u << 6,
    kCombatReturnedKnown = 1u << 7,
    kCombatQuickCombat = 1u << 8,
    kCombatTurnActive = 1u << 9,
    kCombatGameFlagsRead = 1u << 10,
};
constexpr uint16_t kCombatKindUnit = 25;   // kUnitCombat (GameplayUnitCombat)
constexpr uint16_t kCombatKindCity = 28;   // kCityCombat (GameplayCityCombat)

struct CombatSide {
    int32_t owner = -1, unit = -1;   // the unit (unit = -1 for a city side)
    int32_t city = -1;               // >= 0: the side is a city (a participant without figures, 0321 5.5)
    int32_t final_damage = 0;        // GetFinalDamage: the unit's damage after the combat
    int32_t max_hp = 100;            // the unit's (or city's) maximum hit points
    // 4777 (additive): the damage this side takes in this combat, as the RunCombatSim event's damage field carries it (the
    // EXE's participant record, 0321 13.4: the air strike's opening phase reads the attacker's); -1 = not known (the
    // server's SrvFeed::CombatRecord does not carry it today: the retaliate flag decides then).
    int32_t damage = -1;
};

// One damage member (SrvFeed::CombatMember). 4777: each is a participant (3 onward, 0321 4.1): a unit member whose figures
// the caller gives (CombatRun::start's `others`) loses its planned deaths at the area hit; a city member, or a unit
// member without figures, takes part without figures (its damage shows on the unit model after the fight).
struct CombatMemberIn {
    int32_t player = -1, id = -1;
    uint16_t flags = 0;              // bit 0: a city (INFO_FLAG_IS_CITY)
    int16_t damage = 0, final_damage = 0, max_hp = 0;
};

struct CombatInput {
    uint32_t seq = 0;                // the combat event's seq
    uint16_t kind = kCombatKindUnit;
    uint16_t flags = kCombatVisualize;
    int32_t plot = -1;
    CombatSide attacker, defender;   // 4777: with nuclear_level > 0 the defender may name neither unit nor city (the
                                     // plot target, 0321 4.1; the DLL's nuclear record has no defender unless a city
                                     // intercepts); its centre is then CombatUnitFigures::centre of the defender's figures
    int32_t nuclear_level = 0;
    std::vector<CombatMemberIn> members;
    // 4777 (additive): the interceptor, participant 2 (0321 5.1, 13.4; the DLL's BATTLE_UNIT_INTERCEPTOR of an air strike):
    // unit = -1 when none. Its `damage` is its record's damage field. Not in SrvFeed::CombatRecord today (a named gap).
    CombatSide interceptor;
    // 0987 (additive; CombatParams::ship_stock_melee): where the attacker stands after the fight, world units: the centre
    // of the plot its advance takes it to (the server: the destination of the attacker's kind 12 the per-unit hold keeps
    // behind the fight, when it goes to the combat's plot). false = none: the attacker stays where it stood.
    bool has_attacker_end_home = false;
    float attacker_end_x = 0, attacker_end_y = 0;
};

// A weapon of a member (ArtDefine_UnitMemberCombatWeapons, 0321 6).
struct CombatWeapon {
    bool projectile = false;         // a projectile weapon (kind 1): its hit is the Transfer trigger plus the flight
    bool one_shot = false;           // the weapon record's one-shot byte (a missile, a suicide attacker; 0321 5.3)
    bool vs_city = false;            // Usage Vs_City
    float flight = 0;                // seconds from the Transfer trigger to the arrival (the caller's: ProjectileSpeed
                                     // and the distance; 0 = arrives at the trigger) [I: 0321 5.5]
    // 4777 (additive): the weapon row's columns the special cases read (ArtDefine_UnitMemberCombatWeapons, 0321 6, 13.5;
    // names as the table writes them, read from the player's database at run time, D83).
    bool dropped = false;            // IsDropped: a bomb, it falls from the striker's position (0321 13.5)
    bool target_ground = false;      // TargetGround
    float speed = 0;                 // ProjectileSpeed (0 = none); read as plots per second, x 64 world units [I]
    float area_delay = 0;            // AreaDamageDelay: seconds from the hit to the area's damage
    bool wait_effect = false;        // WaitForEffectCompletion: the fight waits for the hit's effect to end
    std::string effect;              // HitEffect as written ($(TERRAIN) left for the trigger stream; "" = none)
    float effect_scale = 0;          // HitEffectScale; 0 when NULL, 0 or below: the striking member's own scale applies
                                     // (effects-server.md 1.1 item 1; never 1.0: effects-formats.md 15.7.8)
    std::string sound;               // WeaponTypeSoundOverrideTag, else WeaponTypeTag ("" = none)
    // 4783 (W33, additive): VisKillStrengthMin / Max, percent. A landing strikes max(1, ceil(U(min, max) / 100 x the
    // target's figures)) figures; one figure when max is 0 (NULL). combat-choreography.md 5.4 [C].
    float vis_kill_min = 0;
    float vis_kill_max = 0;
};

// 4776 (additive): how a member's figures move in a fight, from ArtDefine_UnitMemberCombats with the EXE's defaults for
// a NULL or non-positive value (unit-combat-server.md "Figure motion (4776)" M2, [C] the DB reader 0x4B8BF0). A move
// covers MoveRate x 64 world units per second (64 = the plot spacing, [C] 0x61D7D0 with the float at 0x9E0AA8) and ends
// within MoveRadius of its destination; a move whose destination lies within ShortMoveRadius is a shuffle (1450) at
// ShortMoveRate x 64 ([C] 0x6902C0).
struct CombatMotion {
    float move_radius = 3.5f;        // MoveRadius (default 3.5)
    float short_move_radius = 0;     // ShortMoveRadius (default: MoveRadius)
    float move_rate = 0.78125f;      // MoveRate, plots per second (default 0.78125: 50 world units per second)
    float short_move_rate = 0;       // ShortMoveRate (default: MoveRate)
    float turn_rate_min = 0.5f, turn_rate_max = 1.0f;   // TurnRateMin / Max, turns per second (max >= min)
    // 0685 (additive): TurnFacingRateMin / Max (default 15 / 20, max >= min; unit-combat-server.md M1 [C]); the server's
    // walking formations turn at the mid as radians per second (unit-server-scene.md 19.9 [I]); no fight code reads them
    float turn_facing_rate_min = 15.0f, turn_facing_rate_max = 20.0f;
    int reform = 0;                  // ReformBeforeCombat (0, 1, 2)
    float altitude = 90.0f;          // 4777 (additive): AttackAltitude (default 90, M1), world units: an aircraft's flight
    float attack_radius = 8.0f;      // 0743 (additive): AttackRadius (default 8.0, M1): half of stock's melee reach
    float shortRadius() const { return short_move_radius > 0 ? short_move_radius : move_radius; }
    float shortRate() const { return short_move_rate > 0 ? short_move_rate : move_rate; }
};
const float kMoveRateUnits = 64.0f;   // world units per plot of MoveRate ([C] 0x61D7D0)

// One member of a unit, as the choreography needs it.
struct CombatMemberArt {
    std::string member;              // ArtDefine_UnitMemberInfos.Type
    int count = 0;                   // figures of this member
    std::string domain;              // "Land", "Sea", "Air" ("" = Land)
    std::set<std::string> enable;    // ArtDefine_UnitMemberCombats.EnableActions words (empty = no Combats row:
                                     // nothing can be checked, the member cannot attack)
    bool victory = false;            // the member's machine takes 1800 on path 4 (0321 5.3: "it has 1800 enabled") [I]
    bool rush = false;               // RushAttackFormation set (DefaultCavalry, ChariotElephant): approaches by run
                                     // charge (1120) and strikes with charge attack (1140) [I: 0321 5.5]
    bool last_to_die = false;        // LastToDie: its figure is the protected survivor first (0321 13.4)
    std::vector<CombatWeapon> weapons;   // Index order; the first is the one used (Vs_City for a city target)
    CombatMotion motion;             // 4776 (additive)
    // 4777 (additive): whether the member's machine takes the anti-air request 1130 (0321 13.5): 1 yes, 0 no (the
    // submarines' 1_OMNI machine: the answer never plays, the fight holds to its limit as on stock), -1 not known (a
    // member that binds no 1130 clip then answers with its attack clip, as the ships' machines do).
    int anti_air = -1;
};

// A unit side's figures: members in member order (figure index = position in member order, 0041 P8) and the figures
// standing at the combat's start (sorted, distinct).
struct CombatUnitFigures {
    int32_t player = -1, id = -1;
    std::vector<CombatMemberArt> members;
    std::vector<uint16_t> standing;
    uint32_t figures() const;        // sum of the members' counts
    // 4776 (additive): where the standing figures stand at the start, world units (x[i], y[i] for standing[i]; empty =
    // not known: the approach then lasts CombatParams::approach). For a city side only the centre is read.
    std::vector<float> x, y;
    bool has_centre = false;         // the unit's root (or the city's plot centre)
    float centre_x = 0, centre_y = 0;
    // 4735 (additive): the heading the unit's formation stands in at the start (placement.h's yaw convention: radians
    // about +z, the figure facing its local -y; combatPositions sets it from the unit's facing). Without it no figure of
    // the unit turns before its fight (CombatParams::turn_first).
    bool has_facing = false;
    float facing_yaw = 0;
    // 4744 (additive): the figures the unit's placement draws, 0 .. drawn-1 (units::livingFigures of its damage before
    // the fight; Controller::combatFigures sets it). A unit created damaged is held with every figure (4736) while only
    // these are drawn. UINT32_MAX: not known (every standing figure is drawn). CombatParams::fight_drawn_figures.
    uint32_t drawn = 0xFFFFFFFFu;
    // 5528 (additive): where EVERY figure of the unit stands in its formation at the start, absent ones too (figure i in
    // slot i), world units; combatPositions fills it. Empty: not known. Read only for a figure that does not stand, by
    // CombatParams::walk_home_by_shape.
    std::vector<float> layout_x, layout_y;
};

// 5528 (unit-combat-server.md 18.136): how stock pairs a unit's figures with the slots of a layout. Both sets (the same
// count, world units) are moved so that the centre of their own bounding box (along the world's x and y axes) is the
// origin; all points of both stand in one list by their distance from the origin; from the farthest to the nearest, each
// point not paired yet takes the nearest free point of the OTHER set (of equals the lower index; two points at the same
// distance from the origin: the figures before the slots, then the lower index [I: stock's order of them is not known]).
// Returns the slot index per figure; empty when the counts differ.
// 5971: two distances that differ by `tie` world units or less count as equal, so that the rounding of the places at another
// spot of the map (a fight over the seam) does not change the pairing. 0, the walk home's: the distances as they are.
std::vector<int> pairByShape(const std::vector<std::pair<double, double>>& figures,
                             const std::vector<std::pair<double, double>>& slots, double tie = 0);
// The reform's: above what the rounding of float places can do to such a distance on a Huge map (4096 units out, about 0.0015),
// and well under 0.01: stock tells distances 0.010 apart (5591's riders at a turn of 240 degrees, recorded).
const double kPairTie = 0.002;

// 4776 (additive): one straight move of a figure in a fight (the approach run, a run charge or a shuffle).
struct FigureMove {
    int32_t player = -1, id = -1;
    uint16_t figure = 0;
    int32_t code = 1400;             // 1400 run, 1120 run charge, 1450 shuffle
    double t0 = 0, t1 = 0;           // seconds from the combat's start: leaves, arrives
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;   // world units
    // 4777 (additive): an aircraft's move (out to its target, back to its base) at its AttackAltitude: z0 / z1 the height
    // above its start at leaving / arriving (0 for a figure on the ground); `back` the flight home.
    float z0 = 0, z1 = 0;
    bool air = false, back = false;
    // 4735 (additive): a turn in place before the fight (CombatParams::turn_first): the figure stays where it stands
    // (x1, y1 = x0, y0) and its heading goes from yaw0 to yaw1 (the shorter way) over t0..t1, playing `code` (1400).
    bool turn = false;
    float yaw0 = 0, yaw1 = 0;
    // 0987 (additive; CombatParams::ship_stock_melee): a turn to a heading the figure keeps while it stands until its next
    // move (a ship's broadside), instead of facing its target
    bool keep_yaw = false;
};

// The clip timings of a member's action code: the clip's duration and the hit moments, seconds from the action's
// start (the Action triggers of the code's .ftsxml track; for a projectile or a city attack, the Transfer triggers).
struct ActionTiming {
    bool found = false;              // false: the member binds no playable clip for the code (4770's missing clip)
    float duration = 0;
    std::vector<float> hits;         // sorted; the Action triggers of the code's clip, or, when it has none, its
                                     // Transfer triggers (a projectile or a thrown torch: 6.4 of unit-controller.md)
    std::vector<int32_t> hit_ids;    // the trigger id of each hit (same order; empty = not known): the clip-instance
                                     // identity the trigger stream keeps (lead-0042, 4795)
    bool transfer = false;           // the hits are Transfer triggers: each lands after the weapon's flight
    std::string why;                 // when !found: the member, code and file
};
class CombatClips {
public:
    virtual ~CombatClips() = default;
    // The timing of `code` on member `member` of unit (player, id). Called once per member and code.
    virtual ActionTiming timing(int32_t player, int32_t id, const CombatMemberArt& member, int32_t code) = 0;
    // 4777 (additive): seconds the named hit effect plays (WaitForEffectCompletion holds the fight that long after the
    // hit); < 0 = not known (CombatParams::effect_wait is used). Stage A's effect player can answer it.
    virtual double effectDuration(const std::string& effect) {
        (void)effect;
        return -1;
    }
};

// Which figures die when a side has deaths planned (lead-0042 #7555).
enum class DeathPick : uint8_t {
    LastFirst,   // the last standing figures by index (the 0x4B4B80 order, unit-formations.md 7): the placement draws
                 // figures 0..m-1 and the damage rule removes from the last; the hit figure is chosen among these
    Targeted,    // any standing figure but the protected one may be the one hit (0321 13.4 as the EXE has it); for 4776
};
// Who plays victory at the end (0321 5.3: "its side's count at +0x34 is not above +0x2B84", read [I]).
enum class VictoryRule : uint8_t {
    OpponentKilled,   // only figures whose opponent unit is killed (the reading of the count test as "its side won")
    Always,           // every eligible survivor (the other reading; for comparison)
};

struct CombatParams {
    uint64_t seed = 0;               // the scene seed; the combat's draws are seeded with it, the seq and both units
    double step = 1.0 / 30.0;        // the choreography's clock step (the controller's h, unit-controller.md 13.1)
    double limit = 12.0;             // 0321 4.2 [C]
    double limit_air = 20.0;         // with an air figure of any participant (0321 4.2, 13.2 [L]; 4777)
    double death_cap = 3.0;          // a dying figure is removed after its 1200 clip or this many seconds (0321 5.3 [C])
    double approach = 1.0;           // seconds of run before a melee strike when the figures' positions are not given
                                     // (4776: with positions the run lasts its distance at the member's rate)
    float city_reach = 32.0f;        // 4776: a figure attacking a city stops this far from the city's centre [I]
    int victory_threshold = 25;      // victory when random(100) > this (0321 5.3 [C]: 74 of 100 values)
    int max_in_flight = 0;           // strikes under way against one participant at once (0 = as many as it needs);
                                     // the wave counts of 0321 5.1 are not read: a comparison knob [I]
    DeathPick deaths = DeathPick::LastFirst;
    VictoryRule victory = VictoryRule::OpponentKilled;
    // 4777 (additive): the special cases (unit-combat-server.md "Special cases (4777)"). Marks as there.
    double air_flight = 1.0;         // an aircraft's flight out (and the same back) when positions are not given [I]
    double city_strike_at = 0.5;     // a city's ranged strike: its volley leaves this long after the start [I]
    double city_flight = 0.6;        // ... and each shot lands this long after it leaves [I]
    double city_stagger = 0.1;       // ... the volley's shots this far apart [I]
    std::string city_effect, city_sound;   // the city strike's hit effect and sound names (the caller's, "" = none)
    double effect_wait = 10.3;       // a WaitForEffectCompletion hit holds the fight this long when CombatClips names
                                     // no duration ([L 0553]: the Nuclear Missile's end 10.1-10.4 s after its flash)
    bool unnamed_effect_holds = true;   // a WaitForEffectCompletion weapon without a HitEffect (the Atomic Bomb's dropped
                                        // bomb) holds the fight to its limit: stock's 20 s ([L 0553] 6 of 6; ticket 0560)
    bool ships_approach = true;      // a sea figure's melee attack moves to its target (4776's land rule); off: ships
                                     // strike from where they stand. On: 0557 n1-n3 within +0.82 / +0.73 / -0.07 s of
                                     // stock, off: -0.94 / -1.04 / -2.07 s (unit-combat-server.md 8.4) [I]
    // 4783 (W33, C2; combat-choreography.md 13.4 [C], 2026-11-20): every figure a landing strikes pays one owed hit of its
    // side, a death too, as the EXE's hit does; so a killed side's owed hit is paid by its first death. Off: the 4775
    // rule (an owed hit paid only by a landing with no planned death left), under which a lone striker's kill held to
    // the limit (unit-combat-server.md 18.2: the battleship's infantry kill, 12.00 s). A comparison knob.
    bool owed_paid_by_any_hit = true;
    // 4783 (W33, C1; combat-choreography.md 5.4 [C], 2026-11-20): a landing strikes as many figures as the EXE's hit does
    // (the weapon's VisKillStrength range on the target's figures; CombatWeapon::vis_kill_min / max), the aimed one and
    // the nearest others, as many as planned deaths are left. Off: one figure per landing (the 4775 rule), under which few
    // strikers killing a 14-figure unit held to the limit (unit-combat-server.md 18.2). A comparison knob.
    bool vis_kill = true;
    // 4733 (W36; combat-choreography.md 13.4 [C]): the last standing figure of the attacker or the defender is spared (only
    // hit, not killed) while the other side still has planned deaths unplayed or an owed hit open, as the EXE's hit spares
    // it; so a killed side keeps one figure to play the other side's deaths. Off: the 4775 rule, under which a side whose
    // figures all fell before any of its strikes landed left the other side's deaths unplayed and held the fight to the
    // limit (live W0-b, 4733: a 14-figure attacker owed 4-6 deaths, 0 played). A comparison knob.
    bool spare_last_figure = true;
    // 4737 (W39; research/02-exe-internals/exe-audio.md 13.3 [C], lead-0042 #9324): an attacking figure that approaches
    // run-charges (1120) whenever its member enables RunCharge, as the EXE's target step puts every attacking figure
    // farther than its MoveRadius from its target into the charge state 0xC (0x5C7100) with no rush test; with
    // AttackCharge it then strikes with 1140 and skips the combat-ready entry (1600). Off: the 4775 rule, run charge only
    // for a RushAttackFormation member (the swordsman then ran, entered 1600 and sent its FOOT_ALWAYS / FORTIFY_VOX per
    // figure; stock charged, W37's Tiny pair). A comparison knob.
    // 4743 (W46, MC #9883): OFF by default. Before charge_wait (below), with it on a charge's 1140 strike could be
    // requested of a figure whose machine is not in its run loop (the only state that takes 1140); the strike then never
    // played and the fight held to the 12 s limit (S15 on 26577625, Pathfinder on a barbarian Warrior; offline with one
    // long frame, unit-combat-server.md 18.13). The fix exists (charge_wait, W46/W48).
    // 4743 (W81, MC #11142 after W79's live sessions S26-S30, unit-combat-server.md 18.28, 18.28.1): ON by default again.
    // With charge_wait, S15's fight ends in 5.15 s (0 at the limit, every hold ended by OwnerEnd), and only charge_any
    // gives stock's run-charge vox in infantry melee; same-dice length cost melee -0.17 s, kill +0.26 s. Off is the 4775
    // rush-only rule (the default from 4743 W46 to W81).
    bool charge_any = true;
    // 4743 (W46, unit-combat-server.md 18.13): live (with the controller's feedback), a charging figure with AttackCharge
    // strikes with 1140 only once its machine takes 1140 (its run loop); it waits for that at most this long past its
    // charge's end, then stops in combat ready and strikes 1100. Negative: the 4737 rule (1140 at the charge's end
    // whatever the machine's state; a 1140 asked of a figure in combat ready never plays and the fight holds to the
    // limit). Self-timed runs (no feedback) are not affected.
    double charge_wait = 0.5;
    // 4733 (W36, form C of unit-combat-server.md 18.9): without positions, a melee attack's figures approach whatever
    // their weapon (the EXE's fight phase moves every attacking figure of a melee attack, 4776 M3 [C]), so they are
    // engaged and a melee defender can strike at them. Off: the 4775 rule (melee weapons only), under which an
    // attacker with a projectile weapon (HasShortRangedAttack: Great War Infantry, Marines, Paratroopers) stood still and
    // a melee-only defender (a Mamluk, a Knight) never found a target: the attacker's deaths held the fight to the limit
    // (live fe44, event id 120850). A comparison knob.
    bool unplaced_attacker_approaches = true;
    // 4735 (W45; unit-combat-server.md 10.11): before a fight whose figures stand (a ranged attack: both sides; a city's
    // volley: its target; a ship that strikes where it stands), a placed figure whose unit's heading (CombatUnitFigures::
    // facing_yaw) is more than turn_threshold off the direction to the opponent's centre first turns in place, playing
    // the run (1400), then goes on as before (combat ready, bombard defend). The EXE's phase 2 turns both sides (5.1 M3,
    // state 0xF [C]) at TurnRateMin + (TurnRateMax - TurnRateMin) x a fraction turns per second (M5 [C]); stock's figures
    // play their run and its loops about 0.1 s into every such fight (W37's Miles logs [L]). Read [I]: the fraction 0.5;
    // 30 degrees, half a facing step (a unit facing its target's hex direction needs no turn); the turn lasts
    // turn_min..turn_max seconds (a run shorter than turn_min crosses none of its sound triggers). The strike waits for
    // the turn, so these fights are longer by it, as stock's. Off: no turn (the rule before 4735). A comparison knob.
    bool turn_first = true;
    float turn_threshold = 0.5235988f;   // radians (30 degrees)
    double turn_min = 0.3, turn_max = 1.2;   // seconds
    // 4744 (W49; unit-combat-server.md 18.16): only the standing figures the unit's placement draws take part (index below
    // CombatUnitFigures::drawn). The EXE plans a fight's deaths over the figures its model shows: figures x damage % /
    // 100 minus the figures already out (combat-choreography.md 13.4, 5.4 [C 0321]); a unit the controller created
    // damaged holds every figure, so without this its undrawn figures stood, took planned deaths and were the riders'
    // first targets (W46's horseman kill of a Warrior at 50 damage: 10 standing for 5 drawn, 12 s offline; S15's
    // Warrior at 75: 10 standing for 2 drawn, live). Off: every held standing figure takes part (the rule before 4744).
    // A comparison knob.
    bool fight_drawn_figures = true;
    // 4745 + 4747 (W53; unit-combat-server.md 18.15, 18.15.1, 18.17): stock's phase 1, the reform, for every fight kind.
    // A participant (the attacker or the defender) whose members' ReformBeforeCombat (CombatMotion::reform) has its side's
    // bit (1 the attacker, 2 the defender) lays its formation out again around its own centre (CombatUnitFigures::centre,
    // else its figures' centroid), turned from its heading (facing_yaw) to face the opponent's centre; each standing
    // figure takes the nearest new slot (greedy, nearest pair first) and runs there at the 4776 motion (1400 run, or the
    // 1450 shuffle within ShortMoveRadius, x 64 world units per second; FigState::Reform), then plays its run stop (1440)
    // and stands (1000). No figure of either side looks, approaches or strikes (a city's volley waits too) until every
    // reforming figure has arrived and stopped: stock's phase ends when every living figure of both sides stands [C 0321
    // read, 18.15]; stock re-lays in place, not towards the opponent [L 18.15.1]. A reformed unit's figures face the
    // opponent and take no turn_first turn. Needs positions and the unit's heading (combatPositions); without them no
    // reform. [I]: the new layout is the figures' own start slots turned about the centre (the formation for the living
    // count is not re-derived); a figure nearer its slot than reform_min_move stands. Off: no reform (the rule before
    // 4745). A comparison knob.
    bool reform_first = true;
    float reform_min_move = 1.0f;    // world units
    // 5971 (unit-combat-server.md 18.151): stock's reform turns the unit from its plot to the opponent's plot, not to the
    // centre of the opponent's figures (34 of 34 recorded reforms within 0.3 degrees; the figures' centre lies up to 1.65
    // off), and pairs figures with the new slots as at the walk home, by pairByShape (365 of 365 figures; the nearest slot
    // first: 120) [L]. On (with reform_first): the reform aims at the opponent's root (CombatUnitFigures::centre; without
    // one the centre of its figures) and pairs so, points within kPairTie as far apart counting as equal, the figures
    // before the slots, then the lower index [I: stock's order of them is not known]. Off: byte for byte the rule before
    // 5971. A parity fix (D255); on by default, no host key.
    bool reform_stock_slots = true;
    // 4742 (W54; unit-combat-server.md 18.18): stock's walk home inside the fight. A surviving figure that finishes
    // without victory, of a placed participant (not an aircraft: 4777's flight home), more than walk_home_min_move from
    // its home runs there inside the fight: Done (0xB) with 1400 (the 1450 shuffle inside ShortMoveRadius, at the 4776
    // motion), then Reface (7) with 1000 at its arrival; the fight ends at the last arrival, so the run's loops are sent
    // before the fight's OwnerEnd and stop at it (D210). Stock walks each figure to its own home slot and refaces there,
    // the simulation ends just after the last arrival [C 0xB's end handler, L 18.15.1]; the victory branch does not walk
    // [C]. [I]: the home is the start slot of the survivor's rank (rank i of the participant's survivors in figure order
    // -> the start position of figure i: the slot the post-fight placement draws it in, as FightMotion's walk after the
    // end ranks them), not the figure's own slot (stock closes that gap outside the fight); the limit cuts a walk (the
    // after-end walk then finishes it). Off: Done with 1000 at once, the walk after the fight's end (the rule before
    // 4742). A comparison knob. 5069: walk_home_nearest (below, on by default) replaces the rank order by stock's pairing.
    bool walk_home = true;
    float walk_home_min_move = 1.0f;   // world units
    // 4748 (W59; unit-combat-server.md 18.21, MC #10313): a melee attack on a city strikes from where the attacking
    // figures stand. Stock's fight on a city (type 0: phases 1, 2, 4) moves no attacking figure: every rider of W52's five
    // recorded Lancer attacks on a city struck where it stood, first strike 0.03-0.83 s, whole 2.57-3.95 s [L 18.21]. So
    // an attacking figure (not an aircraft) whose target part is a city takes no approach: no run, no run charge, no move;
    // it is engaged and enters Ready (its 1600 entry, then the strike). Before 4748 it ran (or, a rush member, charged) to
    // within city_reach of the city's centre, played its run stop (1440) and its 1600 entry, and only then struck: the
    // Lancer fights ended 5.93-6.70 s (1.65x stock). Off: that approach (the rule before 4748). A comparison knob.
    bool city_in_place = true;
    // 4746 (W57; unit-combat-server.md 10.12; research/02-exe-internals/exe-audio.md 13.3 [C], the state setter): stock
    // requests combat ready (1600) for a waiting figure (state 2) only when its current request, or with none its last
    // action, is a movement (1400 run, 1450 shuffle, 1120 run charge), and then 1600 when its member enables Walk (1450),
    // else 1000; a figure that was not moving gets no new request (an idle defender waiting for its turn stays in its
    // idle clip). State 5 (ready to strike) always requests 1600, unchanged here. Before 4746 every figure put into Wait
    // requested 1600 (ready()), so route S's waiting defenders and attackers sent the 1600 clip's tier -1 FOOT_ALWAYS and
    // FORTIFY_VOX (W44's Tiny pair: about 10 fortify vox and 10 foot dirt per land fight, none on stock [L]). Applies to a
    // figure's first combat-ready entry only (a figure already combat ready after a strike keeps 1600 as its state's
    // request without a new one, as before). A waiting figure that then gets a target enters Ready with 1600 and strikes
    // when that entry is done (0321 5.3). Off: every waiting figure requests 1600 (the rule before 4746). A comparison knob.
    bool ready_after_move = true;
    // 4750 (W61; unit-combat-server.md 10.14): stock's phase-2 stance of a non-answering defender. Stock puts every figure
    // of a defender that does not answer (and every figure that cannot attack) into 0xE with 1280 at phase 5's start, as
    // route S does [C 18.14 / 18.15; L W52's 401 figures]; but its figures meet that request after phase 2's 0xF, which
    // requests 1450 (shuffle) for about 0.47 s [L 18.15.1]: the machine is then in its run loop (or combat ready), and
    // the 1280 request takes the machine's path-6 = 1 branch, the 1285 bombard-defend loop, which has no Sound trigger;
    // from idle (path 6 = 0) it plays the 1280 clip and its tier -1 FOOT_ALWAYS x2 and FORTIFY_VOX per figure (~32
    // one-shots per ranged fight offline, 10.12; none on stock's Tiny warrior [L 15.12]). So a defender figure that does
    // not answer or cannot attack, of a land member that enables Walk and BombardDefend and has a 1450 clip, whose last
    // request is not a movement already (a turn_first turn leaves the machine running), in a fight whose attacker is not
    // an aircraft (type 5's phase 2 not read), first requests 1450 (ActionKind::Walk) and defend_stance_s later 1280
    // (at least 0.15 s: the machine's start-run time). Ships (no Walk; their machines take no 1450 from idle), members
    // without Walk and air fights keep 1280 from idle, as stock's do as far as read. Off: 1280 at once (the rule before
    // 4750). A comparison knob.
    bool defend_from_stance = true;
    double defend_stance_s = 0.45;   // seconds (W52's ranged type-1 phase 2: 0.468 / 0.477 s [L 18.15.1])
    // 5050 (W65; unit-combat-server.md 18.22, 18.23) (a): stock's phase 1 ends at the LAST ARRIVAL of the reforming
    // figures (each goes 0xD -> 3 on arrival and the phase map moves on when every living figure stands in 3; the run stop
    // 1440 is the machine's own and is not waited for [C rule, L W52: phase 2 starts in the pass of the last 0xD exit]).
    // On: reform_first's phase 1 ends at the last arrival (the figures stand and request 1000 there, as before). Off:
    // it ends at the last arrival plus that figure's 1440 clip (the rule of 4745, before 5050). No effect without a
    // reform. A comparison knob; ON by default since ticket 5050 W74 (2026-11-22, MC #10667 / #10726, after W70's live
    // session, unit-combat-server.md 18.23.1, 18.23.2); off is the rule before 5050.
    bool reform_ends_at_arrival = true;
    // 5050 (W65; unit-combat-server.md 10.14 section 4, 18.23) (b): stock's phase 2 for the attacker. Stock's attacking
    // figures stand in 0xF, which requests 1450 (shuffle), for about 0.45 s before phase 5 (0.468 / 0.477 s ranged,
    // 0.406 s melee type 1 [L 18.15.1]); state 3 then requests 1600 (with Walk), which meets the machine in its run loop
    // with the shuffle selected: the stop-shuffle state (26, about 0.15 s) takes it to the combat-ready loop with path 6
    // = 1, without the enter-combat-ready clip (1600 with FOOT_ALWAYS / FORTIFY_VOX) [C census, 10.14]. On: an attacking
    // figure's first entry into Ready (5), when it has not moved (its last request is not 1400, 1450 or 1120), of a land
    // member that enables Walk and CombatReady and has a 1450 clip, in a fight whose attacker is not an aircraft, first
    // requests 1450 (FigState::Turn, ActionKind::Walk) for attack_stance_s, then 1600 and strikes attack_ready_s after it
    // (self-timed; live: when the controller says the machine takes the strike). Skips as 4750's: a figure already moving
    // (an approach, a charge, a turn_first turn), air, ships. A land member WITHOUT Walk or a 1450 clip (the Gatling gun,
    // cannon, artillery, machine gun crews: no Walk in VP's art [D census]) takes stock's phase 2 as a hold instead when
    // attack_hold_without_walk: FigState::Turn with no request for attack_stance_s, then 1600 from idle with its whole
    // entry clip before the strike (no live shortcut), as stock's crew plays the entry and then fires (W64's live S20:
    // stock's Gatling fires at 2.68 s after the combat-ready entry's sounds, route S at 1.47 s) [I for the hold: stock's
    // 0xF requests 1450, which such a member has no clip for]. Off: Ready requests 1600 at once and may strike when the
    // machine takes it (the rule before 5050). A comparison knob; ON by default since ticket 5050 W74 (2026-11-22, MC
    // #10667 / #10726, unit-combat-server.md 18.23.2).
    bool attack_from_stance = true;
    double attack_stance_s = 0.45;   // seconds (stock's phase 2, as defend_stance_s; at least 0.15: the start-run time)
    double attack_ready_s = 0.15;    // seconds: the stop-shuffle state's time to combat ready (10.14 [C census])
    bool attack_hold_without_walk = true;   // with attack_from_stance: the hold and the full entry for a member without Walk
    // 5074 (W162; unit-combat-server.md 18.26.4): stock's crew entry after a turn. Stock's attacking figures play phase 2
    // as 0xF (the run clip's sounds for a Gatling crew, 0.59-0.83 s [L W52's sampler]); a member without Walk then takes
    // state 3's 1000 (4746's rule), so its machine plays the run stop (1440) and goes idle, and the strike (10, 1180) from
    // idle enters combat ready through the whole 1600 entry clip (the Gatling's riflecock and fortify vox) before the
    // attack [L W158's stock sounds, 18.26.2]. Route S's turn_first turn is that 0xF; after it, ready() sent 1600 straight
    // to the run loop (5050 (b) skips a figure that moved), so the machine went to combat ready without the entry and the
    // crew struck 1.0 s after the turn, about 1.2 s before stock. On: at the end of a turn_first turn, an attacking
    // figure of a land member without Walk or a 1450 clip (attack_hold_without_walk's class), with CombatReady and a 1440
    // clip, of a fight whose attacker is not an aircraft, keeps its run in place until attack_turn_stance_s after the
    // turn's start when the turn was shorter (stock's 0xF), then requests 1000 and stands until attack_turn_stop_s or
    // its 1440 clip, whichever is longer; then it looks again and requests 1600 from idle, striking only after the whole
    // entry clip (no live shortcut). Off: 1600 at the turn's end (the rule before 5074), byte for byte. A parity fix, on
    // by default (D255: no player key).
    bool attack_entry_after_turn = true;
    // seconds from the turn's start to the stop: stock's crew runs 0.454-0.489 s in 0xF before its 1.0 s run stop
    // (W158's four stock Gatling fights: the run clip starts 0.096 s after Run, the entry clip at 1.550-1.585 s
    // [L 18.26.4]) less the 0.064 s by which route S's crew starts its run later after Run (its run triggers at 0.241 s
    // against stock's 0.177)
    double attack_turn_stance_s = 0.40;
    double attack_turn_stop_s = 0.0;   // seconds: the stand after the turn at least this long (0: the 1440 clip alone)
    // 5057 (W85, design W80 #11160, MC #11162; unit-combat-server.md 18.29, 18.29.1) (A): stock's riders strike as they
    // ride through. Stock's knights kill each Spearman figure as a rider reaches it in the run charge, ride on in the
    // 1120 loop and never play the run stop (1440) or the combat-ready entry (1600) before their hits [L 18.29]. On: a
    // rush member (RushAttackFormation) without AttackCharge whose charge (1120) ends at a target figure lands its hit at
    // the arrival (a landing with no attack clip, the 1120 left playing; the hit's code is 1120); it then takes its next
    // target: one ahead of it within its ShortMoveRadius of its line [I] it rides on to in the same 1120 (a move with no
    // new request) and lands on arrival again; else it stops (1000 from the run: the machine's run stop 1440, then idle)
    // and stands without a 1600 request, looking again after the 1440 clip. A re-charge lands on its arrival too. A
    // standing rider in reach of its target strikes 1100 at once only when the controller says its machine takes it
    // (live), else it enters combat ready (1600) first as before. [I, open until the live pair]: whether stock's hit is a
    // landing at arrival or a 1140 played from the run (the sounds fit the first, 18.29); the 1140 form would change only
    // Sim::rideLand (18.29.1). Off: today's route S (every rider stops, enters 1600, strikes 1100), byte for byte.
    bool rush_ride_through = true;
    // 5057 (B) (18.15 phase 3 [C], 18.29): in stock's fight type 2 (an attacker with no ranged member against a defender
    // with none: no Part::can_answer side, no air, a melee attack on a unit) the defender's figures do not strike before
    // the attacker's first landing (phase 3 ends there); they wait (no request) and look from that landing on. The wait
    // also ends when no attacking figure can still land (none approaching, charging, ready or striking). Off: the defender
    // strikes as soon as an attacker is engaged (today's route S), byte for byte.
    bool defender_waits_first_landing = true;
    // 5053 (W112, design W72; unit-combat-server.md 18.26 (d)) R2: a dying figure lasts the death clip its machine
    // plays. Stock's machines draw death A (1200) or B (2200) 50/50 (unit-controller.md 6.5) and a dying figure lasts
    // the clip drawn, up to death_cap [L 18.26 (b) R2]. On, with the controller's feedback (live, trigger_scene): the
    // first step the figure's machine plays ec 2200 (CombatFeedback::playingVariant) sets its removal to the dying start
    // plus min(death_cap, the member's 2200 clip); on 1200 it stays at A's length. Self-timed (no feedback) the core
    // draws A or B 50/50 at die() from a generator of its own (the fight's other draws are unchanged). Off: every
    // dying figure is removed after its member's 1200 clip (the rule before 5053), byte for byte. A comparison knob; on
    // by default (the MC's word, 2026-11-25: a parity fix back to stock's fight-end timing).
    bool death_by_variant = true;
    // 5053 R1 + R3: stock holds a fight's standing figures until every dying figure is removed (state 0x10), then
    // ends them; a non-answering land target leaves its bombard-defend stance with one shuffle [L 18.26 (b)]. On: the
    // end test also holds while any figure of the fight is Dying (the attacker's figures are not held: R4), and a
    // finished defender figure in Defend (1280) of a land member with Walk, BombardDefend and a 1450 clip (4750's test)
    // requests 1450 (FigState::Done, ActionKind::Walk) for end_stance_s, then refaces (Reface, 1000) before it counts
    // as ended; without Walk it ends at once. Off: the standing figures end in the step of the last landing (the rule
    // before 5053), byte for byte. A comparison knob; on by default (the MC's word, 2026-11-25, as death_by_variant).
    bool end_after_dying = true;
    double end_stance_s = 0.45;      // seconds: R3's 0x10 -> 0xB -> 7 (0.485 [0.070] s, n 26 [L 18.26 (b)])
    // 5059 (W100; design W96, unit-combat-server.md 18.36; lead-0042 GO #11696 / #11703): stock takes victory (0x12, 1800)
    // only for a member whose EnableActions carry the word Victory (the EXE's enable mask has it as bit 13; 0 of VP's 364
    // ArtDefine_UnitMemberCombats rows carry it), so stock plays no victory clip and no victory vox in VP [L 18.36: no entry
    // into 0x12 in two live samplers, no victory vox in any stored stock Miles arm; I: that 5.3's "1800 enabled" test reads
    // that bit]. On: victoryEligible also needs the member's enable word "Victory" (CombatMemberArt::enable); a survivor
    // without it ends Done with no victory draw. Off: eligibility by the machine's 1800 alone (CombatMemberArt::victory),
    // the rule before 5059, byte for byte.
    bool victory_needs_word = true;
    // 5067 S1 (W122, lead-0042 #12649 / #12652; unit-combat-server.md 18.29.3): stock's phase 2 of a type 2 fight (the
    // fights 5057 (B) calls type 2). Stock starts the attacker's charge (phase 3) only after phase 2: in W91's 24 sampled
    // type 2 fights phase 2 lasts 0.665 s [0.648-0.667] whenever phase 1 ended at once (22 of 24), so the charge starts
    // 0.699 s after the simulation in every Knight fight [L, 18.33's sampler re-read in 18.29.3]; the defender's figures
    // stand in 0xF meanwhile (W52's one type 2 sample [L]). On: in type 2, phase 2 starts when phase 1 ends (the reform's
    // end, or the first step) and lasts type2_phase2_s; no figure looks before its end; each defender figure of a land
    // member with Walk and a 1450 clip requests 1450 (stock's 0xF) at its start, the attacker's figures stand with no
    // request ("waits in 3"). [I]: whether stock's phase 2 is a fixed time or its slowest figure's turn (after
    // sp_warrior's 0.73 s reform it lasted 0.066 s; this rule gives 0.665 s there). Answered by 5186 [L]: the
    // defender's turn from the fight's start; type2_phase2_turn (below) times it. Off: no phase 2 in a charge fight
    // (route S before 5067), byte for byte. Off by default until the MC's word.
    bool type2_phase2 = false;
    double type2_phase2_s = 0.665;   // seconds [L W91 n 22: 0.648-0.667]
    // 5071 (unit-combat-server.md 18.46): with rush_ride_through, stock's riders strike again from their run. Stock's ride
    // pays only part of the defender's planned deaths (4 of 5, 6 of 7 [L W91's sampler]); every knight attack vox comes
    // after the ride with a sword swing and no run stop (1440) or combat-ready entry (1600) sound [L W101 S34, W79 S28].
    // Stock's strike state asks 1140 when the last action was 1120 and the member enables RunCharge (0321 5.2 state 10
    // [C]); the mounted machine takes 1140 straight from its run loop (17 -> 14, no stop) while 1100 from the run goes
    // through the whole 1440 stop and the 1600 entry [C: the machine as read, unit-controller.md 6.2]; the knight's 1140
    // clip carries the attack vox and the swing [C: its trigger file]. Under 5057 alone the ride landings paid every
    // planned death, the riders found no open need and stood: 0 rider attack vox (W147, 18.36.4). On: (1) a ride landing
    // never pays the defender's last planned death (nor do its extra struck figures): the rider whose arrival would pay
    // it strikes its reserved target with 1140 from its run instead; (2) a rider standing after its ride while the
    // defender still has a planned death or an owed hit open strikes the nearest standing defender figure with no
    // reservation (1140 from its run, riding on in its 1120 when out of reach; 1100 from combat ready after a strike);
    // a landing kills only a planned death (0321 13.4), so the deaths are those of 5057. Live, a run strike is asked
    // only when the controller's machine takes it (charge_wait at most at an arrival, then 5057's landing). Only rush
    // riders after a ride-through with a 1140 clip: every other fight is byte for byte the same. Off: 5057's rule.
    bool ride_strikes_while_held = true;
    // 5072 (W165; 18.29.3's T1, unit-combat-server.md 18.48): stock ends no rider of a type 2 fight while a figure of
    // the fight is dying. In W91's 24 type 2 fights the attacker's first release (0xB or 7) comes 0.020 s [0.000-0.034]
    // after the last dying figure's death is done [L 18.29.3 (1)], so the riders walk home after it, the fight ends at
    // their arrival and their run stop (1440, HORSE_FOOT) plays after End [L W151's stock arm: End + 0.15 s]. 5053's R1
    // hold (end_after_dying) leaves the attacker out (R4, read from the Gatling's crew), so route S's riders walked home
    // while the last figure fell and played that run stop at home 0.7-1.6 s before End [L W151's 5071 arms, 18.46]. On:
    // in a type 2 fight (the fights 5057 (B) calls type 2) the attacker's standing figures of a rush member are held
    // too while any figure of the fight is Dying (they keep their state and request, stock's 0x10) and are finished
    // (victory draw, walk home) in the step the last dying figure is removed; a rider still charging then rides on to
    // its arrival. While held, a rider stands: it neither looks nor strikes (stock's riders stand in 0x10 [L W91's
    // sampler, 18.29.3 (1)]). A rider home from its walk before the fight's end waits there
    // without a request and refaces (1000) in the fight's last step, so no run stop at home comes before the end (stock
    // [L]: W151's stock arms hear none before End although W91's sampler has riders reach 7 0.1-0.7 s before the
    // removal; stock's reason is open, 18.48 [I]). Foot attackers are 0849's (type2_foot_end_after_dying). Off:
    // the rule before 5072 (riders finished in the step of the last landing), byte for byte. A parity fix; on by default.
    bool type2_end_after_dying = true;
    // 0849 (W192; unit-combat-server.md 18.29.3 (1), 18.50): stock releases both sides of a type 2 fight together after
    // the last dying figure's death and removes the simulation at the last arrival home. W91's 24 type 2 fights [L,
    // server/evidence/0042/0849/w192/stock192.txt]: attacker minus defender release +0.000 to +0.034 s in every foot
    // fight, release -> removal 0.667 s [0.633-0.767], removal minus the last arrival +0.033. Route S finished a foot
    // attacker (no RushAttackFormation) at the last landing (5053's R1 hold leaves the attacker out, 5072 holds only its
    // riders), 0.817 s (median) before the defender's release at the last removal, so its walk window was 1.23 s on W91's
    // cases. On: in a type 2 fight the attacker's standing figures of a member without RushAttackFormation (not an
    // aircraft) are held too while any figure of the fight is Dying (they keep their state and request and stand: no
    // look, no strike, stock's 0x10; one arriving from a move stops in combat ready) and are finished (victory draw, walk
    // home) in the step the last dying figure is removed; no wait at home (5072's home_wait is the riders' run stop). Off:
    // the rule before 0849 (foot attackers finished in the step after the last landing), byte for byte. A parity fix; on
    // by default.
    bool type2_foot_end_after_dying = true;
    // 0743 (W137; unit-combat-server.md 18.44): stock's melee reach. Stock's target step (old build [C]) sends a melee
    // figure (no HasShortRangedAttack) whose target is a figure to strike (state 10) once its distance to that figure is
    // within the striker's AttackRadius plus the target's AttackRadius (8 + 8 = 16 world units by default), and keeps it
    // charging (0xC, 1120) only while it is farther; W91's live stock type 2 fights end their foot charges in a strike
    // 12-16 units from the nearest defender [L 18.44]. On: an attacking land figure of a member without
    // RushAttackFormation that approaches a target figure stops at that reach instead of MoveRadius (3.5), and takes as
    // its target the nearest of its candidates (stock's melee chooser 0x6F8DC0 [C]: the nearest opponent figure not yet
    // claimed, then the claimed ones; here among the figures the death rule allows, least struck first) instead of a
    // random one, so it strikes from where stock's does and no longer runs into the defender's formation (the owner's beta 4 report: melee
    // attackers move much further forward than in stock). Rush members (riders: stock sends them to the target's slots
    // and they ride through, 5057 (A)), aircraft, ships and city targets keep the rule before 0743. Off: byte for byte
    // the rule before 0743 (every approach ends MoveRadius short of its target figure). A comparison knob; on by default.
    bool melee_reach = true;
    // 5061 (W139, lead-0042 #13806; unit-combat-server.md 18.45): stock's phase 4 of a type 2 fight for the defender. From
    // the attacker's first landing on, stock's target step treats the defender's figures as the attacker's: W91's live
    // foot fights [L, re-read per figure in 18.45] send 8-9 of 12 defender figures into the run charge (0xC) 0.067 s after
    // the first landing, 109 charge spans in 12 fights, each ending 16.8 units (median) from the nearest attacker figure,
    // the two AttackRadius values of 0743's reach; figures already within it strike where they stand; a rush defender
    // does not step. On: in a type 2 fight (the fights 5057 (B) calls type 2), from the attacker's first landing, a
    // defender figure that answers, of a land member without RushAttackFormation (not a ship, not a flyer), with both
    // sides placed, (a) takes the nearest of its candidates as its target and runs to it as an attacker does under
    // melee_reach (stopping within the two AttackRadius values of the first standing attacker figure it meets, the
    // attacker's clip rule), then strikes; (b) without a strike to hold, it steps to that reach of the nearest standing
    // attacker figure that has made its approach and is not walking home, and waits there (combat ready), again whenever
    // that figure is out of reach by more than defender_step_slack, while a strike is still due. Off: the defender
    // strikes from where it stands, byte for byte the rule before 5061.
    bool defender_step = true;
    float defender_step_slack = 1.0f;   // world units [I: keeps a stepped figure from shuffling at its reach's edge]
    // 5073 (W197, design W194, ticket 5073 Design 1-10): stock's phase 3 of a type 2 fight for the defender of a mounted
    // attack. As the riders start their charge, stock lays the defender's figures out in two wings either side of the
    // riders' lane (a 12-slot table in the attack frame, the same in W91's 12 mounted fights within about 1 unit [L]);
    // every planned death but one takes bombard defend (0xE, 1280) [L 12 of 12; C the R-read: the figures on the riders'
    // paths], every other figure the nearest free slot, and it runs there (0xC, 1120) when the slot lies ahead along the
    // defender's facing, stopping within MoveRadius of it [C] (live 12.8-14.3 units short: the calibrated stop below
    // [L]); 2-4 runners per non-kill fight, forward median 3.5, p90 14.9 units [L]. Route S held them in Wait until the
    // first landing (5057 (B)). On: in a type 2 fight whose attacker has a rush member, both sides placed, in the step the
    // first rider enters its charge (1120): (b) the doomed figures but the last by LastFirst order (the lowest index: the
    // damage rule removes from the last) of land members with BombardDefend take Defend with 1280 (4750's stance first
    // when the machine is idle) and look again from the first landing; (a) every other standing land figure of a member
    // without RushAttackFormation that is not doomed takes a place of the table (rush_defender_makes_way_match; entries
    // 0..n-1 for a smaller unit [I]) and runs there (the attacker's clip rule: 1120 with RunCharge and its art, else
    // 1400; the 1450 shuffle inside ShortMoveRadius) when the place lies ahead along the defender's facing (to the
    // attacker's centroid) and its run, the distance less max(MoveRadius, rush_defender_makes_way_stop), exceeds
    // rush_defender_makes_way_min (cut to rush_defender_makes_way_max); it then waits as before (5057 (B)) and steps in
    // from the first landing (5061). Which figures stock runs is [I] (the R-read's path test is not ported: route S has
    // none). Foot attackers, cities, ships, flyers and ranged fights are unchanged. Off: byte for byte the rule before
    // 5073. A parity fix; on by default (D255: no player key).
    bool rush_defender_makes_way = true;
    // 5073 step 2d (W201, unit-combat-server.md 18.55; replaces W198's step 2b pick: same side 0, ahead 0, stop 20): the
    // defaults below are the pick on the LIVE facings of the 4779 cases (every unit created at facing 2, the defender 120
    // degrees off its attacker; there route S's figures start where stock's do per index [L]) against W91's stock runs
    // [L]: own index, the same-side test (stock's best single predictor of who runs [L, 8 non-kill fights]), a place up to
    // 1 unit behind counts as ahead, stop 14, runs cut at 19.5 (stock's longest run). Every death equals the knob-off
    // arm's at all six defender facings; W198's pick lost kn_kill's attacker death with the defender turned 60 degrees.
    // _stop: world units short of the place (stock's live stop against stock's own starts [L: 13 of 30 runs, 12.8-14.3]).
    float rush_defender_makes_way_stop = 14.0f;
    float rush_defender_makes_way_min = 1.0f;     // world units: a shorter run is not made (reform_min_move's) [I]
    // _match: 0 = the nearest free place in figure order (W197's first form), 1 = the place of the figure's own index
    // (stock's phase-3 target of figure i is entry i of the table in all 12 live fights [L W91, p3layout]), 2 = the
    // pairing of the figures with the free places with the least longest distance (5069's leastLongest).
    // _ahead: the place must lie more than this far ahead of the figure along the defender's facing (0: ahead at all;
    // -1: a place level with the figure within 1 unit counts too).
    // _same_side: 1 = a figure runs only when its place lies on its own side of the riders' lane (the defender's
    // facing through its centroid) [L W201: stock's runners, 8 non-kill fights]; 0 = either side.
    int rush_defender_makes_way_match = 1;
    float rush_defender_makes_way_ahead = -1.0f;
    int rush_defender_makes_way_same_side = 1;
    float rush_defender_makes_way_max = 19.5f;   // world units: a longer run is cut to this length (0: no cut) [L: 19.5]
    // 5069 (W177; unit-combat-server.md 18.50): stock's survivors walk home to the nearest place of their unit's
    // formation. W91's live sampler [L, re-read in 18.50] records each figure's target: at the release stock writes the
    // target of every survivor of a side at once, a fresh layout of the survivors' places, and the pairing of survivors
    // to places is close to the one with the least longest walk (stock's longest walk 33.9 / 19.6 units median for the
    // foot attacker / defender against 31.4 / 19.2 for that pairing; 4742's rank order walks further). On (with
    // walk_home): at a participant's first walk home its survivors (not Dying / Removed) are paired, once, with the m
    // places 4742 uses (place r: the start slot of the standing figure whose index is r, r < m; a missing index is the
    // survivor's own start slot, 4742's gap rule): the least longest distance, then the least total, a survivor of
    // another member than place r's figure only when no pairing avoids it; every later walker of the participant takes
    // its entry. Each place is taken once; the walk, its stop on the place and its reface are 4742's. The pairing goes
    // into CombatResult::homes, and FightMotion's walk after the end takes the same places. Off: rank i of the survivors
    // -> place i (4742), byte for byte. A parity fix; on by default.
    bool walk_home_nearest = true;
    // 5508 + 5507 (W352; unit-combat-server.md 18.121): stock's survivors walk home to their start slots TURNED with the
    // unit to face its opponent, about the unit's centre, for the defender and the attacker [L 5183, W91, W348's 12
    // fights: the targets at state 7 fit the start slots rotated by the unit's turn, rms <= 1.4 units], and the unit keeps
    // that turned heading after the fight [L W348: nothing moves or turns from +0.2 to +12 s after EndCombatSim]. On (with
    // walk_home_nearest): homeTable's places are the start slots turned about the participant's centre (its root, else
    // its start-slot centroid) by d, the turn from its heading to the bearing of the opponent's centre (its root, else its
    // start-slot centroid), rounded to a whole facing (60 degrees: adjacent plots are a whole facing apart) [I: beyond an
    // adjacent melee]; the pairing is 5069's without its member rule (stock's survivors take turned places of other
    // members' figures [L]); the turn goes into CombatResult::turns, FightMotion faces a refaced figure that way, and the server
    // draws the unit at the turned facing until its next move. Not for a participant without a heading or a turn of 0,
    // nor by itself for a ranged fight or a side that re-laid its formation in phase 1 (reformFirst): 5591's switches
    // below. Off: the start facing's slots, byte for byte. A parity fix; on by default.
    bool walk_home_turned = true;
    // 5528 (unit-combat-server.md 18.136): the walk home's pairing is stock's own, pairByShape, for riders and foot
    // [C: static-read.txt 4; L: 1664 of 1666 recorded foot survivors' places; 5069's least longest 1131]. On (with
    // walk_home_nearest): homeTable pairs the survivors, where they stand, with the same places as before (5508's turn
    // included) by it, across members; a place whose figure is absent is that figure's own place in the formation
    // (CombatUnitFigures::layout_x), not the walker's start slot. A participant with a place not known pairs as with the
    // switch off, and so does a side that can answer at range and has played no death: stock does not pair it and its
    // figures stay [C static-read.txt 4; L w209u, w213u, w215u, 5591]. Off: byte for byte the rule before 5528. A parity fix (D255); on by default, no host key.
    bool walk_home_by_shape = true;
    // 5591 + 5968 (unit-combat-server.md 18.133, 18.137): a side that re-laid itself before the fight (reformFirst: archers,
    // gun infantry, tanks, the Spearman kind) stays on that line in stock: nobody moves after the last strike when nobody
    // fell (19 of 19 volleys, 1 of 1 melee), else the survivors take places 0 .. m-1 of the RE-LAID layout (24 of 24) [L].
    // Main ran it back to its start slots and turned it away again. On (with walk_home_nearest and walk_home_turned, ranged
    // fights too): homeTable's places are the start slots turned by the reform's own angle about the reform's own centre,
    // and that angle goes into CombatResult::turns. Not for a turn of 0.05 rad or less (it faced its opponent already), nor
    // in a fight with a city, a ship or an aircraft on either side (no record). Off: byte for byte the rule before 5591. A
    // parity fix (D255); on by default, no host key.
    bool walk_home_relaid = true;
    // 5591 (unit-combat-server.md 18.133): the DEFENDER of a ranged fight between two land units walks home to its start slots
    // turned to face the shooter, whether it lost a figure or not, by the exact bearing from root to root (a target of a
    // ranged attack may stand off the line) [L: 18 of 18 in line, 12 of 12 off it]. On (with walk_home_nearest and
    // walk_home_turned): homeTurn gives it that turn; within 0.05 rad of a whole facing exactly that, and none within 0.05 of
    // the heading it has. Not in a fight with a city, a ship or an aircraft (no record). Off: byte for byte the rule before
    // 5591 (the start slots as they are). A parity fix (D255); on by default, no host key.
    bool walk_home_turned_ranged = true;
    // 5968 (unit-combat-server.md 18.137): a side that can shoot (Part::can_answer), did not re-lay itself and has lost nobody
    // when its first figure finishes is not paired with places in stock: its figures stay where they fought [C; no recorded
    // fight of this kind]. Main walked them to their turned slots. On (with walk_home_nearest): no figure of such a side
    // walks home inside the fight and the unit gets no turn; the target of a ranged attack too, before
    // walk_home_turned_ranged. Not in a fight with a city, a ship or an aircraft. Off: byte for byte the rule before 5968. A
    // parity fix (D255); on by default, no host key.
    bool walk_home_shooter_stays = true;
    // 5561 (W354; unit-combat-server.md 18.123): stock's melee figure strikes when it is within the two AttackRadius values
    // of ITS target, the chooser's nearest unclaimed figure (18.44 [C]); it runs past a nearer figure another attacker has
    // claimed [L 5183: 4 of 14 phase-3 strikes stand 9.4-14.0 from such a figure, 14.3-15.8 from their own target, claimed
    // in 4 of 4]. melee_reach cuts a run at the first standing opponent figure it reaches, so against a defender turned
    // away (one or two figures standing out 19-21 units forward) every route S striker stopped at the claimed corner
    // figure, 34-36 forward against stock's 24-30, and the defender stepped out to them. On (with melee_reach): an
    // attacking figure's strike approach (its own claimed target; not 5068's step, not 5061's step-in, not a defender) is
    // not cut by a standing opponent figure that another figure claims (Fig::strikers, the mover's own claim aside); its
    // target and every unclaimed figure still cut it. Off: byte for byte the rule before 5561. A parity fix; on by default
    // (D255: no player key).
    bool reach_cut_unclaimed = true;
    // 5596 (W357; unit-combat-server.md 18.125): stock's striker reaches its OWN target: every phase-3 strike of 5183's
    // record stands within the two AttackRadius values of the figure it aims at (27 of 27, 7.5-17.2 units [L]), 9 of them
    // nearer to another standing figure, and the struck figure dies (26 of 27 [L]); stock's chooser takes the nearest
    // standing figure not yet claimed (18.44 [C]; the first striker of every fight [L 6 of 6], a later one not always [L]).
    // Route S aimed at a doomed figure (LastFirst: the rear) and melee_reach cut the run at the first unclaimed figure it
    // reached, so against a defender turned away its strikers stopped 16 from a corner figure that was nobody's target
    // (0 of 24 within their own target's reach at kD 1 / 5 of 5186's geometry). On (with melee_reach, in a fight of 5190's
    // stock waves: without the waves' restrikes a doom that cannot move is never struck, 5183's scan with
    // melee_stock_waves off ran to the limit): an attacking figure
    // that melee_reach runs up (not 5068's step, not 5061's step-in, not a defender) (a) takes the nearest standing
    // figure among the least claimed as its target, the doomed or not (the protected survivor and a rider-marked figure
    // still aside), (b) its strike approach is cut only by that target's reach, and (c) under DeathPick::LastFirst its
    // hit on an undoomed figure (not rider-marked, not LastToDie, not spared) takes the doom of the last doomed figure by
    // index that no striker aims at, no rider marked and that is no LastToDie figure, so the struck figure dies and each
    // side's count of deaths is unchanged; without such a figure nothing moves (the doomed figure dies, as before).
    // Off: byte for byte the rule before 5596 (with reach_cut_unclaimed's cut). A parity fix (D255); on by default,
    // library only, no host or player key.
    bool striker_own_target = true;
    // 5068 (W176; unit-combat-server.md 18.49): stock's phase 3 of a type 2 fight for every attacking figure. W91's live
    // foot fights [L, read per figure in 18.49] send all 12 attacking figures into the run charge (0xC) at the phase-3
    // start; the 4-5 per fight that strike before the first landing end at the two AttackRadius values of the nearest
    // defender figure (0743's reach), the others are about one rank behind them at the first landing (27.2 units from
    // the nearest defender figure, median; their charge stops with an own figure 9.7 units in front) and close to the
    // reach in phase 4 (16.4 at the walk home). Route S moved only the figures holding a strike (18.44 "Also not here").
    // On: in a type 2 fight, an attacking figure of a land member without RushAttackFormation (not a ship, not a flyer),
    // in a melee attack with both sides placed and melee_reach on, that gets no strike to hold steps toward the nearest
    // defender figure no striker or other stepping figure aims at (else the nearest standing one; stock's chooser 18.44),
    // as 5061 (b) does for the defender: to the reach plus attacker_step_rank until the attacker's first landing, to the
    // reach from attacker_step_close_wait after it, again whenever the nearest standing defender figure is out of that reach by more than
    // attacker_step_slack, while a strike is still due. Riders, ships, aircraft, ranged attacks, city targets and type 1
    // fights are unchanged. Off: byte for byte the rule before 5068 (only the figures holding a strike move).
    bool attacker_step = true;
    float attacker_step_rank = 10.0f;   // world units [L 18.49: one rank behind the strikers until the first landing]
    float attacker_step_slack = 1.0f;   // world units [I: as defender_step_slack, its own so that 5061's is not read]
    // s from the attacker's first landing before a figure without a strike closes in to the reach: the defender steps first
    // (stock's defender figures charge 0.03 s after the first landing, the attacker's reach 17 units of a defender figure
    // 0.30 s after it, median [L 18.49]; a 10 unit close-in at run speed lasts about 0.2 s). 0: at once, which left the
    // defender's step-in less to do (5061's defender strike p95 12.0 -> 11.5 on W91's cases, 18.49)
    float attacker_step_close_wait = 0.1f;
    // 0883 (unit-combat-server.md 18.57): stock's attacking figures keep their ranks when they close in. At the walk home
    // W91's live foot fights [L] have 64 of 113 walkers with an own figure 9.8 units (median) in front, within 60
    // degrees of the way to the nearest defender figure, and 47 of 113 more than 20 units from that figure; route S's
    // close-in after the first landing put every figure at the reach (16.0 units, 8 of 124 with an own figure within 12
    // in front), so the survivors left from one line and the side's longest walk home was 46.5 units against stock's
    // 34.5. On (with attacker_step): after the first landing a figure without a strike that has a standing own figure
    // (not walking home) within attacker_step_hold_ahead in front, within 60 degrees of its way to the nearest standing
    // defender figure, keeps the reach plus attacker_step_rank, as before the first landing. Off: 5068's close-in, byte
    // for byte. A parity fix; on by default.
    bool attacker_step_hold = true;
    float attacker_step_hold_ahead = 14.0f;   // world units [L: stock's own figure in front, median 9.8, p75 13.3]
    float attacker_step_hold_cone = 60.0f;    // degrees either side of the way [L: stock's stops, 18.49]
    // 5063 (W187; unit-combat-server.md 18.38, 18.51): a city defender answers a melee attack with its own volley. Stock
    // fires the defending city owner era's CITY_BOMBARD_* VisEffect at the attacker's dying figures, one volley, at a
    // class-fixed time 0.63-0.73 s before the attacker's throw; the deaths fall at its landings, before the throw; a
    // ranged attack gets none [L 18.38]. On, with city_effect named (the caller's: the defending owner's era bucket) and
    // the attacker's deaths planned: when part 0's first strike on the city starts (the strike's request; live its clip
    // starts later), city_answer_delay after it, the city's centre launches one shot per planned death still open
    // (city_stagger apart, each landing city_flight after it leaves, through CombatResult::launches as 0742's volley),
    // and each landing kills one; the attacker's first hit on the city then kills only the deaths no answer covers (it
    // fires the answer first when it comes before it). A ranged, air or nuclear attack, a figureless attacker, no
    // planned death or an empty city_effect: no answer. Off: byte for byte the rule before 5063 (the deaths at that hit).
    bool city_answer = true;
    double city_answer_delay = 0.0;   // s after part 0's first strike start on the city [I: 18.51; the live pair's knob]
    // 0886 step 2 (W202; unit-combat-server.md 18.54): stock's types 1 and 4 for an attacker that can answer. Stock types
    // a melee fight by its sides' HasShortRangedAttack members (18.15 [C]); with one on the attacker's side (type 1: the
    // defender has one too; type 4: it has none) the attacker's figures strike from where they stand in phase 5, with no
    // approach state [C 18.15], seen live: 23 of 23 type 1 melee attackers did not move [L 18.15.1], and the Iron
    // Chariot (VP's melee chariot with the ranged chariots' art) shoots from its own plot while the defending Warriors
    // run to it, their first run charge sound 1.31-1.35 s after RunCombatSim, before the chariots' first shot at
    // 1.88-1.91 s [L impl-0886's Miles log, ticket 0886]. Route S ran such an attacker up to the defender under
    // melee_reach, and the Iron Chariot's re-approaches of no length held every fight to the 12 s limit (the owner's
    // "runs in place"). On, with melee_reach and positions: an attacking figure melee_reach would run up (a land member
    // without RushAttackFormation in a melee attack on a unit, not air) of a side with Part::can_answer makes no
    // approach and strikes from where it stands (the reform still re-lays it in place); in type 4 (the defender cannot
    // answer, land sides) the defender's land figures without RushAttackFormation come to it from their first look, as
    // defender_step's figures do in type 2 (the run to the two AttackRadius values of the nearest attacker figure, then
    // the strike; without a strike the step-in), whatever defender_step says. Type 1 defenders strike from where they
    // stand, as before. Off: byte for byte the rule before 0886. A parity fix (D255); on by default.
    bool answerer_holds = true;
    // 0972 (W204; ticket 0972's research: stock's seven city melees measured by W91's sampler, laptop job
    // 20261130-052707-ee0d): stock's class timing of a melee attack on a city. Stock's attacking figures stand in phase
    // 2's 0xF for 0.63 s (the Swordsman's and the Spearman's NULL TurnRate rows: a floor) or 0.86 s (the Horseman's
    // TurnRateMax 0.75), then enter the strike state together with the city's figures, and the city's volley leaves then,
    // about 0.17 s before the attack clip starts; a reforming attacker's figures (0xD) each start their run 0.22 s after
    // phase 1 begins [L]. On, for a melee attack on a city (part 1 a city, not ranged; part 0 not a city or an aircraft):
    // (1) 5050 (b)'s attacker stance lasts city_stance_s / min(1, TurnRateMax) instead of attack_stance_s [I: the
    // TurnRate scaling fits one facing]; (2) 5063's answer is due when that stance ends (city_answer_delay after it), not
    // at the strike's start; (3) the attacker's reform runs (4745) start reform_start_s after the phase starts. Off: byte
    // for byte the rule before 0972. A parity fix (D255); on by default.
    bool city_stock_timing = true;
    double city_stance_s = 0.65;    // stock: 0xF 0.631 s + two frames to the strike entry (0.665-0.698 s from phase 2)
    double reform_start_s = 0.22;   // stock: each 0xD ends at 0.22 s + distance / (ShortMoveRate x 64) (8 figures)
    // 0985 (W210; unit-combat-server.md 18.61: three stock Spearman runs, 36 figures, from 0972's recorded tables): a
    // figure that reformed (0xD) on a city leaves 0xF city_reform_stand_s after its OWN arrival (0.595-0.601 s, 35 of
    // 36), whenever its 0xF began, and every figure enters the strike state together at phase 2's end, so the early ones
    // stand combat ready and attack at once (the attack clip about 0.02 s after the strike entry) [L]. On, with
    // city_stock_timing, for a part 0 figure of a reform on a city (a figure that did not move counts as arriving
    // reform_start_s after the phase began, stock's formula at distance 0): its 5050 (b) stance ends (1600) at
    // max(the stance's start + 0.15 s, its arrival + city_reform_stand_s), and its strike waits for the common stance's
    // end (city_stance_s, where 5063's answer is due), so it strikes there once its stop-shuffle (attack_ready_s) is
    // over. Off: byte for byte the rule before 0985. A parity fix (D255); on by default.
    bool city_reform_strike = true;
    double city_reform_stand_s = 0.60;   // stock: 0xF ends 0.600 s (0.595-0.601) after the figure's 0xD end
    // 5077 (W206 / W207; unit-combat-server.md 18.59): stock's riders leave their run by the shuffle. Stock's per-figure
    // request sender holds a stand request (1000, 1600) of a figure that has not reached its facing and, when the
    // figure's last sent request was a run (1400) or a run charge (1120) and its member enables Walk, sends 1450 (the
    // shuffle) in its place; the mounted machine switches its run loop to the shuffle (0.20-0.23 s), the held stand
    // request then goes out and the machine leaves by the silent stop-shuffle (no 1440, no 1600 entry); the teardown sends
    // every request still pending at once [C the sender and the teardown, build 4390913; L W206's stock row S34 u0,
    // 2026-11-30]. So stock's rider home early shuffles in place and stands (no held gallop), and no rider plays its run
    // stop at the line before End; only the last rider home (snapped in the simulation's last frame) leaves its run by the
    // 1440 after End. On: in a type 2 fight, an attacking rider (a rush member, not a flyer) whose member enables Walk and
    // has a 1450 clip, asked to stand while its last request is 1400 or 1120 (5057's stop after a ride, 5071's stop after
    // a held ride-on, the walk home's arrival), requests 1450 and keeps the stand request pending; the pending request is
    // sent rider_stand_switch_s later (live: once the controller says the machine plays the shuffle and takes the request,
    // rider_stand_wait_s at most after that), and a rider stopping at the line looks again attack_ready_s after it (the
    // stop-shuffle, not the 1440). A walk home's arrival takes its shuffle after the step's end test: a rider home in the
    // fight's last step refaces with 1000 straight from its run (stock's teardown), and the end sends every pending
    // stand request. 5072's home wait gives way to it (stock answers the open item of 18.48). Off: byte for byte the rule
    // before 5077. A parity fix (D255); on by default.
    bool rider_stand_by_shuffle = true;
    double rider_stand_switch_s = 0.20;   // s: stock's switch of the run loop to the shuffle, 0.20-0.23 s [L W206]
    double rider_stand_wait_s = 0.50;     // s: live, the longest the core waits past the switch for the machine [I]
    // 0989 F1 (W212; unit-combat-server.md 18.64, the cause in 18.64.1): stock's phase 3 of a rider fight ends
    // when its LAST rider stands at its line. In all 16 sampled stock Knight fights [L W208 S34 u0, W91 x2] phase 4 (both
    // sides strike) starts one frame after the last attacking rider enters state 3 at its line, 0.40-1.03 s after the
    // ride's first death; foot fights end phase 3 at the first landing (14 / 14). Route S ended it at the first ride
    // landing (5057 (B)'s att_landed_), so the defender struck and the riders struck again (5071's 1140) while riders
    // still charged. On: in a type 2 fight whose attacker has a rush member without AttackCharge (rush_ride_through on),
    // a ride landing no longer ends phase 3; it ends in the first step in which a rider has entered its charge and no
    // living rush figure of the attacker is in Charge or Approach (another landing of the attacker still ends it, as
    // before). Until then a rider whose landing would pay the defender's last planned death neither lands nor strikes
    // (it stops, its target stands), no rider strikes again (5071's heldStrike) and a rider that has ridden does not
    // look again (stock's riders wait in 3). Every reader of the phase's end (5057 (B), 5061, 5068, 5073 (b)) takes the
    // new end. Foot fights and the other types are unchanged. Off: byte for byte the rule before 0989. A parity fix
    // (D255); on by default.
    bool rush_phase3_to_lines = true;
    // 0989 F2 (W212; unit-combat-server.md 18.64; server/evidence/0989/stand-riders.txt, 74 riders of 16 stock Knight
    // fights [L]): stock's rider stands before it runs (OnlyTurnInMovementActions 1 on every rush member: it turns only
    // inside its movement action). Its charge move starts 0.634 s (median; 0.565-0.706, n 74) after phase 3 starts,
    // whatever its turn (the charge way 0-15 degrees off the attack); its walk-home move starts 0.27-0.30 s after its
    // release when it walks on straight and up to 0.80 s when it turns about (0.50-0.80 s at 157-180 degrees; r 0.90).
    // On, for a rush figure of a type 2 attacker (a land member, not a flyer): (a) a charge requested in look() while
    // phase 3 is open, from a stand (its last request not 1120, 1400 or 1450), keeps its 1120 request at once but its
    // move starts rider_run_stand_charge_s later; (b) its walk home (4742) keeps its 1400 at once but its move starts
    // max(rider_run_stand_walk_min_s, angle / (360 degrees x the member's mid TurnRate)) later, the angle between its
    // last move and its way home, the mid TurnRate TurnRateMin + 0.5 (TurnRateMax - TurnRateMin) (4735's M5 reading)
    // (stock's stands within 0.074 s on average). The drawn heading still snaps at the move's start [I: no turn leg].
    // Off: byte for byte the rule before 0989. A parity fix (D255); on by default.
    bool rider_run_stand = true;
    double rider_run_stand_charge_s = 0.634;    // s [L n 74: median 0.634, 0.565-0.706]
    double rider_run_stand_walk_min_s = 0.30;   // s [L: 0.266-0.300 for the riders that walk on straight]
    // 5576 (unit-combat-server.md 18.131; 18.130 (5); render/evidence/0042/5540/stand-stock.txt, 91 riders of 20 stock
    // Knight fights [L]; render/evidence/0042/5576/): stock's rider stands by its TURN, not one time: its move flag comes
    // 10 + ceil((turn - 2.74) / 6.69) steps after phase 3 starts (88 of 91 riders exact), turn = the angle in degrees from
    // the unit's facing to the rider's ride (start -> ride end), and its ride begins one step before that flag (54 of 54
    // riders [L]). Route S stood every rider rider_run_stand_charge_s (19.02 steps) and began each leg of a ride at the
    // step that landed the pick before it, so its riders reached their lines up to 2 steps late (18.130 (5)). On, for a
    // rider whose first ride F2 (a) stands, in a fight decideSlots laid out on 5517's table (the attacker's facing known,
    // rider_slots_formation): (a) its move starts rider_stand_by_turn_base_steps + ceil((turn -
    // rider_stand_by_turn_offset_deg) / rider_stand_by_turn_deg_per_step) steps after its 1120 request (n - 1 of the
    // fitted n); (b) each later leg of its ride starts where the leg before it ended in time (the rider passed its pick
    // then), not at the step that landed the pick, and a leg that ends within the step that landed it is over in that
    // step (its pick lands, or the rider stands at its line, then); (c) a leg counts as ended in a step that lies within
    // rider_stand_by_turn_arrive_tol_s of its end (float places make a ride of k whole steps a hair longer); and 5519's
    // first striker (rider_spare_first_strike) is the rider that stood at its line in the earliest step (ties the lower
    // index), no longer the shortest ride. Any other fight or rider: F2 as before. With rider_run_stand off it is not read.
    // Off: byte for byte the rule before 5576. A parity fix (D255); on by default (library only, no server key).
    bool rider_stand_by_turn = true;
    double rider_stand_by_turn_base_steps = 9.0;      // steps [L fit: 10 - 1, 18.130 (5)]
    double rider_stand_by_turn_offset_deg = 2.74;     // degrees [L fit, 5540]
    double rider_stand_by_turn_deg_per_step = 6.69;   // degrees per step [L fit: 6.33-6.69 name the same 88 of 91]
    double rider_stand_by_turn_arrive_tol_s = 5e-4;   // s (0.015 step) [I]
    // 0989 F3 (W212; unit-combat-server.md 18.64; server/evidence/0989/p4moves989.py over the three stock records [L]):
    // stock's riders strike phase 4 from where they stand. 61 of 74 stock riders do not move between phase 4's start and
    // their release, no rider sends a 1140, and the first rider 1100 goes out 0.033-0.067 s into phase 4 (W208's 4 / 4).
    // Route S's riders re-charged after the F1 gate (moveTo's MoveRadius 3.5 reach) and struck 1140 on arrival. On, with
    // rush_phase3_to_lines in its fight and after its gate: a rush figure of the attacker (not a flyer) whose target
    // stands within the two AttackRadius values (0743's reach) makes no move and strikes from where it stands (offline
    // at once with 1100, live as 5057 (A)'s standing rider: when its machine takes the strike, else combat ready first);
    // 5071's held strike takes the same reach. A rider outside it keeps the rule before (the re-charge; 5350: it stands
    // instead, rider_stands_out_of_reach below). Off: F1 / F2 as
    // before F3, byte for byte. A parity fix (D255); on by default.
    bool rider_strike_in_reach = true;
    // 5350 (unit-combat-server.md 18.101; 18.75 gap (h); server/evidence/0042/5350/): stock's riders do not re-charge in
    // phase 4. In the two request-sampled stock records (w208u, w212u: 8 Knight fights, 36 riders) no rider asks 1120 or
    // 1140 between phase 4's start and its release [L]; a rider whose target stands out of its reach stands combat ready
    // (1600) where it is and looks again (w208u kn_kill_b r0: 18.3 units from the last defender figure, 1.27 s in
    // states 1 / 2, no move, no strike [L]). Route S's F3 rider out of reach kept the rule before F3: a re-charge (1120)
    // to its target and, for a rider without AttackCharge, 5071's run strike (1140) on arrival, a clip with no hit
    // trigger (5121 lends it 1100's moment); after it the rider's stay run (5088 F5) turned about with F2's 0.8 s walk
    // stand (kn_kill_b on the live facings, 18.95 (7)). On, read only while rider_strike_in_reach is on, for an F3 rider
    // (after the F1 gate), standing (its last request not its ride's 1120: a rider still in its run keeps 5071's strike
    // from the run), whose look() would re-charge (1120) to a target out of the two-AttackRadius reach: no move; it
    // releases the target, stands combat ready (Wait; no new request when it already is) and looks again in the next
    // step, striking 1100 once a target stands within the reach (the defender's figures step in by 5061). Only while
    // another figure of the attacker, not itself one of its open planned deaths, can pay the fight's open need (it
    // strikes, or one of the figures pickTarget would give it stands within its reach); otherwise the re-charge stays, so the rule neither holds a fight nor makes it
    // wait for nothing [C] (each such fall-back is noted "5350 re-charge: nobody else engages"; stock's spare defender
    // figure makes way so that both deep riders reach it, ticket 5356). Off: byte for byte the rule before 5350. A
    // parity fix (D255); on by default, no host key.
    bool rider_stands_out_of_reach = true;
    // 5356 (unit-combat-server.md 18.102; 18.75 gap (a); server/evidence/0042/5356/): which rider dies in phase 4, and the
    // kill's last defender figure. Stock [L, the four Knight sampler records: 20 fights, 22 phase-4 rider deaths]: in the 6
    // kills the lone defender striker kills the DEEPEST rider (the C-slot rider in 5, the E rider standing deeper in 1;
    // route S's LastFirst, the last rider by index, 0 of 6), and over the 14 other records the deepest rider dies in 7
    // (LastFirst 2). In all 6 kills that striker (the figure no rider's path takes) first makes way: it runs 10.0-11.7
    // units in 0.37-0.40 s at the riders' charge start to (17.2-17.8, 9.6-10.8) forward / left on the slot frame (5088
    // F4's), within the reach of both deep riders' slots (C 13.4-14.1, E 9.2-10.0), so both strike it from where they
    // stand and none re-charges; in the 2 non-kill records it does not run. Route S doomed the last rider by index (the
    // front rider at B, or E with five riders) and its spare figure stood 17.6 units from E (reach 16): the E rider
    // re-charged (5350's fall-back) and the front rider never walked to the dead deep rider's slot (kn_kill_b's End).
    // On, in a fight that rider_line_slots laid out: (S1) when the attacker has planned deaths and is not killed, the
    // doomed riders are the deepest standing ones by their slot's forward value (C, E, A, D, B; ties lower index; a
    // LastToDie rider left out), the protected survivor the LastToDie one or the first rider not doomed; (S2) when the
    // defender is killed, its spare figure (decideSlots' remaining planned death, no rider's pick) runs at the riders'
    // charge start, with 5073's mover (code and speed), to rider_kill_spare_fwd / _left on the slot frame and stays
    // doomed; in a fight that is not a kill it runs so only when S1 re-picked and no rider that is not doomed has its
    // slot within reach of it [I: in stock's two non-kill kn_kill records the phase-4 defender death (figure 4) stands 6.3
    // units from C and 8.9 from E, and in the kills the spare runs into reach of both [L]; on the live facings route S's
    // ride picks take figure 4 and leave kn_kill's spare (figure 2) 17.6 units from E, and with the C rider doomed
    // 5350's fall-back re-charged] (S2 is read only while rush_defender_makes_way is on). Off: byte for byte the rule before
    // 5356. A parity fix (D255); on by default, no host key.
    bool rider_deepest_dies = true;
    float rider_kill_spare_fwd = 17.6f;    // slot frame, world units [L: 17.2-17.8, mean of 6 stock kills 17.6]
    float rider_kill_spare_left = 10.0f;   // slot frame, world units [L: 9.6-10.8, mean of 6 stock kills 10.0]
    // 0988 (W213; unit-combat-server.md 18.65, from 5078's 18.60 (c) / (d)): stock's attacking crew strikes at phase 2's
    // end, the frame after the last figure of both sides leaves 0xF; a defender with its back to the attacker sits in 0xF
    // through its turn (S5078u: the defenders' 0xF 0.866 s, the facing Gatling crews' 1600 entry at 1.000 [L]), while
    // route S's 5050 (b) stance ends at attack_stance_s whatever the defender does (trigger_scene --defender-turn 3:
    // the strike 1.467 s while the defender turns [C]). Stock's defender 0xF is its machine's switch to the run (its
    // 1450 at 0.034, the run at 0.233) and then the turn (0.667 s for 180 degrees at the Rifleman's mid TurnRate, 4735's
    // M5 reading: 0xF ends 0.900); route S's turn_first turn starts its run at once, so the gate adds the switch. On: in
    // a fight whose defender figures turn first (4735's turn_first: ranged fights only), an attacking figure (not air)
    // waits for the gate, the defenders' last turn end + strike_turn_switch_s + strike_turn_lag_s: (a) the no-Walk hold
    // (attack_hold_without_walk) lasts to the gate, so its 1600 from idle and
    // its whole entry come after it; (b) a turned crew after 5074's stop sends its 1600 no earlier; (c) no attacker
    // figure starts a strike before it (a Walk attacker's 1450 stance and 1600 keep their times). A ship attacker waits
    // too [I: stock's phase 5 is the fight's]. Off: byte for byte the rule before 0988. A parity fix (D255); on by default.
    bool strike_waits_defender_turn = true;
    // s: stock's defender switches to its run before it turns (S5078u: 0xF from 0.034, the run at 0.233: 0.20 s; the
    // turned control's 0xF 0.629 s for a 0.444 s turn: 0.19 s [L]); as rider_stand_switch_s
    double strike_turn_switch_s = 0.20;
    // s: the last 0xF exit to the crew's 1600 entry, calibrated on one stock row (S5078u: 0.900 -> 1.000 [L]; phase 5
    // one frame after the exit, the strike state one frame later, the entry sent one frame after that)
    double strike_turn_lag_s = 0.10;
    // 0987 step 2 (W214; unit-combat-server.md 18.62 [L: S0987u, four naval cases], 18.67): stock's naval melee. Stock's
    // melee ship never approaches: in phase 2 it turns broadside (a quarter turn off the target, to the side nearer its
    // heading, even with the target on its heading: HasLeftRightAttack, 18.15 [C]), plays its run stop and stands idle,
    // then strikes from its own plot after the whole 1600 entry; after the strike both ships stand in 0x10 for 1.10 s
    // (no kill) or the winner for the dying ship's death (3.0 s), then it runs at its MoveRate into the plot its advance
    // took (the DLL has already moved the unit) and the simulation ends about 2.83 units short of that plot's centre, its
    // run stop after End [L]. Route S's ship approached (ships_approach), struck at its target, walked home before End
    // and snapped 64 units onto the plot after it. On, for an attacking figure of a Sea member in a melee (not ranged)
    // attack on a unit: (1) no approach (ships_approach is not read); the turnFirst turn is the broadside one, always
    // taken, its heading kept while the figure stands (FigureMove::keep_yaw), followed by 5074's stance, stop and whole
    // 1600 entry; (2) after a kill the figure is held while any figure of the fight is dying, then runs (1400, the 4776
    // motion) towards CombatInput's attacker end home and the fight ends when it is within ship_advance_snap of it (the
    // move cut there, 1000 in the last step); no end home: it stays where it stood. Without a kill the fight ends when
    // the strikes' clips end, as before (stock's 1.10 s of 0x10 run from the hit to the attack clip's end, 18.67). Off:
    // byte for byte the rule before 0987. A parity fix (D255); on by default.
    bool ship_stock_melee = true;
    float ship_advance_snap = 2.9f;   // world units: stock's removal 2.83-2.84 units short of the plot [L 18.62]
    // 5099 (W351, ticket 5099; unit-combat-server.md 18.120): stock's melee ships turn broadside at their member's
    // TurnRateMin (M5 [C 18.15]; the ships' rows are NULL: the EXE's 0.5 turns per second), so phase 2 lasts by the angle:
    // stock nv_nk (30 degrees to broadside) 0xF 0.034-0.233 s, stop sound 0.38 s, first cannon 1.88 s; nv_nk_se (90
    // degrees) 0xF 0.034-0.533 s, stop 0.68 s, cannon 2.18-2.23 s [L 18.62, two stock records]. Route S's turn took the mid
    // rate (0.75 turns per second) clamped to turn_min and its stance was held to attack_turn_stance_s, one phase 2 (0.40 s)
    // at any angle. On, for a shipSide figure of ship_stock_melee: (1) the turnFirst turn lasts |angle| / (2 pi x
    // TurnRateMin) (at most turn_max; no turn_min floor); (2) its stance ends ship_turn_lag_s after the turn's end (stock's
    // two request frames, 1450 then 1400, before its run turns the figure), not at attack_turn_stance_s; (3) after the
    // stop it stands ship_stop_stand_s longer before its 1600 (route S's stop-to-strike chain is that much shorter than
    // stock's: stop to first cannon 1.47 s live on main against stock's 1.65 s). Off: byte for byte the rule before 5099.
    // A parity fix (D255); on by default; no host key (the server takes the core's default).
    bool ship_turn_by_angle = true;
    double ship_turn_lag_s = 0.0667;    // seconds: two 30 fps frames [L 18.62]
    double ship_stop_stand_s = 0.1667;  // seconds: [I] fitted to stock's stop-to-cannon (18.120)
    // 5088 F4 (W220 cause, W223 fix; ticket 5088, the research text in its Result; server/evidence/5088/): stock's riders
    // ride STRAIGHT to fixed line slots in the defender's plot and kill the figures on their paths [L: 20 stock Knight
    // fight records, 91 riders, W208 / W212 S34 and W91's two runs]. The slots are a table on the centroid of the
    // defender's whole layout (every figure's place, a damaged unit's absent figures too; route S: the unit's root when
    // CombatUnitFigures has it, else the standing figures' centroid) in the attack frame (forward from the attacker's
    // centre, taken the same way, to the defender's, left of forward):
    // A (+7.9, -12.3), B (-15.5, -5.8), C (+10.3, -1.5), D (-15.3, +6.4), E (+8.0, +11.5) (sd <= 1.5 units); by rider
    // count in figure order 5 -> A B C D E (10 / 11), 4 -> A C E B (8 / 8); 1-3 -> the first n of A C E B [I: no stock
    // record]; more than 5 riders: the rule stays off for the fight [I]. The figures stock marks 0xE (1280) at phase 3
    // are exactly the ride's deaths (74 / 74), each near a rider's straight path; the one other planned death stands
    // unmarked (1600) and dies in phase 4 (20 / 20). Route S rode to doomed figures picked by index (LastFirst), landed on
    // arrival and rode on in line (5057 (A)): longer rides across the lane (wh_knight_pike +0.40 s charge live, 0989's
    // row 2) and longer walks home. On, in a 0989 F1 fight (rush3_) with 1-5 riders, once at the first rider's charge in
    // phase 3: each rider's slot; the planned deaths but one re-picked in turn over the riders as the standing figure
    // nearest the rider's straight start-to-slot segment within rider_line_slots_path units (fewer found: the remaining
    // ones by the nearest segment, any distance); the remaining planned death is the other figure nearest a rider's slot
    // (not a LastToDie one; unmarked, it stands combat ready and phase 4's strike reaches it where the riders stand), the
    // protected survivor the LastToDie one or the first figure not doomed; makeWay (b) (5073) marks
    // the path picks. Each rider then rides straight to its slot in 1120 legs (F2's stand on the first), landing on each
    // of its picks where its segment first comes within rider_line_slots_pass units of it (no stop), and stops at the
    // slot as 5057 (A)'s rider stops (5077's shuffle, lineStand). After phase 3 nothing changes (F3, walk home).
    // Off: byte for byte the rule before 5088. A parity fix (D255); on by default.
    bool rider_line_slots = true;
    float rider_line_slots_path = 7.0f;   // world units: stock's marked figures 0.2-6.8 units off a path [L W220]
    float rider_line_slots_pass = 6.3f;   // world units: stock's figure dies as a rider passes 5.5-7.7 away [L W220]
    // 5377 (unit-combat-server.md 18.105; server/evidence/0042/5377/): WHICH standing figures the riders' paths take.
    // Stock [L, the four Knight sampler records: the 8 kn_kill / kn_kill_b fights on the live facings, 2 not kills]: its
    // marks are the lowest-index standing figures within rider_line_slots_path of any rider's straight start-to-slot
    // segment, in figure order (8 of 8; and 24 of the 44 marks of the 12 wh_knight records, where F4's turn over the
    // riders names 13), each killed by the rider within that width that reaches it first: its landing (where its
    // segment first comes within rider_line_slots_pass, else its nearest point) lies earliest along its ride (68 of 68
    // ride deaths of the 20 records; the rider with the nearest segment 58 [L]). F4's turn over
    // the riders (one figure per rider per round) instead gave the A rider one figure where stock's A path takes three
    // (kn_kill: figures 3, 1, 0 at 1.47 / 1.67 / 1.87 s after phase 3), so it took figure 4 off the C path and left figure
    // 2 as kn_kill's phase-4 death, 17.6 units from the E slot (stock's: figure 4, 6.3 from C and 8.9 from E), and 5356's
    // S2 ran it 11 units at the charge start where stock's figure 2 stands. On, in a fight rider_line_slots laid out: the
    // planned deaths but one are the standing figures (not a LastToDie one) in figure order that lie within
    // rider_line_slots_path of a rider's segment, each the pick of the rider among them whose landing lies earliest along
    // its ride (lower rank on a tie); fewer found: F4's fall-back (the nearest segment, any distance); the remaining planned death and the
    // protected survivor as F4. Off: byte for byte the rule before 5377 (F4's turn over the riders). A parity fix
    // (D255); on by default, no host key.
    bool rider_picks_by_index = true;
    // 5398 (unit-combat-server.md 18.114; server/evidence/0042/5398/): WHICH figures stock's riders mark in a whole
    // 12-figure defender, where 5377's figure order names 24 of the 44 marks of the 12 wh_knight records and no whole set.
    // Stock's phase-3 entry [C, a static read of EXE 4390913, behaviour only]: for each attacker figure with a target (its
    // own slot), in figure order, a list of every participant's figures (the attacker's first, then the defender's, each
    // in figure order; not the rider itself, not an absent or dying figure) that lie in the rider's corridor toward its
    // slot: along the way at least 0 and less than the way's length plus the figure's MoveRadius, and off the way by less
    // than the rider's MoveRadius plus the figure's (3.5 + 3.5 here); then the marks go round over the riders BY DEPTH:
    // each rider's first entry, then each rider's second, and so on, where an attacker figure or a figure already marked
    // gives nothing. Route S's slot is where stock's rider reached its line; stock's slot lies further along the ride
    // (the 0xC run stops within MoveRadius of it), by rider_corridor_beyond [I: every one of the 20 Knight records is
    // named exactly for 1.75-2.75 units, 2.25 the middle; 12 of 12 wh_knight, 8 of 8 kn on the records' own lines].
    // On, in a fight rider_line_slots laid out against a WHOLE defender (no absent places): the planned deaths but one are
    // taken so (a LastToDie figure gives nothing), each the pick of 5377's rider (the one within rider_line_slots_path
    // whose landing lies earliest along its ride; none within it: the rider whose list gave it); fewer found: F4's
    // fall-back. It takes the place of rider_picks_by_index's figure order there. A DAMAGED defender takes it too since
    // 5520 (rider_corridor_damaged below; stock runs one loop for both). *5520, 2026-12-12: the offline live-facing
    // starts that kept 5398 to a whole defender (0.9-1.5 units off stock's, the corridor 6 of the 8 kn records there)
    // were laid with formation seed 0; with each record's seed they are stock's and the corridor names 8 of 8. Was: "A
    // DAMAGED defender keeps 5377's figure order: ... the split is a product compromise [I]".* Off: byte for byte the
    // rule before 5398. A parity fix (D255); on by default, no host key.
    bool rider_picks_by_corridor = true;
    float rider_corridor_beyond = 2.25f;   // world units: stock's slot beyond route S's along the ride [I]
    // 5520 (unit-combat-server.md 18.118; render/evidence/0042/5520/): the whole-unit split above removed. Route S's
    // live-facing defender starts lay off stock's only by the formation SEED: every one of the 20 Knight records'
    // defender starts is the formation slot rule (unit-formations.md 3; Phalanx or Pikeman, all 12 members, figure i in
    // slot i) with its own seed, turned to the unit's facing and centred on its plot centre, rms 0.003-0.004 units
    // [L: fitdef-stock.txt; the seed is the attacker's plus one in all 20], and the 0.9-1.5 units were route S's offline
    // harnesses laying seed 0 (trigger_scene, test_combat's liveFacingSpearmen) [C]; the product server lays each unit
    // with the EXE's own seed (srvunits::SeedAllocator) [I: not run live, D137]. On route S's placement rule with each
    // record's seed the corridor names kn 8 of 8 for every defender, damaged or whole, and wh 12 of 12 on rider_slots_
    // formation's table [C: prod-perfight.txt; seed 0: kn 6 of 8]. On, with rider_picks_by_corridor: the corridor lists
    // for a DAMAGED defender too, stock's one loop [C 18.114 (2)]. Off: byte for byte the rule before 5520 (the corridor
    // for a whole defender only). A parity fix (D255); on by default, no host key.
    bool rider_corridor_damaged = true;
    // 5517 (unit-combat-server.md 18.116; render/evidence/0042/5517/): WHERE stock's rider slot table stands per fight.
    // W91's sampler wrote every participant's slot table (participant + 0x2B8C) on each phase line; at the phase-3 line
    // the attacker's table is [L: 12 of 12 W91 Knight records, rms 0.03 units] the attacker's OWN formation layout (laid
    // for all its members, an absent one too, with the seed that laid its start places: figure i in slot i), turned from
    // its facing so that its front (local -y) points from the attacker's root to the defender's and moved onto the
    // DEFENDER's root (the plot centre). 5088's fixed table (kRiderSlots, the mean of the lines on the defender's
    // centroid) missed the layout's random part per fight (UnitRandomness: up to 2.0 units along the attack, 0.96
    // across), so no one rider_corridor_beyond named all 12 wh_knight records on it (9 of 12). Each rider's line lies on
    // its straight way to its entry, short of it by stock's stop: its 0xC run stops at the first step within MoveRadius
    // of the entry [C 18.55 for MoveRadius; L: at MoveRate x 64 = 50 units/s in steps of CombatParams::step the step rule
    // gives each of 55 W91 riders' short (1.88-3.48) within median 0.03, p90 0.08, max 0.34 units]. On, in a fight
    // rider_line_slots laid out, when the attacker has its root (CombatUnitFigures::centre) and facing (facing_yaw) and
    // the defender its root: each rider keeps 5088's slot by rank (kRiderSlotOrder), whose layout member is A 1, B 3,
    // C 0, D 4, E 2 [C: the formation's slot rule, unit-formations.md 3, for DefaultCavalry's front row of 3 and back
    // row of 4; L: the entries of the 12 W91 tables]; its entry is that member's start place turned and moved so; it
    // rides straight toward the entry and stops by the step rule (its MoveRadius, its MoveRate x 64, step); its
    // corridor (5398) runs to the entry itself (rider_corridor_beyond is not read) [L: wh 12 of 12, kn 8 of 8 records
    // named; by the step rule the ride ends lie median 0.02, p90 0.07, max 1.60 units from stock's 91 lines, where
    // kRiderSlots lay median 1.08, max 3.04 (unit-combat-server.md 18.116 (6))]. advanceStay's
    // places are those ride ends. Main's table for the fight (off's path) when a root or the facing is missing, when a
    // rider's member has no start place (one rider of a damaged unit) or when a rider stands within its MoveRadius + 1
    // of its entry. Not read: 5356's deepest-rider order keeps kRiderSlots' forward values. [I]: the rush formation
    // (RushAttackFormation) is the unit's own formation for DefaultCavalry units; the one ChariotElephant member is not
    // recorded. Off: byte for byte the rule before 5517. A parity fix (D255); on by default, no host key.
    bool rider_slots_formation = true;
    // 5519 (unit-combat-server.md 18.117; render/evidence/0042/5519/): WHICH defender figure dies in phase 4 of a rider
    // fight that is not a kill (the one planned death the ride's marks leave). Stock: at its phase-4 entry every standing
    // rider strikes in the same step, and the first strike to land kills [L: the 20 Knight records, p4rule-stock.txt];
    // a rider's 1100 starts in the order its machine reached combat ready, which is its arrival at its line plus a constant
    // 0.233 s (the 1440 stop and the 1600 entry) [L: the two request-sampled records, req-stock.txt], so the rider that
    // arrived first strikes first; its target is 18.44's chooser (the nearest standing figure not yet taken by a rider
    // before it in figure order) [C 18.44 for the chooser; L: on stock's arrivals and phase-4 places it names wh 9 of 12,
    // kn 8 of 8]. Route S on main left the figure nearest any rider's slot (wh 3 of 12). On, in a fight rider_line_slots
    // laid out, at the F1 gate (route S's phase-4 entry): the planned death moves from decideSlots' spare to the target of
    // the rider with the shortest ride (decideSlots' start to its slot; ties within 1e-3 units the lower index) by that
    // chooser over the riders standing then, the figures' places then, a LastToDie figure and the ride's path picks left
    // out; the protected survivor follows (the LastToDie figure, else the first figure not doomed) [I: the order of whole
    // ride steps stands for stock's arrival order; on the product's per-fight table it names wh 8 of 12 with stock's
    // phase-4 places, rule-prod.txt; L: every route S rider starts its ride in the same step, 92 of 92 product fights]. Main's path (nothing moves) for a killed defender, when not exactly one such
    // spare stands unstruck, or when the target is struck. Off: byte for byte the rule before 5519. A parity fix (D255);
    // on by default, no host key.
    bool rider_spare_first_strike = true;
    // 5518 (unit-combat-server.md 18.114 and 5518's section; render/evidence/0042/5518/): HOW MANY of the defender's
    // planned deaths stock's phase-3 entry marks. Stock marks them all, capped by the defender figures its corridor
    // lists name, and one fewer only when the attacker has planned deaths of its own [C 18.114; L: W348's 40 mounted
    // stock fights, no attacker death: all marked in 4 of 6, the cap in 2; one attacker death: planned - 1 in 17 of 19].
    // Route S on main marked planned - 1 in every fight and killed the one left in phase 4. On, in a fight rider_line_
    // slots laid out whose attacker has no planned deaths and whose defender is not killed: every open planned death is
    // a mark (the LastToDie figure gives nothing); under rider_picks_by_corridor with no fall-back at any distance
    // (stock's cap: fewer when the lists run out); the planned deaths left are the spares, each the standing figure
    // nearest a rider's slot in turn, doomed, dying in phase 4 (Sim::land's planned-death victim rule). Every death
    // marked: the ride pays the last planned death too (0989 F1's hold of it for phase 4, Sim::keepsLast, is not
    // applied), no phase-4 death, the fight ends after the last death and the after phase; stock's hold of phase 3 to
    // its 12 s limit is a fault not copied (D211). A fight with an attacker planned death, a kill, or off: byte for byte
    // the rule before 5518. A parity fix (D255); on by default, no host key.
    bool rider_marks_all_without_attacker_deaths = true;
    // 5600 (5518's follow-up K1; unit-combat-server.md 18.126; render/evidence/0042/5600/): the same in a KILL. Stock's
    // phase-3 entry marks every planned death up to the cap of the riders' corridor lists in a kill too, when the
    // attacker has no planned death [L: W348's 13 mounted kills, 18.114 (2)]; route S on main marked planned - 1 there
    // with its any-distance fill (stock's count in 1 of 13). On, in a fight rider_line_slots laid out whose attacker has
    // no planned deaths and whose defender is killed (every standing figure a planned death): 5518's rule (every open
    // planned death a mark, under rider_picks_by_corridor no fall-back at any distance, the planned deaths left the
    // spares in turn, every death marked: Sim::keepsLast not applied). Off: byte for byte the rule before 5600; 5518's
    // own switch keeps its fights (not killed). A parity fix (D255); on by default, no host key. D211's guard (W358e,
    // MC #45085 (2)): no such kill ends later than main's rule for the same fight. CombatRun::start runs it self-timed
    // with the rule and with main's (pure probes, no feedback); when the rule's End is later it caps the kill's spares
    // one fewer at a time (main's any-distance fill marks the rest) and plays the first cap not later, else main's rule
    // (CombatResult::kill_spare_cap names the choice).
    bool rider_marks_all_in_kill_without_attacker_deaths = true;
    // 5600: a test hook for the guard (test_combat, acc5600; no host key): k >= 1 plays the kill's spares capped at k
    // without the probes; -1 (the default): the guard decides
    int32_t rider_kill_spare_cap_fixed = -1;
    // 5088 F5 (W220 cause (5) (b), W223 fix): after a kill stock's riders do not walk home: they stay at their slots in the
    // defender's plot (6 stock kill records [L]: the deep riders move 2-3 units, the front-row rider walks to a dead
    // rider's slot and the fight ends with it still walking; 5130: all 6 are kills WITHOUT the attacker's advance, the
    // unit stays on its own plot and its figures are drawn home at the removal). On, for a rider of a fight that
    // rider_line_slots laid out, whose defender is killed and whose CombatInput has the attacker's end home (0987's
    // plumbing: the advance into the combat's plot; 5130: or none, with rider_stay_without_advance below), with walk_home
    // on (it takes the walk home's place; off, the riders end where they stand as before): no walk home; the survivors
    // take the slots of the first m entries of the fight's slot order (m riders standing; a rider whose own slot is among them keeps it, the others the nearest
    // free one, in figure order), a run there (1400, the 4776 motion, F2's walk stand first; none within
    // walk_home_min_move: it stands), Done with 1400 until it arrives, as the walk home. Off: byte for byte the rule
    // before 5088 F5. A parity fix (D255); on by default.
    bool rider_advance_stay = true;
    // 5130 (unit-combat-server.md 18.95): rider_advance_stay for a kill WITHOUT the attacker's end home (no advance: the
    // 4779 kill cases, stock's 6 kill records). Read only while rider_advance_stay is on. On: the riders stay at their
    // slots as with an end home, and each figure that stays so is listed in CombatResult::stays: FightMotion places it
    // in its slot at once after the end (stock's snap home at the removal) instead of the walk back. Off: byte for byte
    // the rule before 5130 (F5 needs the end home; the riders walk home). A parity fix (D255); on by default, no host
    // key.
    bool rider_stay_without_advance = true;
    // 5121 (unit-combat-server.md, "5121"): a strike whose clip is found but has no hit trigger (no Action and no Transfer
    // under its code in the member's .ftsxml: VP's Scout's 1140; the Mobile SAM's 1160, whose clip is its AttackA with
    // the Action triggers listed under 1100 only) never lands, and the fight holds to the limit (the EXE lands a hit only
    // at an Action or a Transfer, 0321 4.2 / 13.5 [C]; the figure charges again and strikes the same clip). On: such a
    // strike takes the hit moments of the member's 1100 clip (its Action triggers, else its Transfer triggers), each
    // clamped into the strike's own clip, with no trigger id; the clip played is unchanged. A member whose 1100 has no
    // hit either keeps the rule before 5121. Off: byte for byte the rule before 5121. A fault fix (D255); on by
    // default, no player key of its own (5159 below keys its 1160 part).
    bool hitless_strike_lands = true;
    // 5159 (unit-combat-server.md 18.79, "5159"): hitless_strike_lands for a strike of code 1160 (attack city: the Mobile
    // SAM). Stock holds that fight to its limit (5156 [L]: 4 of 4 at 12.03-12.07 s; the EXE matches a clip's triggers by
    // the requested code), so 5121's landing there fixes a stock fault and the player's [Extras] FixHitlessCityStrike
    // keys it (D255, D169/D170: a bugfix, default 1). On: as 5121 (lands at the member's 1100 moments). Off: a hitless
    // 1160 never lands, the fight holds to the limit as stock's; every other code (the Scout's 1140, parity per 5156)
    // keeps hitless_strike_lands. Read only while hitless_strike_lands is on.
    bool hitless_city_strike_lands = true;
    // 5276 (unit-combat-server.md 18.104, from 18.88 [L]: stock's Scout lands its hitless charge attack by its own hit
    // 1.033-1.099 s after the strike's start, 42 of 44 in the frame the strike, and its clip, ends): hitless_strike_lands
    // for a strike asked as 1140 and played as 1140. On: it lands once, at its own clip's end (one hit moment at the
    // clip's duration, no trigger id, no Transfer), in the step its strike ends, instead of at the member's 1100
    // moments (5121 lent the Scout AttackA's 0.548 s: about 0.5 s early). Off: as 5121 (the 1100 moments). Every other
    // code keeps hitless_strike_lands (the 1160 keeps hitless_city_strike_lands). Read only while hitless_strike_lands
    // is on. A parity fix (D255); on by default, no player key, no host key.
    bool hitless_charge_lands_at_end = true;
    // 5122 (unit-combat-server.md, "5122"): 5077's held stand request goes out live when the controller says the rider
    // plays its shuffle (1450) and takes the request (the mounted machine's run loop again), or rider_stand_wait_s past
    // the switch at the latest; that deadline runs on the fight clock. After one long frame the fight clock is ahead of
    // the figures' clock (the controller takes at most 0.2 s of a frame, K6), so the deadline can pass while the machine
    // still plays the shuffle in its shuffle state (omni mounted state 23), which reads only 1450, 1120, 1400 and 1200
    // and leaves for the run loop only while path 4 still holds 1450: the stand written there takes its exit away, the
    // figure loops the shuffle for good, its strike is never played (4782's live wait) and the fight holds to the limit
    // [C: 24 of 51 kn_kill_b runs with one 0.7 s frame on 5088's rule off, 1 of 51 with it on]. On: past the deadline the
    // stand is still held while the controller says the rider's machine does not take the stand request; the machine
    // leaves the shuffle state by itself and the stand goes out once it takes it. The hold is bounded on the figures'
    // clock (per frame min(dt, ClockParams::max_dt), as the controller's K6): once the shuffle clip's length plus
    // stand_shuffle_slack_s has run after the frame of the 1450, the stand goes as before, so the hold adds no new way to
    // hold a fight; in steady frames that much has run long before the deadline, so nothing changes there. Self-timed
    // runs are unchanged. Off: byte for byte the rule before 5122. A fault fix (D255); on by default, no player key.
    bool stand_waits_shuffle = true;
    double stand_shuffle_slack_s = 0.10;   // s of figure clock past the shuffle clip (3 frames at 30 fps) [I]
    // 5136 (unit-combat-server.md, "5136"): the limit cuts a returning figure (Done with 1400: walk_home's walk home,
    // rider_advance_stay's run to a slot, ship_stock_melee's run into the advance's plot) where it stands, and before
    // 5136 stepped nothing: its last request stayed the run (1400), which neither the fight's end nor FightMotion's walk
    // after it replaces, so its machine looped the run in place until the unit's next event (fork #34's symptom, 18.76).
    // On: at the cut it steps its reface (Reface, 1000; 0 without Idle), the request every other figure ends with at the
    // limit (finish's Done 1000) and every walker takes at its arrival; its machine meets it in its run loop, which reads
    // 1000 (or, its 1400 still carried at the fight's end, in its state before the walk: a rider still in the mounted
    // shuffle state reads neither, 5160's family). Off: byte for byte the rule before 5136. A fault fix (D255); on by
    // default, no player key.
    bool limit_cut_walker_refaces = true;
    // 5157 (unit-combat-server.md, "5157"): melee_reach cuts a run where it first comes within the two AttackRadius values
    // of any standing opponent figure, and the figure's position is kept as float. When the figure looks again after its
    // strike, the reach test against that figure (or against its target) can come out a hair outside (a float tie: about
    // 1e-5 world units at positions of a few hundred), and moveTo sent a run charge of no length (1120, t0 = t1). Its last
    // request was 1120 again, so its next strike was a charge attack (1140, 0321 5.2 state 10) where stock's target step
    // strikes (1100) a figure within the reach and charges only one farther away (18.44 [C]). On: a reach move (the
    // melee_reach branch of moveTo: a figure target, reaches()) whose cut travel is under kReachTie (0.01 world units, in
    // combat.cpp) counts as within reach: no move, and the figure stands combat ready and strikes by look()'s within-reach
    // branch. MoveRadius approaches, aircraft, ships and cities are unchanged. Off: byte for byte the rule before 5157. A
    // fault fix (D255); on by default, no player key, no host key.
    bool charge_tie_in_reach = true;
    // 5183 (unit-combat-server.md 18.88; folds 5179): after a charge attack (1140) the omni machine goes back to combat
    // ready by itself (14 -> 20 -> 12 on the 1140 clip's end, unit-controller.md 6.2), and stock's state setter gives a
    // figure whose last action was not a movement no new stance request (0321 5.2 / exe-audio.md 13.3), so stock's next
    // strike, a 1100 from where the figure stands, follows its 1140 with no 1450 and no 1600 [C the .fsmxml; L 18.92 T1:
    // a figure strikes again one clip after its strike]. Before 5183 route S's figure took 5050 (b)'s attacker stance
    // (1450, or the hold without a request) and then the 1600 entry before that 1100 (5157 arm E: 0.47 s + 0.17 s a
    // Scout). On: a figure whose strike from its charge (the Charge branch's 1140) has started counts as combat ready,
    // as 5071's runStrike does: its next Ready or Wait asks nothing (ready()), until it asks a movement again (1400, 1450
    // or 1120). Off: byte for byte the rule before 5183. A fault fix (D255); on by default, no player key, no host key.
    bool charge_strike_leaves_ready = true;
    // 5190 (folds 5189; unit-combat-server.md 18.103, from 18.92 [L: 24 stock fights, every strike's target] and 18.90 E
    // [L]): stock's type 2 melee kills in two waves; route S killed in one (its open() let planned + 1 strikers go once,
    // 288 of 288 runs). Stock's melee has no reservation: every figure may take an enemy target, several share one, and a
    // figure strikes while its opponent still has deaths (or an owed hit) open; only the front figures reach in phase 3,
    // the others run on a friendly figure; at the first death the charges still under way look again; a striker strikes
    // again when its own clip ends (median 1.100 s strike to strike); two hits on one figure in one frame: the first
    // kills, the second is spent; a figure struck while its strike clip plays finishes the clip, its hit still lands, and
    // only then does it play its death. On, in a type 2 fight with both sides placed and no RushAttackFormation member on
    // either side, for the attacker's and the defender's land figures (a "wave figure"): (1) a wave figure takes a target
    // while its opponent's need (planned - died + owed - paid) is above 0, not its open() (no reservation gate); an
    // attacking one only when no standing own figure is in front of it (0883's rankAhead test toward the nearest standing
    // opponent figure: attacker_step_hold_ahead, attacker_step_hold_cone), in phase 3 read once on the positions at the
    // phase's start, from the attacker's first landing on, on the current ones; without a target it steps as 5068 / 5061
    // say; (2) in the step after the attacker's first landing a charging attacking figure whose target is dying looks
    // again where it stands (its move cut there), and one that has its standing target in reach arrives there (its strike
    // follows as at a charge's end); (3) a striker whose clip ends looks again and, the need still open, strikes from
    // where it stands (its combat ready is kept: no new 1600); (4) a hit whose aimed figure entered dying in the same step
    // kills no other figure (it pays an owed hit if one is open, else it is spent); (5) a wave figure struck while its
    // strike clip plays (started, not stuck; live: the clip is playing) is counted dead at once and leaves every chooser,
    // but keeps its clip and its target: its hits land at the clip's triggers (also after its death), and at the clip's
    // end it requests combat ready (1600, still Dying) for one step, as stock's machine shows one frame of 1600 there
    // [L 18.92], and its death in the next step (1200; removal by death_cap / death_by_variant from there; lead-0042
    // #36331). Off: byte for byte the rule before 5190. A parity fix (D255); no host key.
    bool melee_stock_waves = true;
    // 5190 (1)'s front test from the attacker's first landing on [I: stock's phase-4 front not read per figure]: on, an
    // attacking wave figure takes a target only when no standing own figure is in front of it on the current positions
    // (a back figure comes to the front when its front figure falls); off, every attacking wave figure may take one from
    // the first landing on. Read only while melee_stock_waves is on. An internal test parameter (lead-0042 #36307): not a
    // host or player key; melee_stock_waves is the one D255 switch. Off, the attacker strikes in one wave (18.103: F4).
    bool melee_waves_front4 = true;
    // 5964 (unit-combat-server.md 18.103): 0883's front test did not ask whether the own figure in front is nearer to the
    // enemy, so two figures on either side of the last defender were each in front of the other; nobody struck and the fight
    // stood still to its limit (12 on 12 with 10 or 11 defenders to die, one attack direction of six). On: an own figure is
    // in front only when it is nearer to that enemy than the figure itself, so the nearest attacker is never held back.
    // The front test has two users, and this changes both: who may take a target (melee_waves_front4) and who keeps its rank
    // after the first landing (attacker_step_hold). So places may move in fights that never stood still.
    // Foot only (riders do not ask). Off: byte for byte the rule before 5964. A fix (D255); on by default, no host key.
    bool wave_front_nearer = true;
    // 5396 (unit-combat-server.md 18.106, from 5183's sampler record [L: 24 stock fights, 100 struck strikers] and 5188's
    // strike tables [L: 24 fights, 133 struck strikers]): stock lands no hit of a struck striker that falls due after its
    // death. Its struck 1100 is cut at the death (the played action leaves the strike one frame later); its struck 1140
    // plays the clip on to its end, but no later hit of it lands (its own trigger, or a hitless 1140's clip-end landing):
    // of 31 struck 1140s whose hit moment fell after the death none shows a landing that the living strikers' hits due in
    // the same frames do not cover, 17 show no event at all. 5190 (5) landed them at the clip's triggers (with 5276 a
    // hitless 1140 at its clip's end too: 2 of 226 Scout charge strikes on 5276's B arm). On: a struck wave figure
    // (melee_stock_waves (5)) launches only the hits due before the step of its death; one due in that step or later is
    // dropped; and in a wave fight the hits due in one step land in the order of their moments, before the figures step,
    // so a striker struck by an earlier hit of the same step lands nothing (two strikers due on each other at one moment:
    // the first in figure order lands, the other is struck and its hit dropped, as stock shows no mutual landing in one
    // frame in 48 fights); its clip, its 1600 step and its death request stay 5190 (5)'s. Read only while
    // melee_stock_waves is on. Off: byte for byte the rule before 5396. A parity fix (D255); on by default, no player key,
    // no host key.
    bool struck_hits_stop_at_death = true;
    // 5186 (unit-combat-server.md, the 5186 section; 46 stock fights [L: 5183's and W91's sampler records, 5184's
    // st-live.tsv; VP 5.4.8, EXE 4390913]): stock's type 2 phase 2 lasts the DEFENDER's turn, counted from the fight's
    // start, not a fixed time. Every defender figure leaves 0xF in the same frame once the unit has turned from its
    // heading to the attacker: the charge (phase 3) starts at 0.106 / 0.444 / 0.704 / 0.945 s for a turn of 0 / 60 / 120
    // / 180 degrees (n 6 / 12 / 22 / 6, each the same to a frame), and one frame after a reform that outlasted the turn
    // (W91's sp_warrior). Main's fixed type2_phase2_s (0.665 s, W91's 120-degree Knight fights) is off by -0.65..+0.24 s.
    // On (read only while type2_phase2 is on): when the defender is placed with a heading (CombatUnitFigures::has_facing)
    // and the attacker placed, and the defender has not re-laid its own formation (phase 1), phase 2 ends at the later of
    // its start and type2_turn_base_s + the turn time of theta, the angle between the defender's heading and the bearing
    // of the attacker's figure centroid from the defender's centre: an accelerating turn (type2_turn_accel_deg degrees
    // per second squared up to type2_turn_rate_deg degrees per second, then that rate). The fit over the 46 fights: rms
    // 0.016 s, max |residual| 0.031 s (one frame) [L]; only default-TurnRate defenders (TurnRateMin / Max NULL: 0.5 / 1.0,
    // 311 of VP's 364 rows) were read, so the member's TurnRate is not used [I]. A defender that re-laid its formation
    // (ReformBeforeCombat bit 2: the rush cavalry) or a side without positions or a heading keeps type2_phase2_s after
    // phase 1 (W91's rf_lancer: 0.667 s after its reform [L]). Off: byte for byte the rule before 5186. A parity fix
    // (D255); on as built, its shipped default the MC's call at the merge; no player key, no host key.
    bool type2_phase2_turn = true;
    // seconds: the continuous fit's 0.086 less half a step (the charge waits for the first step at or after the end, so
    // route S's charge lands on stock's frames: 0.100 / 0.433 / 0.700 / 0.967 s against stock's means 0.106 / 0.444 /
    // 0.704 / 0.945 at 1/30 s steps)
    double type2_turn_base_s = 0.070;
    double type2_turn_rate_deg = 235.0;    // degrees per second, the top rate [L: the fit]
    double type2_turn_accel_deg = 1100.0;  // degrees per second squared [L: the fit]
    // 5391 (unit-combat-server.md 18.111, from 5183's sampler record [L: 24 stock fights] and 18.106 (1) [L]): stock asks
    // a struck striker's death (1200) in the frame of the hit; only a struck charge attack (1140) plays its clip on (one
    // frame of 1600 at its end, then its death clip). A struck 1100 is cut there (47 of 47: the played action leaves the
    // strike 0.032-0.067 s after the hit) and its death clip starts 0.03-0.07 s after the hit. A fight's survivors finish
    // when the last dying figure's death clip has played, in stock (23 of 24 fights to the frame) as in route S, so a
    // struck 1100 that plays its clip on holds them up to a clip longer. 5190 (5) kept every struck strike in its clip.
    // On (read only while melee_stock_waves is on): 5190 (5)'s keep-in-clip applies to a struck 1140 only; a wave figure
    // struck in any other strike (1100) dies as a figure struck standing: its strike is released and it asks 1200 in the
    // step of the hit (no 1600 step, no later hit of its own). Off: byte for byte the rule before 5391. A parity fix
    // (D255); on by default, no player key, no host key.
    bool struck_1100_dies_at_hit = true;
    // 5514 (unit-combat-server.md, the section after 18.118; render/evidence/0042/5514/): live (a CombatFeedback), a
    // charge attack (1140) is requested and waits for the controller's figure to play its clip (4782's live wait: the
    // figure's machine finishes its run, 1120, first). A wave figure struck in that wait was taken for one struck
    // standing (Sim::die read only a strike whose clip plays): it asked 1200 at the hit and was removed at its death
    // clip's length, while the controller still played the 1140 to its end and began the death clip only then, after the
    // removal (5499's product runs: one attacker death in each of 60). On (read only with a feedback and while
    // melee_stock_waves is on): such a figure is kept in its strike as 5190 (5)'s struck 1140 is (Dying, no request); its
    // clip's clock starts when the controller plays it, it plays to its end, one step of 1600, then 1200 (the death
    // variant read live); its hits are dropped by struck_hits_stop_at_death. Should the controller not play the clip
    // within the clip's length after the hit, the figure asks 1200 then (the rule before 5514). Off: byte for byte the
    // rule before 5514. A parity fix (D255); on by default, no player key, no host key.
    bool struck_waiting_charge_plays_on = true;
};

// ---------------------------------------------------------------------------------------------- the output
enum class CombatCode : uint8_t {
    Ok = 0,
    QuickCombat,      // the record says Quick Combat: no choreography; the damage and deaths show at once (0321 7)
    NotVisualised,    // the visualise flag is clear: the EXE starts no simulation (0321 4.1, 7)
    BadInput,         // a field out of range or the figures do not match the record (text names it)
    NoFigures,        // a unit side has no figure standing at the start
    // 4777: the next four are no longer returned (the cases are played); kept so that callers' names and texts stay valid
    CityAttacker,     // a city attacks (InitCityRangeStrike)
    AirCombat,        // an air figure, a bombing run or an air sweep
    Nuclear,          // nuclear_level > 0
    AreaMembers,      // damage members (an area attack, a garrison bystander)
    UnknownKind,      // a record kind other than 25 / 28
};
const char* combatCodeName(CombatCode c);

struct CombatStatus {
    CombatCode code = CombatCode::Ok;
    std::string text;
    bool ok() const { return code == CombatCode::Ok; }
};

// The choreography's figure states (0321 5.2; the numbers are the EXE's state numbers).
enum class FigState : uint8_t {
    Look = 1,          // 0/1: idle, looking for a target
    Wait = 2,          // waiting (1000 idle or 1600 combat ready)
    Approach = 3,      // approaching (1400 run)
    Ready = 5,         // ready to strike (1600)
    Reface = 7,        // after combat (1000 idle); 4742: a figure home from its walk (CombatParams::walk_home)
    Dying = 8,         // 1200
    Removed = 9,       // the dying figure is gone (reported dead)
    Strike = 10,       // the attack action
    Done = 11,         // 0xB: finished, refaced; 4742: with 1400, walking home inside the fight (walk_home)
    Charge = 12,       // 0xC: run charge (1120)
    Defend = 14,       // 0xE: bombard defend (1280): cannot attack, or does not answer
    Reform = 13,       // 0xD: running to its re-laid slot before the fight (4745: 1400; CombatParams::reform_first)
    Turn = 15,         // 0xF: turning to face the opponent before the fight (4735: 1400 while it turns)
    Victory = 18,      // 0x12: 1800
};
const char* figStateName(FigState s);

struct FigureStep {
    double time = 0;                 // seconds from the combat's start
    int32_t player = -1, id = -1;
    uint16_t figure = 0;
    FigState state = FigState::Look;
    int32_t code = 0;                // the action requested on entering the state (0 = keeps the current one)
    int32_t target_player = -1, target_id = -1, target_figure = -1;   // -1: none; a city target: figure -1
    uint8_t approach = 0;            // 1 run, 2 run charge (the motion is 4776's)
};

enum class HitResult : uint8_t { Death, OwedHit, Spent };
struct CombatHit {
    double time = 0;                 // the hit lands (the trigger, or the trigger plus the flight)
    double launch = 0;               // the trigger's time
    int32_t player = -1, id = -1;    // the striker
    uint16_t figure = 0;
    int32_t code = 0;                // the striker's action code (its clip's ec); 0 for a city's (no clip)
    int32_t trigger = -1;            // the trigger's id in the member's trigger file (-1: not known)
    int32_t target_player = -1, target_id = -1, target_figure = -1;
    bool projectile = false;
    HitResult result = HitResult::Spent;
    // 4777 (additive): what the hit shows and sounds, for the trigger stream (4795; names as vp_trigger.h's records take
    // them: an effect and a sound script by name, a position, a scale). A figure's own clip triggers stay the
    // controller's; these name what no clip carries: the weapon's HitEffect at the landing, a city's strike from the
    // city's position, a nuke's blast, an area member's share. Names are the database's, read at run time ("" = none).
    std::string effect;              // the striker's weapon's HitEffect ($(TERRAIN) unresolved), or the city's
    std::string sound;               // the weapon's sound tag (WeaponTypeSoundOverrideTag, else WeaponTypeTag)
    float scale = 0;                 // HitEffectScale; 0 = unset: the striker's member scale (the router fills it)
    bool area = false;               // an area hit: a nuke's blast on its members, a garrison's share of a city's hit
    bool city = false;               // the striker is a city (no figure: `figure` 0, `code` 0)
    bool has_pos = false;            // pos: where it lands (world units, z up); false when no positions were given
    float pos[3] = {0, 0, 0};
    bool has_origin = false;         // origin: where it leaves (the striking figure, or the city's centre)
    float origin[3] = {0, 0, 0};
    int32_t shot = -1;               // 0742 (additive): a city volley's shot, its index in CombatResult::launches; -1 else
};

// A controller event at its time (Action with its figure set, Kill).
struct TimedEvent {
    double time = 0;
    TimelineEvent ev;
};

struct CombatNote {
    double time = 0;
    std::string text;                // "MissingClip ...", "NoHitTrigger ...", "Naval ..."
};

struct SideOutcome {
    int32_t player = -1, id = -1;    // the unit, or (owner, -1) for a city
    bool city = false, killed = false;
    uint32_t standing = 0;           // figures standing at the start
    uint32_t planned = 0, died = 0;  // deaths the damage calls for, deaths played
    uint32_t owed = 0, paid = 0;     // owed hits (0321 13.4), paid
    int32_t protected_figure = -1;   // the survivor no chooser takes while another figure stands
    bool figures = true;             // 4777 (additive): false when the participant took part without figures (a city,
                                     // the nuke's plot, a damage member whose figures were not given)
};

// 5069: a survivor's home place (CombatResult::homes)
struct HomePlace {
    int32_t player = -1, id = -1;
    uint16_t figure = 0;
    int32_t place = -1;
};

// 5508: a participant whose survivors walked home to its turned slots (CombatResult::turns)
struct HomeTurn {
    int32_t player = -1, id = -1;
    float yaw0 = 0;   // its heading at the start (CombatUnitFigures::facing_yaw)
    float turn = 0;   // radians, not 0: the turned heading is yaw0 + turn. A whole facing (k x 60 degrees), or the exact
                      // turn (5591: a re-laid side's; a target off the line)
};

struct CombatResult {
    CombatStatus status;
    double end = 0;                  // seconds: every figure finished, or the limit
    double limit = 0;
    bool at_limit = false;
    SideOutcome attacker, defender;
    std::vector<FigureStep> steps;   // in time order, then participant, then figure
    std::vector<CombatHit> hits;     // in time order
    // 0742 (additive): a city volley's shots at their launch (one per shot, in launch order; `time` = its planned
    // landing, `pos` = the aimed figure at the launch, `shot` = the index here); each landing's own CombatHit follows
    // in `hits` with the same `shot`. The trigger stream flies the projectile from these (unit-combat-server.md 18.43)
    std::vector<CombatHit> launches;
    std::vector<TimedEvent> events;  // in time order; same time: in the order made
    std::vector<CombatNote> notes;
    std::vector<FigureMove> moves;   // 4776: every figure's moves in time order (only with positions given; 4777: an
                                     // aircraft's flights out and back always, timed by CombatParams::air_flight
                                     // without positions)
    std::vector<SideOutcome> others; // 4777: the interceptor (when named), then the damage members in input order
    // 5069 (CombatParams::walk_home_nearest; additive): each survivor's place r in its participant's pairing (the r-th
    // place 4742 counts, the r-th figure the placement after the fight draws), one entry per survivor of a participant
    // that walked home, in the pairing's order. Empty with the knob off (the rank order: rank i -> place i).
    std::vector<HomePlace> homes;
    // 5508 (CombatParams::walk_home_turned; additive): each participant whose places homeTable turned, once, in the
    // order of its first walk home. Empty with the knob off.
    std::vector<HomeTurn> turns;
    // 5130 (CombatParams::rider_stay_without_advance; additive): the riders that stayed at their slots after a kill
    // without the attacker's end home (`place` -1), in the order they finished. FightMotion places them home at once after the end
    // (stock's snap at the removal). Empty with the knob off and for every other fight.
    std::vector<HomePlace> stays;
    // 5600 (CombatParams::rider_marks_all_in_kill_without_attacker_deaths, D211's guard in CombatRun::start; additive):
    // -1 the fight played as laid out (no guard step), k >= 1 the kill's spares capped at k, 0 main's rule played
    int32_t kill_spare_cap = -1;
};

// Runs one combat. `attacker` / `defender` are the units' figures (ignored for a city side; pass an empty one; 4776: a
// city or plot side's centre is read). The result's status names a refusal; on a refusal nothing else is filled. (= a
// CombatRun stepped to its end, self-timed)
CombatResult choreograph(const CombatInput& in, const CombatUnitFigures& attacker, const CombatUnitFigures& defender,
                         CombatClips& clips, const CombatParams& params);
// 4777 (additive): the same with the figures of the other participants (the interceptor, the damage members that are
// units), found by (player, id); a participant whose figures are not in `others` takes part without figures.
CombatResult choreograph(const CombatInput& in, const CombatUnitFigures& attacker, const CombatUnitFigures& defender,
                         const std::vector<CombatUnitFigures>& others, CombatClips& clips, const CombatParams& params);

// 4782 (additive): the live feedback a CombatRun asks for (Controller's ControllerFeedback, controller.h).
class CombatFeedback {
public:
    virtual ~CombatFeedback() = default;
    // True when the figure's machine would take a path-4 request of `code` now (its current state reads it).
    virtual bool accepts(int32_t player, int32_t id, uint16_t figure, int32_t code) = 0;
    // True when the figure plays the clip of `code` (or its B variant, code + 1000) now.
    virtual bool playing(int32_t player, int32_t id, uint16_t figure, int32_t code) = 0;
    // 5053 (additive): which variant of `code` the figure plays now: `code` (A), `code + 1000` (B) or 0 (neither, or not
    // known). Unlike playing(), a dead figure (it plays its death) is answered. Default 0: a feedback without it
    // leaves CombatParams::death_by_variant at A's length.
    virtual int32_t playingVariant(int32_t player, int32_t id, uint16_t figure, int32_t code) {
        (void)player;
        (void)id;
        (void)figure;
        (void)code;
        return 0;
    }
};

// 4782 (additive): one combat stepped with a caller's clock (the server's fight clock, srv_units_fights.h). With a
// feedback, a figure in Ready sends its attack request when its machine takes it now or its combat-ready entry is over
// (whichever first), and its strike's clock (the hit moments, the strike's end) starts only when the controller's figure
// plays the attack clip: the EXE's simulation waits for the model's animation the same way (0321 4.2 slots 3-4, 5.3); a
// clip that never plays holds the fight to its limit. Everything else is the self-timed rule of choreograph(). Each step appends the controller events it made (time = the step's time); the
// result grows as it runs and is final when step() / advance() returns true.
class CombatRun {
public:
    CombatRun();
    ~CombatRun();
    CombatRun(const CombatRun&) = delete;
    CombatRun& operator=(const CombatRun&) = delete;
    // The checks and refusals of choreograph(). `clips` and `fb` (may be null) must outlive the run.
    CombatStatus start(const CombatInput& in, const CombatUnitFigures& attacker, const CombatUnitFigures& defender,
                       CombatClips& clips, const CombatParams& params, CombatFeedback* fb);
    // 4777 (additive): with the other participants' figures (as choreograph()'s overload).
    CombatStatus start(const CombatInput& in, const CombatUnitFigures& attacker, const CombatUnitFigures& defender,
                       const std::vector<CombatUnitFigures>& others, CombatClips& clips, const CombatParams& params,
                       CombatFeedback* fb);
    bool step(std::vector<TimedEvent>& out);                // one step of params.step; true when ended
    // every step the caller's clock (sum of dt) has reached. rate (5798): the playback rate already in dt (quick_combat.h):
    // the figures' clock takes at most ClockParams::max_dt x rate of it, as the controller's does at that rate (0796)
    bool advance(double dt, std::vector<TimedEvent>& out, double rate = 1.0);
    bool done() const;                                      // ended, or never started (a refusal)
    const CombatResult& result() const;
private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

// ---------------------------------------------------------------------------------------------- the art tables
// What the database gives a member (ArtDefine_UnitMemberCombats, ArtDefine_UnitMemberCombatWeapons; 0321 6).
struct CombatArtRow {
    std::set<std::string> enable;    // EnableActions, split at spaces
    bool rush = false;               // RushAttackFormation not empty
    bool last_to_die = false;        // LastToDie = 1
    bool ranged = false;             // HasShortRangedAttack or HasLongRangedAttack = 1 (the weapon of Index 0 is a
                                     // projectile weapon) [I: the weapon record's kind 1 is not a column]
    CombatMotion motion;             // 4776: MoveRadius, ShortMoveRadius, MoveRate, ShortMoveRate, TurnRateMin / Max,
                                     // ReformBeforeCombat with the EXE's defaults (CombatMotion); 4777: AttackAltitude
    bool collision = false;          // 4777: HasCollisionAttack (0321 5.3, M6): every weapon of the member is one-shot
    std::vector<CombatWeapon> weapons;   // by Index; Index >= 1 with WeaponTypeTag FLAMING_ARROW is the Vs_City one
                                         // [I: Usage is in the templates, not the table]; flight 0 (the caller's)
};
using CombatArtTables = std::map<std::string, CombatArtRow>;   // by UnitMemberType
// Reads both tables. False with `err` naming the table or column when one is missing; rows of a member without a
// Combats row are kept with the weapons only.
bool loadCombatTables(c5m::TableSource& db, CombatArtTables& out, std::string& err);
// 4783 (W33, C1; MC #8906): what the load found about the figures a landing strikes. vis_kill_columns: the database
// has ArtDefine_UnitMemberCombatWeapons.VisKillStrengthMin / Max (C1's rule); else every landing strikes one figure.
struct CombatTablesInfo {
    bool vis_kill_columns = false;
};
bool loadCombatTables(c5m::TableSource& db, CombatArtTables& out, std::string& err, CombatTablesInfo* info);
// The rule in use, as the server's log names it once per load: "VisKillStrength per landing" or "one figure per landing
// (database has no VisKillStrength columns)".
std::string combatStrikeRule(const CombatTablesInfo& info);

// The events of `r` as timeline frames of length `dt` (the first frame at t = 0 holds the events at time < dt, ...),
// numbered from `first_seq`, through max(r.end, last event) plus one frame. Empty for a refused result.
std::vector<TimelineFrame> combatFrames(const CombatResult& r, double dt, uint64_t first_seq);

}}  // namespace c5r::unitanim
