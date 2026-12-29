// render/tests/unitanim/test_combat_special.cpp - issue 4777: the special fights of the combat choreography core
// (combat.h; unit-combat-server.md "Special cases (4777)"): a city as the attacker (its strikes from its centre), the
// aircraft's flight out and back, 0321 13.4's air opening rule with 0477's submarine fix and stock's submarine loop, the
// answer of a ship (1130) and of a land figure (1180) to an air side, an interception (participant 2), a naval duel (ships
// strike from where they stand), a nuclear strike (the plot target, the area members, the effect wait, the Atomic
// Bomb's run to the 20 s limit), a garrison as an area member, and every former refusal of 4775 played; 4735's turn and
// 4745 + 4747's reform before a fight. Synthetic data
// only (no game files; the names are test strings).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <sstream>
#include <string>

#include "anim_testkit.h"
#include "c5r/unitanim/combat.h"
#include "c5r/unitanim/motion.h"   // 4735: yawFacing, FightMotion

using namespace anim_test;

namespace {

// 5050 W74 (unit-combat-server.md 18.23.2): reform_ends_at_arrival and attack_from_stance are on by default; a case
// written before 5050 that measures another rule (4735's turn, 4747's reform, 4748's city melee) runs with both off, as
// it did, and checks the default beside it where the two meet
CombatParams before5050() {
    CombatParams p;
    p.reform_ends_at_arrival = false;
    p.attack_from_stance = false;
    return p;
}
bool sameResult(const CombatResult& a, const CombatResult& b);   // below (4745's cases)

std::set<std::string> words(const std::string& s) {
    std::set<std::string> w;
    std::istringstream in(s);
    std::string x;
    while (in >> x) w.insert(x);
    return w;
}
const char* kSoldier = "Idle Attack RunCharge AttackCity Bombard Death BombardDefend Run Fortify CombatReady Walk "
                       "AttackCharge";
const char* kPlane = "Idle Attack Bombard Death Run";
const char* kShip = "Idle Attack RunCharge AttackCity Bombard Death BombardDefend Run Fortify CombatReady "
                    "AttackSurfaceToAir";

CombatMemberArt soldier(const std::string& name, int n) {
    CombatMemberArt m;
    m.member = name;
    m.count = n;
    m.domain = "Land";
    m.enable = words(kSoldier);
    m.victory = true;
    CombatWeapon blade;
    blade.sound = "METAL";
    m.weapons.push_back(blade);
    return m;
}
CombatMemberArt rifle(const std::string& name, int n) {   // a ranged member (can answer, 0321 13.3)
    CombatMemberArt m = soldier(name, n);
    m.weapons[0].projectile = true;
    m.weapons[0].sound = "BULLET";
    return m;
}
CombatMemberArt bomber(const std::string& name, int n) {
    CombatMemberArt m;
    m.member = name;
    m.count = n;
    m.domain = "Air";
    m.enable = words(kPlane);
    m.motion.move_rate = 5.4f;   // 345.6 world units per second
    m.motion.altitude = 90.0f;
    CombatWeapon gun;            // Index 0: the guns
    gun.effect = "TEST_GUN_HIT";
    gun.sound = "GUN";
    m.weapons.push_back(gun);
    CombatWeapon bomb;           // Index 1: the dropped bomb
    bomb.projectile = true;
    bomb.dropped = true;
    bomb.target_ground = true;
    bomb.speed = 0.9f;           // 57.6 world units per second: 90 / 57.6 = 1.5625 s of fall
    bomb.sound = "BOMB";
    m.weapons.push_back(bomb);
    return m;
}
CombatMemberArt ship(const std::string& name, int anti_air) {
    CombatMemberArt m;
    m.member = name;
    m.count = 1;
    m.domain = "Sea";
    m.enable = words(kShip);
    m.anti_air = anti_air;
    CombatWeapon gun;
    gun.projectile = true;
    gun.effect = "TEST_SHELL_IMPACT";
    m.weapons.push_back(gun);
    return m;
}

CombatUnitFigures unit(int32_t player, int32_t id, std::vector<CombatMemberArt> members) {
    CombatUnitFigures u;
    u.player = player;
    u.id = id;
    u.members = members;
    for (uint32_t i = 0; i < u.figures(); ++i) u.standing.push_back(static_cast<uint16_t>(i));
    return u;
}
// every standing figure at (x + 4 i, y), the root at (x, y)
CombatUnitFigures placed(CombatUnitFigures u, float x, float y) {
    u.x.clear();
    u.y.clear();
    for (size_t i = 0; i < u.standing.size(); ++i) {
        u.x.push_back(x + 4.0f * static_cast<float>(i));
        u.y.push_back(y);
    }
    u.has_centre = true;
    u.centre_x = x;
    u.centre_y = y;
    return u;
}
CombatUnitFigures centre(float x, float y) {
    CombatUnitFigures u;
    u.has_centre = true;
    u.centre_x = x;
    u.centre_y = y;
    return u;
}

class Clips : public CombatClips {
public:
    std::map<int32_t, ActionTiming> t;
    std::map<std::string, std::set<int32_t>> missing;   // member -> codes it binds no clip to
    double effect = -1;
    Clips() {
        t[1100] = timing(1.0f, {0.4889f});
        t[1130] = timing(1.2f, {0.5f});
        t[1140] = timing(1.0f, {0.3630f});
        t[1160] = timing(1.2f, {0.5759f}, true);
        t[1180] = timing(1.5f, {0.5778f}, true);
        t[1200] = timing(2.5f, {});
        for (int32_t c : {1000, 1120, 1280, 1400, 1600, 1800}) t[c] = timing(1.0f, {});
    }
    static ActionTiming timing(float d, std::vector<float> hits, bool transfer = false) {
        ActionTiming a;
        a.found = true;
        a.duration = d;
        a.hits = hits;
        a.transfer = transfer;
        return a;
    }
    ActionTiming timing(int32_t, int32_t, const CombatMemberArt& m, int32_t code) override {
        ActionTiming a;
        auto it = missing.find(m.member);
        if ((it != missing.end() && it->second.count(code)) || !t.count(code)) {
            a.why = m.member + " code " + std::to_string(code) + ": not bound (test)";
            return a;
        }
        return t[code];
    }
    double effectDuration(const std::string&) override { return effect; }
};

CombatInput record(int32_t afinal, int32_t dfinal, uint16_t flags) {
    CombatInput in;
    in.seq = 77;
    in.kind = kCombatKindUnit;
    in.flags = static_cast<uint16_t>(kCombatVisualize | kCombatGameFlagsRead | flags);
    in.attacker.owner = 0;
    in.attacker.unit = 1;
    in.attacker.final_damage = afinal;
    in.defender.owner = 63;
    in.defender.unit = 2;
    in.defender.final_damage = dfinal;
    return in;
}

size_t countSteps(const CombatResult& r, int32_t player, FigState s, int32_t code = -1) {
    size_t n = 0;
    for (auto& x : r.steps)
        if (x.player == player && x.state == s && (code < 0 || x.code == code)) ++n;
    return n;
}
}  // namespace

C5R_TEST(every_former_refusal_is_played) {
    Clips clips;
    const CombatParams p;
    auto A = unit(0, 1, {soldier("W", 5)});
    auto D = unit(63, 2, {soldier("W", 5)});
    auto played = [&](const CombatInput& in, const CombatUnitFigures& a, const CombatUnitFigures& d) {
        CombatResult r = choreograph(in, a, d, clips, p);
        if (!r.status.ok())
            c5r::test::fail(__FILE__, __LINE__, std::string("refused: ") + combatCodeName(r.status.code) + ": " +
                                                    r.status.text);
        CHECK(!r.steps.empty());
        return r;
    };
    CombatInput in = record(0, 40, kCombatRanged);   // CityAttacker
    in.kind = kCombatKindCity;
    in.attacker.unit = -1;
    in.attacker.city = 3;
    CombatResult r = played(in, CombatUnitFigures(), D);
    CHECK(!r.at_limit);
    in = record(0, 40, kCombatDefenderRetaliates);   // Nuclear (a unit defender)
    in.nuclear_level = 2;
    r = played(in, A, D);
    in = record(0, 40, kCombatDefenderRetaliates | kCombatBombing);   // a bombing run, then an air sweep
    played(in, A, D);
    in = record(0, 40, kCombatDefenderRetaliates | kCombatAirSweep);
    played(in, A, D);
    r = played(record(0, 40, kCombatDefenderRetaliates), unit(0, 1, {bomber("B", 2)}), D);   // an air attacker
    CHECK_NEAR(r.limit, 20.0, 1e-9);
    r = played(record(0, 40, kCombatDefenderRetaliates), A, unit(63, 2, {bomber("B", 2)}));   // an air defender
    CHECK_NEAR(r.limit, 20.0, 1e-9);
    in = record(0, 40, kCombatDefenderRetaliates);   // AreaMembers: one member without figures
    in.members.push_back(CombatMemberIn());
    in.members[0].player = 5;
    in.members[0].id = 9;
    in.members[0].max_hp = 100;
    r = played(in, A, D);
    CHECK_EQ(r.others.size(), 1u);
    CHECK(!r.others[0].figures);
    CHECK(!r.notes.empty() && r.notes[0].text.find("Members: 1 of 1") == 0);
    // still refused: a defender naming neither unit nor city outside a nuclear strike; a bad 4777 parameter; > 64 members
    in = record(0, 40, 0);
    in.defender.unit = -1;
    CHECK(choreograph(in, A, D, clips, p).status.code == CombatCode::BadInput);
    CombatParams q;
    q.effect_wait = -1;
    CHECK(choreograph(record(0, 40, 0), A, D, clips, q).status.code == CombatCode::BadInput);
    q = CombatParams();
    q.air_flight = std::nan("");
    CHECK(choreograph(record(0, 40, 0), A, D, clips, q).status.code == CombatCode::BadInput);
    in = record(0, 40, 0);
    in.members.resize(65);
    CHECK(choreograph(in, A, D, clips, p).status.code == CombatCode::BadInput);
}

C5R_TEST(a_city_attacker_strikes_from_its_centre) {
    Clips clips;
    CombatParams p;
    p.city_effect = "TEST_CITY_IMPACT";
    p.city_sound = "TEST_CITY_SHOT";
    CombatInput in = record(0, 60, kCombatRanged);   // the DLL's city strike: ranged, no retaliation
    in.kind = kCombatKindCity;
    in.attacker.unit = -1;
    in.attacker.city = 3;
    in.attacker.owner = 0;
    in.attacker.max_hp = 300;
    // 6 figures, 60 of 100: round(2.4) = 2 survive... livingFigures decides; the planned deaths and the owed hit
    CombatResult r = choreograph(in, centre(0, 0), placed(unit(63, 2, {soldier("S", 6)}), 128, 0), clips, p);
    CHECK(r.status.ok());
    CHECK(!r.at_limit);
    CHECK(r.attacker.city && !r.attacker.figures);
    CHECK(r.defender.planned > 0);
    CHECK_EQ(r.defender.died, r.defender.planned);
    CHECK_EQ(r.defender.paid, 1u);
    // the volley: one shot per need, from the city's centre, the first at city_strike_at + city_flight
    size_t shots = 0;
    double first = 1e9;
    for (auto& h : r.hits) {
        CHECK(h.city && h.code == 0 && h.figure == 0 && h.player == 0 && h.id == -1);
        CHECK(h.has_origin && h.origin[0] == 0 && h.origin[1] == 0);
        CHECK(h.has_pos && h.pos[0] >= 128);
        CHECK(h.effect == "TEST_CITY_IMPACT" && h.sound == "TEST_CITY_SHOT");
        first = std::min(first, h.time);
        ++shots;
    }
    CHECK_EQ(shots, static_cast<size_t>(r.defender.planned + 1));
    CHECK_NEAR(first, p.city_strike_at + p.city_flight, 1.0 / 30.0 + 1e-9);
    // the defender does not answer: 1280 bombard defend, no strike
    CHECK_EQ(countSteps(r, 63, FigState::Strike), 0u);
    CHECK(countSteps(r, 63, FigState::Defend, 1280) > 0);
    // a city defender's return fire now leaves the city's centre too (4775's rule, 4777's origin)
    CombatInput m = record(12, 70, kCombatDefenderRetaliates);
    m.kind = kCombatKindCity;
    m.defender.unit = -1;
    m.defender.city = 7;
    m.defender.max_hp = 258;
    CombatResult c = choreograph(m, placed(unit(0, 1, {soldier("W", 5)}), 0, 0), centre(128, 0), clips, p);
    CHECK(c.status.ok() && !c.at_limit);
    bool fromCity = false;
    for (auto& h : c.hits)
        if (h.city) fromCity = h.has_origin && h.origin[0] == 128 && h.result == HitResult::Death;
    CHECK(fromCity);
}

C5R_TEST(an_aircraft_flies_out_strikes_and_flies_home) {
    Clips clips;
    CombatParams p;
    CombatInput in = record(0, 40, kCombatDefenderRetaliates | kCombatBombing);
    in.attacker.damage = 0;   // no answer from the ground (13.4's opening rule)
    auto B = placed(unit(0, 1, {bomber("B", 1)}), 0, 0);
    auto D = placed(unit(63, 2, {soldier("W", 5)}), 256, 0);
    CombatResult r = choreograph(in, B, D, clips, p);
    CHECK(r.status.ok());
    CHECK(!r.at_limit);
    CHECK_NEAR(r.limit, 20.0, 1e-9);
    // out: one air move at the altitude, back: one air move down to the base
    const FigureMove* out = nullptr;
    const FigureMove* back = nullptr;
    for (auto& mv : r.moves) {
        if (mv.player != 0) continue;
        CHECK(mv.air);
        if (mv.back) back = &mv;
        else if (!out) out = &mv;
    }
    CHECK(out != nullptr && back != nullptr);
    if (out && back) {
        CHECK_NEAR(out->t0, 0.0, 1e-9);
        CHECK_NEAR(out->z1, 90.0, 1e-6);
        CHECK_NEAR(out->x0, 0.0, 1e-6);
        // to within MoveRadius (3.5) of the target figure at 345.6 units per second
        const double d = std::sqrt((out->x1 - out->x0) * (out->x1 - out->x0) + (out->y1 - out->y0) * (out->y1 - out->y0));
        CHECK_NEAR(out->t1 - out->t0, d / (5.4 * 64.0), 1e-6);
        CHECK(back->t0 > out->t1);
        CHECK_NEAR(back->x1, 0.0, 1e-6);
        CHECK_NEAR(back->z1, 0.0, 1e-6);
        CHECK(r.end + 1.0 / 30.0 + 1e-9 >= back->t1);   // the fight ends when it is home (or its last death is played)
        CHECK(r.end < back->t1 + 2.5 + 1e-9);
    }
    // the strike: 1180 bombard over the ground with the dropped bomb, which falls 90 / (0.9 x 64) s and lands below it
    CHECK(countSteps(r, 0, FigState::Strike, 1180) > 0);
    bool bomb = false;
    for (auto& h : r.hits)
        if (h.player == 0) {
            CHECK(h.projectile && h.sound == "BOMB");
            CHECK_NEAR(h.time - h.launch, 90.0 / (0.9 * 64.0), 1e-6);
            CHECK(h.has_origin && h.has_pos && h.pos[0] == h.origin[0] && h.origin[2] == 90.0f);
            bomb = true;
        }
    CHECK(bomb);
    CHECK_EQ(r.defender.died, r.defender.planned);
    // no victory pose for an aircraft; the defender bombard-defends (damage 0: 13.4)
    CHECK_EQ(countSteps(r, 0, FigState::Victory), 0u);
    CHECK_EQ(countSteps(r, 63, FigState::Strike), 0u);
    // without positions: out and back take air_flight each, no moves
    CombatResult n = choreograph(in, unit(0, 1, {bomber("B", 1)}), unit(63, 2, {soldier("W", 5)}), clips, p);
    CHECK(n.status.ok() && !n.at_limit && n.moves.empty());
    double outEnd = -1, backStart = -1;
    for (auto& s : n.steps)
        if (s.player == 0 && s.state == FigState::Approach) {
            if (outEnd < 0) outEnd = s.time + p.air_flight;
            else backStart = s.time;
        }
    CHECK(outEnd > 0 && backStart > outEnd);
    // the fight ends when the bomber is home or the last dying figure is removed, whichever is later (4783 C2: the owed
    // hit goes with the first death, so the bomber flies home one strike earlier and the last removal can come after it)
    double lastRemoved = 0;
    for (auto& s : n.steps)
        if (s.state == FigState::Removed) lastRemoved = std::max(lastRemoved, s.time);
    CHECK_NEAR(n.end, std::max(backStart + p.air_flight, lastRemoved), 1.0 / 30.0 + 1e-9);
}

C5R_TEST(the_air_opening_rule_0477s_fix_and_the_answer_to_an_air_side) {
    Clips clips;
    CombatParams p;
    auto B = [] { return unit(0, 1, {bomber("B", 1)}); };
    // stock: a bomber on a submarine whose machine takes no 1130, the attacker damaged (5) and retaliation set: the
    // submarine must answer and cannot: the fight holds to the 20 s limit (0321 12.2, 13.4-13.5 [L 0456, 0477])
    CombatInput in = record(5, 31, kCombatDefenderRetaliates | kCombatBombing);
    in.attacker.damage = 5;
    CombatResult stock = choreograph(in, B(), unit(63, 2, {ship("SUB", 0)}), clips, p);
    CHECK(stock.status.ok());
    CHECK(stock.at_limit);
    CHECK_NEAR(stock.end, 20.0, 1e-9);
    CHECK_EQ(stock.attacker.owed, 1u);
    CHECK_EQ(stock.attacker.paid, 0u);
    bool noAA = false;
    for (auto& n : stock.notes) noAA = noAA || n.text.find("NoAntiAir") == 0;
    CHECK(noAA);
    CHECK(countSteps(stock, 63, FigState::Strike, 1130) > 0);
    // 0477's fix: the record carries the attacker's damage in this combat as 0 and no retaliation: the submarine
    // bombard-defends, the attacker owes nothing, the fight ends by itself (stock with the fix: 1.87-3.87 s [L 0477])
    in.flags = static_cast<uint16_t>(kCombatVisualize | kCombatGameFlagsRead | kCombatBombing);
    in.attacker.damage = 0;
    CombatResult fixed = choreograph(in, B(), unit(63, 2, {ship("SUB", 0)}), clips, p);
    CHECK(fixed.status.ok() && !fixed.at_limit);
    CHECK(fixed.end < 6.0);
    CHECK_EQ(fixed.attacker.owed, 0u);
    CHECK(countSteps(fixed, 63, FigState::Defend, 1280) > 0);
    CHECK_EQ(countSteps(fixed, 63, FigState::Strike), 0u);
    // a ship without a 1130 clip whose machine is not known: it requests 1130 and plays its attack (13.5: a frigate's
    // 3.4 s); the attacker's owed hit is paid
    in = record(5, 31, kCombatDefenderRetaliates | kCombatBombing);
    in.attacker.damage = 5;
    Clips noClip;
    noClip.missing["FRIGATE"] = {1130};
    CombatResult frigate = choreograph(in, B(), unit(63, 2, {ship("FRIGATE", -1)}), noClip, p);
    CHECK(frigate.status.ok() && !frigate.at_limit);
    CHECK(countSteps(frigate, 63, FigState::Strike, 1130) > 0);
    CHECK_EQ(frigate.attacker.paid, 1u);
    // a land figure answers with 1180; with the damage not known (-1) the retaliate byte decides
    in.attacker.damage = -1;
    CombatResult land = choreograph(in, B(), unit(63, 2, {rifle("INF", 4)}), clips, p);
    CHECK(land.status.ok() && !land.at_limit);
    CHECK(countSteps(land, 63, FigState::Strike, 1180) > 0);
    CHECK_EQ(land.attacker.paid, 1u);
    // the defenders fire only at an aircraft that has arrived over them
    double arrive = 1e9, firstAnswer = 1e9;
    for (auto& s : land.steps) {
        if (s.player == 0 && s.state == FigState::Ready) arrive = std::min(arrive, s.time);
        if (s.player == 63 && s.state == FigState::Strike) firstAnswer = std::min(firstAnswer, s.time);
    }
    CHECK(firstAnswer + 1e-9 >= arrive);
}

C5R_TEST(an_interception_is_participant_2) {
    Clips clips;
    CombatParams p;
    // a bomber (2 figures, killed by the interception: 100 of 100) intercepted by a fighter (3 figures, unhurt)
    CombatInput in = record(100, 0, kCombatBombing);
    in.attacker.damage = 0;
    in.interceptor.owner = 63;
    in.interceptor.unit = 5;
    in.interceptor.damage = 100;
    auto B = placed(unit(0, 1, {bomber("B", 2)}), 0, 0);
    auto D = placed(unit(63, 2, {soldier("W", 5)}), 256, 0);
    auto F = placed(unit(63, 5, {bomber("F", 3)}), 300, 64);
    CombatResult r = choreograph(in, B, D, {F}, clips, p);
    CHECK(r.status.ok());
    CHECK(!r.at_limit);
    CHECK_EQ(r.others.size(), 1u);
    CHECK(r.others[0].figures && r.others[0].player == 63 && r.others[0].id == 5);
    // the bomber's two figures die by the fighter's guns (1100: air against air), and the defender owes nothing (the
    // attacker is killed and there is an interceptor, 13.4)
    CHECK_EQ(r.attacker.planned, 2u);
    CHECK_EQ(r.attacker.died, 2u);
    CHECK_EQ(r.defender.owed, 0u);
    CHECK(countSteps(r, 63, FigState::Strike, 1100) > 0);
    for (auto& h : r.hits)
        if (h.result == HitResult::Death && h.target_player == 0) {
            CHECK(h.player == 63 && h.id == 5);
            CHECK(h.effect == "TEST_GUN_HIT" && h.sound == "GUN");
        }
    // the fighter flies out and home
    size_t out = 0, back = 0;
    for (auto& mv : r.moves)
        if (mv.player == 63 && mv.id == 5) (mv.back ? back : out)++;
    CHECK(out > 0 && back > 0);
    // an aborted interception (the attacker's final damage 0, the interceptor's damage > 0, VP's GenerateAirCombatInfo):
    // the attacker owes the interception one hit [I], the defender one
    in.attacker.final_damage = 0;
    CombatResult a = choreograph(in, B, D, {F}, clips, p);
    CHECK(a.status.ok() && !a.at_limit);
    CHECK_EQ(a.attacker.owed, 1u);
    CHECK_EQ(a.attacker.paid, 1u);
    CHECK_EQ(a.defender.owed, 1u);
    // the interceptor's figures not given: it takes part without figures, named in a note
    CombatResult g = choreograph(in, B, D, clips, p);
    CHECK(g.status.ok());
    CHECK(!g.others[0].figures);
    bool named = false;
    for (auto& n : g.notes) named = named || n.text.find("Members: the interceptor") == 0;
    CHECK(named);
}

C5R_TEST(a_naval_duel_approaches_or_strikes_from_where_the_ships_stand) {
    Clips clips;
    CombatParams p;
    p.ship_stock_melee = false;   // 0987: the rule ships_approach measures (the stock naval melee is the case below)
    CombatInput in = record(17, 51, kCombatDefenderRetaliates);
    auto A = placed(unit(0, 1, {ship("IRONCLAD", -1)}), 0, 0);
    auto D = placed(unit(63, 2, {ship("FRIGATE", -1)}), 64, 0);
    // the default (ships_approach): 4776's land rule, the ship moves to its target first
    CombatResult m = choreograph(in, A, D, clips, p);
    CHECK(m.status.ok() && !m.at_limit);
    CHECK(!m.moves.empty());
    CHECK(!m.notes.empty() && m.notes[0].text.find("Naval") == 0);
    // off: the ship strikes from where it stands: no move, shorter
    p.ships_approach = false;
    CombatResult r = choreograph(in, A, D, clips, p);
    CHECK(r.status.ok() && !r.at_limit);
    CHECK(r.moves.empty());
    CHECK(countSteps(r, 0, FigState::Strike) > 0);
    CHECK_EQ(countSteps(r, 0, FigState::Approach), 0u);
    CHECK(m.end > r.end);
}

// 0987 step 2 (CombatParams::ship_stock_melee; unit-combat-server.md 18.62 [L], 18.67): stock's melee ship turns broadside,
// stops, enters combat ready from idle and strikes from its own plot; after a kill it stands until the dying ship is gone,
// then runs into the plot of its advance and the fight ends ship_advance_snap short of it; without a kill both ships stand
// ship_end_wait_s after the strike. Off: the ships_approach rule before 0987.
C5R_TEST(p8_a_melee_ship_strikes_in_place_and_runs_into_the_dead_ships_plot) {
    Clips clips;
    clips.t[1440] = Clips::timing(0.6f, {});   // the run stop
    const CombatParams p;                      // ship_stock_melee on (the default)
    CHECK(p.ship_stock_melee);
    auto A = placed(unit(0, 1, {ship("DESTROYER", -1)}), 0, 0);
    auto D = placed(unit(63, 2, {ship("FRIGATE", -1)}), 64, 0);
    A.has_facing = D.has_facing = true;
    A.facing_yaw = yawFacing(64, 0);    // the target lies on its heading: stock turns broadside all the same
    D.facing_yaw = yawFacing(-64, 0);
    CombatInput kill = record(5, 100, kCombatDefenderRetaliates | kCombatAttackerAdvances);
    kill.has_attacker_end_home = true;  // its advance: the dead ship's plot
    kill.attacker_end_x = 64;
    kill.attacker_end_y = 0;
    const CombatResult r = choreograph(kill, A, D, clips, p);
    CHECK(r.status.ok() && !r.at_limit);
    CHECK(r.defender.killed && r.defender.died == 1);
    const float kTwoPi = 6.2831853f, kQuarter = 1.5707963f;
    const FigureMove *turn = nullptr, *run = nullptr, *dturn = nullptr;
    for (const FigureMove& mv : r.moves) {
        if (mv.player == 0 && mv.turn && !turn) turn = &mv;
        if (mv.player == 0 && !mv.turn && !run) run = &mv;
        if (mv.player == 63 && mv.turn && !dturn) dturn = &mv;
    }
    // (1) no approach: a broadside turn in place, its heading kept; both ships turn
    CHECK(turn && turn->keep_yaw && turn->x0 == turn->x1 && turn->y0 == turn->y1);
    CHECK(turn && std::fabs(std::fabs(std::remainder(turn->yaw1 - yawFacing(64, 0), kTwoPi)) - kQuarter) < 1e-4f);
    CHECK(dturn && dturn->keep_yaw &&
          std::fabs(std::fabs(std::remainder(dturn->yaw1 - yawFacing(-64, 0), kTwoPi)) - kQuarter) < 1e-4f);
    CHECK_EQ(countSteps(r, 0, FigState::Approach), 0u);
    CHECK_EQ(countSteps(r, 0, FigState::Charge), 0u);
    double stop = -1, entry = -1, strike = -1, removed = -1, release = -1, reface = -1;
    for (const FigureStep& s : r.steps) {
        if (s.player == 0 && s.state == FigState::Look && s.code == 1000 && stop < 0) stop = s.time;
        if (s.player == 0 && s.code == 1600 && entry < 0) entry = s.time;
        if (s.player == 0 && s.state == FigState::Strike && strike < 0) strike = s.time;
        if (s.player == 63 && s.state == FigState::Removed) removed = s.time;
        if (s.player == 0 && s.state == FigState::Done && s.code == 1400) release = s.time;
        if (s.player == 0 && s.state == FigState::Reface) reface = s.time;
    }
    // the stop after the turn (its 1440), then 1600 from idle with the whole entry, then the strike from its spot
    CHECK(turn && stop + 1e-9 >= turn->t1 && entry + 1e-9 >= stop + 0.6 && strike + 1e-6 >= entry + 1.0);
    // the broadside heading is kept while it stands (FightMotion)
    FightMotion fm;
    CHECK(fm.build(r, A, D).ok());
    FigurePose ps;
    CHECK(turn && fm.pose(strike, 0, 1, 0, ps) && std::fabs(std::remainder(ps.yaw - turn->yaw1, kTwoPi)) < 1e-4f);
    // (2) it stands until the dying ship is removed, then runs at 50 units/s; the fight ends 2.9 short of the plot
    CHECK(removed > 0 && release + 1e-9 >= removed && release < removed + 1.5 / 30.0);
    CHECK(run && run->code == 1400 && std::fabs(run->t0 - release) < 1e-9);
    if (run) {
        const double left = std::hypot(64.0 - run->x1, 0.0 - run->y1);
        CHECK(std::fabs(left - 2.9) < 1e-3);
        const double len = std::hypot(static_cast<double>(run->x1 - run->x0), static_cast<double>(run->y1 - run->y0));
        CHECK(std::fabs(len / (run->t1 - run->t0) - 50.0) < 1e-3);
        CHECK(r.end + 1e-9 >= run->t1 && r.end < run->t1 + 1.0 / 30.0 + 1e-9);
    }
    CHECK(reface > 0 && std::fabs(reface - r.end) < 1e-9);   // its 1000 in the last step: the run stop after the end
    // 5136 (CombatParams::limit_cut_walker_refaces): the limit inside the run into the plot cuts it; on (the default) the
    // ship refaces (7, 1000) at the limit, off its last request stays the run (1400), the only difference
    if (run && run->t1 > release + 0.3) {
        CombatParams on = p, off = p;
        on.limit = off.limit = release + 0.2;
        off.limit_cut_walker_refaces = false;
        const CombatResult c = choreograph(kill, A, D, clips, on), d = choreograph(kill, A, D, clips, off);
        CHECK(c.status.ok() && d.status.ok() && c.at_limit && d.at_limit);
        const FigureStep *lc = nullptr, *ld = nullptr;
        for (const FigureStep& s : c.steps)
            if (s.player == 0) lc = &s;
        for (const FigureStep& s : d.steps)
            if (s.player == 0) ld = &s;
        CHECK(ld && ld->state == FigState::Done && ld->code == 1400);
        CHECK(lc && lc->state == FigState::Reface && lc->code == 1000 && std::fabs(lc->time - c.end) < 1e-9);
        CHECK_EQ(c.steps.size(), d.steps.size() + 1);
        CHECK(c.moves.size() == d.moves.size() && c.hits.size() == d.hits.size());
    } else {
        CHECK(false);   // the run into the plot is long enough to cut (61 units at 50 units/s)
    }
    // no end home (no advance): no run, it stands, a shorter fight
    CombatInput stay = kill;
    stay.has_attacker_end_home = false;
    const CombatResult s = choreograph(stay, A, D, clips, p);
    CHECK(s.status.ok() && !s.at_limit);
    bool moved = false;
    for (const FigureMove& mv : s.moves) moved = moved || (mv.player == 0 && !mv.turn);
    CHECK(!moved);
    CHECK(s.end < r.end);
    // no kill: both strike from their spots and the fight ends when the strikes end (no run)
    const CombatResult n = choreograph(record(22, 41, kCombatDefenderRetaliates), A, D, clips, p);
    CHECK(n.status.ok() && !n.at_limit);
    bool nmoved = false;
    for (const FigureMove& mv : n.moves) nmoved = nmoved || !mv.turn;
    CHECK(!nmoved);
    CHECK(countSteps(n, 0, FigState::Strike) > 0 && countSteps(n, 63, FigState::Strike) > 0);
    // off: the rule before 0987 (ships_approach: the ship runs at its target; no broadside, no run into the plot)
    CombatParams q;
    q.ship_stock_melee = false;
    const CombatResult o = choreograph(kill, A, D, clips, q);
    CHECK(o.status.ok() && !o.at_limit);
    CHECK(countSteps(o, 0, FigState::Approach) + countSteps(o, 0, FigState::Charge) > 0);
    bool kept = false;
    for (const FigureMove& mv : o.moves) kept = kept || mv.keep_yaw;
    CHECK(!kept);
    // a land melee is not touched by the knob
    auto L = placed(unit(0, 1, {soldier("W", 5)}), 0, 0);
    auto M = placed(unit(63, 2, {soldier("W", 5)}), 64, 0);
    CHECK(sameResult(choreograph(record(10, 100, kCombatDefenderRetaliates), L, M, clips, p),
                     choreograph(record(10, 100, kCombatDefenderRetaliates), L, M, clips, q)));
}

// 5099 (CombatParams::ship_turn_by_angle; unit-combat-server.md 18.120): stock's melee ships turn broadside at their
// member's TurnRateMin, so the turn and phase 2 last by the angle (stock nv_nk, 30 degrees: 0xF 0.20 s, first cannon
// 1.88 s; nv_nk_se, 90 degrees: 0xF 0.50 s, first cannon 2.18-2.23 s [L 18.62]); route S before 5099 clamped the turn to
// turn_min and held the stance to attack_turn_stance_s, one phase 2 at any angle. Lines marked 5099-knob name the switch
// (a failing-first build on main leaves them out). Off: the rule before 5099.
C5R_TEST(p8_a_ships_broadside_turn_lasts_by_its_angle) {
    Clips clips;
    clips.t[1440] = Clips::timing(0.6f, {});   // the run stop
    const float kTwoPi = 6.2831853f, kSixth = kTwoPi / 6.0f;
    struct Arm {
        double t0 = -1, turn = -1, dturn = -1, stop = -1, strike = -1;
        CombatResult r;
    };
    // both ships' headings off_steps x 60 degrees off their target: 0 = the target on the heading, a 90 degree turn to
    // broadside (nv_nk_se); 1 = a 30 degree turn (nv_nk, the ships' creation facing SE and the target W / E)
    auto fight = [&](int off_steps, const CombatParams& p) {
        auto A = placed(unit(0, 1, {ship("DESTROYER", -1)}), 0, 0);
        auto D = placed(unit(63, 2, {ship("DESTROYER", -1)}), 64, 0);
        A.has_facing = D.has_facing = true;
        A.facing_yaw = std::remainder(yawFacing(64, 0) + off_steps * kSixth, kTwoPi);
        D.facing_yaw = std::remainder(yawFacing(-64, 0) + off_steps * kSixth, kTwoPi);
        Arm a;
        a.r = choreograph(record(22, 41, kCombatDefenderRetaliates), A, D, clips, p);
        for (const FigureMove& mv : a.r.moves) {
            if (mv.player == 0 && mv.turn && a.turn < 0) {
                a.t0 = mv.t0;
                a.turn = mv.t1 - mv.t0;
            }
            if (mv.player == 63 && mv.turn && a.dturn < 0) a.dturn = mv.t1 - mv.t0;
        }
        for (const FigureStep& s : a.r.steps) {
            if (s.player == 0 && s.state == FigState::Look && s.code == 1000 && a.stop < 0) a.stop = s.time;
            if (s.player == 0 && s.state == FigState::Strike && a.strike < 0) a.strike = s.time;
        }
        return a;
    };
    const CombatParams p;                      // the default
    CHECK(p.ship_turn_by_angle);               // 5099-knob
    CombatParams q;
    q.ship_turn_by_angle = false;              // 5099-knob
    const double rmin = CombatMemberArt().motion.turn_rate_min;   // the EXE's default, 0.5 turns per second
    const Arm n90 = fight(0, p), n30 = fight(1, p), o90 = fight(0, q), o30 = fight(1, q);
    for (const Arm* a : {&n90, &n30, &o90, &o30}) {
        CHECK(a->r.status.ok() && !a->r.at_limit);
        CHECK(a->turn > 0 && a->dturn > 0 && a->stop > 0 && a->strike > 0);
        CHECK(a->stop + 1e-9 >= a->t0 + a->turn);   // the stop after the turn
    }
    // on: the turn lasts its angle at TurnRateMin, for both ships (a quarter turn 0.5 s, a twelfth 0.167 s)
    CHECK(std::fabs(n90.turn - 0.25 / rmin) < 1e-3 && std::fabs(n90.dturn - 0.25 / rmin) < 1e-3);
    CHECK(std::fabs(n30.turn - (1.0 / 12.0) / rmin) < 1e-3 && std::fabs(n30.dturn - (1.0 / 12.0) / rmin) < 1e-3);
    // so the 90 degree fight strikes later by the difference of the turns, as stock's (phase 2 +0.30 s, cannon +0.30-0.35)
    CHECK(n90.strike - n30.strike > 0.30 && n90.strike - n30.strike < 0.37);
    // the 30 degree fight keeps its strike (route S's nv_nk already met stock's 1.88 s: 1.87)
    CHECK(std::fabs(n30.strike - o30.strike) < 1.0 / 30.0 + 1e-6);
    // off: the rule before 5099, one phase 2 at any angle
    CHECK(std::fabs(o90.strike - o30.strike) < 1e-6);
    // a land figure's turn is not touched by the switch: a ranged fight whose crew stands 120 degrees off its target
    CombatMemberArt gun = soldier("G", 3);
    gun.weapons[0].projectile = true;
    auto L = placed(unit(0, 1, {gun}), 0, 0);
    auto M = placed(unit(63, 2, {soldier("W", 5)}), 128, 0);
    L.has_facing = M.has_facing = true;
    L.facing_yaw = std::remainder(yawFacing(128, 0) + 2 * kSixth, kTwoPi);
    M.facing_yaw = yawFacing(-128, 0);
    const CombatInput ranged = record(0, 30, kCombatRanged);
    CHECK(sameResult(choreograph(ranged, L, M, clips, p), choreograph(ranged, L, M, clips, q)));
}

C5R_TEST(a_nuke_is_an_area_strike_that_waits_for_its_effect) {
    CombatParams p;
    // a Nuclear Missile (a collision attacker: it dies at its own hit) on a plot with no defender; two damage members: a
    // unit with figures (killed) and a city
    CombatMemberArt missile = bomber("MISSILE", 1);
    missile.weapons.clear();
    CombatWeapon warhead;
    warhead.one_shot = true;   // the member's HasCollisionAttack (M6)
    warhead.effect = "TEST_NUCLEAR_BOMB";
    warhead.sound = "TEST_1TON";
    warhead.area_delay = 0.5f;
    warhead.wait_effect = true;
    missile.weapons.push_back(warhead);
    CombatInput in = record(0, 0, kCombatBombing);
    in.nuclear_level = 3;
    in.defender.unit = -1;
    in.defender.owner = -1;
    CombatMemberIn u;
    u.player = 63;
    u.id = 8;
    u.final_damage = 100;
    u.max_hp = 100;
    CombatMemberIn c;
    c.player = 63;
    c.id = 4;
    c.flags = 1;
    c.final_damage = 80;
    c.max_hp = 300;
    in.members = {u, c};
    auto M = placed(unit(0, 1, {missile}), 0, 0);
    auto V = placed(unit(63, 8, {soldier("V", 4)}), 260, 10);
    Clips clips;
    CombatResult r = choreograph(in, M, centre(256, 0), {V}, clips, p);
    CHECK(r.status.ok());
    CHECK(!r.at_limit);
    CHECK_NEAR(r.limit, 20.0, 1e-9);
    CHECK_EQ(r.others.size(), 2u);
    CHECK(r.others[0].figures && !r.others[1].figures && r.others[1].city);
    CHECK_EQ(r.others[0].died, 4u);
    // the blast: one hit on the plot with the effect and sound; the member's four deaths 0.5 s later, as area hits
    double blast = -1;
    for (auto& h : r.hits)
        if (!h.area && h.player == 0) {
            CHECK(h.effect == "TEST_NUCLEAR_BOMB" && h.sound == "TEST_1TON");
            CHECK(h.has_pos && h.pos[0] == 256 && h.target_figure == -1);
            blast = h.time;
        }
    CHECK(blast > 0);
    size_t area = 0;
    for (auto& h : r.hits)
        if (h.area) {
            CHECK_NEAR(h.time, blast + 0.5, 1.0 / 30.0 + 1e-9);
            CHECK(h.target_player == 63 && h.target_id == 8 && h.result == HitResult::Death);
            ++area;
        }
    CHECK_EQ(area, 4u);
    // the missile dies at its own hit; the fight waits effect_wait for the effect after the blast
    CHECK(countSteps(r, 0, FigState::Dying, 1200) == 1);
    CHECK_NEAR(r.end, blast + p.effect_wait, 1.0 / 30.0 + 1e-9);
    // the effect player names its length: that wins
    Clips named;
    named.effect = 2.0;
    CombatResult e = choreograph(in, M, centre(256, 0), {V}, named, p);
    CHECK(e.status.ok() && !e.at_limit);
    CHECK(e.end < blast + 0.5 + 2.5 + 2.0 / 30.0);   // then the member's deaths (0.5 s, a 2.5 s death clip) end it
    CHECK(e.end < r.end);
    // the Atomic Bomb: a dropped bomb with WaitForEffectCompletion and no HitEffect holds to the 20 s limit, as stock
    // ([L 0553] 6 of 6); with unnamed_effect_holds off it ends by itself
    CombatMemberArt atom = bomber("ATOM", 1);
    atom.weapons[1].wait_effect = true;
    atom.weapons[1].area_delay = 0.5f;
    atom.weapons[1].effect.clear();
    in.nuclear_level = 2;
    CombatResult b = choreograph(in, placed(unit(0, 1, {atom}), 0, 0), centre(256, 0), {V}, clips, p);
    CHECK(b.status.ok());
    CHECK(b.at_limit);
    CHECK_NEAR(b.end, 20.0, 1e-9);
    CHECK_EQ(b.others[0].died, 4u);   // the blast's deaths come long before the limit
    p.unnamed_effect_holds = false;
    CombatResult b2 = choreograph(in, placed(unit(0, 1, {atom}), 0, 0), centre(256, 0), {V}, clips, p);
    CHECK(b2.status.ok() && !b2.at_limit);
    CHECK(b2.end < 10.0);
}

C5R_TEST(a_garrison_is_an_area_member_of_a_city_attack) {
    Clips clips;
    CombatParams p;
    // a swordsman on a city with a garrison (0557 g1: the garrison took 17 of 100)
    CombatInput in = record(18, 24, kCombatDefenderRetaliates);
    in.kind = kCombatKindCity;
    in.defender.unit = -1;
    in.defender.city = 7;
    in.defender.max_hp = 258;
    CombatMemberIn g;
    g.player = 63;
    g.id = 9;
    g.final_damage = 60;
    g.max_hp = 100;
    in.members = {g};
    auto A = placed(unit(0, 1, {soldier("S", 5)}), 0, 0);
    auto G = placed(unit(63, 9, {soldier("G", 5)}), 120, 4);
    CombatResult r = choreograph(in, A, centre(128, 0), {G}, clips, p);
    CHECK(r.status.ok() && !r.at_limit);
    CHECK_EQ(r.others.size(), 1u);
    CHECK(r.others[0].planned > 0);
    CHECK_EQ(r.others[0].died, r.others[0].planned);
    // the garrison's deaths fall at the attacker's first hit on the city; its figures bombard-defend meanwhile
    double firstOnCity = 1e9, firstArea = 1e9;
    for (auto& h : r.hits) {
        if (!h.area && h.player == 0 && h.target_id == -1) firstOnCity = std::min(firstOnCity, h.time);
        if (h.area) firstArea = std::min(firstArea, h.time);
    }
    CHECK_NEAR(firstArea, firstOnCity, 1.0 / 30.0 + 1e-9);
    CHECK(countSteps(r, 63, FigState::Defend, 1280) > 0);
    CHECK_EQ(countSteps(r, 63, FigState::Strike), 0u);
    // deterministic
    CombatResult again = choreograph(in, A, centre(128, 0), {G}, clips, p);
    CHECK_EQ(again.steps.size(), r.steps.size());
    CHECK_NEAR(again.end, r.end, 1e-12);
}

namespace {
// the controller's live answers: a ship's machine that takes 1130 but plays its attack clip (13.5)
class ShipFeedback : public CombatFeedback {
public:
    bool accepts(int32_t, int32_t, uint16_t, int32_t) override { return true; }
    bool playing(int32_t player, int32_t, uint16_t, int32_t code) override {
        return player == 63 ? code == 1100 : true;
    }
};
}  // namespace

C5R_TEST(a_live_ship_answers_1130_with_its_attack_clip) {
    Clips noClip;
    noClip.missing["FRIGATE"] = {1130};
    CombatParams p;
    CombatInput in = record(5, 31, kCombatDefenderRetaliates | kCombatBombing);
    in.attacker.damage = 5;
    ShipFeedback fb;
    CombatRun run;
    CHECK(run.start(in, unit(0, 1, {bomber("B", 1)}), unit(63, 2, {ship("FRIGATE", -1)}), {}, noClip, p, &fb).ok());
    std::vector<TimedEvent> out;
    bool end = false;
    for (int k = 0; k < 30 * 25 && !end; ++k) end = run.advance(1.0 / 30.0, out);
    CHECK(end);
    const CombatResult& r = run.result();
    CHECK(!r.at_limit);
    CHECK_EQ(r.attacker.paid, 1u);
    bool aa = false;
    for (auto& e : out) aa = aa || (e.ev.player == 63 && e.ev.action == ActionKind::AntiAir);
    CHECK(aa);
}

// ---- 4735 (unit-combat-server.md 10.11): the turn before a fight whose figures stand (CombatParams::turn_first)
namespace {
const double kPi = 3.14159265358979323846;
CombatUnitFigures facingWay(CombatUnitFigures u, float dx, float dy) {
    u.has_facing = true;
    u.facing_yaw = yawFacing(dx, dy);
    return u;
}
double firstStep(const CombatResult& r, int32_t player, FigState s) {
    for (auto& x : r.steps)
        if (x.player == player && x.state == s) return x.time;
    return -1;
}
double firstHit(const CombatResult& r) { return r.hits.empty() ? -1 : r.hits.front().time; }
}  // namespace

C5R_TEST(a_ranged_attacker_facing_away_turns_first_with_the_run) {
    Clips clips;
    CombatParams p = before5050();   // 5050 apart (its stance is a Turn too); the default below
    const CombatInput in = record(0, 40, kCombatRanged);
    // the attacker faces west, its target stands east of it; the defender already faces the attacker
    const CombatUnitFigures A = facingWay(placed(unit(0, 1, {rifle("R", 3)}), 0, 0), -1, 0);
    const CombatUnitFigures D = facingWay(placed(unit(63, 2, {soldier("S", 6)}), 128, 0), -1, 0);
    CombatResult r = choreograph(in, A, D, clips, p);
    CHECK(r.status.ok());
    CHECK(!r.at_limit);
    CHECK_EQ(countSteps(r, 0, FigState::Turn, 1400), 3u);   // every attacker figure, the run requested
    CHECK_EQ(countSteps(r, 63, FigState::Turn), 0u);        // within 30 degrees: no turn
    const double want = kPi / (2 * kPi * 0.75);   // 180 degrees at TurnRateMin + 0.5 x (Max - Min) = 0.75 turns per second
    size_t turns = 0;
    for (auto& m : r.moves) {
        if (!m.turn) continue;
        ++turns;
        CHECK(m.player == 0 && m.id == 1 && m.code == 1400);
        CHECK_NEAR(m.t0, 0, 1e-9);
        CHECK_NEAR(m.t1 - m.t0, want, 1e-4);
        CHECK(m.x0 == m.x1 && m.y0 == m.y1);   // in place
        CHECK_NEAR(m.yaw0, yawFacing(-1, 0), 1e-6);
        CHECK_NEAR(std::remainder(m.yaw1 - yawFacing(1, 0), 2 * kPi), 0, 1e-3);   // ends facing the defender (east)
    }
    CHECK_EQ(turns, 3u);
    for (auto& s : r.steps)   // turned: combat ready, then the bombard, as before
        if (s.player == 0 && s.state == FigState::Ready) CHECK(s.time >= want - 1e-9);
    // off: the rule before 4735 (no turn, no move); the strike and the first hit come the turn's length earlier
    CombatParams q = before5050();
    q.turn_first = false;
    const CombatResult r0 = choreograph(in, A, D, clips, q);
    CHECK(r0.status.ok());
    CHECK_EQ(countSteps(r0, 0, FigState::Turn), 0u);
    CHECK(r0.moves.empty());
    CHECK_NEAR(firstStep(r, 0, FigState::Strike) - firstStep(r0, 0, FigState::Strike), want, 1.0 / 30.0 + 1e-6);
    CHECK_NEAR(firstHit(r) - firstHit(r0), want, 1.0 / 30.0 + 1e-6);
    CHECK(r.end > r0.end);
    CHECK_EQ(r.defender.died, r0.defender.died);
    // the default (5050 on, W74): a figure that turned has moved, so 5050 (b) takes no stance, and without a reform (a)
    // changes nothing: the same fight as before 5050
    CHECK(sameResult(choreograph(in, A, D, clips, CombatParams()), r));
    // the timeline asks the controller for the run of the turning figures at 0
    bool run = false;
    for (auto& e : r.events)
        if (e.time == 0 && e.ev.player == 0 && e.ev.kind == EventKind::Action && e.ev.action == ActionKind::Run) run = true;
    CHECK(run);
    // the motion: in place, the heading the shorter way over the turn, then facing its target
    FightMotion fm;
    CHECK(fm.build(r, A, D).ok());
    FigurePose a0, mid, after;
    CHECK(fm.pose(0, 0, 1, 0, a0) && fm.pose(want / 2, 0, 1, 0, mid) && fm.pose(want + 0.1, 0, 1, 0, after));
    CHECK_NEAR(a0.yaw, yawFacing(-1, 0), 1e-4);
    CHECK_NEAR(std::fabs(std::remainder(mid.yaw - yawFacing(-1, 0), 2 * kPi)), kPi / 2, 1e-3);
    CHECK_NEAR(std::remainder(after.yaw - yawFacing(1, 0), 2 * kPi), 0, 1e-2);
    CHECK(mid.x == A.x[0] && mid.y == A.y[0] && !mid.moving);
}

C5R_TEST(a_city_volley_target_facing_away_turns_and_the_volley_keeps_its_time) {
    Clips clips;
    CombatParams p;
    CombatInput in = record(0, 60, kCombatRanged);
    in.kind = kCombatKindCity;
    in.attacker.unit = -1;
    in.attacker.city = 3;
    in.attacker.max_hp = 300;
    const CombatUnitFigures D = facingWay(placed(unit(63, 2, {soldier("S", 6)}), 128, 0), 1, 0);   // faces away from the city
    const CombatResult r = choreograph(in, centre(0, 0), D, clips, p);
    CHECK(r.status.ok());
    CHECK(!r.at_limit);
    CHECK_EQ(countSteps(r, 63, FigState::Turn, 1400), 6u);
    CHECK(countSteps(r, 63, FigState::Defend, 1280) > 0);   // turned, it bombard-defends as before
    CombatParams q;
    q.turn_first = false;
    const CombatResult r0 = choreograph(in, centre(0, 0), D, clips, q);
    CHECK_EQ(countSteps(r0, 63, FigState::Turn), 0u);
    CHECK_NEAR(firstHit(r), firstHit(r0), 1e-9);   // the city's volley does not wait for its target's turn
    CHECK_EQ(r.defender.died, r0.defender.died);
}

C5R_TEST(no_turn_when_facing_the_opponent_unknown_facing_no_run_clip_or_a_melee_fight) {
    Clips clips;
    CombatParams p = before5050();   // 5050 apart: its stance is a Turn too (P2 checks it)
    const CombatUnitFigures D = facingWay(placed(unit(63, 2, {soldier("S", 6)}), 128, 0), -1, 0);
    // facing its target already (within 30 degrees)
    CombatResult r = choreograph(record(0, 40, kCombatRanged), facingWay(placed(unit(0, 1, {rifle("R", 3)}), 0, 0), 1, 0.3f),
                                 D, clips, p);
    CHECK(r.status.ok());
    CHECK_EQ(countSteps(r, 0, FigState::Turn), 0u);
    // the unit's heading not given (has_facing false): the rule before 4735
    r = choreograph(record(0, 40, kCombatRanged), placed(unit(0, 1, {rifle("R", 3)}), 0, 0), D, clips, p);
    CHECK_EQ(countSteps(r, 0, FigState::Turn), 0u);
    // no run clip: no turn (no hold to the limit through a missing clip)
    Clips noRun;
    noRun.missing["R"] = {1400};
    r = choreograph(record(0, 40, kCombatRanged), facingWay(placed(unit(0, 1, {rifle("R", 3)}), 0, 0), -1, 0), D, noRun, p);
    CHECK(r.status.ok());
    CHECK(!r.at_limit);
    CHECK_EQ(countSteps(r, 0, FigState::Turn), 0u);
    // a melee attack: its figures approach (they run anyway); nobody turns first
    r = choreograph(record(0, 40, kCombatDefenderRetaliates), facingWay(placed(unit(0, 1, {soldier("A", 3)}), 0, 0), -1, 0),
                    facingWay(placed(unit(63, 2, {soldier("S", 6)}), 128, 0), 1, 0), clips, p);
    CHECK(r.status.ok());
    CHECK_EQ(countSteps(r, 0, FigState::Turn) + countSteps(r, 63, FigState::Turn), 0u);
    // a bad turn parameter is used as clamped (turn_max below turn_min: turn_min)
    CombatParams b;
    b.turn_min = 0.5;
    b.turn_max = 0.1;
    r = choreograph(record(0, 40, kCombatRanged), facingWay(placed(unit(0, 1, {rifle("R", 3)}), 0, 0), -1, 0), D, clips, b);
    CHECK(r.status.ok());
    for (auto& m : r.moves)
        if (m.turn) CHECK_NEAR(m.t1 - m.t0, 0.5, 1e-9);
}

// ---- 4745 + 4747 (unit-combat-server.md 18.15, 18.15.1, 18.17): stock's phase 1, the reform (CombatParams::reform_first)
namespace {
CombatMemberArt reformer(CombatMemberArt m, int mask) {
    m.motion.reform = mask;
    return m;
}
// the last reform arrival (the end of the moves that start with a Reform step); -1 when none
double reformArrival(const CombatResult& r) {
    double t = -1;
    for (auto& s : r.steps) {
        if (s.state != FigState::Reform) continue;
        for (auto& m : r.moves)
            if (!m.turn && m.player == s.player && m.id == s.id && m.figure == s.figure && m.t0 == s.time) t = std::max(t, m.t1);
    }
    return t;
}
// 5971 apart (CombatParams::reform_stock_slots, on by default): the reform to the nearest slots, as the cases below were written;
// what the default does in the same scenes is s1's
CombatParams nearestSlots(CombatParams p = CombatParams()) {
    p.reform_stock_slots = false;
    return p;
}
bool sameResult(const CombatResult& a, const CombatResult& b) {
    if (a.end != b.end || a.at_limit != b.at_limit || a.steps.size() != b.steps.size() || a.hits.size() != b.hits.size() ||
        a.moves.size() != b.moves.size() || a.events.size() != b.events.size())
        return false;
    for (size_t i = 0; i < a.steps.size(); ++i)
        if (a.steps[i].time != b.steps[i].time || a.steps[i].state != b.steps[i].state || a.steps[i].code != b.steps[i].code ||
            a.steps[i].figure != b.steps[i].figure || a.steps[i].player != b.steps[i].player)
            return false;
    for (size_t i = 0; i < a.hits.size(); ++i)
        if (a.hits[i].time != b.hits[i].time || a.hits[i].target_figure != b.hits[i].target_figure) return false;
    for (size_t i = 0; i < a.moves.size(); ++i)
        if (a.moves[i].t0 != b.moves[i].t0 || a.moves[i].t1 != b.moves[i].t1 || a.moves[i].x1 != b.moves[i].x1) return false;
    return true;
}
}  // namespace

// R1 (GWI on a machine gun): the attacker's ReformBeforeCombat 1 names it; facing away from its target it re-lays its
// figures about its root turned to face the defender, each runs to the nearest new slot, and no figure of either side
// strikes or lands a hit before the last one has arrived. Fails on the code before 4745 (no Reform step).
C5R_TEST(r1_a_reforming_attacker_re_lays_before_anyone_strikes) {
    Clips clips;
    CombatParams p = nearestSlots();
    // 0886 W202: as written (the GWI ran up to the machine gun after its reform); with answerer_holds (on by default) it
    // stands after the reform and takes the phase-2 hold (Turn), checked at the end
    p.answerer_holds = false;
    const CombatInput in = record(20, 45, kCombatDefenderRetaliates);
    // the attacker's figures at (0, 0), (4, 0), (8, 0), root (0, 0), facing west; the defender east of it at 128
    const CombatUnitFigures A = facingWay(placed(unit(0, 1, {reformer(rifle("G", 3), 1)}), 0, 0), -1, 0);
    const CombatUnitFigures D = facingWay(placed(unit(63, 2, {rifle("M", 3)}), 128, 0), -1, 0);
    const CombatResult r = choreograph(in, A, D, clips, p);
    CHECK(r.status.ok());
    CHECK(!r.at_limit);
    // turned 180 degrees about the root: slots (0, 0), (-4, 0), (-8, 0); figure 0 stands, 1 and 2 run 8 and 16 units
    CHECK_EQ(countSteps(r, 0, FigState::Reform, 1400), 2u);
    CHECK_EQ(countSteps(r, 63, FigState::Reform), 0u);   // ReformBeforeCombat 0: the defender stands
    size_t legs = 0;
    for (auto& m : r.moves) {
        if (m.t0 != 0 || m.player != 0) continue;
        ++legs;
        CHECK(m.code == 1400 && !m.turn);
        CHECK_NEAR(m.y1, 0, 1e-4);
        CHECK(m.x1 < 0);   // the formation now lies west of the root, facing east
        CHECK_NEAR(m.t1, std::fabs(m.x1 - m.x0) / 50.0, 1e-4);   // the default MoveRate 0.78125 x 64 = 50 units per second
    }
    CHECK_EQ(legs, 2u);
    const double arrive = reformArrival(r);
    CHECK_NEAR(arrive, 16.0 / 50.0, 1e-4);
    for (auto& s : r.steps)   // nobody looks, approaches or strikes during the reform
        if (s.state == FigState::Strike || s.state == FigState::Approach || s.state == FigState::Charge ||
            s.state == FigState::Ready)
            CHECK(s.time >= arrive - 1e-9);
    CHECK(firstHit(r) >= arrive);
    CHECK_EQ(countSteps(r, 0, FigState::Turn), 0u);
    // the arrival: the run stops and the figure stands (1000) until the phase ends
    CHECK_EQ(countSteps(r, 0, FigState::Look, 1000), 2u);
    // off: the rule before 4745, no Reform step; the fight is shorter by the reform
    CombatParams q = nearestSlots();
    q.reform_first = false;
    q.answerer_holds = false;   // 0886 W202: as p
    const CombatResult r0 = choreograph(in, A, D, clips, q);
    CHECK(r0.status.ok());
    CHECK_EQ(countSteps(r0, 0, FigState::Reform) + countSteps(r0, 63, FigState::Reform), 0u);
    CHECK(r.end > r0.end);
    CHECK_EQ(r.defender.died, r0.defender.died);
    CHECK_EQ(r.attacker.died, r0.attacker.died);
    // the motion: the reform's run, then (standing) facing the defender
    FightMotion fm;
    CHECK(fm.build(r, A, D).ok());
    FigurePose mid, after;
    CHECK(fm.pose(arrive / 2, 0, 1, 2, mid) && fm.pose(arrive + 0.01, 0, 1, 2, after));
    CHECK(mid.moving);
    CHECK_NEAR(after.x, -8.0f, 1e-3);
    // 0886 (answerer_holds, the default): the same reform, then the GWI stands on its re-laid slots (stock's type 1:
    // phase 5 strikes from where it stands) and takes the phase-2 hold; no move of either side after the reform
    {
        const CombatResult d = choreograph(in, A, D, clips, nearestSlots());
        CHECK(d.status.ok() && !d.at_limit);
        CHECK_EQ(countSteps(d, 0, FigState::Reform, 1400), 2u);
        CHECK_NEAR(reformArrival(d), 16.0 / 50.0, 1e-4);
        CHECK_EQ(countSteps(d, 0, FigState::Charge) + countSteps(d, 0, FigState::Approach), 0u);
        CHECK(countSteps(d, 0, FigState::Turn) > 0u);   // the phase-2 hold (this case's clips bind no 1450: no stance)
        size_t after_reform = 0;
        for (auto& m : d.moves)
            if (!m.turn && m.t0 > 0 && m.t0 < firstHit(d)) ++after_reform;
        CHECK_EQ(after_reform, 0u);
        CHECK_EQ(d.defender.died, r.defender.died);
        CHECK_EQ(d.attacker.died, r.attacker.died);
    }
}

// R2: a rush member's ReformBeforeCombat 2 names the defender: it reforms when attacked (WWI tank on a Lancer), not when
// it attacks (Lancer on a Destroyer)
C5R_TEST(r2_the_defender_bit_reforms_only_a_defender) {
    Clips clips;
    CombatParams p;
    CombatMemberArt lancer = reformer(soldier("L", 3), 2);
    lancer.rush = true;
    // the lancer defends, facing east (away from the attacker west of it)
    CombatResult r = choreograph(record(10, 45, kCombatDefenderRetaliates),
                                 facingWay(placed(unit(0, 1, {reformer(rifle("T", 3), 1)}), 0, 0), 1, 0),
                                 facingWay(placed(unit(63, 2, {lancer}), 128, 0), 1, 0), clips, p);
    CHECK(r.status.ok());
    CHECK(!r.at_limit);
    CHECK(countSteps(r, 63, FigState::Reform, 1400) > 0);
    CHECK_EQ(countSteps(r, 0, FigState::Reform), 0u);   // the tank faces its target already: its slots do not move
    CHECK(firstHit(r) >= reformArrival(r));
    // the lancer attacks, facing away from its target: 2 names the defender only, no reform
    r = choreograph(record(25, 30, kCombatDefenderRetaliates), facingWay(placed(unit(0, 1, {lancer}), 0, 0), -1, 0),
                    facingWay(placed(unit(63, 2, {ship("D", 1)}), 128, 0), -1, 0), clips, p);
    CHECK(r.status.ok());
    CHECK_EQ(countSteps(r, 0, FigState::Reform) + countSteps(r, 63, FigState::Reform), 0u);
}

// R3 / R4: no ReformBeforeCombat (Warrior on Warrior) is the same fight to the frame with the knob on or off; a reforming
// unit with the knob off is the same fight as without the column
C5R_TEST(r3_r4_no_reform_column_or_knob_off_is_todays_fight_to_the_frame) {
    Clips clips;
    CombatParams on, off;
    off.reform_first = false;
    const CombatInput in = record(20, 40, kCombatDefenderRetaliates);
    const CombatUnitFigures A = facingWay(placed(unit(0, 1, {soldier("W", 4)}), 0, 0), -1, 0);
    const CombatUnitFigures D = facingWay(placed(unit(63, 2, {soldier("W", 4)}), 128, 0), 1, 0);
    const CombatResult a = choreograph(in, A, D, clips, on), b = choreograph(in, A, D, clips, off);
    CHECK(a.status.ok() && b.status.ok());
    CHECK(sameResult(a, b));
    const CombatUnitFigures AR = facingWay(placed(unit(0, 1, {reformer(soldier("W", 4), 3)}), 0, 0), -1, 0);
    const CombatUnitFigures DR = facingWay(placed(unit(63, 2, {reformer(soldier("W", 4), 3)}), 128, 0), 1, 0);
    const CombatResult c = choreograph(in, AR, DR, clips, off);
    CHECK(c.status.ok());
    CHECK(sameResult(b, c));
    const CombatResult d = choreograph(in, AR, DR, clips, on);   // and on, both sides reform
    CHECK(countSteps(d, 0, FigState::Reform) > 0 && countSteps(d, 63, FigState::Reform) > 0);
    // without the unit's heading (has_facing false) or without positions: no reform
    CombatUnitFigures noFacing = AR;
    noFacing.has_facing = false;
    CHECK_EQ(countSteps(choreograph(in, noFacing, D, clips, on), 0, FigState::Reform), 0u);
    CHECK_EQ(countSteps(choreograph(in, unit(0, 1, {reformer(soldier("W", 4), 1)}), unit(63, 2, {soldier("W", 4)}), clips, on),
                        0, FigState::Reform),
             0u);
}

// 4747: a ranged attacker reforms too (phase 1 for every fight kind); it then faces its target and takes no turn_first
// turn; a city's volley waits for its reforming target
C5R_TEST(a_ranged_attacker_reforms_instead_of_turning_and_a_city_volley_waits) {
    Clips clips;
    CombatParams p = nearestSlots(before5050());   // 5050 apart: its stance is a Turn too (P1 / P2 check it)
    const CombatInput in = record(0, 40, kCombatRanged);
    const CombatUnitFigures A = facingWay(placed(unit(0, 1, {reformer(rifle("C", 3), 1)}), 0, 0), -1, 0);
    const CombatUnitFigures D = facingWay(placed(unit(63, 2, {soldier("S", 6)}), 128, 0), -1, 0);
    const CombatResult r = choreograph(in, A, D, clips, p);
    CHECK(r.status.ok());
    CHECK(!r.at_limit);
    CHECK_EQ(countSteps(r, 0, FigState::Reform, 1400), 2u);
    CHECK_EQ(countSteps(r, 0, FigState::Turn), 0u);
    const double arrive = reformArrival(r);
    CHECK(arrive > 0);
    CHECK(firstStep(r, 0, FigState::Strike) >= arrive);
    CombatParams q = nearestSlots(before5050());
    q.reform_first = false;
    const CombatResult r0 = choreograph(in, A, D, clips, q);
    CHECK_EQ(countSteps(r0, 0, FigState::Turn, 1400), 3u);   // off: 4735's turn as before
    // a city attacks a defender whose ReformBeforeCombat names it, standing turned away: the volley leaves after the reform
    CombatInput ci = record(0, 60, kCombatRanged);
    ci.kind = kCombatKindCity;
    ci.attacker.unit = -1;
    ci.attacker.city = 3;
    ci.attacker.max_hp = 300;
    const CombatUnitFigures DR = facingWay(placed(unit(63, 2, {reformer(soldier("S", 6), 2)}), 128, 0), 1, 0);
    const CombatResult c = choreograph(ci, centre(0, 0), DR, clips, p);
    CHECK(c.status.ok());
    CHECK(!c.at_limit);
    CHECK(countSteps(c, 63, FigState::Reform) > 0);
    CHECK(c.hits.front().launch >= reformArrival(c) - 1e-9);
}

// ---- 4742 (unit-combat-server.md 18.18): the survivors' walk home inside the fight (CombatParams::walk_home)
namespace {
struct Walk {
    size_t walkers = 0, refaces = 0;
    double start = -1, arrive = -1;
    bool homes_ok = true;     // every walk ends at the start slot of the walker's rank (5069: of its place)
    bool refaces_ok = true;   // every walker refaces (1000) at its arrival, within one step
};
// the walks of `player` in `r`: Done steps that request the run (1400) and their moves; `u` the side's figures as given
// (their start positions: figure i of a `placed` unit at u.x[i], u.y[i])
Walk walksOf(const CombatResult& r, int32_t player, const CombatUnitFigures& u, double step) {
    Walk w;
    std::set<uint16_t> died;
    for (auto& s : r.steps)
        if (s.player == player && (s.state == FigState::Dying || s.state == FigState::Removed)) died.insert(s.figure);
    for (auto& s : r.steps) {
        if (s.player != player) continue;
        if (s.state == FigState::Reface) ++w.refaces;
        if (s.state != FigState::Done || s.code != 1400) continue;
        ++w.walkers;
        if (w.start < 0 || s.time < w.start) w.start = s.time;
        int rank = 0;
        for (uint16_t g : u.standing)
            if (g < s.figure && !died.count(g)) ++rank;
        for (const HomePlace& h : r.homes)   // 5069 (walk_home_nearest, on by default): the place of the core's pairing
            if (h.player == s.player && h.id == s.id && h.figure == s.figure) rank = h.place;
        const FigureMove* mv = nullptr;
        for (auto& m : r.moves)
            if (!m.turn && m.player == s.player && m.id == s.id && m.figure == s.figure && m.t0 == s.time) mv = &m;
        if (!mv) {
            w.homes_ok = false;
            continue;
        }
        w.arrive = std::max(w.arrive, mv->t1);
        if (std::fabs(mv->x1 - u.x[rank]) > 1e-3f || std::fabs(mv->y1 - u.y[rank]) > 1e-3f) w.homes_ok = false;
        bool refaced = false;
        for (auto& q : r.steps)
            if (q.player == s.player && q.id == s.id && q.figure == s.figure && q.state == FigState::Reface && q.code == 1000 &&
                q.time >= mv->t1 - 1e-9 && q.time <= mv->t1 + step + 1e-9)
                refaced = true;
        if (!refaced) w.refaces_ok = false;
    }
    return w;
}
bool sameHits(const CombatResult& a, const CombatResult& b) {
    if (a.hits.size() != b.hits.size()) return false;
    for (size_t i = 0; i < a.hits.size(); ++i)
        if (a.hits[i].time != b.hits[i].time || a.hits[i].target_figure != b.hits[i].target_figure ||
            a.hits[i].figure != b.hits[i].figure || a.hits[i].result != b.hits[i].result)
            return false;
    return true;
}
// the placement after the fight: the survivors (figures 0..m-1) in slots 0..m-1 of a `placed` unit
c5r::units::UnitPlacement afterPlacement(const CombatUnitFigures& u, uint32_t living) {
    c5r::units::UnitPlacement p;
    p.rootX = u.centre_x;
    p.rootY = u.centre_y;
    p.yaw = 0;
    p.figures = static_cast<uint32_t>(u.standing.size());
    p.living = living;
    for (uint32_t i = 0; i < living; ++i) {
        c5r::units::FigurePlacement f;
        f.figure = static_cast<uint16_t>(i);
        f.slot = static_cast<uint16_t>(i);
        f.x = u.x[i];
        f.y = u.y[i];
        p.placed.push_back(f);
    }
    return p;
}
}  // namespace

// H3 (melee, Swordsman on a Warrior): the attackers run to contact and, once the fight's deaths are played, the
// survivors run home inside the fight (Done with 1400), reface at their slots (Reface with 1000) and the fight ends at
// the last arrival; FightMotion then has nothing left to walk after the end. Fails on the code before 4742 (no Done step
// with 1400; the walk only after the end).
C5R_TEST(h3_melee_survivors_walk_home_inside_the_fight) {
    Clips clips;
    CombatParams p;
    p.charge_any = false;   // 4743 W81: as written (W54, charge_any off then); the default (on) below
    p.defender_waits_first_landing = false;   // 5057 W85: as written (before 5057); the default arm below takes it
    p.melee_reach = false;   // 0743 W137: as written (before 0743); the default arm below takes it
    p.defender_step = false;   // 5061 W139: as written (the defender stands, before 5061); the default arm below takes it
    p.melee_stock_waves = false;   // 5190-knob: as written (before 5190; with the knobs above off its back figures walk in after the front one falls and the walk home meets the limit); the default arm below takes it
    const CombatInput in = record(30, 60, kCombatDefenderRetaliates);
    const CombatUnitFigures A = facingWay(placed(unit(0, 1, {soldier("S", 4)}), 0, 0), 1, 0);
    const CombatUnitFigures D = facingWay(placed(unit(63, 2, {soldier("W", 4)}), 128, 0), -1, 0);
    const CombatResult r = choreograph(in, A, D, clips, p);
    CHECK(r.status.ok());
    CHECK(!r.at_limit);
    const Walk w = walksOf(r, 0, A, p.step);
    CHECK(w.walkers > 0);
    CHECK(w.homes_ok);
    CHECK(w.refaces_ok);
    CHECK_EQ(w.refaces, w.walkers);
    CHECK(r.end >= w.arrive - 1e-9 && r.end <= w.arrive + p.step + 1e-9);   // the fight ends at the last arrival
    CHECK(w.start > firstHit(r));
    for (auto& h : r.hits) CHECK(h.time <= w.start + 1e-9);   // every landing is before the walk
    for (auto& s : r.steps)   // no strike or approach after the walk's start (the fight's deaths are all played)
        if (s.time > w.start + 1e-9) CHECK(s.state != FigState::Strike && s.state != FigState::Approach);
    // off: the rule before 4742: no walk inside the fight, the same strikes and deaths, the fight shorter by the walk
    // (the walk runs while the last figures fall: it starts before the old end, the last fall)
    CombatParams q;
    q.charge_any = false;   // 4743 W81: as p
    q.defender_waits_first_landing = false;   // 5057 W85: as p
    q.melee_reach = false;   // 0743 W137: as p
    q.defender_step = false;   // 5061 W139: as p
    q.melee_stock_waves = false;   // 5190-knob: as p
    q.walk_home = false;
    const CombatResult r0 = choreograph(in, A, D, clips, q);
    CHECK(r0.status.ok());
    CHECK_EQ(countSteps(r0, 0, FigState::Done, 1400) + countSteps(r0, 63, FigState::Done, 1400), 0u);
    CHECK_EQ(countSteps(r0, 0, FigState::Reface) + countSteps(r0, 63, FigState::Reface), 0u);
    CHECK(sameHits(r, r0));
    CHECK_EQ(r.attacker.died, r0.attacker.died);
    CHECK_EQ(r.defender.died, r0.defender.died);
    CHECK(r.end > r0.end + 0.5);
    CHECK(w.start <= r0.end + 1e-9);
    // the motion: running home mid-walk, then the placement's heading; nothing left to walk after the end, while the
    // rule before 4742 walks after the end
    FightMotion fm, fm0;
    CHECK(fm.build(r, A, D).ok() && fm0.build(r0, A, D).ok());
    FigurePose mid, home;
    CHECK(fm.pose((w.start + w.arrive) / 2, 0, 1, 0, mid) && fm.pose(r.end, 0, 1, 0, home));
    CHECK(mid.moving);
    CHECK(!home.moving && !home.yaw_known);
    const c5r::units::UnitPlacement after = afterPlacement(A, A.figures() - r.attacker.died);
    std::vector<c5r::units::FigureOffset> offs;
    CHECK(!fm.offsets(r.end + 0.2, 0, 1, after, offs));
    CHECK(offs.empty());
    CHECK(fm0.offsets(r0.end + 0.2, 0, 1, after, offs));
    // 4743 W81: the default (charge_any on: the Swordsman charges, 1120 / 1140): the survivors still walk home inside the
    // fight, reface at their slots, every landing is before the walk and the fight ends at the last arrival
    {
        const CombatResult d = choreograph(in, A, D, clips, CombatParams());
        CHECK(d.status.ok() && !d.at_limit);
        CHECK(countSteps(d, 0, FigState::Charge) > 0u);
        const Walk wd = walksOf(d, 0, A, p.step);
        CHECK(wd.walkers > 0);
        CHECK(wd.homes_ok);
        CHECK(wd.refaces_ok);
        CHECK_EQ(wd.refaces, wd.walkers);
        // 0743 (melee_reach, on by default): the attackers stop 16 units short of the defender, so their walk home is
        // shorter and may end before the last figure's fall: the walk ends inside the fight, the fight no later than the
        // later of the two
        CHECK(d.end >= wd.arrive - 1e-9);
        for (auto& h : d.hits) CHECK(h.time <= wd.start + 1e-9);
    }
}

// H1 (ranged, an Archer whose ReformBeforeCombat names its side, standing turned away): its figures re-lay facing the
// target (4745), shoot, and by the rule before 5591 walk back from the re-laid slots to their start slots inside the fight;
// the defender, which never moved, does not walk. 5591 (walk_home_relaid, the default): the Archer stays where it shot from
C5R_TEST(h1_a_reformed_ranged_attacker_walks_back_from_its_re_laid_slots) {
    Clips clips;
    CombatParams p = nearestSlots();
    p.walk_home_nearest = false;   // 5069 W177: as written (4742's rank order); the default arm at the end takes it
    const CombatInput in = record(0, 40, kCombatRanged);
    const CombatUnitFigures A = facingWay(placed(unit(0, 1, {reformer(rifle("A", 3), 1)}), 0, 0), -1, 0);
    const CombatUnitFigures D = facingWay(placed(unit(63, 2, {soldier("S", 6)}), 128, 0), -1, 0);
    const CombatResult r = choreograph(in, A, D, clips, p);
    CHECK(r.status.ok());
    CHECK(!r.at_limit);
    CHECK_EQ(countSteps(r, 0, FigState::Reform, 1400), 2u);
    const Walk w = walksOf(r, 0, A, p.step);
    CHECK_EQ(w.walkers, 2u);   // figures 1 and 2 ran 8 and 16 units in the reform; figure 0 stood at the root
    CHECK(w.homes_ok && w.refaces_ok);
    CHECK_NEAR(w.arrive - w.start, 16.0 / 50.0, 1e-4);
    CHECK_EQ(walksOf(r, 63, D, p.step).walkers, 0u);
    // the fight ends at the later of the walk's last arrival and the rule before 4742's end (the defender's falls)
    CombatParams q = nearestSlots();
    q.walk_home = false;
    const CombatResult r0 = choreograph(in, A, D, clips, q);
    CHECK(sameHits(r, r0));
    CHECK(w.start <= r0.end + 1e-9);
    CHECK(r.end >= w.arrive - 1e-9 && r.end >= r0.end - 1e-9);
    CHECK(r.end <= std::max(w.arrive, r0.end) + p.step + 1e-9);
    // 5069 (walk_home_nearest, the default): the re-laid figures (x 0, -4, -8) take the nearest places (x 8, 4, 0: 8
    // units each, the least longest walk) instead of their own (0, 16 units): three walkers, the walk half as long
    CombatParams back = nearestSlots();
    back.walk_home_relaid = false;
    const CombatResult rn = choreograph(in, A, D, clips, back);
    const Walk wn = walksOf(rn, 0, A, p.step);
    CHECK_EQ(wn.walkers, 3u);
    CHECK(wn.homes_ok && wn.refaces_ok);
    CHECK_NEAR(wn.arrive - wn.start, 8.0 / 50.0, 1e-4);
    CHECK(sameHits(rn, r0));
    // 5591 (the default): nobody fell, nobody walks
    const CombatResult rs = choreograph(in, A, D, clips, nearestSlots());
    CHECK_EQ(walksOf(rs, 0, A, p.step).walkers, 0u);
    CHECK(sameHits(rs, r0));
    CHECK(rs.end <= rn.end + 1e-9);
}

// H2 (siege, a two-figure gun crew that shuffles: its walk home lies inside ShortMoveRadius): the walk is a 1450 shuffle
// move at ShortMoveRate, the step still requests the run (1400; the machine has no 1450 request). 5591 (the default): none
C5R_TEST(h2_a_siege_crew_shuffles_home_inside_short_move_radius) {
    Clips clips;
    CombatParams p = nearestSlots();
    p.walk_home_nearest = false;   // 5069 W177: as written (4742's rank order: slot 1 walks back 8 units)
    const CombatInput in = record(0, 30, kCombatRanged);
    CombatMemberArt gun = reformer(rifle("C", 2), 1);
    gun.motion.short_move_radius = 24.0f;
    gun.motion.short_move_rate = 0.35f;   // 22.4 world units per second
    const CombatUnitFigures A = facingWay(placed(unit(0, 1, {gun}), 0, 0), -1, 0);
    const CombatUnitFigures D = facingWay(placed(unit(63, 2, {soldier("S", 4)}), 128, 0), -1, 0);
    const CombatResult r = choreograph(in, A, D, clips, p);
    CHECK(r.status.ok());
    CHECK(!r.at_limit);
    const Walk w = walksOf(r, 0, A, p.step);
    CHECK_EQ(w.walkers, 1u);
    CHECK(w.homes_ok && w.refaces_ok);
    size_t shuffles = 0;
    for (auto& m : r.moves)
        if (m.player == 0 && m.t0 >= w.start - 1e-9 && m.code == 1450) {
            ++shuffles;
            CHECK_NEAR(m.t1 - m.t0, 8.0 / 22.4, 1e-4);   // the reform turned slot 1 from x 4 to x -4: 8 units back
        }
    CHECK_EQ(shuffles, 1u);
    // 5069 (walk_home_nearest, the default): figures at x 0 and -4 take the places x 4 and 0 (4 units each), both shuffle
    CombatParams back = nearestSlots();
    back.walk_home_relaid = false;
    CHECK_EQ(walksOf(choreograph(in, A, D, clips, nearestSlots()), 0, A, p.step).walkers, 0u);
    const CombatResult rn = choreograph(in, A, D, clips, back);
    const Walk wn = walksOf(rn, 0, A, p.step);
    CHECK_EQ(wn.walkers, 2u);
    CHECK(wn.homes_ok && wn.refaces_ok);
    size_t nshuffles = 0;
    for (auto& m : rn.moves)
        if (m.player == 0 && m.t0 >= wn.start - 1e-9 && m.code == 1450) {
            ++nshuffles;
            CHECK_NEAR(m.t1 - m.t0, 4.0 / 22.4, 1e-4);
        }
    CHECK_EQ(nshuffles, 2u);
}

// The 12 s limit cuts a walk: the fight ends at its limit, the walking figure's move ends where it was, and FightMotion's
// walk after the end finishes it; a fight without positions is the same fight on or off. 5136
// (CombatParams::limit_cut_walker_refaces, on by default): each cut walker refaces (7, 1000) at the limit, the only
// difference from the rule off, under which it is not refaced and its last request stays the run (1400).
C5R_TEST(the_limit_cuts_a_walk_home_and_no_positions_means_no_walk) {
    Clips clips;
    CombatParams p;
    const CombatInput in = record(30, 60, kCombatDefenderRetaliates);
    const CombatUnitFigures A = facingWay(placed(unit(0, 1, {soldier("S", 4)}), 0, 0), 1, 0);
    const CombatUnitFigures D = facingWay(placed(unit(63, 2, {soldier("W", 4)}), 128, 0), -1, 0);
    const CombatResult full = choreograph(in, A, D, clips, p);
    const Walk w = walksOf(full, 0, A, p.step);
    CHECK(w.walkers > 0 && w.arrive > w.start + 0.4);
    CombatParams q;
    q.limit = w.start + 0.2;
    q.limit_cut_walker_refaces = false;   // 5136 off: the rule before 5136
    const CombatResult r = choreograph(in, A, D, clips, q);
    CHECK(r.status.ok());
    CHECK(r.at_limit);
    CHECK_NEAR(r.end, q.limit, 1e-9);
    CHECK_EQ(countSteps(r, 0, FigState::Reface), 0u);
    // 5136 on (the default): the same fight, each cut walker (Done with 1400 as its last step off) refaces at the limit
    {
        CombatParams on = q;
        on.limit_cut_walker_refaces = true;
        const CombatResult o = choreograph(in, A, D, clips, on);
        CHECK(o.status.ok() && o.at_limit);
        std::map<uint16_t, const FigureStep*> lastOff, lastOn;
        for (auto& s : r.steps)
            if (s.player == 0) lastOff[s.figure] = &s;
        for (auto& s : o.steps)
            if (s.player == 0) lastOn[s.figure] = &s;
        size_t cutWalkers = 0;
        for (auto& kv : lastOff) {
            if (kv.second->state != FigState::Done || kv.second->code != 1400) continue;
            ++cutWalkers;
            const FigureStep* x = lastOn[kv.first];
            CHECK(x && x->state == FigState::Reface && x->code == 1000 && std::fabs(x->time - o.end) < 1e-9);
        }
        CHECK(cutWalkers > 0);
        CHECK_EQ(countSteps(o, 0, FigState::Reface, 1000), cutWalkers);
        CHECK_EQ(o.steps.size(), r.steps.size() + cutWalkers);
        CHECK(o.moves.size() == r.moves.size() && o.hits.size() == r.hits.size());
    }
    size_t cut = 0;
    for (auto& m : r.moves)
        if (m.player == 0 && m.t0 >= w.start - 1e-9) {
            CHECK(m.t1 <= q.limit + p.step + 1e-9);
            ++cut;
        }
    CHECK(cut > 0);
    FightMotion fm;
    CHECK(fm.build(r, A, D).ok());
    std::vector<c5r::units::FigureOffset> offs;
    CHECK(fm.offsets(r.end + 0.05, 0, 1, afterPlacement(A, A.figures() - r.attacker.died), offs));   // the fallback walks
    // no positions: nothing to walk; on and off give the same fight
    CombatParams off;
    off.walk_home = false;
    const CombatUnitFigures An = unit(0, 1, {soldier("S", 4)}), Dn = unit(63, 2, {soldier("W", 4)});
    const CombatResult a = choreograph(in, An, Dn, clips, p), b = choreograph(in, An, Dn, clips, off);
    CHECK(sameResult(a, b));
    CHECK_EQ(countSteps(a, 0, FigState::Done, 1400), 0u);
}

// 5069 (CombatParams::walk_home_nearest, unit-combat-server.md 18.50): the survivors walk home to the places of the
// pairing with the least longest walk (stock's survivors run to the nearest place of their formation [L W91]), not rank i
// -> place i. An 8-figure unit in two ranks of four (the odd figures in front) that loses 2-5 figures (seeds 1-8, the
// attacker's damage 25-60): every walker ends on one of the m places, no two on one, the core's pairing names every
// survivor once and differs from the rank order in some seed, the longest walk is never longer than the rank order's and
// shorter in some seed, the
// hits and deaths are those of the rank order, and FightMotion leaves nothing to walk after the end (its walk after the
// end takes the same places). Fails on the code before 5069 (no CombatResult::homes; the rank order). H1's default arm
// above has the shorter walk (8 units against the rank order's 16).
C5R_TEST(n1_survivors_walk_home_to_the_nearest_places_of_their_formation) {
    Clips clips;
    CHECK(CombatParams().walk_home_nearest);   // on by default (a parity fix)
    CombatUnitFigures A = unit(0, 1, {soldier("S", 8)});
    A.x.clear();
    A.y.clear();
    for (uint32_t i = 0; i < 8; ++i) {   // two ranks: the odd figures in front (x 12), the even ones behind (x 0)
        A.x.push_back(i % 2 ? 12.0f : 0.0f);
        A.y.push_back(-18.0f + 12.0f * static_cast<float>(i / 2));
    }
    A.has_centre = true;
    A.centre_x = 6;
    A.centre_y = 0;
    A = facingWay(A, 1, 0);
    const CombatUnitFigures D = facingWay(placed(unit(63, 2, {soldier("W", 8)}), 44, -14), -1, 0);
    size_t shorter = 0, walked = 0, differs = 0;
    for (uint64_t seed = 1; seed <= 8; ++seed) {
        const CombatInput in = record(20 + 5 * static_cast<int32_t>(seed), 60, kCombatDefenderRetaliates);
        CombatParams on, off;
        on.seed = off.seed = seed;
        on.melee_stock_waves = off.melee_stock_waves = false;   // 5190-knob: n1's fixture is the fight before 5190 (its deaths off the rank order)
        // 5528-knob: this case holds 5069's rule, the least longest walk, which since 5528 only the switch's off arm (and a
        // side stock does not pair) takes. Stock does not keep it [L]: in 103 of 208 recorded sides (tickets 5591, 5681, 5183
        // and W357b; render/evidence/0042/5528/longest5528.txt) its longest walk is over the least one, by up to 8.5 units,
        // and of 1666 foot survivors 1131 stand on the place this rule names, 1664 on the one pairByShape names.
        on.walk_home_by_shape = false;
        off.walk_home_nearest = false;
        const CombatResult r = choreograph(in, A, D, clips, on), r0 = choreograph(in, A, D, clips, off);
        CHECK(r.status.ok() && r0.status.ok() && !r.at_limit && !r0.at_limit);
        CHECK(r0.homes.empty());
        CHECK(sameHits(r, r0));
        CHECK_EQ(r.attacker.died, r0.attacker.died);
        CHECK_EQ(r.defender.died, r0.defender.died);
        const uint32_t m = A.figures() - r.attacker.died;
        // the core's pairing: every survivor of the attacker once, each place 0..m-1 once
        std::set<int32_t> places;
        std::set<uint16_t> named;
        for (const HomePlace& h : r.homes)
            if (h.player == 0) {
                CHECK(h.place >= 0 && h.place < static_cast<int32_t>(m));
                places.insert(h.place);
                named.insert(h.figure);
                int32_t rank = 0;   // 4742's place for it: its rank among the survivors in figure order
                for (uint16_t g = 0; g < h.figure; ++g) {
                    bool dead = false;
                    for (auto& s : r.steps)
                        if (s.player == 0 && s.figure == g && (s.state == FigState::Dying || s.state == FigState::Removed))
                            dead = true;
                    if (!dead) ++rank;
                }
                if (rank != h.place) ++differs;
            }
        CHECK_EQ(places.size(), static_cast<size_t>(m));
        CHECK_EQ(named.size(), static_cast<size_t>(m));
        const Walk w = walksOf(r, 0, A, on.step), w0 = walksOf(r0, 0, A, off.step);
        CHECK(w.homes_ok && w0.homes_ok && w.refaces_ok);
        CHECK_EQ(w.walkers, w0.walkers);
        // the walks: every walker ends on a place, no two on one; the longest against the rank order's
        double longest = 0, longest0 = 0;
        std::set<std::pair<float, float>> ends;
        for (const CombatResult* res : {&r, &r0})
            for (const FigureMove& mv : res->moves) {
                if (mv.player != 0 || mv.turn) continue;
                bool walk = false;
                for (auto& s : res->steps)
                    if (s.player == 0 && s.figure == mv.figure && s.state == FigState::Done && s.code == 1400 && s.time == mv.t0)
                        walk = true;
                if (!walk) continue;
                const double len = std::hypot(static_cast<double>(mv.x1 - mv.x0), static_cast<double>(mv.y1 - mv.y0));
                if (res == &r) {
                    longest = std::max(longest, len);
                    CHECK(ends.insert(std::make_pair(mv.x1, mv.y1)).second);
                    bool onPlace = false;
                    for (uint32_t k = 0; k < m; ++k)
                        if (mv.x1 == A.x[k] && mv.y1 == A.y[k]) onPlace = true;
                    CHECK(onPlace);
                } else {
                    longest0 = std::max(longest0, len);
                }
            }
        if (w.walkers) ++walked;
        std::printf("n1 seed %llu: survivors %u walkers %zu longest %.2f (rank order %.2f), off the rank so far %zu\n",
                    static_cast<unsigned long long>(seed), m, w.walkers, longest, longest0, differs);
        CHECK(longest <= longest0 + 1e-6);
        if (longest < longest0 - 0.5) ++shorter;
        // nothing left to walk after the end: the walk after the end takes the core's places
        FightMotion fm;
        CHECK(fm.build(r, A, D).ok());
        std::vector<c5r::units::FigureOffset> offs;
        CHECK(!fm.offsets(r.end + 0.2, 0, 1, afterPlacement(A, m), offs));
    }
    CHECK(walked >= 6u);
    CHECK(differs >= 1u);
    CHECK(shorter >= 1u);   // W177 2026-11-26: 4 of 8 (seeds 1-4: 32.39 against 33.61 units)
    std::printf("n1: the longest walk shorter than the rank order's in %zu of 8 seeds\n", shorter);
}

// 5508 + 5507 (CombatParams::walk_home_turned, unit-combat-server.md 18.121): stock's survivors walk home to their start
// slots turned with the unit to face its opponent, about the unit's centre, for the defender and the attacker [L 5183,
// W91, W348], and keep that heading after the fight [L W348]. Two 12-figure units (three ranks of four in each one's own
// frame, roots 40 units apart); in arm "def" the defender stands turned 120 degrees from its attacker, in arm "att" the
// attacker from its defender (seeds 1-4). On: the turned side's entry in CombatResult::turns (its heading, a turn of 120
// degrees), every walker of it ends on one of its start slots turned by that turn (within 0.01), no two on one, each on
// the turned slot of its place; the side that faces its opponent has no entry; hits and deaths as off; a refaced
// survivor faces the turned heading in FightMotion, and nothing is left to walk after the end in a placement laid at the
// turned heading. Off: no turns, 5069's places (the start slots as they are). The longest walk of the turned side is
// shorter than off's in some seeds. Fails on the code before 5508 (no CombatParams::walk_home_turned, no turns).
namespace {
// 12 figures in three ranks of four about the root (rx, ry), laid in the unit's own frame facing (fx, fy)
CombatUnitFigures ranks12(int32_t player, int32_t id, float rx, float ry, float fx, float fy) {
    CombatUnitFigures u = unit(player, id, {soldier(player ? "W" : "S", 12)});
    const float n = std::sqrt(fx * fx + fy * fy), ax = fx / n, ay = fy / n;   // forward; lateral (-ay, ax)
    u.x.clear();
    u.y.clear();
    for (uint32_t i = 0; i < 12; ++i) {
        const float fwd = 8.0f - 8.0f * static_cast<float>(i / 4), lat = -12.0f + 8.0f * static_cast<float>(i % 4);
        u.x.push_back(rx + fwd * ax - lat * ay);
        u.y.push_back(ry + fwd * ay + lat * ax);
    }
    u.has_centre = true;
    u.centre_x = rx;
    u.centre_y = ry;
    return facingWay(u, fx, fy);
}
// figure i's start slot turned by `turn` about the unit's root
void turnedSlot(const CombatUnitFigures& u, size_t i, double turn, double& x, double& y) {
    const double c = std::cos(turn), s = std::sin(turn), ex = u.x[i] - u.centre_x, ey = u.y[i] - u.centre_y;
    x = u.centre_x + c * ex - s * ey;
    y = u.centre_y + s * ex + c * ey;
}
// the walks home of `player` in `r`: (figure, the walk's move)
std::vector<std::pair<uint16_t, const FigureMove*>> walkMoves(const CombatResult& r, int32_t player) {
    std::vector<std::pair<uint16_t, const FigureMove*>> v;
    for (auto& s : r.steps) {
        if (s.player != player || s.state != FigState::Done || s.code != 1400) continue;
        for (auto& m : r.moves)
            if (!m.turn && m.player == s.player && m.id == s.id && m.figure == s.figure && m.t0 == s.time)
                v.push_back(std::make_pair(s.figure, &m));
    }
    return v;
}
}  // namespace

C5R_TEST(w1_survivors_walk_home_to_their_slots_turned_with_the_unit) {
    Clips clips;
    CHECK(CombatParams().walk_home_turned);   // on by default (a parity fix) 5508-knob
    const double kTurn = 2.0 * kPi / 3.0;
    size_t shorter = 0, walked = 0, refaced = 0;
    for (int arm = 0; arm < 2; ++arm) {   // 0: the defender turned 120 degrees from its attacker; 1: the attacker
        const float c60 = 0.5f, s60 = 0.8660254f;
        const CombatUnitFigures A = arm ? ranks12(0, 1, 0, 0, -c60, s60) : ranks12(0, 1, 0, 0, 1, 0);
        const CombatUnitFigures D = arm ? ranks12(63, 2, 40, 0, -1, 0) : ranks12(63, 2, 40, 0, c60, s60);
        const CombatUnitFigures& T = arm ? A : D;   // the turned side
        const int32_t tp = T.player;
        const CombatUnitFigures& O = arm ? D : A;
        // the turn the rule gives: heading -> bearing of the opponent's root, a whole facing (here 120 degrees)
        const double want = yawFacing(O.centre_x - T.centre_x, O.centre_y - T.centre_y);
        const double turn = std::round(std::remainder(want - T.facing_yaw, 2.0 * kPi) / (kPi / 3.0)) * (kPi / 3.0);
        CHECK_NEAR(std::fabs(turn), kTurn, 1e-6);
        for (uint64_t seed = 1; seed <= 4; ++seed) {
            const CombatInput in = record(30 + 5 * static_cast<int32_t>(seed), 40 + 5 * static_cast<int32_t>(seed),
                                          kCombatDefenderRetaliates);
            CombatParams on, off;
            on.seed = off.seed = seed;
            off.walk_home_turned = false;   // 5508-knob
            const CombatResult r = choreograph(in, A, D, clips, on), r0 = choreograph(in, A, D, clips, off);
            CHECK(r.status.ok() && r0.status.ok());
            CHECK(r0.turns.empty());   // 5508-knob
            CHECK(sameHits(r, r0));
            CHECK_EQ(r.attacker.died, r0.attacker.died);
            CHECK_EQ(r.defender.died, r0.defender.died);
            // the turns: the turned side once, its heading and its turn; none for the other
            size_t mine = 0;   // 5508-knob
            // 5508-knob-begin
            for (const HomeTurn& h : r.turns) {
                CHECK_EQ(h.player, tp);
                if (h.player != tp) continue;
                ++mine;
                CHECK_NEAR(h.yaw0, T.facing_yaw, 1e-6);
                CHECK_NEAR(static_cast<double>(h.turn), turn, 1e-5);
            }
            // 5508-knob-end
            const auto ws = walkMoves(r, tp), ws0 = walkMoves(r0, tp);
            if (ws.empty()) continue;
            CHECK_EQ(mine, 1u);   // 5508-knob
            ++walked;
            // every walker ends on a turned slot, each on its place's, no two on one
            std::set<size_t> on_slot;
            double longest = 0, longest0 = 0;
            for (auto& w : ws) {
                const FigureMove& mv = *w.second;
                longest = std::max(longest, std::hypot(static_cast<double>(mv.x1 - mv.x0), static_cast<double>(mv.y1 - mv.y0)));
                int32_t place = -1;
                for (const HomePlace& h : r.homes)
                    if (h.player == tp && h.figure == w.first) place = h.place;
                size_t hit = T.x.size();
                for (size_t i = 0; i < T.x.size(); ++i) {
                    double x = 0, y = 0;
                    turnedSlot(T, i, turn, x, y);
                    if (std::fabs(mv.x1 - x) <= 0.01 && std::fabs(mv.y1 - y) <= 0.01) hit = i;
                }
                CHECK(hit < T.x.size());
                CHECK(on_slot.insert(hit).second);   // dupPlaces 0
                bool own = true;                      // the place's figure stands (else the walker's own slot, 4742's gap)
                for (auto& s : r.steps)
                    if (s.player == tp && s.figure == static_cast<uint16_t>(place) &&
                        (s.state == FigState::Dying || s.state == FigState::Removed))
                        own = false;
                if (own && place >= 0) CHECK_EQ(hit, static_cast<size_t>(place));
            }
            for (auto& w : ws0) {
                const FigureMove& mv = *w.second;
                longest0 = std::max(longest0, std::hypot(static_cast<double>(mv.x1 - mv.x0), static_cast<double>(mv.y1 - mv.y0)));
            }
            // off: 5069's places, the start slots as they are
            const Walk w0 = walksOf(r0, tp, T, off.step);
            CHECK(w0.homes_ok);
            std::printf("w1 arm %s seed %llu: walkers %zu longest %.2f (off %.2f) turn %.1f deg\n", arm ? "att" : "def",
                        static_cast<unsigned long long>(seed), ws.size(), longest, longest0, turn * 180.0 / kPi);
            if (longest < longest0 - 0.5) ++shorter;
            // FightMotion: a refaced survivor faces the turned heading; after the end, in a placement laid at the turned
            // heading (survivors 0..m-1 in turned slots 0..m-1), nothing is left to walk
            FightMotion fm;
            CHECK(fm.build(r, A, D).ok());
            const double hy = T.facing_yaw + turn;   // the turned heading
            // 5508-knob-begin
            float fy = 0, ft = 0;
            CHECK(fm.homeTurn(tp, T.id, fy, ft));
            CHECK_NEAR(std::remainder(static_cast<double>(fy) - hy, 2.0 * kPi), 0.0, 1e-5);
            // 5508-knob-end
            for (auto& w : ws) {
                bool rf = false;
                for (auto& s : r.steps)
                    if (s.player == tp && s.figure == w.first && s.state == FigState::Reface) rf = true;
                if (!rf) continue;
                FigurePose ps;
                CHECK(fm.pose(r.end, tp, T.id, w.first, ps));
                if (!ps.moving) {
                    CHECK(ps.yaw_known);
                    CHECK_NEAR(std::remainder(static_cast<double>(ps.yaw) - hy, 2.0 * kPi), 0.0, 1e-5);
                    ++refaced;
                }
            }
            const uint32_t m = T.figures() - (arm ? r.attacker.died : r.defender.died);
            c5r::units::UnitPlacement p;
            p.rootX = T.centre_x;
            p.rootY = T.centre_y;
            p.yaw = 0;
            p.figures = T.figures();
            p.living = m;
            for (uint32_t i = 0; i < m; ++i) {
                c5r::units::FigurePlacement f;
                f.figure = static_cast<uint16_t>(i);
                f.slot = static_cast<uint16_t>(i);
                double x = 0, y = 0;
                turnedSlot(T, i, turn, x, y);
                f.x = static_cast<float>(x);
                f.y = static_cast<float>(y);
                p.placed.push_back(f);
            }
            std::vector<c5r::units::FigureOffset> offs;
            if (!r.at_limit) CHECK(!fm.offsets(r.end + 0.2, tp, T.id, p, offs));
        }
    }
    CHECK(walked >= 4u);
    CHECK(refaced >= 1u);
    CHECK(shorter >= 1u);
    std::printf("w1: the turned side's longest walk shorter than off's in %zu of %zu fights with walkers\n", shorter, walked);
}

// 5508 (walk_home_turned): a defender without a heading, a ranged fight, and a defender that re-laid its formation in phase 1
// (ReformBeforeCombat) give the result of the knob off byte for byte (no turns, the same moves); the last two with 5591's
// walk_home_turned_ranged and walk_home_relaid off: on, the default, each has a turn.
C5R_TEST(w2_no_turned_homes_without_a_heading_in_a_ranged_fight_or_after_a_relay) {
    Clips clips;
    const CombatUnitFigures A = ranks12(0, 1, 0, 0, 1, 0);
    CombatUnitFigures noHeading = ranks12(63, 2, 40, 0, 0.5f, 0.8660254f);
    noHeading.has_facing = false;
    CombatUnitFigures relay = ranks12(63, 2, 40, 0, 0.5f, 0.8660254f);
    relay.members[0].motion.reform = 2;   // the defender's side re-lays (ReformBeforeCombat)
    const CombatUnitFigures Dt = ranks12(63, 2, 40, 0, 0.5f, 0.8660254f);
    struct Case {
        const char* name;
        const CombatUnitFigures* d;
        uint16_t flags;
    } cases[] = {{"no heading", &noHeading, kCombatDefenderRetaliates},
                 {"ranged", &Dt, static_cast<uint16_t>(kCombatRanged)},
                 {"re-laid", &relay, kCombatDefenderRetaliates}};
    for (const Case& k : cases)
        for (uint64_t seed = 1; seed <= 2; ++seed) {
            // a ranged attack costs its attacker nothing: with a loss planned there nobody plays it, and the fight stands to the
            // 12 s limit without a walk home
            const CombatInput in = record(k.flags == kCombatRanged ? 0 : 35, 45, k.flags);
            CombatParams on, off;
            on.seed = off.seed = seed;
            off.walk_home_turned = false;   // 5508-knob
            if (k.d != &noHeading) {   // 5591
                const CombatResult rd = choreograph(in, A, *k.d, clips, on);
                CHECK(rd.turns.size() == 1 && rd.turns[0].player == 63);
                on.walk_home_relaid = on.walk_home_turned_ranged = false;
            }
            const CombatResult r = choreograph(in, A, *k.d, clips, on), r0 = choreograph(in, A, *k.d, clips, off);
            CHECK(r.status.ok() && r0.status.ok());
            CHECK(!r.at_limit);
            CHECK(r.turns.empty());   // 5508-knob
            CHECK(sameResult(r, r0));
            std::printf("w2 %s seed %llu: moves %zu\n", k.name, static_cast<unsigned long long>(seed), r.moves.size());
        }
}
// 5508 (walk_home_turned; lead-0042 #43557 (2)): a turned participant pairs without 5069's member rule, as stock's
// survivors take turned places of other members' figures [L frame-5183-att.txt]; an unturned one keeps it. A 12-figure
// unit of three members (3 + 6 + 3, as the Swordsman's V2, base and V3) in three ranks: turned 120 degrees from its
// opponent (seeds 1-4), some walker ends on the turned slot of another member's figure, no two on one; facing its
// opponent (no turn), the result is the knob off's byte for byte (the member rule as on main).
C5R_TEST(w3_a_turned_unit_pairs_across_its_members_an_unturned_one_keeps_the_member_rule) {
    Clips clips;
    auto three = [](CombatUnitFigures u) {   // the same positions, three members in figure order
        CombatUnitFigures v = unit(u.player, u.id, {soldier("V2", 3), soldier("B", 6), soldier("V3", 3)});
        v.x = u.x;
        v.y = u.y;
        v.has_centre = u.has_centre;
        v.centre_x = u.centre_x;
        v.centre_y = u.centre_y;
        v.has_facing = u.has_facing;
        v.facing_yaw = u.facing_yaw;
        return v;
    };
    auto memberOf = [](size_t i) { return i < 3 ? 0 : (i < 9 ? 1 : 2); };
    const CombatUnitFigures A = three(ranks12(0, 1, 0, 0, 1, 0));
    const CombatUnitFigures Dt = three(ranks12(63, 2, 40, 0, 0.5f, 0.8660254f));   // turned 120 degrees from A
    const CombatUnitFigures Df = three(ranks12(63, 2, 40, 0, -1, 0));              // facing A
    const double want = yawFacing(A.centre_x - Dt.centre_x, A.centre_y - Dt.centre_y);
    const double turn = std::round(std::remainder(want - Dt.facing_yaw, 2.0 * kPi) / (kPi / 3.0)) * (kPi / 3.0);
    size_t mixed = 0, walkers = 0;
    for (uint64_t seed = 1; seed <= 4; ++seed) {
        const CombatInput in = record(30 + 5 * static_cast<int32_t>(seed), 40 + 5 * static_cast<int32_t>(seed),
                                      kCombatDefenderRetaliates);
        CombatParams on, off;
        on.seed = off.seed = seed;
        off.walk_home_turned = false;   // 5508-knob
        // facing its opponent: no turn, the member rule as off's
        const CombatResult f = choreograph(in, A, Df, clips, on), f0 = choreograph(in, A, Df, clips, off);
        CHECK(f.status.ok() && f0.status.ok());
        CHECK(sameResult(f, f0));
        CHECK(f.turns.empty());   // 5508-knob
        // turned: walkers on the turned slots, none shared, some on another member's slot
        const CombatResult r = choreograph(in, A, Dt, clips, on);
        CHECK(r.status.ok());
        std::set<size_t> taken;
        for (auto& w : walkMoves(r, 63)) {
            const FigureMove& mv = *w.second;
            size_t hit = Dt.x.size();
            for (size_t i = 0; i < Dt.x.size(); ++i) {
                double x = 0, y = 0;
                turnedSlot(Dt, i, turn, x, y);
                if (std::fabs(mv.x1 - x) <= 0.01 && std::fabs(mv.y1 - y) <= 0.01) hit = i;
            }
            CHECK(hit < Dt.x.size());
            if (hit >= Dt.x.size()) continue;
            CHECK(taken.insert(hit).second);   // dupPlaces 0
            ++walkers;
            if (memberOf(hit) != memberOf(w.first)) ++mixed;
        }
        std::printf("w3 seed %llu: turned walkers %zu, on another member's slot so far %zu\n",
                    static_cast<unsigned long long>(seed), taken.size(), mixed);
    }
    CHECK(walkers >= 4u);
    CHECK(mixed >= 1u);
}

// 4748 (W58, unit-combat-server.md 18.21): a melee attack on a city. Stock (type 0, phases 1, 2, 4) lets the attacking
// figures strike the city from where they stand [L W52: five Lancer attacks on city 13132, no rider moved]; route S
// charged (a rush member) or ran (any other) one figure to the city's centre and so added its run stop (1440) and the
// combat-ready entry before its 1160. Default: no approach, no move, the strike asked after the 1600 entry alone.
namespace {
CombatMemberArt rider(const std::string& name, int n) {   // a rush member without AttackCharge (VP's cavalry, 18.13)
    CombatMemberArt m = soldier(name, n);
    m.rush = true;
    m.enable.erase("AttackCharge");
    return m;
}
CombatInput onCity(int32_t afinal) {
    CombatInput in = record(afinal, 30, kCombatDefenderRetaliates);
    in.kind = kCombatKindCity;
    in.defender.unit = -1;
    in.defender.city = 7;
    in.defender.max_hp = 200;
    return in;
}
double firstStrikeStep(const CombatResult& r, int32_t player) {
    double t = 1e9;
    for (auto& s : r.steps)
        if (s.player == player && s.state == FigState::Strike) t = std::min(t, s.time);
    return t;
}
}  // namespace

C5R_TEST(a_melee_attack_on_a_city_strikes_from_where_the_figures_stand) {
    Clips clips;
    const CombatParams p = before5050();   // 5050 (b) apart: the entry from idle as written; the default below
    for (const CombatMemberArt& m : {rider("L", 5), soldier("G", 6)}) {   // a Lancer and a gun infantry stand-in
        const CombatInput in = onCity(25);
        const CombatUnitFigures A = placed(unit(0, 1, {m}), 0, 0);
        const CombatResult r = choreograph(in, A, centre(128, 0), clips, p);
        CHECK(r.status.ok() && !r.at_limit);
        CHECK_EQ(countSteps(r, 0, FigState::Charge), 0u);     // today: the rider charges (1120) to the centre
        CHECK_EQ(countSteps(r, 0, FigState::Approach), 0u);   // ... a non-rush figure runs (1400)
        size_t moved = 0;
        for (auto& mv : r.moves)
            if (mv.player == 0 && mv.t0 < firstStrikeStep(r, 0)) ++moved;
        CHECK_EQ(moved, 0u);
        // the strike is asked after the combat-ready entry (1.0 s here) and a step, with no run stop before it
        CHECK(firstStrikeStep(r, 0) <= clips.t[1600].duration + 2.0 / 30.0 + 1e-9);
        CHECK_EQ(r.attacker.died, r.attacker.planned);
        CHECK(r.end < 6.0);
        // the default (5050 (b) on, W74): the figures still strike from where they stand, after the phase-2 stance or
        // hold (attack_stance_s; no 1450 clip here: the hold and then the whole entry)
        {
            const CombatResult d = choreograph(in, A, centre(128, 0), clips, CombatParams());
            CHECK(d.status.ok() && !d.at_limit);
            size_t movedD = 0;
            for (auto& mv : d.moves)
                if (mv.player == 0 && mv.t0 < firstStrikeStep(d, 0)) ++movedD;
            CHECK_EQ(movedD, 0u);
            // 0972: on a city the stance is city_stance_s (these stand-ins' TurnRateMax is the default 1)
            CHECK(firstStrikeStep(d, 0) <= CombatParams().city_stance_s + clips.t[1600].duration + 3.0 / 30.0 + 1e-9);
            CHECK_EQ(d.attacker.died, d.attacker.planned);
        }
        // 4748 (W59): off (city_in_place false) is the rule before 4748: the rider charges, the other figure runs, to the
        // city's centre before its strike, and the fight is longer
        CombatParams off = before5050();
        off.city_in_place = false;
        off.charge_any = false;   // 4743 W81: as written (W59, charge_any off then: the non-rush figure runs)
        const CombatResult o = choreograph(in, A, centre(128, 0), clips, off);
        CHECK(o.status.ok() && !o.at_limit);
        CHECK_EQ(countSteps(o, 0, m.rush ? FigState::Charge : FigState::Approach) > 0u, true);
        size_t movedOff = 0;
        for (auto& mv : o.moves)
            if (mv.player == 0 && mv.t0 < firstStrikeStep(o, 0)) ++movedOff;
        CHECK(movedOff > 0u);
        CHECK(firstStrikeStep(o, 0) > firstStrikeStep(r, 0));
        CHECK(o.end > r.end);
    }
}

// ---- 5063 (W187; unit-combat-server.md 18.38, 18.51): the defending city answers a melee attack with its volley
namespace {
// the attacker's first hit on the city (a strike of participant 0's figures, not the city's own shot)
double firstHitOnCity(const CombatResult& r) {
    double t = 1e9;
    for (auto& h : r.hits)
        if (h.player == 0 && !h.city && h.target_player == 63) t = std::min(t, h.time);
    return t;
}
size_t attackerDeaths(const CombatResult& r, bool projectile) {
    size_t n = 0;
    for (auto& h : r.hits)
        if (h.target_player == 0 && h.result == HitResult::Death && h.city && h.projectile == projectile) ++n;
    return n;
}
}  // namespace

C5R_TEST(a_city_answers_a_melee_with_a_volley) {
    Clips clips;
    CombatParams p;
    p.city_stock_timing = false;   // 0972 apart: 5063's own moment (the strike's start); 0972's case below
    p.city_effect = "TEST_CITY_IMPACT";
    p.city_sound = "TEST_CITY_SHOT";
    for (const CombatMemberArt& m : {soldier("S", 6), rider("L", 5)}) {
        const CombatInput in = onCity(25);
        const CombatUnitFigures A = placed(unit(0, 1, {m}), 0, 0);
        const CombatResult r = choreograph(in, A, centre(128, 0), clips, p);
        CHECK(r.status.ok() && !r.at_limit);
        CHECK(r.attacker.planned > 0);
        CHECK_EQ(r.attacker.died, r.attacker.planned);
        // one shot per planned death, from the city's centre, each at the attacker, launched with the first strike
        CHECK_EQ(r.launches.size(), static_cast<size_t>(r.attacker.planned));
        const double start = firstStrikeStep(r, 0);
        for (size_t k = 0; k < r.launches.size(); ++k) {
            const CombatHit& s = r.launches[k];
            CHECK(s.city && s.projectile && s.shot == static_cast<int32_t>(k));
            CHECK(s.player == 63 && s.id == -1 && s.target_player == 0 && s.target_id == 1);
            CHECK(s.has_origin && s.origin[0] == 128 && s.origin[1] == 0);
            CHECK(s.effect == "TEST_CITY_IMPACT" && s.sound == "TEST_CITY_SHOT");
            CHECK(s.result == HitResult::Death);
            CHECK_NEAR(s.launch, start + p.step + static_cast<double>(k) * p.city_stagger, 1e-9);
            CHECK_NEAR(s.time, s.launch + p.city_flight, 1e-9);
        }
        // every death is a landing of the answer, at its shot's landing time; none from the attacker's hit on the city
        CHECK_EQ(attackerDeaths(r, true), static_cast<size_t>(r.attacker.planned));
        CHECK_EQ(attackerDeaths(r, false), 0u);
        for (auto& h : r.hits)
            if (h.target_player == 0 && h.result == HitResult::Death) {
                CHECK(h.shot >= 0 && h.shot < static_cast<int32_t>(r.launches.size()));
                if (h.shot >= 0 && h.shot < static_cast<int32_t>(r.launches.size()))
                    CHECK_NEAR(h.time, r.launches[static_cast<size_t>(h.shot)].time, 1e-9);
                CHECK(h.has_origin && h.origin[0] == 128);
            }
        CHECK(firstHitOnCity(r) < 1e9);
        // off: no launch; the deaths fall at the attacker's hit on the city, from its centre, as before 5063
        CombatParams off = p;
        off.city_answer = false;
        const CombatResult o = choreograph(in, A, centre(128, 0), clips, off);
        CHECK(o.status.ok() && !o.at_limit);
        CHECK(o.launches.empty());
        CHECK_EQ(attackerDeaths(o, true), 0u);
        CHECK_EQ(attackerDeaths(o, false), static_cast<size_t>(o.attacker.planned));
        for (auto& h : o.hits)
            if (h.target_player == 0 && h.result == HitResult::Death) CHECK_NEAR(h.time, firstHitOnCity(o), 1e-9);
        // no effect named: no answer, the same fight as off but for the names
        CombatParams unnamed = off;
        unnamed.city_answer = true;
        unnamed.city_effect.clear();
        const CombatResult u = choreograph(in, A, centre(128, 0), clips, unnamed);
        CHECK(u.launches.empty());
        CHECK_EQ(u.hits.size(), o.hits.size());
        CHECK_EQ(u.steps.size(), o.steps.size());
        CHECK_NEAR(u.end, o.end, 1e-9);
        // the delay knob moves the volley
        CombatParams later = p;
        later.city_answer_delay = 0.3;
        const CombatResult d = choreograph(in, A, centre(128, 0), clips, later);
        CHECK(!d.launches.empty());
        if (!d.launches.empty()) CHECK(d.launches[0].launch >= firstStrikeStep(d, 0) + 0.3 - 1e-9);
        CHECK_EQ(d.attacker.died, d.attacker.planned);
    }
    // no planned death: no volley, the fight as off
    {
        const CombatInput in = onCity(0);
        const CombatUnitFigures A = placed(unit(0, 1, {soldier("S", 6)}), 0, 0);
        CombatParams off = p;
        off.city_answer = false;
        const CombatResult r = choreograph(in, A, centre(128, 0), clips, p);
        const CombatResult o = choreograph(in, A, centre(128, 0), clips, off);
        CHECK(r.status.ok() && !r.at_limit);
        CHECK_EQ(r.attacker.planned, 0u);
        CHECK(r.launches.empty());
        CHECK(sameResult(r, o));
    }
    // a ranged attack on the city: no answer (stock's Catapult, 18.38)
    {
        CombatInput in = record(25, 30, kCombatRanged | kCombatDefenderRetaliates);
        in.kind = kCombatKindCity;
        in.defender.unit = -1;
        in.defender.city = 7;
        in.defender.max_hp = 200;
        const CombatUnitFigures A = placed(unit(0, 1, {rifle("R", 6)}), 0, 0);
        const CombatResult r = choreograph(in, A, centre(128, 0), clips, p);
        CHECK(r.status.ok());
        CHECK(r.launches.empty());
        CHECK_EQ(attackerDeaths(r, true), 0u);
    }
    // a killed attacker: every figure falls to the answer, none is spared, and the fight ends before its limit
    {
        const CombatInput in = onCity(100);
        const CombatUnitFigures A = placed(unit(0, 1, {soldier("S", 6)}), 0, 0);
        const CombatResult r = choreograph(in, A, centre(128, 0), clips, p);
        CHECK(r.status.ok() && !r.at_limit);
        CHECK_EQ(r.attacker.planned, 6u);
        CHECK_EQ(r.attacker.died, 6u);
        CHECK_EQ(r.launches.size(), 6u);
        CHECK_EQ(attackerDeaths(r, true), 6u);
    }
    // W190 (18.51.3): an attacker without figure positions (live: not placed in the frame before) but with its root: the
    // answer's shots aim at the root, so the routes can fly them; without a root they have no position, as before W190
    {
        const CombatInput in = onCity(25);
        CombatUnitFigures A = unit(0, 1, {soldier("S", 6)});
        A.has_centre = true;
        A.centre_x = 10;
        A.centre_y = 20;
        const CombatResult r = choreograph(in, A, centre(128, 0), clips, p);
        CHECK(r.status.ok() && !r.at_limit);
        CHECK(r.attacker.planned > 0);
        CHECK_EQ(r.launches.size(), static_cast<size_t>(r.attacker.planned));
        for (const CombatHit& s : r.launches) {
            CHECK(s.has_origin && s.origin[0] == 128 && s.origin[1] == 0);
            CHECK(s.has_pos && s.pos[0] == 10 && s.pos[1] == 20);
        }
        CHECK_EQ(r.attacker.died, r.attacker.planned);
        const CombatResult n = choreograph(in, unit(0, 1, {soldier("S", 6)}), centre(128, 0), clips, p);
        CHECK(n.status.ok());
        CHECK_EQ(n.launches.size(), r.launches.size());
        for (const CombatHit& s : n.launches) CHECK(!s.has_pos);
    }
}

// ---- 0972 (W204; the ticket's research: stock's seven city melees by W91's sampler, laptop job 20261130-052707-ee0d):
// stock's class timing of a melee on a city (CombatParams::city_stock_timing)
namespace {
double stanceLength(const CombatResult& r) {   // part 0's figure 0: its Turn (5050 (b)'s stance) to its Ready
    double t0 = -1;
    for (auto& s : r.steps) {
        if (s.player != 0 || s.figure != 0) continue;
        if (s.state == FigState::Turn && t0 < 0) t0 = s.time;
        if (s.state == FigState::Ready && t0 >= 0) return s.time - t0;
    }
    return -1;
}
double firstReformLeave(const CombatResult& r) {
    double t = 1e9;
    for (auto& mv : r.moves)
        if (mv.player == 0 && !mv.turn) t = std::min(t, mv.t0);
    return t;
}
}  // namespace

C5R_TEST(a_city_melee_takes_stocks_class_timing) {
    Clips clips;
    CombatParams p;
    p.city_effect = "TEST_CITY_IMPACT";
    const CombatInput in = onCity(25);
    const double step = p.step;
    CombatMemberArt sword = soldier("S", 6);   // TurnRate NULL: the EXE's defaults (max 1 turn per second)
    CombatMemberArt horse = soldier("H", 5);
    horse.motion.turn_rate_min = 0.5f;   // VP's Horseman row
    horse.motion.turn_rate_max = 0.75f;
    for (const CombatMemberArt& m : {sword, horse}) {
        const CombatUnitFigures A = placed(unit(0, 1, {m}), 0, 0);
        const CombatResult r = choreograph(in, A, centre(128, 0), clips, p);
        CHECK(r.status.ok() && !r.at_limit);
        CHECK_EQ(r.attacker.died, r.attacker.planned);
        // (1) phase 2 on a city: city_stance_s for a NULL row, longer by 1 / TurnRateMax for a slow-turning member
        const double want = p.city_stance_s / std::min(1.0, static_cast<double>(m.motion.turn_rate_max));
        const double st = stanceLength(r);
        CHECK(st >= want - 1e-9 && st <= want + step + 1e-9);
        // (2) the answer leaves when the stance ends (stock: the strike entry), before the strike's start
        CHECK(!r.launches.empty());
        if (!r.launches.empty()) {
            CHECK(r.launches[0].launch <= st + 2 * step + 1e-9);
            CHECK(r.launches[0].launch + 0.1 < firstStrikeStep(r, 0));
        }
        // off: the rule before 0972 (5050 (b)'s stance, the answer one step after the strike's start)
        CombatParams off = p;
        off.city_stock_timing = false;
        const CombatResult o = choreograph(in, A, centre(128, 0), clips, off);
        CHECK(o.status.ok() && !o.at_limit);
        const double so = stanceLength(o);
        CHECK(so >= off.attack_stance_s - 1e-9 && so <= off.attack_stance_s + step + 1e-9);
        CHECK(!o.launches.empty());
        if (!o.launches.empty()) CHECK_NEAR(o.launches[0].launch, firstStrikeStep(o, 0) + step, 1e-9);
        // a unit target: the switch changes nothing
        {
            const CombatInput u = record(25, 30, kCombatDefenderRetaliates);
            const CombatUnitFigures D = placed(unit(1, 2, {soldier("D", 6)}), 64, 0);
            CHECK(sameResult(choreograph(u, A, D, clips, p), choreograph(u, A, D, clips, off)));
        }
    }
    // (3) a reforming attacker (ReformBeforeCombat 1) facing away from the city: its runs leave reform_start_s late
    {
        CombatMemberArt spear = soldier("P", 6);
        spear.motion.reform = 1;
        const CombatUnitFigures A = facingWay(placed(unit(0, 1, {spear}), 0, 0), -1, 0);
        const CombatResult r = choreograph(in, A, centre(128, 0), clips, p);
        CombatParams off = p;
        off.city_stock_timing = false;
        const CombatResult o = choreograph(in, A, centre(128, 0), clips, off);
        CHECK(r.status.ok() && !r.at_limit && o.status.ok() && !o.at_limit);
        CHECK(firstReformLeave(o) < 1e9);
        CHECK_NEAR(firstReformLeave(r), firstReformLeave(o) + p.reform_start_s, 1e-9);
        CHECK(firstStrikeStep(r, 0) > firstStrikeStep(o, 0) + p.reform_start_s - 1e-9);
    }
}

// ---- 0985 (W210; unit-combat-server.md 18.61): a reformed attacker on a city strikes at the stance's end
namespace {
double firstStep0(const CombatResult& r, int32_t player, int32_t figure, FigState st) {
    for (auto& s : r.steps)
        if (s.player == player && s.figure == figure && s.state == st) return s.time;
    return -1;
}
// the end of its reform run (a move that ends by the stance's start t0), -1 without one
double arrivalOf(const CombatResult& r, int32_t player, int32_t figure, double t0) {
    for (auto& m : r.moves)
        if (!m.turn && m.player == player && m.figure == figure && m.t1 <= t0 + 1e-9) return m.t1;
    return -1;
}
}  // namespace

// Stock (three Spearman runs, 36 figures, server/evidence/0985/reform-stand-stock.txt): a figure that reformed (0xD) on
// a city leaves 0xF city_reform_stand_s (0.60 s) after its own arrival, and every figure enters the strike state at
// phase 2's end (the city's volley leaves then). The early ones are combat ready by then and attack at once. Route S
// before 0985: 1600 for every figure at the common stance's end and the strike attack_ready_s (0.15 s) later.
C5R_TEST(a_reformed_attacker_strikes_a_city_at_the_stances_end) {
    Clips clips;
    clips.t[1450] = Clips::timing(0.8f, {});   // Walk with a shuffle clip: 5050 (b)'s stance with 1450
    CombatParams p = nearestSlots();
    p.city_effect = "TEST_CITY_IMPACT";
    const CombatInput in = onCity(25);
    const double step = p.step;
    CombatMemberArt spear = soldier("P", 6);
    spear.motion.reform = 1;
    const CombatUnitFigures A = facingWay(placed(unit(0, 1, {spear}), 0, 0), -1, 0);
    const CombatResult r = choreograph(in, A, centre(128, 0), clips, p);
    CHECK(r.status.ok() && !r.at_limit);
    CHECK_EQ(r.attacker.died, r.attacker.planned);
    // the common stance: from part 0's first Turn step, city_stance_s long (a NULL TurnRate row)
    double t0 = 1e9;
    for (auto& s : r.steps)
        if (s.player == 0 && s.state == FigState::Turn) t0 = std::min(t0, s.time);
    CHECK(t0 < 1e9);
    const double want = p.city_stance_s / std::min(1.0, static_cast<double>(spear.motion.turn_rate_max));
    const double S = t0 + want;
    // (1) the first strike at the stance's end (stock's strike entry), not attack_ready_s after it
    const double fs = firstStrikeStep(r, 0);
    CHECK(fs >= S - 1e-9 && fs < S + step + 1e-6);
    // (2) every reformed figure: 1600 not before its arrival + city_reform_stand_s (stock's 0xF), nor after the stance's
    // end, and no strike before the stance's end
    int reformed = 0;
    for (uint32_t i = 0; i < A.figures(); ++i) {
        const int32_t fi = static_cast<int32_t>(i);
        const double arr = arrivalOf(r, 0, fi, t0);
        const double rd = firstStep0(r, 0, fi, FigState::Ready);
        const double st = firstStep0(r, 0, fi, FigState::Strike);
        std::printf("0985 fig %d arrival %.3f stance %.3f end %.3f ready %.3f strike %.3f\n", fi, arr, t0, S, rd, st);
        if (arr >= 0) ++reformed;
        if (rd < 0) continue;   // a figure with no strike of its own on the city
        CHECK(rd >= std::max(t0 + 0.15, arr + p.city_reform_stand_s) - 1e-9);
        CHECK(rd < S + step + 1e-6);
        CHECK(st < 0 || st >= S - 1e-9);
    }
    CHECK(reformed > 1);
    // (3) the answer still leaves at the stance's end (0972), before the strike's throw
    CHECK(!r.launches.empty());
    if (!r.launches.empty()) CHECK(r.launches[0].launch >= S - 1e-9 && r.launches[0].launch <= S + 2 * step + 1e-9);
    // off: the rule before 0985 (1600 at the stance's end, the strike attack_ready_s later), the answer at the same time
    CombatParams off = p;
    off.city_reform_strike = false;
    const CombatResult o = choreograph(in, A, centre(128, 0), clips, off);
    CHECK(o.status.ok() && !o.at_limit);
    CHECK(firstStrikeStep(o, 0) >= S + p.attack_ready_s - 1e-9);
    CHECK(!o.launches.empty() && !r.launches.empty());
    if (!o.launches.empty() && !r.launches.empty()) CHECK_NEAR(o.launches[0].launch, r.launches[0].launch, 1e-9);
    CHECK(r.end <= o.end);
    CHECK_EQ(r.attacker.died, o.attacker.died);
    // the switch changes nothing for: the same Spearman facing the city (no reform run), a Swordsman (no reform), the
    // reforming Spearman on a unit target
    const CombatUnitFigures AF = facingWay(placed(unit(0, 1, {spear}), 0, 0), 1, 0);
    CHECK(sameResult(choreograph(in, AF, centre(128, 0), clips, p), choreograph(in, AF, centre(128, 0), clips, off)));
    const CombatUnitFigures AS = facingWay(placed(unit(0, 1, {soldier("S", 6)}), 0, 0), -1, 0);
    CHECK(sameResult(choreograph(in, AS, centre(128, 0), clips, p), choreograph(in, AS, centre(128, 0), clips, off)));
    {
        const CombatInput u = record(25, 30, kCombatDefenderRetaliates);
        const CombatUnitFigures D = placed(unit(1, 2, {soldier("D", 6)}), 128, 0);
        CHECK(sameResult(choreograph(u, A, D, clips, p), choreograph(u, A, D, clips, off)));
    }
}

// ---- 5050 (W65; unit-combat-server.md 18.22, 18.23): stock's phases 1 + 2 (CombatParams::reform_ends_at_arrival,
// attack_from_stance)
namespace {
// the first step of `player` in any state but the reform's (Reform, or Look with 1000 / nothing)
double firstActionStep(const CombatResult& r, int32_t player) {
    for (auto& s : r.steps)
        if (s.player == player && s.state != FigState::Reform &&
            !(s.state == FigState::Look && (s.code == 1000 || s.code == 0)))
            return s.time;
    return -1;
}
bool walkEventFor(const CombatResult& r, int32_t player) {
    for (auto& e : r.events)
        if (e.ev.kind == EventKind::Action && e.ev.player == player && e.ev.action == ActionKind::Walk) return true;
    return false;
}
}  // namespace

// P1 (a): a reforming ranged attacker (4747's case) with a 0.9 s run stop: before 5050 its phase 1 ends at the last
// arrival plus the stop; with reform_ends_at_arrival at the arrival (stock: 0xD -> 3 on arrival, 18.22), and the whole
// fight is shorter by the stop. Without a reform the knob changes nothing.
C5R_TEST(p1_phase_1_ends_at_the_last_arrival_not_after_the_run_stop) {
    CHECK(CombatParams().reform_ends_at_arrival);   // on by default since 5050 W74 (MC #10667 / #10726); off: the rule before
    Clips clips;
    clips.t[1440] = Clips::timing(0.9f, {});
    const CombatInput in = record(0, 40, kCombatRanged);
    const CombatUnitFigures A = facingWay(placed(unit(0, 1, {reformer(rifle("C", 3), 1)}), 0, 0), -1, 0);
    const CombatUnitFigures D = facingWay(placed(unit(63, 2, {soldier("S", 6)}), 128, 0), -1, 0);
    CombatParams off = nearestSlots(), on = nearestSlots();
    off.reform_ends_at_arrival = false;   // the rule before 5050 (explicit since the default is on, W74)
    off.attack_from_stance = false;       // (b) apart: this case measures (a) alone
    on.attack_from_stance = false;
    on.reform_ends_at_arrival = true;
    const CombatResult r0 = choreograph(in, A, D, clips, off), r = choreograph(in, A, D, clips, on);
    CHECK(r0.status.ok() && !r0.at_limit && r.status.ok() && !r.at_limit);
    const double arrive = reformArrival(r);
    CHECK(arrive > 0);
    CHECK_NEAR(reformArrival(r0), arrive, 1e-9);   // the same reform runs
    const double h = on.step;
    // off: nobody acts before the arrival plus the stop; on: the first action is the step after the arrival
    CHECK(firstActionStep(r0, 0) >= arrive + 0.9 - 1e-9);
    CHECK(firstActionStep(r, 0) >= arrive - 1e-9 && firstActionStep(r, 0) < arrive + h + 1e-6);
    CHECK(firstActionStep(r, 63) >= arrive - 1e-9);   // the defender too waits for phase 1
    CHECK_NEAR(firstStep(r0, 0, FigState::Strike) - firstStep(r, 0, FigState::Strike), 0.9, 2 * h + 1e-6);
    CHECK_NEAR(r0.end - r.end, 0.9, 2 * h + 1e-6);
    CHECK_EQ(r.defender.died, r0.defender.died);
    // the default (both knobs on since 5050 W74): phase 1 ends at the arrival as with `on`, the run stop not waited for;
    // (b) then adds its phase 2 (the reformed figure has not moved since: the hold, no 1450 clip here), so the fight is
    // shorter than off but not by the whole stop
    {
        const CombatResult rd = choreograph(in, A, D, clips, nearestSlots());
        CHECK(rd.status.ok() && !rd.at_limit);
        CHECK(firstActionStep(rd, 0) >= arrive - 1e-9 && firstActionStep(rd, 0) < arrive + h + 1e-6);
        CHECK(rd.end < r0.end);
    }
    // no reform (facing its target already): the same fight to the frame
    const CombatUnitFigures AF = facingWay(placed(unit(0, 1, {reformer(rifle("C", 3), 1)}), 0, 0), 1, 0);
    CHECK(sameResult(choreograph(in, AF, D, clips, off), choreograph(in, AF, D, clips, on)));
}

// S1. 5971 (unit-combat-server.md 18.151), the default, in the scenes of r1, the 4747 case, h1, h2, the reformed attacker on a city and
// p1: figures in a row at x 0, 4, 8 .. from their root, turned by 180 degrees, pair by the shape of the row (figure i with the
// slot that lies as far on the same side), so all of them run the same way, where the nearest slot left the first at the root.
C5R_TEST(s1_a_row_that_reforms_to_stocks_slots_runs_as_one) {
    Clips clips;
    const CombatUnitFigures D = facingWay(placed(unit(63, 2, {soldier("S", 6)}), 128, 0), -1, 0);
    const double step = CombatParams().step;
    {   // r1, the 4747 case and h1: three figures, 8 units each, to x -8, -4, 0
        const CombatUnitFigures A = facingWay(placed(unit(0, 1, {reformer(rifle("A", 3), 1)}), 0, 0), -1, 0);
        const CombatUnitFigures M = facingWay(placed(unit(63, 2, {rifle("M", 3)}), 128, 0), -1, 0);
        const CombatInput volley = record(0, 40, kCombatRanged), answered = record(20, 45, kCombatDefenderRetaliates);
        for (int melee = 0; melee <= 1; ++melee) {
            const CombatInput& in = melee ? answered : volley;
            const CombatUnitFigures& foe = melee ? M : D;
            const CombatResult r = choreograph(in, A, foe, clips, CombatParams()), was = choreograph(in, A, foe, clips, nearestSlots());
            CHECK(r.status.ok() && !r.at_limit);
            CHECK_EQ(countSteps(r, 0, FigState::Reform, 1400), 3u);
            CHECK_NEAR(reformArrival(r), 8.0 / 50.0, 1e-4);
            for (auto& m : r.moves)
                if (m.player == 0 && m.t0 == 0) CHECK_NEAR(m.x1, m.x0 - 8.0f, 1e-3);
            CHECK(firstStep(r, 0, FigState::Strike) >= reformArrival(r));
            CHECK(firstHit(r) >= reformArrival(r));
            CHECK_EQ(r.defender.died, was.defender.died);
            CHECK_EQ(r.attacker.died, was.attacker.died);
            if (!melee) CHECK_EQ(walksOf(r, 0, A, step).walkers, 0u);   // 5591: nobody fell, nobody walks
        }
        CombatParams back;   // h1 by the rule before 5591: three walkers of 8 units
        back.walk_home_relaid = false;
        const Walk w = walksOf(choreograph(volley, A, D, clips, back), 0, A, step);
        CHECK_EQ(w.walkers, 3u);
        CHECK(w.homes_ok && w.refaces_ok);
        CHECK_NEAR(w.arrive - w.start, 8.0 / 50.0, 1e-4);
    }
    {   // h2: a crew of two, 4 units each, both ways a shuffle
        CombatMemberArt gun = reformer(rifle("C", 2), 1);
        gun.motion.short_move_radius = 24.0f;
        gun.motion.short_move_rate = 0.35f;
        const CombatUnitFigures A = facingWay(placed(unit(0, 1, {gun}), 0, 0), -1, 0);
        CombatParams back;
        back.walk_home_relaid = false;
        const CombatResult r = choreograph(record(0, 30, kCombatRanged), A, D, clips, back);
        size_t shuffles = 0;
        for (auto& m : r.moves)
            if (m.player == 0 && m.code == 1450) {
                ++shuffles;
                CHECK_NEAR(m.t1 - m.t0, 4.0 / 22.4, 1e-4);
            }
        CHECK_EQ(shuffles, 4u);   // two out, two home
    }
    {   // the city: all six run 20 units, so none is ready early; each strikes attack_ready_s after its own stand (0985), and the
        // city's answer leaves at the stance's end as before
        Clips walk;
        walk.t[1450] = Clips::timing(0.8f, {});
        CombatParams p, q = nearestSlots();
        p.city_effect = q.city_effect = "TEST_CITY_IMPACT";
        CombatMemberArt spear = soldier("P", 6);
        spear.motion.reform = 1;
        const CombatUnitFigures A = facingWay(placed(unit(0, 1, {spear}), 0, 0), -1, 0);
        const CombatResult r = choreograph(onCity(25), A, centre(128, 0), walk, p), was = choreograph(onCity(25), A, centre(128, 0), walk, q);
        CHECK(r.status.ok() && !r.at_limit);
        CHECK_EQ(countSteps(r, 0, FigState::Reform, 1400), 6u);
        const double strike = firstStrikeStep(r, 0);
        double arrive = -1;   // on a city the runs start reform_start_s after their steps
        for (int32_t f = 0; f < 6; ++f) arrive = std::max(arrive, arrivalOf(r, 0, f, strike));
        CHECK(arrive > 0);
        std::printf("5971 s1: city arrival %.4f strike %.4f stand %.3f ready %.3f\n", arrive, strike, p.city_reform_stand_s, p.attack_ready_s);
        CHECK(strike >= arrive + p.city_reform_stand_s + p.attack_ready_s - 1e-9);
        CHECK(strike < arrive + p.city_reform_stand_s + p.attack_ready_s + 2 * step + 1e-6);
        CHECK_EQ(r.attacker.died, was.attacker.died);
        CHECK(!r.launches.empty() && !was.launches.empty());
    }
    {   // p1: phase 1 ends at the arrival, not after the run stop: nobody acts before it, and soon after it somebody does
        Clips stop;
        stop.t[1440] = Clips::timing(0.9f, {});
        const CombatUnitFigures A = facingWay(placed(unit(0, 1, {reformer(rifle("C", 3), 1)}), 0, 0), -1, 0);
        const CombatResult r = choreograph(record(0, 40, kCombatRanged), A, D, stop, CombatParams());
        const double arrive = reformArrival(r), first = firstActionStep(r, 0);
        std::printf("5971 s1: arrival %.4f, first action %.4f\n", arrive, first);
        CHECK(first >= arrive - 1e-9 && first < arrive + 0.9);
    }
}

// P2 (b): an attacker that strikes from where it stands (a ranged attack) takes stock's phase-2 stance: 1450 (Turn, a
// Walk event) at its first look, then 1600 attack_stance_s later and its strike attack_ready_s after that, instead of
// 1600 at once and the strike after the 1600 entry clip. Skips (the same fight to the frame as off): a ship, a figure
// whose Ready follows a run (a melee approach). A member without Walk or without a 1450 clip holds instead (no request),
// then plays its whole 1600 entry before the strike.
C5R_TEST(p2_an_attacker_that_has_not_moved_takes_the_phase_2_stance_first) {
    CHECK(CombatParams().attack_from_stance);   // on by default since 5050 W74 (MC #10667 / #10726); off: the rule before
    CHECK(CombatParams().attack_hold_without_walk);
    CHECK_NEAR(CombatParams().attack_stance_s, 0.45, 1e-12);
    CHECK_NEAR(CombatParams().attack_ready_s, 0.15, 1e-12);
    Clips clips;
    clips.t[1450] = Clips::timing(0.8f, {});
    const CombatInput in = record(0, 40, kCombatRanged);
    const CombatUnitFigures A = facingWay(placed(unit(0, 1, {rifle("A", 3)}), 0, 0), 1, 0);   // faces its target
    const CombatUnitFigures D = facingWay(placed(unit(63, 2, {soldier("W", 5)}), 128, 0), -1, 0);
    CombatParams off, on;
    off.attack_from_stance = false;       // the rule before 5050 (explicit since the default is on, W74)
    off.reform_ends_at_arrival = false;   // (a) apart: this case measures (b) alone
    on.reform_ends_at_arrival = false;
    on.attack_from_stance = true;
    const CombatResult r0 = choreograph(in, A, D, clips, off), r = choreograph(in, A, D, clips, on);
    CHECK(r0.status.ok() && !r0.at_limit && r.status.ok() && !r.at_limit);
    const double h = on.step;
    CHECK_EQ(countSteps(r, 0, FigState::Turn, 1450), 3u);   // every attacker figure: stock's 0xF
    CHECK_EQ(countSteps(r0, 0, FigState::Turn), 0u);
    CHECK(walkEventFor(r, 0) && !walkEventFor(r0, 0));
    for (auto& s : r.steps)   // per figure: 1450 at 0, then 1600 at the stance's end, never 1600 before it
        if (s.player == 0 && s.state == FigState::Ready && s.code == 1600) CHECK(s.time >= 0.45 - 1e-9 && s.time < 0.45 + h + 1e-6);
    CHECK_NEAR(firstStep(r0, 0, FigState::Ready), 0.0, 1e-9);
    // off: the strike after the 1600 entry clip (1.0 s); on: after the stance (0.45 s) and the stop shuffle (0.15 s)
    CHECK(firstStep(r0, 0, FigState::Strike) >= 1.0 - 1e-9);
    CHECK(firstStep(r, 0, FigState::Strike) >= 0.6 - 1e-9 && firstStep(r, 0, FigState::Strike) < 0.6 + 2 * h + 1e-6);
    CHECK(r.end < r0.end);
    CHECK_EQ(r.defender.died, r0.defender.died);
    CHECK_EQ(r.attacker.died, r0.attacker.died);
    // the default (both knobs on since 5050 W74): the same fight as `on` (no reform here, so (a) changes nothing)
    {
        const CombatResult rd = choreograph(in, A, D, clips, CombatParams());
        CHECK(rd.status.ok() && !rd.at_limit && sameResult(rd, r));
        CHECK_EQ(countSteps(rd, 0, FigState::Turn, 1450), 3u);
    }

    // a ship: no stance, the same fight to the frame as off
    {
        const CombatUnitFigures S = facingWay(placed(unit(0, 1, {ship("S", 0)}), 0, 0), 1, 0);
        const CombatResult x = choreograph(in, S, D, clips, on), x0 = choreograph(in, S, D, clips, off);
        CHECK(x.status.ok() && countSteps(x, 0, FigState::Turn) == 0 && sameResult(x, x0));
    }
    // without Walk (a Gatling crew) or without a 1450 clip: the phase-2 hold (Turn, no request, no Walk event), then 1600
    // from idle and the strike after the whole entry clip (1.0 s); attack_hold_without_walk off: the same fight as off
    CombatMemberArt noWalk = rifle("A", 3);
    noWalk.enable.erase("Walk");
    struct Case {
        const char* name;
        CombatUnitFigures att;
        bool clip;
    } cases[] = {{"no Walk", facingWay(placed(unit(0, 1, {noWalk}), 0, 0), 1, 0), true}, {"no 1450 clip", A, false}};
    CombatParams noHold = on;
    noHold.attack_hold_without_walk = false;
    for (auto& c : cases) {
        Clips cc;
        if (c.clip) cc.t[1450] = Clips::timing(0.8f, {});
        const CombatResult x = choreograph(in, c.att, D, cc, on), x0 = choreograph(in, c.att, D, cc, off),
                           xn = choreograph(in, c.att, D, cc, noHold);
        const bool hold = countSteps(x, 0, FigState::Turn, 0) == 3u && countSteps(x, 0, FigState::Turn, 1450) == 0u &&
                          !walkEventFor(x, 0);
        const double ready = firstStep(x, 0, FigState::Ready), strike = firstStep(x, 0, FigState::Strike);
        const bool timed = ready >= 0.45 - 1e-9 && ready < 0.45 + h + 1e-6 && strike >= ready + 1.0 - 1e-9;
        if (!x.status.ok() || !hold || !timed || x.end <= x0.end || !sameResult(xn, x0))
            c5r::test::fail(__FILE__, __LINE__, std::string(c.name) + ": hold " + std::to_string(hold) + " ready " +
                                                    std::to_string(ready) + " strike " + std::to_string(strike));
    }
    // a melee attacker runs to its target first: its Ready follows the run (the machine is in its run loop), no stance.
    // 0886 W202 (answerer_holds, on by default): the case's rifle attacker can answer, so it no longer runs (stock's type
    // 4); the rule is kept with it under answerer_holds off and with an attacker that cannot answer (type 2)
    const CombatInput mi = record(20, 40, kCombatDefenderRetaliates);
    CombatParams onRun = on, offRun = off;
    onRun.answerer_holds = offRun.answerer_holds = false;
    const CombatResult m = choreograph(mi, A, D, clips, onRun), m0 = choreograph(mi, A, D, clips, offRun);
    CHECK(m.status.ok() && m0.status.ok());
    CHECK_EQ(countSteps(m, 0, FigState::Turn, 1450), 0u);
    CHECK(sameResult(m, m0));
    const CombatUnitFigures AS = facingWay(placed(unit(0, 1, {soldier("A", 3)}), 0, 0), 1, 0);
    const CombatResult ms = choreograph(mi, AS, D, clips, on), ms0 = choreograph(mi, AS, D, clips, off);
    CHECK(ms.status.ok() && ms0.status.ok());
    CHECK_EQ(countSteps(ms, 0, FigState::Turn, 1450), 0u);
    CHECK(sameResult(ms, ms0));
    // 0886: with answerer_holds the rifle melee attacker stands, so it takes the phase-2 stance as a ranged one does
    const CombatResult mh = choreograph(mi, A, D, clips, on);
    CHECK(mh.status.ok() && !mh.at_limit);
    CHECK_EQ(countSteps(mh, 0, FigState::Turn, 1450), 3u);
    CHECK_EQ(countSteps(mh, 0, FigState::Charge) + countSteps(mh, 0, FigState::Approach), 0u);
}

// P3 (5074, unit-combat-server.md 18.26.4): a turned attacking crew without Walk (a Gatling crew) stops after its turn
// (Look with 1000: its machine's run stop 1440, then idle), and only after the 1440 clip requests 1600 from idle and
// strikes after the whole entry clip; off (the rule before 5074): 1600 at the turn's end and the strike 1.0 s later.
// A member with Walk and a 1450 clip, or without a 1440 clip, keeps the rule before 5074 to the frame.
C5R_TEST(p3_a_turned_crew_without_walk_stops_then_plays_its_whole_entry) {
    CHECK(CombatParams().attack_entry_after_turn);   // on by default (a parity fix)
    CHECK_NEAR(CombatParams().attack_turn_stop_s, 0.0, 1e-12);
    Clips clips;
    clips.t[1440] = Clips::timing(0.9f, {});
    const CombatInput in = record(0, 40, kCombatRanged);
    CombatMemberArt crew = rifle("G", 3);
    crew.enable.erase("Walk");
    const CombatUnitFigures A = facingWay(placed(unit(0, 1, {crew}), 0, 0), -1, 0);   // faces away: it turns
    const CombatUnitFigures D = facingWay(placed(unit(63, 2, {soldier("S", 6)}), 128, 0), -1, 0);
    CombatParams on, off;
    off.attack_entry_after_turn = false;
    const CombatResult r = choreograph(in, A, D, clips, on), r0 = choreograph(in, A, D, clips, off);
    CHECK(r.status.ok() && !r.at_limit && r0.status.ok() && !r0.at_limit);
    const double h = on.step;
    const double turn = kPi / (2 * kPi * 0.75);   // 180 degrees at 0.75 turns per second (4735's case)
    CHECK_EQ(countSteps(r, 0, FigState::Turn, 1400), 3u);
    CHECK_EQ(countSteps(r0, 0, FigState::Turn, 1400), 3u);
    CHECK_EQ(countSteps(r, 0, FigState::Look, 1000), 3u);    // the stop after the turn
    CHECK_EQ(countSteps(r0, 0, FigState::Look, 1000), 0u);
    for (auto& s : r.steps) {
        if (s.player != 0) continue;
        if (s.state == FigState::Look && s.code == 1000) CHECK(s.time >= turn - 1e-9 && s.time < turn + h + 1e-6);
        if (s.state == FigState::Ready && s.code == 1600) CHECK(s.time >= turn + 0.9 - 1e-9 && s.time < turn + 0.9 + 2 * h + 1e-6);
    }
    const double ready = firstStep(r, 0, FigState::Ready), ready0 = firstStep(r0, 0, FigState::Ready);
    CHECK(ready0 >= turn - 1e-9 && ready0 < turn + h + 1e-6);    // off: 1600 at the turn's end
    CHECK(firstStep(r, 0, FigState::Strike) >= ready + 1.0 - 1e-9);   // on: the whole entry clip from idle
    CHECK_NEAR(firstStep(r, 0, FigState::Strike) - firstStep(r0, 0, FigState::Strike), 0.9, 2 * h + 1e-6);
    CHECK(r.end > r0.end);
    CHECK_EQ(r.defender.died, r0.defender.died);
    CHECK_EQ(r.attacker.died, r0.attacker.died);
    // a turn shorter than attack_turn_stance_s (90 degrees: 0.333 s) keeps its run to 0.40 s, then stops
    CHECK_NEAR(CombatParams().attack_turn_stance_s, 0.40, 1e-12);
    {
        const CombatUnitFigures AQ = facingWay(placed(unit(0, 1, {crew}), 0, 0), 0, 1);
        const CombatResult x = choreograph(in, AQ, D, clips, on), x0 = choreograph(in, AQ, D, clips, off);
        CHECK(x.status.ok() && !x.at_limit && x0.status.ok());
        const double q = (kPi / 2) / (2 * kPi * 0.75);
        CHECK_NEAR(firstStep(x0, 0, FigState::Ready), q, h + 1e-6);   // off: at the turn's end
        for (auto& s : x.steps)
            if (s.player == 0 && s.state == FigState::Look && s.code == 1000) CHECK(s.time >= 0.40 - 1e-9 && s.time < 0.40 + h + 1e-6);
        const double rq = firstStep(x, 0, FigState::Ready);
        CHECK(rq >= 0.40 + 0.9 - 1e-9 && rq < 0.40 + 0.9 + 2 * h + 1e-6);
    }
    // a longer stand when attack_turn_stop_s exceeds the 1440 clip
    {
        CombatParams lng = on;
        lng.attack_turn_stop_s = 1.2;
        const CombatResult x = choreograph(in, A, D, clips, lng);
        CHECK(x.status.ok() && !x.at_limit);
        const double rx = firstStep(x, 0, FigState::Ready);
        CHECK(rx >= turn + 1.2 - 1e-9 && rx < turn + 1.2 + 2 * h + 1e-6);
    }
    // the rule before 5074 to the frame: a member with Walk and a 1450 clip; no 1440 clip; a crew that does not turn
    {
        Clips w = clips;
        w.t[1450] = Clips::timing(0.8f, {});
        const CombatUnitFigures AW = facingWay(placed(unit(0, 1, {rifle("R", 3)}), 0, 0), -1, 0);
        CHECK(sameResult(choreograph(in, AW, D, w, on), choreograph(in, AW, D, w, off)));
        Clips n;   // no 1440
        CHECK(sameResult(choreograph(in, A, D, n, on), choreograph(in, A, D, n, off)));
        const CombatUnitFigures AF = facingWay(placed(unit(0, 1, {crew}), 0, 0), 1, 0);   // faces its target
        CHECK(sameResult(choreograph(in, AF, D, clips, on), choreograph(in, AF, D, clips, off)));
    }
}

// P4 (0988, unit-combat-server.md 18.65): stock's attacking crew strikes at phase 2's end, the frame after the last
// figure leaves 0xF, so a ranged attacker waits for a defender that turns (S5078u: the defenders, backs to the
// attacker, sat in 0xF 0.866 s: a 0.20 s switch, then the turn; the facing crews entered combat ready at 1.000 [L]). On
// (CombatParams::strike_waits_defender_turn): an attacker's first 1600 of the no-Walk hold, of a turned crew after its
// stop, and any attacker's strike wait for the defenders' last turn_first turn end + strike_turn_switch_s +
// strike_turn_lag_s. Off: main's rule (the hold ends at attack_stance_s whatever the defender does) to the frame. No
// defender turn, a melee fight: on = off.
C5R_TEST(p4_a_ranged_strike_waits_for_a_turning_defender) {
    CHECK(CombatParams().strike_waits_defender_turn);   // on by default (a D255 parity fix)
    CHECK_NEAR(CombatParams().strike_turn_switch_s, 0.20, 1e-12);
    CHECK_NEAR(CombatParams().strike_turn_lag_s, 0.10, 1e-12);
    const double wait = 0.30;   // the switch and the lag
    Clips clips;
    clips.t[1440] = Clips::timing(0.9f, {});
    const CombatInput in = record(0, 40, kCombatRanged);
    CombatMemberArt crew = rifle("G", 3);
    crew.enable.erase("Walk");
    const CombatUnitFigures A = facingWay(placed(unit(0, 1, {crew}), 0, 0), 1, 0);   // faces its target: the hold
    // the defender stands east of the attacker with its back to it (faces east): it turns 180 degrees first
    const CombatUnitFigures D = facingWay(placed(unit(63, 2, {soldier("S", 6)}), 128, 0), 1, 0);
    CombatParams on, off;
    off.strike_waits_defender_turn = false;
    const double h = on.step;
    const double turn = kPi / (2 * kPi * 0.75);   // 180 degrees at 0.75 turns per second: 0.667 s
    const double gate = turn + wait;   // 0.967 (stock's entry: 1.000)
    // (1) the no-Walk crew facing its target: the hold lasts to the gate, then 1600 from idle and the whole entry
    {
        const CombatResult r = choreograph(in, A, D, clips, on), r0 = choreograph(in, A, D, clips, off);
        CHECK(r.status.ok() && !r.at_limit && r0.status.ok() && !r0.at_limit);
        CHECK_EQ(countSteps(r, 63, FigState::Turn, 1400), 6u);
        CHECK_EQ(countSteps(r0, 63, FigState::Turn, 1400), 6u);
        CHECK_EQ(countSteps(r, 0, FigState::Turn, 0), 3u);   // the hold, no request
        CHECK_EQ(countSteps(r, 0, FigState::Turn, 1450), 0u);
        const double ready = firstStep(r, 0, FigState::Ready), ready0 = firstStep(r0, 0, FigState::Ready);
        CHECK(ready0 >= 0.45 - 1e-9 && ready0 < 0.45 + h + 1e-6);   // off: at the stance's end (main)
        CHECK(ready >= gate - 1e-9 && ready < gate + h + 1e-6);     // on: at the defenders' turn end + the lag
        for (auto& s : r.steps)
            if (s.player == 0 && s.state == FigState::Ready && s.code == 1600) CHECK(s.time >= gate - 1e-9);
        const double strike = firstStep(r, 0, FigState::Strike), strike0 = firstStep(r0, 0, FigState::Strike);
        CHECK(strike >= ready + 1.0 - 1e-9);   // the whole entry clip from idle
        CHECK_NEAR(strike - strike0, ready - ready0, h + 1e-6);
        CHECK_NEAR(firstHit(r) - firstHit(r0), ready - ready0, h + 1e-6);   // the hit follows the moved strike
        CHECK(r.end > r0.end);
        CHECK_EQ(r.defender.died, r0.defender.died);
        CHECK_EQ(r.attacker.died, r0.attacker.died);
        CHECK(sameResult(choreograph(in, A, D, clips, CombatParams()), r));   // the default is on
    }
    // (2) a Walk rifle facing its target: 1450 to the stance's end and 1600 as before; its strike waits for the gate
    {
        Clips w = clips;
        w.t[1450] = Clips::timing(0.8f, {});
        const CombatUnitFigures AW = facingWay(placed(unit(0, 1, {rifle("R", 3)}), 0, 0), 1, 0);
        const CombatResult r = choreograph(in, AW, D, w, on), r0 = choreograph(in, AW, D, w, off);
        CHECK(r.status.ok() && !r.at_limit && r0.status.ok() && !r0.at_limit);
        CHECK_EQ(countSteps(r, 0, FigState::Turn, 1450), 3u);
        CHECK_NEAR(firstStep(r, 0, FigState::Ready), firstStep(r0, 0, FigState::Ready), 1e-9);   // 1600 unchanged
        const double strike = firstStep(r, 0, FigState::Strike), strike0 = firstStep(r0, 0, FigState::Strike);
        CHECK(strike0 >= 0.6 - 1e-9 && strike0 < 0.6 + 2 * h + 1e-6);   // off: the stance and the stop shuffle
        CHECK(strike >= gate - 1e-9 && strike < gate + h + 1e-6);       // on: the gate
        for (auto& s : r.steps)
            if (s.player == 0 && s.state == FigState::Strike) CHECK(s.time >= gate - 1e-9);
        CHECK_NEAR(firstHit(r) - firstHit(r0), strike - strike0, h + 1e-6);
        CHECK_EQ(r.defender.died, r0.defender.died);
    }
    // (3) a turned crew whose stop ends before a slow defender's turn: its 1600 from idle waits for the gate too
    {
        Clips c = clips;
        c.t[1440] = Clips::timing(0.5f, {});
        CombatMemberArt slow = soldier("S", 6);
        slow.motion.turn_rate_min = slow.motion.turn_rate_max = 0.2f;   // 180 degrees: 2.5 s, held to turn_max 1.2
        const CombatUnitFigures DS = facingWay(placed(unit(63, 2, {slow}), 128, 0), 1, 0);
        const CombatUnitFigures AQ = facingWay(placed(unit(0, 1, {crew}), 0, 0), 0, 1);   // 90 degrees off: it turns
        const CombatResult r = choreograph(in, AQ, DS, c, on), r0 = choreograph(in, AQ, DS, c, off);
        CHECK(r.status.ok() && !r.at_limit && r0.status.ok() && !r0.at_limit);
        CHECK_EQ(countSteps(r, 0, FigState::Look, 1000), 3u);   // 5074's stop after the turn, as off
        const double ready = firstStep(r, 0, FigState::Ready), ready0 = firstStep(r0, 0, FigState::Ready);
        CHECK(ready0 >= 0.40 + 0.5 - 1e-9 && ready0 < 0.40 + 0.5 + 2 * h + 1e-6);   // off: after the stop
        const double gs = on.turn_max + wait;
        CHECK(ready >= gs - 1e-9 && ready < gs + h + 1e-6);   // on: the gate
        CHECK(firstStep(r, 0, FigState::Strike) >= ready + 1.0 - 1e-9);
        CHECK_EQ(r.defender.died, r0.defender.died);
    }
    // (4) a shorter defender turn (90 degrees: 0.333 s) still outlasts the stance with the switch and the lag (0.633)
    {
        const CombatUnitFigures DQ = facingWay(placed(unit(63, 2, {soldier("S", 6)}), 128, 0), 0, 1);
        const CombatResult r = choreograph(in, A, DQ, clips, on);
        CHECK(r.status.ok() && !r.at_limit);
        const double q = (kPi / 2) / (2 * kPi * 0.75) + wait;
        const double ready = firstStep(r, 0, FigState::Ready);
        CHECK(ready >= q - 1e-9 && ready < q + h + 1e-6);
    }
    // on = off to the frame: the defender facing its attacker (no turn: within turn_threshold); a turned crew whose stop
    // outlasts the defender's turn; a melee fight
    {
        const CombatUnitFigures DF = facingWay(placed(unit(63, 2, {soldier("S", 6)}), 128, 0), -1, 0);
        CHECK(sameResult(choreograph(in, A, DF, clips, on), choreograph(in, A, DF, clips, off)));
        const CombatUnitFigures DN = facingWay(placed(unit(63, 2, {soldier("S", 6)}), 128, 0), -1, 0.5f);   // 26.6 deg
        CHECK(sameResult(choreograph(in, A, DN, clips, on), choreograph(in, A, DN, clips, off)));
        const CombatUnitFigures AT = facingWay(placed(unit(0, 1, {crew}), 0, 0), -1, 0);   // turns 0.667 + stop 0.9
        CHECK(sameResult(choreograph(in, AT, D, clips, on), choreograph(in, AT, D, clips, off)));
        const CombatInput mi = record(20, 40, kCombatDefenderRetaliates);
        const CombatUnitFigures AS = facingWay(placed(unit(0, 1, {soldier("A", 3)}), 0, 0), 1, 0);
        CHECK(sameResult(choreograph(mi, AS, D, clips, on), choreograph(mi, AS, D, clips, off)));
    }
}

// ---- 5053 (unit-combat-server.md 18.26 (d)): the end after the deaths (CombatParams::death_by_variant, end_after_dying)
namespace {
// per figure of `player`: the time from its Dying step to its Removed step
std::map<uint16_t, double> dyingTimes(const CombatResult& r, int32_t player) {
    std::map<uint16_t, double> at, d;
    for (auto& s : r.steps) {
        if (s.player != player) continue;
        if (s.state == FigState::Dying) at[s.figure] = s.time;
        if (s.state == FigState::Removed && at.count(s.figure)) d[s.figure] = s.time - at[s.figure];
    }
    return d;
}
double lastStep(const CombatResult& r, int32_t player, FigState s) {
    double t = -1;
    for (auto& x : r.steps)
        if (x.player == player && x.state == s) t = std::max(t, x.time);
    return t;
}
// the controller's live death draw: the defender's even figures play B (2200), its odd ones A (1200)
class DeathFeedback : public CombatFeedback {
public:
    int asked = 0;
    bool accepts(int32_t, int32_t, uint16_t, int32_t) override { return true; }
    bool playing(int32_t, int32_t, uint16_t, int32_t) override { return true; }
    int32_t playingVariant(int32_t player, int32_t, uint16_t figure, int32_t code) override {
        ++asked;
        if (player != 63) return code;
        return figure % 2 == 0 ? code + 1000 : code;
    }
};
CombatResult runLive(const CombatInput& in, const CombatUnitFigures& a, const CombatUnitFigures& d, Clips& clips,
                     const CombatParams& p, CombatFeedback& fb) {
    CombatRun run;
    if (!run.start(in, a, d, clips, p, &fb).ok()) return CombatResult();
    std::vector<TimedEvent> out;
    bool end = false;
    for (int k = 0; k < 30 * 25 && !end; ++k) end = run.advance(1.0 / 30.0, out);
    return run.result();
}
}  // namespace

// D1 (R2): a dying figure lasts the death clip its machine drew. Off (the rule before 5053): every dying figure is
// removed after its member's 1200 clip. On (the default since the MC's word of 2026-11-25), self-timed: A or B 50/50
// from the core's own draw, the fight's other draws untouched (the same hits); live: the clip the controller says the
// machine plays. A member without a 2200 clip keeps A's length (the same fight as off). end_after_dying off in both
// arms, as written (W112), so the case checks death_by_variant alone.
C5R_TEST(d1_a_dying_figure_lasts_the_death_clip_its_machine_drew) {
    CHECK(CombatParams().death_by_variant);
    Clips clips;
    clips.t[1200] = Clips::timing(1.0f, {});
    clips.t[2200] = Clips::timing(1.8f, {});
    const CombatInput in = record(0, 60, kCombatRanged);
    const CombatUnitFigures A = facingWay(placed(unit(0, 1, {rifle("A", 3)}), 0, 0), 1, 0);
    const CombatUnitFigures D = facingWay(placed(unit(63, 2, {soldier("W", 6)}), 128, 0), -1, 0);
    CombatParams off, on;
    off.death_by_variant = false;
    off.end_after_dying = on.end_after_dying = false;   // W153: as written (both off before the MC's word)
    on.death_by_variant = true;
    const double tol = on.step + 1e-6;
    size_t na = 0, nb = 0;
    for (uint64_t seed = 1; seed <= 8; ++seed) {
        off.seed = on.seed = seed;
        const CombatResult r0 = choreograph(in, A, D, clips, off), r = choreograph(in, A, D, clips, on);
        CHECK(r0.status.ok() && !r0.at_limit && r.status.ok() && !r.at_limit);
        CHECK(r0.defender.died > 0 && r.defender.died == r0.defender.died);
        CHECK(sameHits(r, r0));   // the fight's own draws are untouched
        for (auto& kv : dyingTimes(r0, 63)) CHECK_NEAR(kv.second, 1.0, tol);
        for (auto& kv : dyingTimes(r, 63)) {
            if (std::fabs(kv.second - 1.0) <= tol) ++na;
            else if (std::fabs(kv.second - 1.8) <= tol) ++nb;
            else c5r::test::fail(__FILE__, __LINE__, "seed " + std::to_string(seed) + ": dying " + std::to_string(kv.second));
        }
    }
    CHECK(na > 0 && nb > 0);   // both clips drawn over the seeds
    // B is capped at death_cap
    {
        CombatParams capped = on;
        capped.death_cap = 1.5;
        Clips longB = clips;
        longB.t[2200] = Clips::timing(4.0f, {});
        size_t at_cap = 0;
        for (uint64_t seed = 1; seed <= 8; ++seed) {
            capped.seed = seed;
            const CombatResult r = choreograph(in, A, D, longB, capped);
            CHECK(r.status.ok() && !r.at_limit);
            for (auto& kv : dyingTimes(r, 63)) {
                CHECK(kv.second < 1.5 + tol);
                if (kv.second > 1.5 - 1e-9) ++at_cap;
            }
        }
        CHECK(at_cap > 0);
    }
    // no 2200 clip: A's length, the same fight as off
    {
        Clips noB;
        noB.t[1200] = Clips::timing(1.0f, {});
        off.seed = on.seed = 1;
        CHECK(sameResult(choreograph(in, A, D, noB, on), choreograph(in, A, D, noB, off)));
    }
    // live: the controller's draw decides; off never asks it
    {
        off.seed = on.seed = 1;
        DeathFeedback fb, fb0;
        const CombatResult l = runLive(in, A, D, clips, on, fb), l0 = runLive(in, A, D, clips, off, fb0);
        CHECK(l.status.ok() && !l.at_limit && l0.status.ok() && !l0.at_limit);
        CHECK(fb.asked > 0 && fb0.asked == 0);
        const std::map<uint16_t, double> dl = dyingTimes(l, 63), dl0 = dyingTimes(l0, 63);
        CHECK(!dl.empty() && !dl0.empty());
        for (auto& kv : dl) CHECK_NEAR(kv.second, kv.first % 2 == 0 ? 1.8 : 1.0, tol);
        for (auto& kv : dl0) CHECK_NEAR(kv.second, 1.0, tol);
    }
}

// E1 (R1 + R3): the standing figures wait for the dying and a land defender leaves 1280 with a shuffle. Off (the rule
// before 5053): the defender's standing figures end at the last landing, before its dying figures are gone. On: none
// ends before the last removal; each standing defender figure in 1280 requests 1450 (Done) and refaces (1000)
// end_stance_s later; the attacker is not held (R4). Without Walk: no shuffle, the end at the last removal. A melee kill
// (no standing figure of the killed side): the same fight as off. On is the default since the MC's word of 2026-11-25;
// death_by_variant off in both arms, as written (W112), so the case checks end_after_dying alone.
C5R_TEST(e1_the_standing_figures_wait_for_the_dying_then_a_defender_shuffles_out_of_1280) {
    CHECK(CombatParams().end_after_dying);
    CHECK_NEAR(CombatParams().end_stance_s, 0.45, 1e-12);
    Clips clips;
    clips.t[1450] = Clips::timing(0.8f, {});
    clips.t[1200] = Clips::timing(2.0f, {});
    const CombatInput in = record(0, 40, kCombatRanged);
    const CombatUnitFigures A = facingWay(placed(unit(0, 1, {rifle("A", 3)}), 0, 0), 1, 0);
    const CombatUnitFigures D = facingWay(placed(unit(63, 2, {soldier("W", 5)}), 128, 0), -1, 0);
    CombatParams off, on;
    off.end_after_dying = false;
    off.death_by_variant = on.death_by_variant = false;   // W153: as written (both off before the MC's word)
    on.end_after_dying = true;
    const double h = on.step;
    const CombatResult r0 = choreograph(in, A, D, clips, off), r = choreograph(in, A, D, clips, on);
    CHECK(r0.status.ok() && !r0.at_limit && r.status.ok() && !r.at_limit);
    CHECK(r.defender.died > 0 && r.defender.died == r0.defender.died && !r.defender.killed);
    CHECK(sameHits(r, r0));
    CHECK(countSteps(r0, 63, FigState::Defend, 1280) > 0);   // the target stands in bombard defend
    // off: a standing figure ends before the last dying figure is removed; no shuffle
    CHECK(firstStep(r0, 63, FigState::Done) >= 0 && firstStep(r0, 63, FigState::Done) < lastStep(r0, 63, FigState::Removed));
    CHECK_EQ(countSteps(r0, 63, FigState::Done, 1450), 0u);
    // on: the release no earlier than the last removal, one 1450 per standing figure, the end end_stance_s later
    const double removed = lastStep(r, 63, FigState::Removed);
    const size_t standing = static_cast<size_t>(r.defender.standing - r.defender.died);
    CHECK(removed > 0 && standing > 0);
    CHECK(firstStep(r, 63, FigState::Done) >= removed - 1e-9);
    CHECK_EQ(countSteps(r, 63, FigState::Done, 1450), standing);
    CHECK_EQ(countSteps(r, 63, FigState::Reface, 1000), standing);
    CHECK(firstStep(r, 63, FigState::Reface) >= removed + 0.45 - 1e-9);
    CHECK(r.end >= removed + 0.45 - 1e-9 && r.end < removed + 0.45 + 2 * h + 1e-6);
    CHECK(r.end > r0.end);
    bool walk = false;
    for (auto& e : r.events)
        walk = walk || (e.time >= removed - 1e-9 && e.ev.kind == EventKind::Action && e.ev.player == 63 &&
                        e.ev.action == ActionKind::Walk);
    CHECK(walk);
    // the attacker is not held (R4): its figures end as before
    CHECK_NEAR(firstStep(r, 0, FigState::Done), firstStep(r0, 0, FigState::Done), 1e-9);
    // without Walk: no shuffle, the standing figures end at the last removal
    {
        CombatMemberArt noWalk = soldier("W", 5);
        noWalk.enable.erase("Walk");
        const CombatUnitFigures DN = facingWay(placed(unit(63, 2, {noWalk}), 128, 0), -1, 0);
        const CombatResult n = choreograph(in, A, DN, clips, on), n0 = choreograph(in, A, DN, clips, off);
        CHECK(n.status.ok() && !n.at_limit && n0.status.ok());
        CHECK_EQ(countSteps(n, 63, FigState::Done, 1450), 0u);
        const double nr = lastStep(n, 63, FigState::Removed);
        CHECK(nr > 0 && firstStep(n, 63, FigState::Done) >= nr - 1e-9 && firstStep(n, 63, FigState::Done) < nr + h + 1e-6);
        CHECK(firstStep(n0, 63, FigState::Done) < lastStep(n0, 63, FigState::Removed));
    }
    // a melee kill: no standing figure of the killed side is left to hold; the same fight as off
    {
        const CombatInput mi = record(20, 100, kCombatDefenderRetaliates);
        const CombatResult m = choreograph(mi, A, D, clips, on), m0 = choreograph(mi, A, D, clips, off);
        CHECK(m.status.ok() && m0.status.ok() && m0.defender.killed);
        CHECK(sameResult(m, m0));
    }
}

// 0886 step 2 (CombatParams::answerer_holds, unit-combat-server.md 18.54): an attacker that can answer (a projectile
// weapon: stock's HasShortRangedAttack) makes no approach under melee_reach and strikes from where it stands; in type 4
// (the defender cannot answer) the defender's figures come to it; in type 1 nobody moves. The attacker is shaped like
// VP's Iron Chariot (two figures, RunCharge without AttackCharge, no rush, an arrow, ShortMoveRadius 24). Fails on the
// code before 0886: the chariots run up (FigureMoves and Charge 1120 steps of player 0) and the Warriors stand.
namespace {
CombatMemberArt ironChariot(int n) {
    CombatMemberArt m = rifle("IC", n);
    m.enable.erase("AttackCharge");
    m.weapons[0].sound = "ARROW";
    m.motion.short_move_radius = 24.0f;
    return m;
}
size_t movesOf(const CombatResult& r, int32_t player, double before) {
    size_t n = 0;
    for (auto& m : r.moves)
        if (m.player == player && m.t0 < before) ++n;
    return n;
}
}  // namespace

C5R_TEST(a_answering_attacker_strikes_from_where_it_stands_and_type_4_defenders_come) {
    Clips clips;
    CombatParams on;
    CHECK(on.answerer_holds);   // on by default
    CombatParams off = on;
    off.answerer_holds = false;
    const CombatInput in = record(15, 60, kCombatDefenderRetaliates);
    const CombatUnitFigures A = facingWay(placed(unit(0, 1, {ironChariot(2)}), 0, 0), 1, 0);
    const CombatUnitFigures D = facingWay(placed(unit(63, 2, {soldier("W", 5)}), 64, 0), -1, 0);
    const CombatResult r = choreograph(in, A, D, clips, on), r0 = choreograph(in, A, D, clips, off);
    CHECK(r.status.ok() && r0.status.ok());
    // off (main): the chariots run up to the Warriors (moves and run charges of player 0 before the first landing)
    CHECK(movesOf(r0, 0, firstHit(r0)) > 0u);
    CHECK(countSteps(r0, 0, FigState::Charge, 1120) > 0u);
    // on: no move and no run charge of the chariots (the walk home has nothing to walk: they never left their places)
    CHECK_EQ(movesOf(r, 0, 1e9), 0u);
    CHECK_EQ(countSteps(r, 0, FigState::Charge), 0u);
    CHECK_EQ(countSteps(r, 0, FigState::Approach), 0u);
    CHECK(countSteps(r, 0, FigState::Strike) > 0u);
    // the Warriors come: each first move of a defender figure ends within the two AttackRadius values (16) of the
    // nearest chariot, which stands on its start slot; off, the Warriors never move
    size_t dm = 0;
    std::set<uint16_t> seen;
    for (auto& m : r.moves) {
        if (m.player != 63 || !seen.insert(m.figure).second || m.t0 > r.end) continue;
        ++dm;
        double nd = 1e30;
        for (size_t i = 0; i < A.standing.size(); ++i) nd = std::min(nd, static_cast<double>(std::hypot(A.x[i] - m.x1, A.y[i] - m.y1)));
        CHECK(nd < 16.0 + 1e-3);
        CHECK(m.x1 < m.x0);   // toward the chariots (west)
    }
    CHECK(dm > 0u);
    CHECK_EQ(movesOf(r0, 63, firstHit(r0)), 0u);
    // the same deaths, inside the limit
    CHECK(!r.at_limit);
    CHECK_EQ(r.attacker.died, r0.attacker.died);
    CHECK_EQ(r.defender.died, r0.defender.died);
    // type 1 (the defender can answer too): nobody moves before the walk home, off the chariots run up
    {
        const CombatUnitFigures D1 = facingWay(placed(unit(63, 2, {rifle("G", 5)}), 64, 0), -1, 0);
        const CombatResult t = choreograph(in, A, D1, clips, on), t0 = choreograph(in, A, D1, clips, off);
        CHECK(t.status.ok() && t0.status.ok() && !t.at_limit);
        CHECK_EQ(movesOf(t, 0, 1e9) + movesOf(t, 63, 1e9), 0u);
        CHECK(movesOf(t0, 0, firstHit(t0)) > 0u);
        CHECK_EQ(t.defender.died, t0.defender.died);
    }
    // unchanged by the knob: a type 2 melee (no projectile on either side), the chariot's ranged attack, a rider that
    // can answer (rush: melee_reach leaves it alone), the fight without positions, and melee_reach off
    {
        const CombatUnitFigures S = facingWay(placed(unit(0, 1, {soldier("S", 4)}), 0, 0), 1, 0);
        CHECK(sameResult(choreograph(in, S, D, clips, on), choreograph(in, S, D, clips, off)));
        const CombatInput ri = record(0, 40, kCombatRanged);
        CHECK(sameResult(choreograph(ri, A, D, clips, on), choreograph(ri, A, D, clips, off)));
        CombatMemberArt rushed = ironChariot(2);
        rushed.rush = true;
        const CombatUnitFigures R = facingWay(placed(unit(0, 1, {rushed}), 0, 0), 1, 0);
        CHECK(sameResult(choreograph(in, R, D, clips, on), choreograph(in, R, D, clips, off)));
        CHECK(sameResult(choreograph(in, unit(0, 1, {ironChariot(2)}), unit(63, 2, {soldier("W", 5)}), clips, on),
                         choreograph(in, unit(0, 1, {ironChariot(2)}), unit(63, 2, {soldier("W", 5)}), clips, off)));
        CombatParams onNoReach = on, offNoReach = off;
        onNoReach.melee_reach = offNoReach.melee_reach = false;
        CHECK(sameResult(choreograph(in, A, D, clips, onNoReach), choreograph(in, A, D, clips, offNoReach)));
    }
}

C5R_TEST_MAIN
