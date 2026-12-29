// render/tests/unitanim/test_combat.cpp - issue 4775: the combat choreography core (combat.h; combat-choreography.md
// 2-7, 13.3-13.5). Positive: melee, ranged, a city as the target, 1 figure against 12 and 12 against 1, a kill with the
// victory chance, the deaths by the damage rule, the hit moments at the Action / Transfer triggers, determinism per
// seed, the death removal, the export to timeline frames and their replay through the controller with the ActionBridge.
// Negative: Quick Combat, the limit (a missing clip, 4770's rule), and every refusal status with its text.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <tuple>

#include "anim_testkit.h"
#include "c5r/unitanim/bridge.h"
#include "c5r/unitanim/combat.h"
#include "c5r/unitanim/motion.h"
#include "c5r/unitanim/timeline.h"

using namespace anim_test;

namespace {

const double kH = 1.0 / 30.0;

std::set<std::string> words(const std::string& s) {
    std::set<std::string> w;
    std::istringstream in(s);
    std::string x;
    while (in >> x) w.insert(x);
    return w;
}
const char* kSoldier = "Idle Attack RunCharge AttackCity Bombard Death BombardDefend Run Fortify CombatReady Walk "
                       "AttackCharge";

CombatMemberArt soldier(const std::string& name, int n) {
    CombatMemberArt m;
    m.member = name;
    m.count = n;
    m.domain = "Land";
    m.enable = words(kSoldier);
    m.victory = true;
    CombatWeapon blade;
    m.weapons.push_back(blade);
    CombatWeapon torch;   // the thrown torch (Vs_City), a Transfer
    torch.projectile = true;
    torch.vs_city = true;
    torch.flight = 0.4f;
    m.weapons.push_back(torch);
    return m;
}
// 5059: a member whose EnableActions carry the word Victory (none in VP; stock's victory needs it, 18.36)
CombatMemberArt withVictoryWord(CombatMemberArt m) {
    m.enable.insert("Victory");
    return m;
}
CombatMemberArt archer(const std::string& name, int n) {
    CombatMemberArt m = soldier(name, n);
    m.weapons.clear();
    CombatWeapon arrow;
    arrow.projectile = true;
    arrow.flight = 0.5f;
    m.weapons.push_back(arrow);
    CombatWeapon fire = arrow;
    fire.vs_city = true;
    m.weapons.push_back(fire);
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

// Clip timings: per code; the warrior's Action and Transfer times of unit-controller.md 6.4.
class Clips : public CombatClips {
public:
    std::map<int32_t, ActionTiming> t;
    std::set<int32_t> missing;
    int calls = 0;
    Clips() {
        t[1100] = timing(1.0f, {0.4889f});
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
        ++calls;
        ActionTiming a;
        if (missing.count(code) || !t.count(code)) {
            a.why = m.member + " code " + std::to_string(code) + ": clip file not in the install (test)";
            return a;
        }
        return t[code];
    }
};

CombatInput melee(int32_t afinal, int32_t dfinal) {
    CombatInput in;
    in.seq = 41;
    in.kind = kCombatKindUnit;
    in.flags = kCombatVisualize | kCombatDefenderRetaliates | kCombatGameFlagsRead;
    in.attacker.owner = 0;
    in.attacker.unit = 1;
    in.attacker.final_damage = afinal;
    in.defender.owner = 63;
    in.defender.unit = 2;
    in.defender.final_damage = dfinal;
    return in;
}

size_t count(const CombatResult& r, int32_t player, FigState s) {
    size_t n = 0;
    for (auto& x : r.steps)
        if (x.player == player && x.state == s) ++n;
    return n;
}
std::set<uint16_t> killed(const CombatResult& r, int32_t player) {
    std::set<uint16_t> k;
    for (auto& e : r.events)
        if (e.ev.kind == EventKind::Kill && e.ev.player == player)
            for (auto f : e.ev.figures.figures) k.insert(f);
    return k;
}
std::string dump(const CombatResult& r) {
    std::ostringstream o;
    o << r.end << "|";
    for (auto& s : r.steps)
        o << s.time << "," << s.player << "," << s.figure << "," << static_cast<int>(s.state) << "," << s.code << ","
          << s.target_figure << ";";
    for (auto& h : r.hits) o << h.time << "," << h.figure << "," << h.target_figure << "," << static_cast<int>(h.result);
    return o.str();
}
// every strike's hits land at its start plus the trigger time (plus the flight for a Transfer)
void checkHitMoments(const CombatResult& r, double flight) {
    for (auto& h : r.hits) {
        double start = -1;
        for (auto& s : r.steps)
            if (s.player == h.player && s.figure == h.figure && s.state == FigState::Strike && s.time <= h.launch + 1e-9)
                start = s.time;
        CHECK(start >= 0);
        double trig = h.code == 1100 ? 0.4889 : h.code == 1140 ? 0.3630 : h.code == 1160 ? 0.5759 : 0.5778;
        // a trigger is taken at the first step at or after it: launch within one step of start + trigger
        if (!(h.launch + 1e-6 >= start + trig && h.launch < start + trig + kH + 1e-6))
            c5r::test::fail(__FILE__, __LINE__, "hit of figure " + std::to_string(h.figure) + " code " +
                                                    std::to_string(h.code) + ": launch " + std::to_string(h.launch) +
                                                    ", strike start " + std::to_string(start));
        CHECK_NEAR(h.time - h.launch, h.projectile ? flight : 0.0, kH + 1e-6);
    }
}

}  // namespace

C5R_TEST(melee_deaths_follow_the_damage_and_hits_land_at_the_action_trigger) {
    Clips clips;
    CombatParams p;
    p.seed = 7;
    p.charge_any = false;   // 4737: this test's subject is the 4775 run-and-1100 path (the charge: below, its own test)
    // attacker 5 figures, 19 damage: round(0.95) = 1 dies; defender 38: round(1.9) = 2 die; the defender owes 1 hit
    CombatResult r = choreograph(melee(19, 38), unit(0, 1, {soldier("W", 5)}), unit(63, 2, {soldier("W", 5)}), clips, p);
    CHECK(r.status.ok());
    CHECK(!r.at_limit);
    CHECK(r.end > 1.0 && r.end < 12.0);
    CHECK_EQ(r.attacker.planned, 1u);
    CHECK_EQ(r.attacker.died, 1u);
    CHECK_EQ(r.defender.planned, 2u);
    CHECK_EQ(r.defender.died, 2u);
    CHECK_EQ(r.defender.owed, 1u);
    CHECK_EQ(r.defender.paid, 1u);
    CHECK_EQ(r.attacker.owed, 0u);   // the defender has no ranged member (13.4)
    // LastFirst: the last figures die, the first is the protected survivor
    CHECK(killed(r, 63) == std::set<uint16_t>({3, 4}));
    CHECK(killed(r, 0) == std::set<uint16_t>({4}));
    CHECK_EQ(r.defender.protected_figure, 0);
    // the attackers approached (run 1400, the soldier is no rush member), then struck with 1100
    bool ran = false, attacked = false;
    for (auto& s : r.steps) {
        if (s.player == 0 && s.state == FigState::Approach) {
            ran = true;
            CHECK_EQ(s.approach, 1);
            CHECK_EQ(s.code, 1400);
            CHECK_EQ(s.target_player, 63);
            CHECK(s.target_figure >= 0);
        }
        if (s.state == FigState::Strike) {
            attacked = true;
            CHECK_EQ(s.code, 1100);
        }
    }
    CHECK(ran && attacked);
    checkHitMoments(r, 0);
    // every death is a Death hit; a dying figure is removed after its 1200 clip (2.5 s, under the 3 s cap)
    size_t deaths = 0;
    for (auto& h : r.hits)
        if (h.result == HitResult::Death) ++deaths;
    CHECK_EQ(deaths, 3u);
    for (auto& s : r.steps)
        if (s.state == FigState::Dying) {
            bool removed = false;
            for (auto& x : r.steps)
                if (x.player == s.player && x.figure == s.figure && x.state == FigState::Removed) {
                    CHECK_NEAR(x.time - s.time, 2.5, kH + 1e-6);
                    removed = true;
                }
            CHECK(removed);
        }
    // events: run, combat_ready, attack, kill; no victory (no unit was killed, VictoryRule::OpponentKilled)
    std::set<int> kinds;
    for (auto& e : r.events) {
        CHECK(!e.ev.figures.all);
        CHECK(!e.ev.figures.figures.empty());
        if (e.ev.kind == EventKind::Action) kinds.insert(static_cast<int>(e.ev.action));
        CHECK(e.ev.action != ActionKind::Victory);
    }
    CHECK(kinds.count(static_cast<int>(ActionKind::Run)) && kinds.count(static_cast<int>(ActionKind::Attack)) &&
          kinds.count(static_cast<int>(ActionKind::CombatReady)) && kinds.count(static_cast<int>(ActionKind::Idle)));
    for (size_t i = 1; i < r.events.size(); ++i) CHECK(r.events[i].time >= r.events[i - 1].time);
}

C5R_TEST(deterministic_for_a_seed) {
    Clips c1, c2, c3;
    CombatParams p;
    p.seed = 11;
    auto a = unit(0, 1, {soldier("W", 8)});
    auto d = unit(63, 2, {soldier("W", 8)});
    CombatResult r1 = choreograph(melee(30, 60), a, d, c1, p);
    CombatResult r2 = choreograph(melee(30, 60), a, d, c2, p);
    CHECK(r1.status.ok() && r2.status.ok());
    CHECK_EQ(dump(r1), dump(r2));
    // another seed changes the tie-breaking draws (targets) somewhere over a few seeds
    bool differs = false;
    for (uint64_t s = 12; s < 20 && !differs; ++s) {
        p.seed = s;
        Clips c;
        if (dump(choreograph(melee(30, 60), a, d, c, p)) != dump(r1)) differs = true;
    }
    CHECK(differs);
    (void)c3;
}

C5R_TEST(ranged_bombard_lands_after_the_flight_and_the_defender_bombard_defends) {
    Clips clips;
    CombatParams p;
    CombatInput in = melee(0, 40);   // 5 figures, 40: 2 die
    in.flags = kCombatVisualize | kCombatRanged;   // no retaliation
    CombatResult r = choreograph(in, unit(0, 1, {archer("A", 2)}), unit(63, 2, {soldier("W", 5)}), clips, p);
    CHECK(r.status.ok());
    CHECK(!r.at_limit);
    CHECK_EQ(r.defender.died, 2u);
    CHECK_EQ(r.defender.paid, 1u);
    CHECK_EQ(r.attacker.owed, 0u);
    for (auto& s : r.steps) {
        CHECK(s.state != FigState::Approach && s.state != FigState::Charge);   // ranged: no approach
        if (s.state == FigState::Strike) CHECK_EQ(s.code, 1180);
        if (s.player == 63 && s.time == 0) {
            CHECK(s.state == FigState::Defend);
            CHECK_EQ(s.code, 1280);
        }
    }
    CHECK_EQ(count(r, 63, FigState::Strike), 0u);
    CHECK(!r.hits.empty());
    for (auto& h : r.hits) CHECK(h.projectile);
    checkHitMoments(r, 0.5);
}

// 4783 (W33, C2; unit-combat-server.md 18.2, combat-choreography.md 13.4): a lone striker kills every figure of the
// defender; the defender's owed hit goes with its first death as the EXE's hit pays it. With the 4775 rule (knob off) no
// figure is left to take the owed hit after the last death and the fight holds to its 12 s limit (the battleship's
// infantry kill offline: 14 of 14 dead at 9.48 s, then 12.00 s).
C5R_TEST(a_killed_sides_owed_hit_goes_with_its_first_death) {
    for (int c2 = 0; c2 < 2; ++c2) {
        Clips clips;
        clips.t[1180] = Clips::timing(1.0f, {0.3f}, true);   // one Transfer per strike: no hit in flight at the end
        CombatParams p;
        p.owed_paid_by_any_hit = c2 != 0;
        CombatInput in = melee(0, 100);   // the defender killed
        in.flags = kCombatVisualize | kCombatRanged;
        CombatResult r = choreograph(in, unit(0, 1, {archer("A", 1)}), unit(63, 2, {soldier("W", 6)}), clips, p);
        CHECK(r.status.ok());
        CHECK_EQ(r.defender.planned, 6u);
        CHECK_EQ(r.defender.died, 6u);
        CHECK_EQ(r.defender.owed, 1u);
        if (c2) {
            CHECK(!r.at_limit);
            CHECK_EQ(r.defender.paid, 1u);
            CHECK(r.end < 10.0);
            // the fight ends when the last dying figure is removed: its death plus the 1200 clip (2.5 s)
            double lastDeath = 0;
            for (auto& h : r.hits)
                if (h.result == HitResult::Death) lastDeath = std::max(lastDeath, h.time);
            CHECK_NEAR(r.end, lastDeath + 2.5, 2 * kH + 1e-6);
        } else {
            CHECK(r.at_limit);
            CHECK_NEAR(r.end, 12.0, 1e-9);
            CHECK_EQ(r.defender.paid, 0u);
        }
    }
}

// 4733 (W36; combat-choreography.md 13.4 [C], unit-combat-server.md 18.8): the attacker's three strikers kill both figures
// of a killed defender before the defender's slow strike lands. With the 4775 rule (knob off) no defending figure is left
// to play the attacker's two planned deaths and the fight holds to its 12 s limit (live W0-b, fights 59984 and 128427:
// a 14-figure attacker, 0 of 4-6 deaths played). Stock spares the defender's last standing figure while the attacker
// still has deaths open: it is only hit, lands its strikes, and dies at the first landing after the attacker's last death.
namespace {
class SlowDefender : public Clips {
public:
    ActionTiming timing(int32_t player, int32_t id, const CombatMemberArt& m, int32_t code) override {
        if (player == 63 && code == 1100) return Clips::timing(2.0f, {1.8f});
        return Clips::timing(player, id, m, code);
    }
};
}  // namespace

C5R_TEST(a_killed_sides_last_figure_is_spared_while_the_other_side_has_deaths_open) {
    for (int spare = 0; spare < 2; ++spare) {
        SlowDefender clips;
        CombatParams p;
        p.spare_last_figure = spare != 0;
        // 4746: the timings below are the rule before 4746 (the waiting defenders combat ready from the start); with
        // ready_after_move the defenders' first strike waits for their 1600 entry (1 s here): checked after the loop
        p.ready_after_move = false;
        // 5057 W85: the timings below are the rule before 5057 too (the type 2 defender strikes before the attacker's first
        // landing; with defender_waits_first_landing the old rule's defenders die before they strike); the default below
        p.defender_waits_first_landing = false;
        // attacker 14 figures at 15 damage: 2 planned deaths; defender 2 figures killed
        CombatResult r = choreograph(melee(15, 100), unit(0, 1, {soldier("W", 14)}), unit(63, 2, {soldier("W", 2)}), clips, p);
        CHECK(r.status.ok());
        CHECK_EQ(r.attacker.planned, 2u);
        CHECK_EQ(r.defender.planned, 2u);
        CHECK_EQ(r.defender.died, 2u);
        CHECK_EQ(r.defender.paid, 1u);
        size_t spared = 0;
        double lastAttackerDeath = 0, lastDefenderDeath = 0;
        for (auto& h : r.hits) {
            if (h.target_player == 63 && h.result != HitResult::Death) ++spared;
            if (h.result == HitResult::Death && h.target_player == 0) lastAttackerDeath = std::max(lastAttackerDeath, h.time);
            if (h.result == HitResult::Death && h.target_player == 63) lastDefenderDeath = std::max(lastDefenderDeath, h.time);
        }
        if (spare) {
            CHECK(!r.at_limit);
            CHECK(r.end < 10.0);
            CHECK_EQ(r.attacker.died, 2u);
            CHECK(spared >= 1u);                               // the last figure was only hit at least once
            CHECK(lastDefenderDeath > lastAttackerDeath);      // it died after the attacker's last death was played
            CHECK(count(r, 63, FigState::Strike) >= 2u);        // and struck twice to play them
        } else {
            CHECK(r.at_limit);
            CHECK_NEAR(r.end, 12.0, 1e-9);
            CHECK_EQ(r.attacker.died, 0u);
            CHECK_EQ(count(r, 63, FigState::Strike) > 0u, true);   // its strikes started, none landed
        }
    }
    // 4746: the default (ready_after_move) spares the last figure the same way, later by the defenders' 1600 entry
    SlowDefender clips;
    CombatResult r = choreograph(melee(15, 100), unit(0, 1, {soldier("W", 14)}), unit(63, 2, {soldier("W", 2)}), clips,
                                 CombatParams());
    CHECK(r.status.ok() && !r.at_limit);
    CHECK_EQ(r.attacker.died, 2u);
    CHECK_EQ(r.defender.died, 2u);
    CHECK(count(r, 63, FigState::Strike) >= 2u);
}

// 4738 (W36; unit-combat-server.md 18.9 form C, live fe44 event id 120850): a melee attack without positions by a unit
// whose weapon is a projectile (the Great War Infantry's HasShortRangedAttack) against a melee-only defender. With the
// 4775 rule the attackers stood still, none was engaged, the defender found no target and the attacker's planned deaths
// held the fight to the limit; every attacking figure of a melee attack now approaches (the EXE's rule, 4776 M3). A
// defender with a projectile weapon (needs no engaged target) ends either way.
// 4737 x 4738 (W43): with charge_any (default on) such an attacker whose member enables RunCharge and AttackCharge (the
// test's archer has the soldier's enable words) charges instead of running: 1120, then its first strike 1140, as the
// EXE's target step does for every approaching attacker (exe-audio.md 13.3 [C]); charge_any off: the run (1400).
C5R_TEST(an_unplaced_melee_attacker_with_a_projectile_weapon_approaches) {
    for (int charge = 0; charge < 2; ++charge)
    for (int on = 0; on < 2; ++on) {
        for (int defArcher = 0; defArcher < 2; ++defArcher) {
            Clips clips;
            CombatParams p;
            p.unplaced_attacker_approaches = on != 0;
            p.charge_any = charge != 0;
            // attacker 14 at 20 damage: 3 planned deaths; defender 8 at 40: 3 planned (no positions given)
            CombatResult r = choreograph(melee(20, 40), unit(0, 1, {archer("G", 14)}),
                                         unit(63, 2, {defArcher ? archer("C", 8) : soldier("M", 8)}), clips, p);
            CHECK(r.status.ok());
            CHECK_EQ(r.attacker.planned, 3u);
            const size_t runs = count(r, 0, FigState::Approach), charges = count(r, 0, FigState::Charge);
            const bool approached = runs + charges > 0;
            if (on) {   // 4737: the approach is a charge with charge_any, a run without
                CHECK_EQ(charges > 0, charge != 0);
                CHECK_EQ(runs > 0, charge == 0);
                std::set<uint16_t> struck;
                for (auto& x : r.steps)
                    if (x.player == 0 && x.state == FigState::Strike && struck.insert(static_cast<uint16_t>(x.figure)).second)
                        CHECK_EQ(x.code, charge ? 1140 : 1100);
                CHECK(!struck.empty());
            }
            if (on || defArcher) {
                CHECK(!r.at_limit);
                CHECK_EQ(r.attacker.died, 3u);
                CHECK_EQ(r.defender.died, 3u);
                CHECK_EQ(approached, on != 0);
            } else {
                CHECK(r.at_limit);
                CHECK_EQ(r.attacker.died, 0u);
                CHECK(!approached);
                CHECK_EQ(count(r, 63, FigState::Strike), 0u);   // the melee defender never found a target
            }
        }
    }
}

// 4783 (W33, C1; combat-choreography.md 5.4 [C]): one landing strikes max(1, ceil(U(Min, Max) % x the target's figures))
// figures when the weapon names VisKillStrength, the aimed one and the nearest others, as many as planned deaths are open.
namespace {
CombatMemberArt gunner(const std::string& name, int n, float lo, float hi) {
    CombatMemberArt m = archer(name, n);
    for (auto& w : m.weapons) {
        w.vis_kill_min = lo;
        w.vis_kill_max = hi;
    }
    return m;
}
// deaths per landing: the Death hits grouped by (striker, figure, launch)
std::map<std::tuple<int, int, double>, int> deathsPerLanding(const CombatResult& r) {
    std::map<std::tuple<int, int, double>, int> g;
    for (auto& h : r.hits)
        if (h.result == HitResult::Death) g[std::make_tuple(static_cast<int>(h.id), static_cast<int>(h.figure), h.launch)]++;
    return g;
}
}  // namespace

C5R_TEST(a_hit_strikes_as_many_figures_as_its_vis_kill_strength) {
    CombatInput in = melee(0, 100);   // 14 figures killed by a lone gunner
    in.flags = kCombatVisualize | kCombatRanged;
    for (int c1 = 0; c1 < 2; ++c1) {
        Clips clips;
        CombatParams p;
        p.seed = 5;
        p.vis_kill = c1 != 0;
        CombatResult r = choreograph(in, unit(0, 1, {gunner("G", 1, 25.0f, 50.0f)}), unit(63, 2, {soldier("W", 14)}), clips, p);
        CHECK(r.status.ok());
        CHECK_EQ(r.defender.planned, 14u);
        if (c1) {
            CHECK(!r.at_limit);
            CHECK_EQ(r.defender.died, 14u);
            CHECK(r.end < 10.0);
            auto g = deathsPerLanding(r);
            CHECK(g.size() >= 2 && g.size() <= 4);   // 14 deaths at 4-7 per landing
            size_t i = 0;
            for (auto& kv : g) {
                if (++i < g.size()) CHECK(kv.second >= 4 && kv.second <= 7);   // ceil(0.25 x 14) .. ceil(0.50 x 14)
                else CHECK(kv.second >= 1 && kv.second <= 7);                  // the last: what was left
            }
            // the extra figures' records carry no effect, sound or trigger; one record per figure, no figure twice
            std::set<int> dead;
            for (auto& h : r.hits)
                if (h.result == HitResult::Death) CHECK(dead.insert(h.target_figure).second);
            CHECK_EQ(dead.size(), 14u);
            // the same seed gives the same run
            Clips c2;
            CHECK_EQ(dump(choreograph(in, unit(0, 1, {gunner("G", 1, 25.0f, 50.0f)}), unit(63, 2, {soldier("W", 14)}), c2, p)),
                     dump(r));
        } else {
            CHECK(r.at_limit);   // one figure per landing: 14 strikes of 1.5 s do not fit in 12 s
            for (auto& kv : deathsPerLanding(r)) CHECK_EQ(kv.second, 1);
        }
    }
    // Max - Min below 1: the fraction is Min, ceil(0.30 x 14) = 5 per landing; deaths capped at the planned ones
    {
        Clips clips;
        CombatInput part = melee(0, 50);   // 14 x 50 % = 7 die
        part.flags = kCombatVisualize | kCombatRanged;
        CombatResult r = choreograph(part, unit(0, 1, {gunner("G", 1, 30.0f, 30.5f)}), unit(63, 2, {soldier("W", 14)}), clips,
                                     CombatParams());
        CHECK(r.status.ok() && !r.at_limit);
        CHECK_EQ(r.defender.died, 7u);
        auto g = deathsPerLanding(r);
        CHECK_EQ(g.size(), 2u);
        if (g.size() == 2u) {
            CHECK_EQ(g.begin()->second, 5);
            CHECK_EQ(std::next(g.begin())->second, 2);
        }
        CHECK(r.defender.protected_figure >= 0);
        for (auto& h : r.hits)
            if (h.result == HitResult::Death) CHECK(h.target_figure != r.defender.protected_figure);
    }
    // Max 0 (NULL): one figure per landing, as before
    {
        Clips clips;
        CombatInput part = melee(0, 40);
        part.flags = kCombatVisualize | kCombatRanged;
        CombatResult r = choreograph(part, unit(0, 1, {gunner("G", 2, 20.0f, 0.0f)}), unit(63, 2, {soldier("W", 5)}), clips,
                                     CombatParams());
        CHECK(r.status.ok() && !r.at_limit);
        for (auto& kv : deathsPerLanding(r)) CHECK_EQ(kv.second, 1);
    }
}

C5R_TEST(a_city_as_the_target_takes_its_owed_hit) {
    Clips clips;
    CombatParams p;
    CombatInput in = melee(12, 70);
    in.kind = kCombatKindCity;
    in.defender.unit = -1;
    in.defender.city = 7;
    in.defender.max_hp = 258;
    CombatResult r = choreograph(in, unit(0, 1, {soldier("W", 4)}), CombatUnitFigures(), clips, p);
    CHECK(r.status.ok());
    CHECK(!r.at_limit);
    CHECK(r.defender.city);
    CHECK_EQ(r.defender.planned, 0u);
    CHECK_EQ(r.defender.paid, 1u);
    CHECK_EQ(r.attacker.planned, 0u);   // 4 figures, 12 of 100: round(0.48) = 0
    CHECK_EQ(count(r, 0, FigState::Strike), 1u);
    for (auto& s : r.steps)
        if (s.state == FigState::Strike) {
            CHECK_EQ(s.code, 1160);   // attack city with the thrown torch (a Transfer)
            CHECK_EQ(s.target_figure, -1);
        }
    CHECK_EQ(r.hits.size(), 1u);
    CHECK(r.hits[0].projectile && r.hits[0].target_figure == -1 && r.hits[0].result == HitResult::OwedHit);
    checkHitMoments(r, 0.4);
}

C5R_TEST(one_figure_against_twelve_and_twelve_against_one) {
    Clips clips;
    clips.t[1100] = Clips::timing(0.8f, {0.4889f});
    CombatParams p;
    // 1 attacker figure, 10 damage: no death; 12 defenders, 50 damage: 6 die, 1 owed hit: six strikes in turn, the owed
    // hit paid by the first death (4783 C2, combat-choreography.md 13.4 [C]; seven with the 4775 rule)
    CombatResult r = choreograph(melee(10, 50), unit(0, 1, {soldier("S", 1)}), unit(63, 2, {soldier("W", 12)}), clips, p);
    CHECK(r.status.ok());
    CHECK(!r.at_limit);
    CHECK_EQ(r.defender.died, 6u);
    CHECK_EQ(r.defender.paid, 1u);
    CHECK_EQ(count(r, 0, FigState::Strike), 6u);
    {
        Clips c0;
        c0.t[1100] = Clips::timing(0.8f, {0.4889f});
        CombatParams p0 = p;
        p0.owed_paid_by_any_hit = false;
        CombatResult r0 = choreograph(melee(10, 50), unit(0, 1, {soldier("S", 1)}), unit(63, 2, {soldier("W", 12)}), c0, p0);
        CHECK_EQ(count(r0, 0, FigState::Strike), 7u);
    }
    CHECK(killed(r, 63) == std::set<uint16_t>({6, 7, 8, 9, 10, 11}));
    CHECK_EQ(r.attacker.protected_figure, 0);
    // 12 against a lone defender figure that survives: the protected figure is the only one, so it is targeted (0557
    // n1/n2: one-figure ships ended in 3-4 s, not at the limit)
    Clips c2;
    CombatResult q = choreograph(melee(30, 30), unit(0, 1, {soldier("W", 12)}), unit(63, 2, {soldier("S", 1)}), c2, p);
    CHECK(q.status.ok());
    CHECK(!q.at_limit);
    CHECK_EQ(q.defender.protected_figure, 0);
    CHECK_EQ(q.defender.died, 0u);
    CHECK_EQ(q.defender.paid, 1u);
    CHECK_EQ(q.attacker.planned, 4u);   // 12 x 30 % = 3.6 -> 4
    CHECK_EQ(q.attacker.died, 4u);      // the lone defender strikes them down
    CHECK(q.end < 12.0);
}

// 4743 W81: with charge_any off, as this test was written (its subject is the 3-in-4 draw among figures whose last action
// is 1600 / 1000). With charge_any on (the default since W81) an attacker whose last action is its charge attack (1140)
// is not victory-eligible ([C 5.3]'s last-action test) and ends Done, so the rate over all attackers is lower.
// 5059: the members carry the enable word Victory (with victory_needs_word on, the default, a member without it never takes
// victory: a_victory_needs_the_enable_word).
C5R_TEST(a_kill_takes_every_figure_and_victory_is_drawn_about_three_in_four) {
    long eligible = 0, won = 0;
    for (uint64_t s = 0; s < 300; ++s) {
        Clips clips;
        CombatParams p;
        p.charge_any = false;   // 4743 W81: see above
        p.seed = s;
        CombatResult r = choreograph(melee(3, 100), unit(0, 1, {withVictoryWord(soldier("W", 4))}),
                                     unit(63, 2, {withVictoryWord(soldier("W", 3))}), clips, p);
        CHECK(r.status.ok());
        CHECK(r.defender.killed);
        CHECK_EQ(r.defender.planned, 3u);
        CHECK_EQ(r.defender.died, 3u);
        CHECK_EQ(r.defender.protected_figure, -1);
        CHECK(killed(r, 63) == std::set<uint16_t>({0, 1, 2}));
        for (auto& x : r.steps)
            if (x.player == 0 && (x.state == FigState::Victory || x.state == FigState::Done)) {
                ++eligible;
                if (x.state == FigState::Victory) {
                    ++won;
                    CHECK_EQ(x.code, 1800);
                }
            }
    }
    CHECK_EQ(eligible, 1200L);   // 4 attackers x 300 combats, each ends once
    const double rate = static_cast<double>(won) / eligible, pp = 0.74;
    CHECK(std::fabs(rate - pp) <= 3.2905 * std::sqrt(pp * (1 - pp) / eligible));
    // no victory where the opponent lives (OpponentKilled), some with VictoryRule::Always
    Clips c;
    CombatParams p;
    p.victory = VictoryRule::Always;
    CombatResult a = choreograph(melee(3, 50), unit(0, 1, {withVictoryWord(soldier("W", 4))}),
                                 unit(63, 2, {withVictoryWord(soldier("W", 3))}), c, p);
    CHECK(a.status.ok());
    CHECK(count(a, 0, FigState::Victory) + count(a, 63, FigState::Victory) > 0);
    // a member that does not take 1800 never plays it (with the word too)
    Clips c2;
    CombatMemberArt w = withVictoryWord(soldier("W", 4));
    w.victory = false;
    CombatResult b = choreograph(melee(3, 100), unit(0, 1, {w}), unit(63, 2, {soldier("W", 3)}), c2, CombatParams());
    CHECK_EQ(count(b, 0, FigState::Victory), 0u);
}

C5R_TEST(targeted_deaths_spare_the_protected_figure) {
    Clips clips;
    CombatParams p;
    p.deaths = DeathPick::Targeted;
    CombatResult r = choreograph(melee(0, 60), unit(0, 1, {soldier("W", 6)}), unit(63, 2, {soldier("W", 6)}), clips, p);
    CHECK(r.status.ok());
    CHECK_EQ(r.defender.died, 4u);   // 6 x 60 % = 3.6 -> 4
    CHECK(!killed(r, 63).count(static_cast<uint16_t>(r.defender.protected_figure)));
    CHECK_EQ(killed(r, 63).size(), 4u);
}

C5R_TEST(rush_members_charge_and_strike_with_charge_attack) {
    Clips clips;
    CombatMemberArt h = soldier("H", 3);
    h.rush = true;
    CombatResult r = choreograph(melee(10, 40), unit(0, 1, {h}), unit(63, 2, {soldier("W", 5)}), clips, CombatParams());
    CHECK(r.status.ok());
    CHECK(count(r, 0, FigState::Charge) > 0);
    bool charge_attack = false;
    for (auto& s : r.steps) {
        if (s.state == FigState::Charge) {
            CHECK_EQ(s.code, 1120);
            CHECK_EQ(s.approach, 2);
        }
        if (s.player == 0 && s.state == FigState::Strike && s.code == 1140) charge_attack = true;
    }
    CHECK(charge_attack);   // 1140 after 1120 (0321 5.2)
    checkHitMoments(r, 0);
    // a rush member without AttackCharge (VP's horseman, knight): run charge, then combat ready, then 1100
    Clips c2;
    CombatMemberArt k = soldier("K", 3);
    k.rush = true;
    k.enable.erase("AttackCharge");
    CombatResult q = choreograph(melee(10, 40), unit(0, 1, {k}), unit(63, 2, {soldier("W", 5)}), c2, CombatParams());
    CHECK(q.status.ok());
    for (auto& s : q.steps)
        if (s.player == 0 && s.state == FigState::Strike) {
            CHECK_EQ(s.code, 1100);
            bool readied = false;
            for (auto& x : q.steps)
                if (x.player == 0 && x.figure == s.figure && x.state == FigState::Ready && x.time < s.time) readied = true;
            CHECK(readied);
        }
}

// 4737: stock's target step sends every attacking figure out of reach into the charge state 0xC (1120), rush or not
// (exe-audio.md 13.3 [C]); with AttackCharge it strikes with 1140 and never enters combat ready (1600) first, so its
// 1600 clip's FOOT_ALWAYS / FORTIFY_VOX are not played (stock's swordsman, W37's Tiny pair [L])
// (4743: charge_any was off by default from W46 and is on again since W81; this test names it on, and
// charge_any_is_on_by_default pins the default)
C5R_TEST(a_soldier_charges_by_default_and_skips_combat_ready) {
    Clips clips;
    CombatParams p;
    p.charge_any = true;
    CombatMemberArt s = soldier("S", 12);   // the swordsman's shape: RunCharge and AttackCharge, no rush formation
    CHECK(!s.rush);
    CombatResult r = choreograph(melee(10, 40), unit(0, 1, {s}), unit(63, 2, {soldier("W", 12)}), clips, p);
    CHECK(r.status.ok() && !r.at_limit);
    CHECK(count(r, 0, FigState::Charge) > 0);
    CHECK_EQ(count(r, 0, FigState::Approach), 0u);
    std::set<uint16_t> struck;
    for (auto& x : r.steps) {
        if (x.player != 0) continue;
        if (x.state == FigState::Charge) {
            CHECK_EQ(x.code, 1120);
            CHECK_EQ(x.approach, 2);
        }
        if (x.state == FigState::Strike && struck.insert(static_cast<uint16_t>(x.figure)).second) {
            CHECK_EQ(x.code, 1140);   // its first strike: the charge attack
            for (auto& y : r.steps)   // no combat-ready entry before it
                if (y.player == 0 && y.figure == x.figure && y.time < x.time) CHECK(y.code != 1600);
        }
    }
    CHECK(!struck.empty());
    checkHitMoments(r, 0);
    // off (the 4775 rule): the same soldier runs (1400) and enters combat ready (1600) before its 1100
    Clips c2;
    CombatParams old;
    old.charge_any = false;
    CombatResult q = choreograph(melee(10, 40), unit(0, 1, {s}), unit(63, 2, {soldier("W", 12)}), c2, old);
    CHECK(q.status.ok());
    CHECK_EQ(count(q, 0, FigState::Charge), 0u);
    bool ready1600 = false;
    for (auto& x : q.steps)
        if (x.player == 0 && x.code == 1600) ready1600 = true;
    CHECK(ready1600);
    // a member whose charge art is missing keeps the run (no new hold to the limit) [I]
    Clips c3;
    c3.missing.insert(1140);
    CombatResult m = choreograph(melee(10, 40), unit(0, 1, {s}), unit(63, 2, {soldier("W", 12)}), c3, p);
    CHECK(m.status.ok() && !m.at_limit);
    CHECK_EQ(count(m, 0, FigState::Charge), 0u);
}

// 4743: charge_any was OFF by default from W46 (MC #9883) to W81: with it on before charge_wait, a charge's 1140 strike
// could be asked of a figure whose machine is not in its run loop (the only state that takes 1140), and the fight held
// to the 12 s limit (unit-combat-server.md 18.13); the fix: a_charge_attack_waits_for_the_machine_to_take_it below.
// 4743 W81 (MC #11142, after W79's live S26-S30, unit-combat-server.md 18.28, 18.28.1): ON by default again. By default a
// non-rush soldier with RunCharge and AttackCharge charges (1120) and strikes first with 1140, with no combat-ready
// entry (1600) before it; with charge_any off (the 4775 rule) it runs (1400), enters combat ready and strikes 1100.
C5R_TEST(charge_any_is_on_by_default) {
    CHECK(CombatParams().charge_any);
    Clips clips;
    CombatMemberArt s = soldier("S", 12);   // RunCharge and AttackCharge, no rush formation
    CHECK(!s.rush);
    CombatResult r = choreograph(melee(10, 40), unit(0, 1, {s}), unit(63, 2, {soldier("W", 12)}), clips, CombatParams());
    CHECK(r.status.ok() && !r.at_limit);
    CHECK(count(r, 0, FigState::Charge) > 0);
    CHECK_EQ(count(r, 0, FigState::Approach), 0u);
    std::set<uint16_t> struck;
    for (auto& x : r.steps)
        if (x.player == 0 && x.state == FigState::Strike && struck.insert(static_cast<uint16_t>(x.figure)).second)
            CHECK_EQ(x.code, 1140);   // each figure's first strike: the charge attack
    CHECK(!struck.empty());
    // off: the 4775 rule
    Clips c2;
    CombatParams off;
    off.charge_any = false;
    CombatResult q = choreograph(melee(10, 40), unit(0, 1, {s}), unit(63, 2, {soldier("W", 12)}), c2, off);
    CHECK(q.status.ok() && !q.at_limit);
    CHECK_EQ(count(q, 0, FigState::Charge), 0u);
    CHECK(count(q, 0, FigState::Approach) > 0);
    bool strike = false;
    for (auto& x : q.steps)
        if (x.player == 0 && x.state == FigState::Strike) {
            CHECK_EQ(x.code, 1100);
            strike = true;
        }
    CHECK(strike);
}

// 4746 (W57; exe-audio.md 13.3 [C], unit-combat-server.md 10.10 P2 (b), 10.12): stock's state setter requests combat
// ready (1600) for a waiting figure (state 2) only when its current request, or with none its last action, is a movement
// (1400 run, 1450 shuffle, 1120 run charge) and its member enables Walk (1450); otherwise it makes no new request (an
// idle defender waiting for its turn stays in its idle clip). State 5 (ready to strike) always requests 1600. Counts the
// Wait steps that request 1600 against that rule (the figure's last request before the step, 1000 at rest).
static size_t waitingCombatReadyAgainstStock(const CombatResult& r, const std::set<std::string>& walkers) {
    std::map<std::tuple<int32_t, int32_t, uint16_t>, int32_t> last;
    size_t bad = 0;
    for (auto& s : r.steps) {
        const auto k = std::make_tuple(s.player, s.id, s.figure);
        const auto it = last.find(k);
        const int32_t prev = it == last.end() ? 1000 : it->second;
        const bool moved = prev == 1400 || prev == 1450 || prev == 1120;
        const bool walk = walkers.count(std::to_string(s.player) + ":" + std::to_string(s.id)) != 0;
        if (s.state == FigState::Wait && s.code == 1600 && !(moved && walk)) ++bad;
        if (s.code != 0) last[k] = s.code;
    }
    return bad;
}

// 4746: a melee fight's waiting figures (the defenders before an attacker is engaged; attackers without a free target)
// do not enter combat ready, as stock's idle figures do not, so their 1600 clip's tier -1 FOOT_ALWAYS / FORTIFY_VOX are
// not sent (W44's Tiny pair: 10 fortify vox and 10-20 foot dirt per melee fight on route S, none on stock [L]); a figure
// that strikes still enters combat ready first (state 5), except a figure whose first strike is its charge attack (1140:
// with charge_any, the default since 4743 W81, a charging attacker skips the entry, 4737)
C5R_TEST(a_waiting_figure_enters_combat_ready_only_after_a_move) {
    const std::set<std::string> both = {"0:1", "63:2"};
    for (int dfinal : {40, 100}) {   // a melee fight and a kill
        Clips clips;
        CombatResult r = choreograph(melee(10, dfinal), unit(0, 1, {soldier("S", 12)}), unit(63, 2, {soldier("W", 12)}),
                                     clips, CombatParams());
        CHECK(r.status.ok() && !r.at_limit);
        CHECK_EQ(waitingCombatReadyAgainstStock(r, both), 0u);
        // the defenders strike, and every striking figure requested 1600 in a Ready step before its first strike
        std::set<std::pair<int32_t, uint16_t>> struck;
        size_t defStrikes = 0, chargeStrikes = 0;
        for (auto& x : r.steps) {
            if (x.state != FigState::Strike || !struck.insert({x.player, x.figure}).second) continue;
            defStrikes += x.player == 63;
            if (x.code == 1140) {   // 4743 W81: a charge attack, no entry before it (4737)
                CHECK_EQ(x.player, 0);
                ++chargeStrikes;
                continue;
            }
            bool readied = false;
            for (auto& y : r.steps)
                if (y.player == x.player && y.figure == x.figure && y.time <= x.time && y.state == FigState::Ready &&
                    y.code == 1600)
                    readied = true;
            CHECK(readied);
        }
        CHECK(defStrikes > 0);
        CHECK(chargeStrikes > 0);   // 4743 W81: the swordsman's figures charge by default
    }
    // a member without Walk: no waiting figure of it requests 1600 at all
    Clips clips;
    CombatMemberArt s = soldier("S", 12), w = soldier("W", 12);
    s.enable.erase("Walk");
    w.enable.erase("Walk");
    CombatResult q = choreograph(melee(10, 40), unit(0, 1, {s}), unit(63, 2, {w}), clips, CombatParams());
    CHECK(q.status.ok() && !q.at_limit);
    CHECK_EQ(waitingCombatReadyAgainstStock(q, {}), 0u);
    // the knob: on by default; off is the rule before 4746 (the waiting defenders request 1600 at the start)
    CHECK(CombatParams().ready_after_move);
    Clips c2;
    CombatParams old;
    old.ready_after_move = false;
    CombatResult o = choreograph(melee(10, 40), unit(0, 1, {soldier("S", 12)}), unit(63, 2, {soldier("W", 12)}), c2, old);
    CHECK(o.status.ok() && !o.at_limit);
    CHECK(waitingCombatReadyAgainstStock(o, both) > 0);
}

// 4750 (W61, unit-combat-server.md 10.14): a ranged attack's non-answering target takes stock's phase-2 stance (0xF:
// 1450) before bombard defend, so its machine takes 1280 on the silent 1285 branch; members without Walk, ships, a
// missing 1450 clip and the knob off request 1280 at once. The fight's hits and end do not move.
namespace {
// per figure of `player`: the code of its first Defend step and the time of its first Defend step with 1280
struct DefendSeq {
    int32_t first = 0;
    double at1280 = -1;
    bool walkEvent = false;
};
std::map<uint16_t, DefendSeq> defendSeq(const CombatResult& r, int32_t player) {
    std::map<uint16_t, DefendSeq> m;
    for (auto& s : r.steps) {
        if (s.player != player || s.state != FigState::Defend) continue;
        DefendSeq& d = m[s.figure];
        if (d.first == 0) d.first = s.code;
        if (s.code == 1280 && d.at1280 < 0) d.at1280 = s.time;
    }
    for (auto& e : r.events)
        if (e.ev.kind == EventKind::Action && e.ev.player == player && e.ev.action == ActionKind::Walk) {
            std::vector<uint16_t> who = e.ev.figures.figures;
            if (e.ev.figures.all)
                for (auto& kv : m) who.push_back(kv.first);
            for (uint16_t f : who) m[f].walkEvent = true;
        }
    return m;
}
CombatInput rangedNoAnswer() {
    CombatInput in = melee(0, 40);   // 5 figures, 40: 2 die
    in.flags = kCombatVisualize | kCombatRanged;
    return in;
}
}  // namespace

C5R_TEST(a_non_answering_target_takes_the_phase_2_stance_before_bombard_defend) {
    CHECK(CombatParams().defend_from_stance);
    CHECK_NEAR(CombatParams().defend_stance_s, 0.45, 1e-12);
    Clips clips;
    clips.t[1450] = Clips::timing(0.8f, {});
    // 5053 W153: end_after_dying off, as written (4750, before 5053): its end shuffle is a Walk (1450) request of its own,
    // which this case's walk count would take for the phase 2 stance (e1 in test_combat_special.cpp covers it)
    CombatParams p;
    p.end_after_dying = false;
    CombatResult r = choreograph(rangedNoAnswer(), unit(0, 1, {archer("A", 2)}), unit(63, 2, {soldier("W", 5)}), clips, p);
    CHECK(r.status.ok() && !r.at_limit);
    const auto seq = defendSeq(r, 63);
    CHECK_EQ(seq.size(), static_cast<size_t>(5));
    for (auto& kv : seq) {
        CHECK_EQ(kv.second.first, 1450);   // stock's 0xF first, sent to the controller as a walk (1450) request
        CHECK(kv.second.walkEvent);
        CHECK(kv.second.at1280 >= 0.45 - 1e-9 && kv.second.at1280 < 0.45 + kH + 1e-6);
    }
    CHECK_EQ(count(r, 63, FigState::Strike), 0u);
    CHECK_EQ(r.defender.died, 2u);

    // the knob off: 1280 at once (the rule before 4750); the strikes, hits and the end are the same
    Clips c2;
    c2.t[1450] = Clips::timing(0.8f, {});
    CombatParams off;
    off.defend_from_stance = false;
    off.end_after_dying = false;   // 5053 W153: as p
    CombatResult o = choreograph(rangedNoAnswer(), unit(0, 1, {archer("A", 2)}), unit(63, 2, {soldier("W", 5)}), c2, off);
    CHECK(o.status.ok() && !o.at_limit);
    for (auto& kv : defendSeq(o, 63)) {
        CHECK_EQ(kv.second.first, 1280);
        CHECK_NEAR(kv.second.at1280, 0.0, 1e-9);
        CHECK(!kv.second.walkEvent);
    }
    CHECK_NEAR(o.end, r.end, 1e-9);
    CHECK_EQ(o.hits.size(), r.hits.size());
    for (size_t i = 0; i < o.hits.size() && i < r.hits.size(); ++i) {
        CHECK_NEAR(o.hits[i].time, r.hits[i].time, 1e-9);
        CHECK_EQ(o.hits[i].target_figure, r.hits[i].target_figure);
    }

    // no stance: a member without Walk, a ship, a missing 1450 clip
    CombatMemberArt noWalk = soldier("W", 5);
    noWalk.enable.erase("Walk");
    CombatMemberArt ship = soldier("SHIP", 1);
    ship.domain = "Sea";
    struct Case {
        const char* name;
        CombatMemberArt target;
        bool clip;
    } cases[] = {{"no Walk", noWalk, true}, {"ship", ship, true}, {"no 1450 clip", soldier("W", 5), false}};
    for (auto& c : cases) {
        Clips cc;
        if (c.clip) cc.t[1450] = Clips::timing(0.8f, {});
        CombatResult x = choreograph(rangedNoAnswer(), unit(0, 1, {archer("A", 2)}), unit(63, 2, {c.target}), cc,
                                     CombatParams());
        CHECK(x.status.ok());
        for (auto& kv : defendSeq(x, 63)) {
            if (kv.second.first != 1280 || std::fabs(kv.second.at1280) > 1e-9)
                c5r::test::fail(__FILE__, __LINE__, std::string(c.name) + ": figure " + std::to_string(kv.first) +
                                                        " first Defend code " + std::to_string(kv.second.first));
        }
    }

    // a defender that answers takes no stance (it strikes)
    Clips c3;
    c3.t[1450] = Clips::timing(0.8f, {});
    CombatInput ans = rangedNoAnswer();
    ans.flags |= kCombatDefenderRetaliates;
    CombatResult a = choreograph(ans, unit(0, 1, {archer("A", 2)}), unit(63, 2, {archer("B", 5)}), c3, CombatParams());
    CHECK(a.status.ok());
    for (auto& s : a.steps) CHECK(!(s.player == 63 && s.code == 1450));
}

// 4743 (W46, unit-combat-server.md 18.13): a feedback double with the omni machine's rule for the charge
// (unit-controller.md 6.2 [C]): 1140 is taken only from the run loop, which a figure reaches 0.1 s after a 1120 reached
// it in combat ready; 1100 is taken in combat ready; per frame only the last request of a figure counts (path 4 is a
// level, the frame's events are applied before the machine steps), and the machine advances once per frame by
// min(dt, 0.2 s) (the controller's continuous clock, clock.h max_dt).
class RunLoopMachine : public CombatFeedback {
public:
    enum { kReady, kStarting, kRun, kAttack };
    struct F {
        int state = kReady;
        double t = 0;
        int32_t code = 0;
    };
    std::map<std::pair<int32_t, uint16_t>, F> figs;   // (player, figure)
    std::map<int32_t, uint16_t> counts;               // figures per player
    int played1140 = 0;
    bool accepts(int32_t player, int32_t, uint16_t figure, int32_t code) override {
        const F& f = figs[std::make_pair(player, figure)];
        return code == 1140 ? f.state == kRun : f.state == kReady;
    }
    bool playing(int32_t player, int32_t, uint16_t figure, int32_t code) override {
        const F& f = figs[std::make_pair(player, figure)];
        return f.state == kAttack && f.code == code;
    }
    static int32_t codeOf(ActionKind a) {
        switch (a) {
        case ActionKind::Charge: return 1120;
        case ActionKind::AttackCharge: return 1140;
        case ActionKind::Attack: return 1100;
        case ActionKind::CombatReady: return 1600;
        case ActionKind::Run: return 1400;
        default: return 1000;
        }
    }
    void frame(const std::vector<TimedEvent>& evs, double dt) {
        std::map<std::pair<int32_t, uint16_t>, int32_t> last;
        for (auto& e : evs) {
            if (e.ev.kind != EventKind::Action) continue;
            std::vector<uint16_t> who = e.ev.figures.figures;
            if (e.ev.figures.all)
                for (uint16_t i = 0; i < counts[e.ev.player]; ++i) who.push_back(i);
            for (uint16_t x : who) last[std::make_pair(e.ev.player, x)] = codeOf(e.ev.action);
        }
        for (auto& kv : last) {
            F& f = figs[kv.first];
            const int32_t c = kv.second;
            if (c == 1120 && f.state == kReady) f = F{kStarting, 0, 0};
            else if (c == 1140 && f.state == kRun) f = F{kAttack, 0, 1140};
            else if (c == 1100 && f.state == kReady) f = F{kAttack, 0, 1100};
            else if (c != 1120 && c != 1140 && c != 1100 && (f.state == kStarting || f.state == kRun)) f = F{};
            if (f.state == kAttack && f.code == 1140 && f.t == 0) ++played1140;
        }
        for (auto& kv : figs) {
            F& f = kv.second;
            f.t += std::min(dt, 0.2);
            if (f.state == kStarting && f.t >= 0.1) f = F{kRun, 0, 0};
            if (f.state == kAttack && f.t >= 1.0) f = F{};
        }
    }
};

CombatResult runWithFrames(const CombatParams& p, RunLoopMachine& fb, double firstDt) {
    Clips clips;
    CombatMemberArt s = soldier("S", 6);   // RunCharge and AttackCharge, no rush formation: charges with charge_any
    CombatUnitFigures a = unit(0, 1, {s}), d = unit(63, 2, {soldier("W", 10)});
    fb.counts[0] = 6;
    fb.counts[63] = 10;
    CombatRun run;
    CHECK(run.start(melee(40, 100), a, d, clips, p, &fb).ok());
    std::vector<TimedEvent> evs;
    double dt = firstDt;
    for (int k = 0; k < 2000; ++k) {
        evs.clear();
        const bool done = run.advance(dt, evs);
        fb.frame(evs, dt);
        dt = kH;
        if (done) break;
    }
    return run.result();
}

// 4743: the S15 form. The charge (unplaced: 1.0 s) begins and ends inside one long first frame, so the machine gets the
// 1140 without the 1120 before it and stays in combat ready; with the 4737 rule (charge_wait < 0) the strike never
// plays and the fight holds to the limit. With the wait, the figure strikes 1140 once its machine is in the run loop,
// else it stops in combat ready and strikes 1100; with short frames the charge attack is still played.
C5R_TEST(a_charge_attack_waits_for_the_machine_to_take_it) {
    CombatParams old;
    old.charge_any = true;
    old.charge_wait = -1;
    RunLoopMachine m0;
    CombatResult r0 = runWithFrames(old, m0, 2.0);
    CHECK(r0.status.ok() && r0.at_limit);
    CHECK_EQ(m0.played1140, 0);
    CombatParams p;
    p.charge_any = true;
    CHECK(p.charge_wait > 0);
    RunLoopMachine m1;
    CombatResult r1 = runWithFrames(p, m1, 2.0);
    CHECK(r1.status.ok() && !r1.at_limit);
    bool struck1100 = false;
    for (auto& x : r1.steps)
        if (x.player == 0 && x.state == FigState::Strike && x.code == 1100) struck1100 = true;
    CHECK(struck1100);
    // short frames: the 1120 reaches the machine in an earlier frame; the charge attack plays, as before
    RunLoopMachine m2;
    CombatResult r2 = runWithFrames(p, m2, kH);
    CHECK(r2.status.ok() && !r2.at_limit);
    CHECK(m2.played1140 > 0);
    // charge_any off: no charge, no hold
    CombatParams off;
    off.charge_any = false;
    RunLoopMachine m3;
    CombatResult r3 = runWithFrames(off, m3, 2.0);
    CHECK(r3.status.ok() && !r3.at_limit);
    CHECK_EQ(count(r3, 0, FigState::Charge), 0u);
}

C5R_TEST(quick_combat_has_no_choreography) {
    Clips clips;
    CombatInput in = melee(19, 38);
    in.flags |= kCombatQuickCombat;
    CombatResult r = choreograph(in, unit(0, 1, {soldier("W", 5)}), unit(63, 2, {soldier("W", 5)}), clips, CombatParams());
    CHECK(r.status.code == CombatCode::QuickCombat);
    CHECK(!r.status.text.empty());
    CHECK(r.steps.empty() && r.events.empty() && r.hits.empty());
    CHECK_EQ(clips.calls, 0);
    CHECK(combatFrames(r, kH, 1).empty());
    // the quick bit without the "read" bit is not read
    in.flags = static_cast<uint16_t>(in.flags & ~kCombatGameFlagsRead);
    CHECK(choreograph(in, unit(0, 1, {soldier("W", 5)}), unit(63, 2, {soldier("W", 5)}), clips, CombatParams())
              .status.ok());
}

C5R_TEST(a_missing_attack_clip_holds_the_combat_to_the_limit) {
    Clips clips;
    clips.missing.insert(1100);
    CombatParams p0;
    p0.charge_any = false;   // 4737: the subject is the missing 1100 (a charging soldier strikes with 1140)
    CombatResult r = choreograph(melee(19, 38), unit(0, 1, {soldier("W", 5)}), unit(63, 2, {soldier("W", 5)}), clips, p0);
    CHECK(r.status.ok());
    CHECK(r.at_limit);
    CHECK_NEAR(r.end, 12.0, 1e-9);
    CHECK_EQ(r.defender.died, 0u);   // no strike ever lands; the damage event after the combat takes them out
    bool noted = false;
    for (auto& n : r.notes)
        if (n.text.find("MissingClip") == 0 && n.text.find("1100") != std::string::npos) noted = true;
    CHECK(noted);
    // at the limit every figure ends (0xB) with an idle request, no victory
    CHECK_EQ(count(r, 0, FigState::Done), 5u);
    CHECK_EQ(count(r, 63, FigState::Done), 5u);
    // the 20 s limit is a parameter (air combats are 4777's)
    Clips c2;
    c2.missing.insert(1100);
    CombatParams p;
    p.limit = 20.0;
    p.charge_any = false;   // 4737: as above
    CHECK_NEAR(choreograph(melee(19, 38), unit(0, 1, {soldier("W", 5)}), unit(63, 2, {soldier("W", 5)}), c2, p).end, 20.0,
               1e-9);
    // a missing death clip: removed at the 3 s cap
    Clips c3;
    c3.missing.insert(1200);
    CombatResult d = choreograph(melee(19, 38), unit(0, 1, {soldier("W", 5)}), unit(63, 2, {soldier("W", 5)}), c3,
                                 CombatParams());
    CHECK(d.status.ok() && !d.at_limit);
    for (auto& s : d.steps)
        if (s.state == FigState::Dying)
            for (auto& x : d.steps)
                if (x.player == s.player && x.figure == s.figure && x.state == FigState::Removed)
                    CHECK_NEAR(x.time - s.time, 3.0, kH + 1e-6);
}

C5R_TEST(every_refusal_names_its_cause) {
    Clips clips;
    auto A = unit(0, 1, {soldier("W", 5)});
    auto D = unit(63, 2, {soldier("W", 5)});
    auto refused = [&](const CombatInput& in, const CombatUnitFigures& a, const CombatUnitFigures& d, CombatCode want,
                       const CombatParams& p) {
        CombatResult r = choreograph(in, a, d, clips, p);
        if (r.status.code != want)
            c5r::test::fail(__FILE__, __LINE__, std::string("want ") + combatCodeName(want) + ", got " +
                                                    combatCodeName(r.status.code) + ": " + r.status.text);
        CHECK(!r.status.text.empty());
        CHECK(r.steps.empty() && r.events.empty() && r.hits.empty() && r.notes.empty());
    };
    const CombatParams p;
    CombatInput in = melee(0, 40);
    in.kind = 26;
    refused(in, A, D, CombatCode::UnknownKind, p);
    in = melee(0, 40);
    in.flags = kCombatDefenderRetaliates;
    refused(in, A, D, CombatCode::NotVisualised, p);
    // 4777: CityAttacker, Nuclear, AirCombat and AreaMembers are played since 4777 (test_combat_special.cpp,
    // every_former_refusal_is_played); their names stay
    // BadInput
    refused(melee(0, 101), A, D, CombatCode::BadInput, p);
    refused(melee(-1, 40), A, D, CombatCode::BadInput, p);
    in = melee(0, 40);
    in.defender.max_hp = 0;
    refused(in, A, D, CombatCode::BadInput, p);
    refused(melee(0, 40), unit(0, 9, {soldier("W", 5)}), D, CombatCode::BadInput, p);   // ids differ
    in = melee(0, 40);
    in.defender.city = 4;   // unit and city both
    refused(in, A, D, CombatCode::BadInput, p);
    CombatUnitFigures bad = D;
    bad.standing = {2, 1};
    refused(melee(0, 40), A, bad, CombatCode::BadInput, p);
    bad.standing = {0, 5};
    refused(melee(0, 40), A, bad, CombatCode::BadInput, p);
    refused(melee(0, 40), A, unit(63, 2, {soldier("W", 65)}), CombatCode::BadInput, p);
    refused(melee(0, 40), A, unit(63, 2, {}), CombatCode::BadInput, p);
    CombatParams q;
    q.step = 0;
    refused(melee(0, 40), A, D, CombatCode::BadInput, q);
    q = CombatParams();
    q.limit = std::nan("");
    refused(melee(0, 40), A, D, CombatCode::BadInput, q);
    q = CombatParams();
    q.victory_threshold = 100;
    refused(melee(0, 40), A, D, CombatCode::BadInput, q);
    // NoFigures
    bad = D;
    bad.standing.clear();
    refused(melee(0, 40), A, bad, CombatCode::NoFigures, p);
    CHECK_EQ(std::string(combatCodeName(CombatCode::Nuclear)), std::string("Nuclear"));
}

C5R_TEST(a_figure_that_cannot_attack_bombard_defends) {
    Clips clips;
    CombatMemberArt civ;
    civ.member = "CIV";
    civ.count = 2;
    civ.enable = words("Idle Death BombardDefend Run");
    CombatResult r = choreograph(melee(0, 60), unit(0, 1, {soldier("W", 3)}), unit(63, 2, {civ}), clips, CombatParams());
    CHECK(r.status.ok());
    CHECK(!r.at_limit);
    CHECK_EQ(count(r, 63, FigState::Strike), 0u);
    for (auto& s : r.steps)
        if (s.player == 63 && s.time == 0) CHECK(s.state == FigState::Defend && s.code == 1280);
    // a naval unit plays the general rule with a note (4777's specifics)
    CombatMemberArt ship = soldier("SHIP", 1);
    ship.domain = "Sea";
    Clips c2;
    CombatResult n = choreograph(melee(17, 51), unit(0, 1, {ship}), unit(63, 2, {ship}), c2, CombatParams());
    CHECK(n.status.ok() && !n.at_limit);
    CHECK(!n.notes.empty() && n.notes[0].text.find("Naval") == 0);
}

C5R_TEST(a_city_target_takes_the_attackers_planned_deaths_at_its_hit) {
    Clips clips;
    CombatInput in = melee(12, 70);   // 5 figures, 12 of 100: round(0.6) = 1 dies; the city cannot strike it
    in.kind = kCombatKindCity;
    in.defender.unit = -1;
    in.defender.city = 7;
    in.defender.max_hp = 258;
    CombatResult r = choreograph(in, unit(0, 1, {soldier("W", 5)}), CombatUnitFigures(), clips, CombatParams());
    CHECK(r.status.ok());
    CHECK(!r.at_limit);   // not the literal 12 s hold: 0557 c1 / c2 ended in 2.97 / 3.50 s
    CHECK_EQ(r.attacker.planned, 1u);
    CHECK_EQ(r.attacker.died, 1u);
    CHECK(killed(r, 0) == std::set<uint16_t>({4}));
    CHECK_EQ(r.defender.paid, 1u);
    CHECK(r.end < 6.0);
}

C5R_TEST(a_strike_waits_for_the_entry_into_combat_ready) {
    Clips clips;
    clips.t[1600] = Clips::timing(0.9f, {});
    CombatInput in = melee(0, 40);
    in.flags = kCombatVisualize | kCombatRanged;
    // 5050 (b) off: the entry from idle at once (attack_from_stance is on by default since 5050 W74)
    CombatParams noStance;
    noStance.attack_from_stance = false;
    CombatResult r = choreograph(in, unit(0, 1, {archer("A", 2)}), unit(63, 2, {soldier("W", 5)}), clips, noStance);
    CHECK(r.status.ok());
    double first = 1e9;
    for (auto& s : r.steps)
        if (s.state == FigState::Strike) first = std::min(first, s.time);
    CHECK(first + 1e-9 >= 0.9);   // 0321 5.3: 5 -> 10 when its animation is done
    CHECK(first < 0.9 + kH + 1e-9);
    // the default (5050 (b) on): no 1450 clip here, so the phase-2 hold (attack_stance_s) and then the whole entry
    {
        CombatResult d = choreograph(in, unit(0, 1, {archer("A", 2)}), unit(63, 2, {soldier("W", 5)}), clips, CombatParams());
        CHECK(d.status.ok());
        double fd = 1e9;
        for (auto& s : d.steps)
            if (s.state == FigState::Strike) fd = std::min(fd, s.time);
        const double hold = CombatParams().attack_stance_s;
        CHECK(fd + 1e-9 >= hold + 0.9);
        CHECK(fd < hold + 0.9 + 2 * kH + 1e-9);
    }
    // max_in_flight 1: one strike at a time against the defender
    CombatParams p;
    p.max_in_flight = 1;
    Clips c2;
    CombatResult q = choreograph(melee(0, 40), unit(0, 1, {soldier("W", 5)}), unit(63, 2, {soldier("W", 5)}), c2, p);
    CHECK(q.status.ok() && !q.at_limit);
    std::vector<std::pair<double, double>> spans;
    for (auto& s : q.steps)
        if (s.player == 0 && s.state == FigState::Strike) spans.push_back(std::make_pair(s.time, s.time + 1.0));
    CHECK_EQ(spans.size(), 2u);   // 2 deaths, the owed hit paid by the first (4783 C2; 3 with the 4775 rule)
    for (size_t i = 1; i < spans.size(); ++i) CHECK(spans[i].first + 1e-9 >= spans[i - 1].first + 0.4889);
}

namespace {
// 5057: a VP knight's shape (RunCharge, no AttackCharge, RushAttackFormation, ShortMoveRadius 24) and placed units
CombatMemberArt rider(const std::string& name, int n) {
    CombatMemberArt m = soldier(name, n);
    m.enable.erase("AttackCharge");
    m.rush = true;
    m.motion.short_move_radius = 24.0f;
    return m;
}
CombatUnitFigures placed(int32_t player, int32_t id, CombatMemberArt m, const std::vector<std::pair<int, int>>& at) {
    m.count = static_cast<int>(at.size());
    CombatUnitFigures u = unit(player, id, {m});
    for (auto& p : at) {
        u.x.push_back(static_cast<float>(p.first));
        u.y.push_back(static_cast<float>(p.second));
    }
    return u;
}
// three riders at x 0 heading +x; eight spearmen in two columns at x 100 and x 140 (the second column in line behind)
CombatUnitFigures riders() { return placed(0, 1, rider("K", 3), {{0, 0}, {0, 12}, {0, 24}}); }
CombatUnitFigures spearmen(const CombatMemberArt& m) {
    return placed(63, 2, m, {{100, 0}, {100, 8}, {100, 16}, {100, 24}, {140, 0}, {140, 8}, {140, 16}, {140, 24}});
}
// the end of the figure's 1120 move that ends at `t` (a landing at the arrival), -1 when none
double moveEndAt(const CombatResult& r, int32_t player, uint16_t figure, double t) {
    for (auto& m : r.moves)
        if (m.player == player && m.figure == figure && (m.code == 1120 || m.code == 1450) && std::fabs(m.t1 - t) <= kH + 1e-6)
            return m.t1;
    return -1;
}
double firstHitOf(const CombatResult& r, int32_t player, int figure) {
    double t = -1;
    for (auto& h : r.hits)
        if (h.player == player && !h.city && (figure < 0 || h.figure == figure) && (t < 0 || h.time < t)) t = h.time;
    return t;
}
double firstStrikeOf(const CombatResult& r, int32_t player) {
    for (auto& s : r.steps)
        if (s.player == player && s.state == FigState::Strike) return s.time;
    return -1;
}
}  // namespace

// 5057 (A) (CombatParams::rush_ride_through, unit-combat-server.md 18.29, 18.29.1): stock's knights kill each Spearman
// figure as a rider reaches it in the run charge and ride on, with no run stop and no combat-ready entry before their hits
// [L 18.29]. On (the default): every hit of a rider before it ever strikes is a landing at the arrival of one of its 1120
// moves (code 1120, no attack clip), no rider requests 1600 before its first hit, and a rider whose next target lies in
// line rides on in the same 1120 (a Charge step with no request) to land again. Off (the rule before 5057): no landing at
// an arrival; every rider strike (1100) follows its combat-ready entry (1600).
C5R_TEST(a_rush_rider_lands_at_its_arrival_and_rides_through) {
    CombatParams p;
    CHECK(p.rush_ride_through);   // the default (MC #11162)
    p.ride_strikes_while_held = false;   // 5057's rule alone (5071's strikes from the run: the next test)
    p.rider_line_slots = false;          // 5088 F4 rides to its slots, not on to the next target in line
    size_t landings = 0, rideOns = 0, rideOnLandings = 0;
    for (uint64_t seed = 1; seed <= 8; ++seed) {
        p.seed = seed;
        Clips clips;
        CombatResult r = choreograph(melee(10, 60), riders(), spearmen(soldier("S", 8)), clips, p);
        CHECK(r.status.ok() && !r.at_limit);
        CHECK(r.defender.planned > 0 && r.defender.died == r.defender.planned);
        for (auto& h : r.hits) {
            if (h.player != 0 || h.code != 1120) continue;
            ++landings;
            CHECK(h.time == h.launch && h.trigger == -1);
            if (moveEndAt(r, 0, h.figure, h.time) < 0)
                c5r::test::fail(__FILE__, __LINE__, "seed " + std::to_string(seed) + ": a 1120 hit of figure " +
                                                        std::to_string(h.figure) + " at " + std::to_string(h.time) +
                                                        " is not at the end of one of its moves");
        }
        for (uint16_t fig = 0; fig < 3; ++fig) {
            const double first = firstHitOf(r, 0, fig);
            for (auto& s : r.steps)
                if (s.player == 0 && s.figure == fig && s.code == 1600) CHECK(first >= 0 && s.time >= first);
        }
        for (auto& s : r.steps)
            if (s.player == 0 && s.state == FigState::Charge && s.code == 0) {
                ++rideOns;
                for (auto& h : r.hits)   // the ride-on's landing: at the end of the move it starts
                    if (h.player == 0 && h.figure == s.figure && h.code == 1120 && h.time > s.time + 1e-9) {
                        double end = -1;
                        for (auto& m : r.moves)
                            if (m.player == 0 && m.figure == s.figure && m.t0 == s.time) end = m.t1;
                        CHECK(end > s.time);
                        if (std::fabs(h.time - end) <= kH + 1e-6) ++rideOnLandings;
                        break;
                    }
            }
    }
    CHECK(landings > 0);
    CHECK(rideOns > 0);
    CHECK_EQ(rideOnLandings, rideOns);
    // off: today's route S
    CombatParams off;
    off.rush_ride_through = false;
    for (uint64_t seed = 1; seed <= 4; ++seed) {
        off.seed = seed;
        Clips clips;
        CombatResult q = choreograph(melee(10, 60), riders(), spearmen(soldier("S", 8)), clips, off);
        CHECK(q.status.ok());
        for (auto& h : q.hits) CHECK(!(h.player == 0 && h.code == 1120));
        for (auto& s : q.steps)
            if (s.player == 0 && s.state == FigState::Strike) {
                CHECK_EQ(s.code, 1100);
                bool readied = false;
                for (auto& x : q.steps)
                    if (x.player == 0 && x.figure == s.figure && x.code == 1600 && x.time <= s.time) readied = true;
                CHECK(readied);
            }
        for (auto& s : q.steps) CHECK(!(s.player == 0 && s.state == FigState::Charge && s.code == 0));
    }
    // a member with AttackCharge (none of VP's rush members) keeps its 1140 from the charge with the knob on
    CombatMemberArt h = soldier("H", 3);
    h.rush = true;
    Clips c3;
    CombatResult k = choreograph(melee(10, 60), placed(0, 1, h, {{0, 0}, {0, 12}, {0, 24}}), spearmen(soldier("S", 8)), c3,
                                 CombatParams());
    CHECK(k.status.ok());
    for (auto& x : k.hits) CHECK(!(x.player == 0 && x.code == 1120));
}

// 5071 (CombatParams::ride_strikes_while_held, unit-combat-server.md 18.46): stock's riders strike again from their run
// after the ride (1140, the knight's swing and attack vox, with no run stop and no combat-ready entry), and the ride
// leaves the defender's last planned death to such a strike. On (the default): rider strikes in every seed, each a 1140
// straight after the figure's 1120 or a 1100 after its own 1140, no rider 1600 before its last strike, the defender's
// last death not a ride landing (1120), each side's deaths equal to the rule off and the fight longer by at most one 1140
// clip + 0.5 s. Off: no 1140 of a rider (5057's rule). A member without a 1140 clip keeps 5057's rule byte for byte.
C5R_TEST(riders_strike_from_the_run_after_the_ride) {
    CHECK(CombatParams().ride_strikes_while_held);   // the default (lead-0042 #14462)
    size_t s1140 = 0, s1100 = 0;
    for (uint64_t seed = 1; seed <= 8; ++seed) {
        CombatParams on, off;
        on.seed = off.seed = seed;
        off.ride_strikes_while_held = false;
        // 0989 F1 (rush_phase3_to_lines) holds every rider strike until the last rider stands, and its riders then strike
        // 1100 from combat ready as stock's do [L 18.64]: this test pins 5071's rule as built (1140s from the run during
        // the ride), so it runs with F1 off (0989's own case covers F1)
        on.rush_phase3_to_lines = off.rush_phase3_to_lines = false;
        Clips c1, c2;
        CombatResult r = choreograph(melee(10, 60), riders(), spearmen(soldier("S", 8)), c1, on);
        CombatResult q = choreograph(melee(10, 60), riders(), spearmen(soldier("S", 8)), c2, off);
        CHECK(r.status.ok() && q.status.ok() && !r.at_limit && !q.at_limit);
        CHECK(r.defender.planned > 0 && r.defender.died == r.defender.planned);
        CHECK_EQ(r.defender.died, q.defender.died);
        CHECK_EQ(r.attacker.died, q.attacker.died);
        // longer by at most one strike from the run and its arrival (the riders finish the clip they started)
        if (!(r.end <= q.end + c1.t[1140].duration + 0.5 + 1e-9))
            c5r::test::fail(__FILE__, __LINE__, "seed " + std::to_string(seed) + ": end " + std::to_string(r.end) +
                                                    " against " + std::to_string(q.end) + " off\n" + dump(r) +
                                                    "\nOFF\n" + dump(q));
        size_t strikes = 0;
        double lastStrike = -1;
        for (size_t i = 0; i < r.steps.size(); ++i) {
            const FigureStep& s = r.steps[i];
            if (s.player != 0 || s.state != FigState::Strike) continue;
            ++strikes;
            lastStrike = std::max(lastStrike, s.time);
            int32_t prev = 0;
            for (size_t j = 0; j < i; ++j) {
                const FigureStep& x = r.steps[j];
                if (x.player == 0 && x.figure == s.figure && x.code != 0) prev = x.code;
            }
            if (s.code == 1140) {
                ++s1140;
                CHECK_EQ(prev, 1120);
            } else {
                ++s1100;
                CHECK_EQ(s.code, 1100);
                CHECK_EQ(prev, 1140);
            }
        }
        if (strikes == 0) c5r::test::fail(__FILE__, __LINE__, "seed " + std::to_string(seed) + ": no rider strike");
        for (auto& s : r.steps) CHECK(!(s.player == 0 && s.code == 1600 && s.time < lastStrike));
        const CombatHit* last = nullptr;
        for (auto& h : r.hits)
            if (h.target_player == 63 && h.result == HitResult::Death && (!last || h.time >= last->time)) last = &h;
        CHECK(last != nullptr && last->code != 1120);
        for (auto& h : q.hits) CHECK(!(h.player == 0 && h.code == 1140));
        for (auto& s : q.steps) CHECK(!(s.player == 0 && s.code == 1140));
    }
    CHECK(s1140 > 0);
    // no 1140 clip: 5057's rule, the same fight with the rule on and off
    CombatParams on, off;
    off.ride_strikes_while_held = false;
    Clips c3, c4;
    c3.missing.insert(1140);
    c4.missing.insert(1140);
    CombatResult a = choreograph(melee(10, 60), riders(), spearmen(soldier("S", 8)), c3, on);
    CombatResult b = choreograph(melee(10, 60), riders(), spearmen(soldier("S", 8)), c4, off);
    CHECK(a.status.ok() && b.status.ok());
    CHECK_EQ(dump(a), dump(b));
    (void)s1100;
}

// 5072 (CombatParams::type2_end_after_dying, unit-combat-server.md 18.48): stock ends no rider of a type 2 fight while a
// figure of the fight is dying, so the riders walk home after the last death and the fight ends at their arrival (their
// run stop at home comes after the end). On (the default): in every seed no rider is finished (Done or Victory) before
// the fight's last removal and no rider's home stop (Reface 1000 after its 1400 walk) comes before the end; the deaths
// of each side equal the rule off. Off: some seed finishes a rider while a figure is still dying (the rule before 5072).
// A foot attacker (no RushAttackFormation) and a fight with a ranged defender (type 1) are the same fight on and off.
C5R_TEST(type_2_riders_wait_for_the_last_dying_figure) {
    CHECK(CombatParams().type2_end_after_dying);   // the default (lead-0042 #15633)
    size_t earlyOff = 0, fights = 0;
    for (uint64_t seed = 1; seed <= 8; ++seed) {
        CombatParams on, off;
        on.seed = off.seed = seed;
        off.type2_end_after_dying = false;
        Clips c1, c2;
        CombatResult r = choreograph(melee(40, 60), riders(), spearmen(soldier("S", 8)), c1, on);
        CombatResult q = choreograph(melee(40, 60), riders(), spearmen(soldier("S", 8)), c2, off);
        CHECK(r.status.ok() && q.status.ok() && !r.at_limit && !q.at_limit);
        CHECK_EQ(r.defender.died, q.defender.died);
        CHECK_EQ(r.attacker.died, q.attacker.died);
        auto lastRemoved = [](const CombatResult& x) {
            double t = -1;
            for (auto& s : x.steps)
                if (s.state == FigState::Removed) t = std::max(t, s.time);
            return t;
        };
        auto firstRelease = [](const CombatResult& x) {
            double t = -1;
            for (auto& s : x.steps)
                if (s.player == 0 && (s.state == FigState::Done || s.state == FigState::Victory) && (t < 0 || s.time < t))
                    t = s.time;
            return t;
        };
        const double rem = lastRemoved(r);
        if (rem < 0) continue;   // nobody died: nothing to wait for
        ++fights;
        if (!(firstRelease(r) + 1e-9 >= rem))
            c5r::test::fail(__FILE__, __LINE__, "seed " + std::to_string(seed) + ": a rider finished at " +
                                                    std::to_string(firstRelease(r)) + " before the last removal " +
                                                    std::to_string(rem) + "\n" + dump(r));
        std::map<uint16_t, int32_t> prev;
        for (auto& s : r.steps) {
            if (s.player != 0) continue;
            if (s.state == FigState::Reface && s.code == 1000 && prev[s.figure] == 1400) CHECK(s.time + 1e-9 >= r.end);
            if (s.code != 0) prev[s.figure] = s.code;
        }
        const double qrem = lastRemoved(q);
        if (firstRelease(q) >= 0 && firstRelease(q) + 1e-9 < qrem) ++earlyOff;
    }
    CHECK(fights > 0);
    CHECK(earlyOff > 0);   // the rule before 5072 releases riders while a figure dies
    // a foot attacker in a type 2 fight and a type 1 fight (an archer defender): the same fight on and off
    CombatParams on, off;
    off.type2_end_after_dying = false;
    Clips c3, c4, c5, c6;
    CombatUnitFigures foot = placed(0, 1, soldier("F", 3), {{0, 0}, {0, 12}, {0, 24}});
    CombatResult a = choreograph(melee(40, 60), foot, spearmen(soldier("S", 8)), c3, on);
    CombatResult b = choreograph(melee(40, 60), foot, spearmen(soldier("S", 8)), c4, off);
    CHECK(a.status.ok() && b.status.ok());
    CHECK_EQ(dump(a), dump(b));
    CombatResult e = choreograph(melee(40, 60), riders(), spearmen(archer("A", 8)), c5, on);
    CombatResult g = choreograph(melee(40, 60), riders(), spearmen(archer("A", 8)), c6, off);
    CHECK(e.status.ok() && g.status.ok());
    CHECK_EQ(dump(e), dump(g));
}

// 5077 (CombatParams::rider_stand_by_shuffle, the comment there; unit-combat-server.md 18.59): stock's riders leave their
// run (1400, 1120) by the shuffle: a stand request (1000, 1600) asked straight after a run is sent as 1450 first and goes
// out after the switch, so no rider plays its run stop (1440) before the end. On (the default, a member with a 1450 clip):
// in every seed and both shapes (a kill of riders 10 / spearmen 60; riders losing a figure 40 / 60) no rider asks 1000 or
// 1600 straight after 1400 or 1120 before the fight's end; each such 1450 is followed by its stand request at least
// rider_stand_switch_s later (or by nothing before the end); some rider shuffles at home before the end (no held gallop:
// 5072's wait gave none); the deaths of each side equal the rule off. Off: some rider asks its stand straight from its
// run before the end (the rule before 5077: the 1440 at the line). Without a 1450 clip, and a foot attacker: the same
// fight on and off.
C5R_TEST(riders_stand_through_the_shuffle) {
    CHECK(CombatParams().rider_stand_by_shuffle);   // the default (a parity fix, D255)
    const double sw = CombatParams().rider_stand_switch_s;
    size_t runStandOff = 0, homeShuffles = 0, lineShuffles = 0, fights = 0;
    // a rider's stand request straight after its run, before the end
    auto runStands = [](const CombatResult& x, std::string& where) {
        size_t n = 0;
        std::map<uint16_t, int32_t> prev;
        for (auto& s : x.steps) {
            if (s.player != 0 || s.code == 0) continue;
            if ((s.code == 1000 || s.code == 1600) && (prev[s.figure] == 1400 || prev[s.figure] == 1120) &&
                s.time + 1e-9 < x.end) {
                ++n;
                where += " fig " + std::to_string(s.figure) + " " + std::to_string(prev[s.figure]) + "->" +
                         std::to_string(s.code) + " at " + std::to_string(s.time) + " (end " + std::to_string(x.end) + ")";
            }
            prev[s.figure] = s.code;
        }
        return n;
    };
    for (uint64_t seed = 1; seed <= 8; ++seed)
        for (int shape = 0; shape < 2; ++shape) {
            CombatParams on, off;
            on.seed = off.seed = seed;
            off.rider_stand_by_shuffle = false;
            Clips c1, c2;
            for (Clips* c : {&c1, &c2}) {
                c->t[1450] = Clips::timing(0.8f, {});
                c->t[1440] = Clips::timing(1.0f, {});
            }
            const CombatInput in = shape == 0 ? melee(10, 60) : melee(40, 60);
            CombatResult r = choreograph(in, riders(), spearmen(soldier("S", 8)), c1, on);
            CombatResult q = choreograph(in, riders(), spearmen(soldier("S", 8)), c2, off);
            CHECK(r.status.ok() && q.status.ok() && !r.at_limit && !q.at_limit);
            CHECK_EQ(r.defender.died, q.defender.died);
            CHECK_EQ(r.attacker.died, q.attacker.died);
            ++fights;
            std::string where;
            if (runStands(r, where) != 0)
                c5r::test::fail(__FILE__, __LINE__, "seed " + std::to_string(seed) + " shape " + std::to_string(shape) +
                                                        ": a rider stands straight from its run:" + where + "\n" + dump(r));
            std::string w2;
            runStandOff += runStands(q, w2);
            // each shuffle out of a run is followed by its stand request after the switch (or by nothing before the end)
            std::map<uint16_t, int32_t> prev;
            for (size_t i = 0; i < r.steps.size(); ++i) {
                const FigureStep& s = r.steps[i];
                if (s.player != 0 || s.code == 0) continue;
                const int32_t before = prev[s.figure];
                prev[s.figure] = s.code;
                if (s.code != 1450 || (before != 1400 && before != 1120)) continue;
                if (s.state != FigState::Wait && s.state != FigState::Reface) continue;
                if (s.state == FigState::Reface && s.time + 1e-9 < r.end) ++homeShuffles;
                if (s.state == FigState::Wait) ++lineShuffles;
                for (size_t j = i + 1; j < r.steps.size(); ++j) {
                    const FigureStep& x = r.steps[j];
                    if (x.player != 0 || x.figure != s.figure || x.code == 0) continue;
                    if (x.code == 1000 || x.code == 1600) CHECK(x.time + 1e-9 >= s.time + sw || x.time + 1e-9 >= r.end);
                    break;
                }
            }
        }
    CHECK(fights > 0);
    CHECK(runStandOff > 0);    // the rule before 5077: stands straight from the run (the 1440 at the line, at home)
    CHECK(homeShuffles > 0);   // a rider home before the end shuffles in place (stock), not 5072's held gallop
    CHECK(lineShuffles > 0);   // a rider stopping after its ride shuffles first (no 1440 at the line)
    // without a 1450 clip (the default Clips) and a foot attacker: the same fight on and off
    CombatParams on, off;
    off.rider_stand_by_shuffle = false;
    Clips c3, c4, c5, c6;
    CombatResult a = choreograph(melee(40, 60), riders(), spearmen(soldier("S", 8)), c3, on);
    CombatResult b = choreograph(melee(40, 60), riders(), spearmen(soldier("S", 8)), c4, off);
    CHECK(a.status.ok() && b.status.ok());
    CHECK_EQ(dump(a), dump(b));
    c5.t[1450] = c6.t[1450] = Clips::timing(0.8f, {});
    CombatUnitFigures foot = placed(0, 1, soldier("F", 3), {{0, 0}, {0, 12}, {0, 24}});
    CombatResult e = choreograph(melee(40, 60), foot, spearmen(soldier("S", 8)), c5, on);
    CombatResult g = choreograph(melee(40, 60), foot, spearmen(soldier("S", 8)), c6, off);
    CHECK(e.status.ok() && g.status.ok());
    CHECK_EQ(dump(e), dump(g));
}

namespace {
// 5122 (unit-combat-server.md, "5122" [C: the omni mounted machine traced in trigger_scene]): a feedback double with the
// mounted machine's shape around 5077's stand. Run loop (17) takes 1450 into the shuffle state (23), 1600 into the stop
// (26, then combat ready 12 after 0.15 s), 1100 / 1140 into the attack (14, 1.0 s, then 12), 1000 into idle; the shuffle
// state reads only 1450, 1120, 1400 and 1200 and goes back to the run loop (the shuffle selected) at its clip's end only
// while path 4 still holds 1450; a stand written there takes that exit away. Path 4 is a level (a frame's requests are
// written before the machine steps); the machine steps once per frame by min(dt, 0.2 s) (K6).
class MountedMachine : public CombatFeedback {
public:
    enum St { kIdle, kRun, kShuffle, kStop, kReady, kAttack, kDead };
    struct F {
        St st = kIdle;
        double t = 0;
        int32_t p4 = 0;
        int32_t attack = 0;
        bool sel = false;   // in the run loop with the shuffle selected (after the shuffle state)
    };
    std::map<std::pair<int32_t, uint16_t>, F> figs;   // (player, figure)
    std::map<int32_t, uint16_t> counts;
    double shuffle = 0.15;        // the shuffle clip's length
    bool shuffle_exits = true;    // false: a shuffle state that never ends (the hold's bound)
    std::vector<double> strands;  // per request written over 1450 in the shuffle state before the end: its time there
    static bool reads(St s, int32_t c) {
        switch (s) {
        case kRun: return c == 1000 || c == 1100 || c == 1120 || c == 1140 || c == 1200 || c == 1400 || c == 1450 || c == 1600;
        case kShuffle: return c == 1450 || c == 1120 || c == 1400 || c == 1200;
        case kStop: return c == 1200;
        case kReady: return c == 1000 || c == 1100 || c == 1120 || c == 1400 || c == 1450 || c == 1200;
        case kIdle: return c == 1100 || c == 1120 || c == 1400 || c == 1450 || c == 1600 || c == 1200;
        case kAttack: return c == 1120 || c == 1400 || c == 1450 || c == 1200;
        default: return false;
        }
    }
    bool accepts(int32_t player, int32_t, uint16_t figure, int32_t code) override {
        return reads(figs[std::make_pair(player, figure)].st, code);
    }
    bool playing(int32_t player, int32_t, uint16_t figure, int32_t code) override {
        const F& f = figs[std::make_pair(player, figure)];
        if (code == 1450) return f.st == kShuffle || (f.st == kRun && f.sel);
        return f.st == kAttack && f.attack == code;
    }
    static int32_t codeOf(ActionKind a) {
        switch (a) {
        case ActionKind::Charge: return 1120;
        case ActionKind::AttackCharge: return 1140;
        case ActionKind::Attack: return 1100;
        case ActionKind::CombatReady: return 1600;
        case ActionKind::Run: return 1400;
        case ActionKind::Walk: return 1450;
        case ActionKind::Idle: return 1000;
        default: return 0;
        }
    }
    // rate (5798): the playback rate in dt, which scales the per-frame ceiling as the controller does (0796)
    void frame(const std::vector<TimedEvent>& evs, double dt, bool ended, double rate = 1.0) {
        for (auto& e : evs) {
            std::vector<uint16_t> who = e.ev.figures.figures;
            if (e.ev.figures.all)
                for (uint16_t i = 0; i < counts[e.ev.player]; ++i) who.push_back(i);
            if (e.ev.kind == EventKind::Kill) {
                for (uint16_t x : who) figs[std::make_pair(e.ev.player, x)].st = kDead;
                continue;
            }
            if (e.ev.kind != EventKind::Action) continue;
            const int32_t c = codeOf(e.ev.action);
            if (c == 0) continue;
            for (uint16_t x : who) {
                F& f = figs[std::make_pair(e.ev.player, x)];
                if (f.st == kDead) continue;
                if (!ended && f.st == kShuffle && f.p4 == 1450 && !reads(kShuffle, c)) strands.push_back(f.t);
                f.p4 = c;
            }
        }
        const double h = std::min(dt, 0.2 * rate);
        for (auto& kv : figs) {
            F& f = kv.second;
            if (f.st == kDead) continue;
            f.t += h;
            const int32_t c = f.p4;
            auto go = [&f](St s, bool consume) {
                f.st = s;
                f.t = 0;
                if (consume) f.p4 = 0;
            };
            switch (f.st) {
            case kIdle:
            case kReady:
                if (c == 1120 || c == 1400) {
                    go(kRun, true);
                    f.sel = false;
                } else if (c == 1100 || c == 1140) {
                    f.attack = c;
                    go(kAttack, true);
                } else if (c == 1450) {
                    go(kShuffle, false);
                } else if (c == 1600 && f.st == kIdle) {
                    go(kStop, true);
                } else if (c == 1000 && f.st == kReady) {
                    go(kIdle, true);
                }
                break;
            case kRun:
                if (c == 1450 && !f.sel) {
                    go(kShuffle, false);
                } else if (c == 1600) {
                    go(kStop, true);
                } else if (c == 1100 || c == 1140) {
                    f.attack = c;
                    go(kAttack, true);
                } else if (c == 1000) {
                    go(kIdle, true);
                } else if (c == 1120 || c == 1400) {
                    f.sel = false;
                    f.p4 = 0;
                }
                break;
            case kShuffle:
                if (c == 1120 || c == 1400) {
                    go(kRun, true);
                    f.sel = false;
                } else if (c == 1450 && shuffle_exits && f.t + 1e-9 >= shuffle) {
                    go(kRun, true);
                    f.sel = true;
                }
                break;
            case kStop:
                if (f.t + 1e-9 >= 0.15) go(kReady, false);
                break;
            case kAttack:
                if (f.t + 1e-9 >= 1.0) go(kReady, false);
                break;
            default:
                break;
            }
        }
    }
};

// 5077's rider fight (three riders on eight spearmen, a kill of riders 10 / spearmen 60) live against the double, every
// frame 1/30 s except frame `hitch` (none for -1) of `len` seconds
CombatResult mountedFight(const CombatParams& p, MountedMachine& fb, int hitch, double len) {
    Clips clips;
    clips.t[1450] = Clips::timing(static_cast<float>(fb.shuffle), {});
    clips.t[1440] = Clips::timing(1.0f, {});
    fb.counts[0] = 3;
    fb.counts[63] = 8;
    CombatRun run;
    CHECK(run.start(melee(10, 60), riders(), spearmen(soldier("S", 8)), clips, p, &fb).ok());
    std::vector<TimedEvent> evs;
    for (int k = 0; k < 3000; ++k) {
        evs.clear();
        const double dt = k == hitch ? len : kH;
        const bool done = run.advance(dt, evs);
        fb.frame(evs, dt, done);
        if (done) break;
    }
    return run.result();
}
}  // namespace

// 5122 (CombatParams::stand_waits_shuffle, the comment there; unit-combat-server.md, "5122"): 5077's held stand request
// goes out at its deadline (rider_stand_wait_s past the switch) on the fight clock; after one long frame the machine may
// still play the shuffle in its shuffle state, and the stand written there takes the state's only exit away: the rider
// never strikes and the fight holds to the limit (kn_kill_b in trigger_scene: 24 of 51 with 5088's rule off, 1 of 51
// on). For main's rider path (rider_line_slots and rider_advance_stay off) and 5088's: steady frames, on equals off byte
// for byte and no stand is written into the shuffle state; one 0.7 s frame at frames 30-150 (every other one), seeds
// 1-4: off holds some fights to the limit with a stand written over the shuffle, on holds none and writes none. The
// bound: with a shuffle state that never ends, on writes the stand only after the shuffle's length plus
// stand_shuffle_slack_s of the figures' clock in that state, and never later than the deadline in steady frames.
C5R_TEST(a_stand_held_behind_the_shuffle_waits_for_the_machine_after_a_long_frame) {
    CHECK(CombatParams().stand_waits_shuffle);   // the default (a fault fix, D255)
    for (bool slots : {false, true}) {
        size_t offLimit = 0, offStrand = 0, onLimit = 0, onStrand = 0, runs = 0;
        for (uint64_t seed = 1; seed <= 4; ++seed) {
            CombatParams on, off;
            on.seed = off.seed = seed;
            on.rider_line_slots = off.rider_line_slots = slots;
            on.rider_advance_stay = off.rider_advance_stay = slots;
            off.stand_waits_shuffle = false;
            MountedMachine a, b;
            const CombatResult x = mountedFight(on, a, -1, 0), y = mountedFight(off, b, -1, 0);
            CHECK(x.status.ok() && y.status.ok() && !x.at_limit && !y.at_limit);
            CHECK_EQ(dump(x), dump(y));
            CHECK(a.strands.empty() && b.strands.empty());
            for (int f = 30; f <= 150; f += 2) {
                MountedMachine c, d;
                const CombatResult u = mountedFight(on, c, f, 0.7), v = mountedFight(off, d, f, 0.7);
                CHECK(u.status.ok() && v.status.ok());
                ++runs;
                onLimit += u.at_limit ? 1 : 0;
                offLimit += v.at_limit ? 1 : 0;
                onStrand += c.strands.empty() ? 0 : 1;
                offStrand += d.strands.empty() ? 0 : 1;
                if (u.at_limit)
                    c5r::test::fail(__FILE__, __LINE__, std::string(slots ? "5088 path" : "main path") + " seed " +
                                                            std::to_string(seed) + " hitch frame " + std::to_string(f) +
                                                            ": at the limit with the rule on\n" + dump(u));
            }
        }
        CHECK(runs > 0);
        CHECK(offLimit > 0);    // the rule before 5122: a stand written into the shuffle state holds the fight
        CHECK(offStrand > 0);
        CHECK_EQ(onLimit, 0u);
        CHECK_EQ(onStrand, 0u);
    }
    // the bound: a shuffle state that never ends
    const double cap = 0.15 + CombatParams().stand_shuffle_slack_s;
    size_t early = 0, held = 0;
    for (int f = 30; f <= 150; f += 4) {
        CombatParams on, off;
        off.stand_waits_shuffle = false;
        MountedMachine c, d;
        c.shuffle_exits = d.shuffle_exits = false;
        mountedFight(on, c, f, 0.7);
        mountedFight(off, d, f, 0.7);
        for (double t : c.strands) {
            CHECK(t + 1e-9 >= cap);   // it waited in the shuffle state for the clip and the slack (figures' clock)
            CHECK(t <= CombatParams().rider_stand_switch_s + CombatParams().rider_stand_wait_s + 2 * kH + 1e-9);
            ++held;
        }
        for (double t : d.strands)
            if (t + 1e-9 < cap) ++early;   // the rule before 5122 wrote it sooner
    }
    CHECK(held > 0);
    CHECK(early > 0);
}

// 5798 (route-s-outer-bound.md 13): at a quick playback rate (0796) the controller's figures take up to 0.2 s x rate of a
// frame, and 5122's figure clock must take the same. Before 5798 it took at most 0.2 s of a step that had the rate in it, so
// at 4x and 15 frames a second (0.267 s a step) it fell behind by a quarter. Seen at the one place that reads it: a stand held
// behind a shuffle that does not end goes out in the first frame after both the clip plus the slack (figures' clock) and the
// deadline (fight clock). Before 5798 one frame later: at 4x and 10 frames a second, 2x and 5, 3x and 5 in every fight; at
// 4x and 15 the last one 0.533 s of clip time in, now 0.267 s. The shipped rates are 2 and 3.
C5R_TEST(the_stand_bound_runs_on_the_figures_clock_at_a_quick_rate) {
    const CombatParams base;
    const double cap = 0.15 + base.stand_shuffle_slack_s, deadline = base.rider_stand_switch_s + base.rider_stand_wait_s;
    for (double rate : {1.0, 2.0, 3.0, 4.0})
        for (double fps : {60.0, 15.0, 10.0, 5.0}) {
            const double dt = rate / fps;
            if (dt > deadline) continue;   // the deadline passes within one frame: no stand is ever held
            size_t n = 0;
            double worst = 0;
            for (uint64_t seed = 1; seed <= 8; ++seed) {
                CombatParams p;
                p.seed = seed;
                MountedMachine m;
                m.shuffle_exits = false;
                Clips clips;
                clips.t[1450] = Clips::timing(static_cast<float>(m.shuffle), {});
                clips.t[1440] = Clips::timing(1.0f, {});
                m.counts[0] = 3;
                m.counts[63] = 8;
                CombatRun run;
                CHECK(run.start(melee(10, 60), riders(), spearmen(soldier("S", 8)), clips, p, &m).ok());
                std::vector<TimedEvent> evs;
                for (int k = 0; k < 3000; ++k) {
                    evs.clear();
                    const bool done = run.advance(dt, evs, rate);
                    m.frame(evs, dt, done, rate);
                    if (done) break;
                }
                for (double t : m.strands) {
                    ++n;
                    worst = std::max(worst, t);
                }
            }
            // whole frames: the deadline's, less the one in which the shuffle was asked; the figures' clock's
            const double bound = std::max((std::ceil(deadline / dt - 1e-9) - 1) * dt, std::ceil(cap / dt - 1e-9) * dt);
            printf("5798: rate %.0f, %2.0f fps: %zu held stands, the last %.3f s into the shuffle (figures' clock), at most %.3f\n", rate,
                   fps, n, worst, bound);
            CHECK(n > 0);
            CHECK(worst <= bound + 1e-9);
        }
}

// 0849 (CombatParams::type2_foot_end_after_dying, the comment there; unit-combat-server.md 18.29.3 (1)): stock releases
// both sides of a type 2 fight together after the last death [L W91's 24 fights], so a foot attacker walks home with the
// defender. On (the default): in every seed no attacker figure is finished (Done or Victory) before the fight's last
// removal; the deaths of each side equal the rule off; the fight ends no earlier than the last removal. Off: some seed
// finishes an attacker figure while a figure is still dying (the rule before 0849: at the last landing). Riders (5072's)
// and a fight with a ranged defender (type 1) are the same fight on and off.
C5R_TEST(type_2_foot_attackers_wait_for_the_last_dying_figure) {
    CHECK(CombatParams().type2_foot_end_after_dying);   // the default (lead-0042 #20523)
    auto lastRemoved = [](const CombatResult& x) {
        double t = -1;
        for (auto& s : x.steps)
            if (s.state == FigState::Removed) t = std::max(t, s.time);
        return t;
    };
    auto firstRelease = [](const CombatResult& x) {
        double t = -1;
        for (auto& s : x.steps)
            if (s.player == 0 && (s.state == FigState::Done || s.state == FigState::Victory) && (t < 0 || s.time < t))
                t = s.time;
        return t;
    };
    size_t earlyOff = 0, fights = 0;
    for (uint64_t seed = 1; seed <= 8; ++seed) {
        CombatParams on, off;
        on.seed = off.seed = seed;
        off.type2_foot_end_after_dying = false;
        Clips c1, c2;
        CombatUnitFigures foot = placed(0, 1, soldier("F", 3), {{0, 0}, {0, 12}, {0, 24}});
        CombatResult r = choreograph(melee(40, 60), foot, spearmen(soldier("S", 8)), c1, on);
        CombatResult q = choreograph(melee(40, 60), foot, spearmen(soldier("S", 8)), c2, off);
        CHECK(r.status.ok() && q.status.ok() && !r.at_limit && !q.at_limit);
        CHECK_EQ(r.defender.died, q.defender.died);
        CHECK_EQ(r.attacker.died, q.attacker.died);
        const double rem = lastRemoved(r);
        if (rem < 0) continue;   // nobody died: nothing to wait for
        ++fights;
        if (!(firstRelease(r) + 1e-9 >= rem))
            c5r::test::fail(__FILE__, __LINE__, "seed " + std::to_string(seed) + ": a foot attacker finished at " +
                                                    std::to_string(firstRelease(r)) + " before the last removal " +
                                                    std::to_string(rem) + "\n" + dump(r));
        CHECK(r.end + 1e-9 >= rem);
        const double qrem = lastRemoved(q);
        if (firstRelease(q) >= 0 && firstRelease(q) + 1e-9 < qrem) ++earlyOff;
    }
    CHECK(fights > 0);
    CHECK(earlyOff > 0);   // the rule before 0849 releases foot attackers while a figure dies
    // riders in a type 2 fight (5072's rule) and a type 1 fight (an archer defender): the same fight on and off
    CombatParams on, off;
    off.type2_foot_end_after_dying = false;
    Clips c3, c4, c5, c6;
    CombatResult a = choreograph(melee(40, 60), riders(), spearmen(soldier("S", 8)), c3, on);
    CombatResult b = choreograph(melee(40, 60), riders(), spearmen(soldier("S", 8)), c4, off);
    CHECK(a.status.ok() && b.status.ok());
    CHECK_EQ(dump(a), dump(b));
    CombatUnitFigures foot = placed(0, 1, soldier("F", 3), {{0, 0}, {0, 12}, {0, 24}});
    CombatResult e = choreograph(melee(40, 60), foot, spearmen(archer("A", 8)), c5, on);
    CombatResult g = choreograph(melee(40, 60), foot, spearmen(archer("A", 8)), c6, off);
    CHECK(e.status.ok() && g.status.ok());
    CHECK_EQ(dump(e), dump(g));
}

// 5057 (B) (CombatParams::defender_waits_first_landing, 18.15 phase 3 [C], 18.29): in fight type 2 (no ranged member on
// either side) the defender strikes only from the attacker's first landing on. Shown with the ride-through off (the
// riders then stand in combat ready for its entry before their first strike, so today's defender strikes first). A
// defender with a projectile weapon (type 1 / 4) is not held: its fight is the same with the knob on and off.
C5R_TEST(a_type_2_defender_waits_for_the_first_landing) {
    CombatParams on;
    CHECK(on.defender_waits_first_landing);   // the default (MC #11162)
    on.rush_ride_through = false;
    // 5072 (W167): with the ride-through off and a 1 s run stop these fights last 10-11 s; type2_end_after_dying (on,
    // the default) lets the riders leave only at the last removal (10.47 s in seed 1), and their walk home met stock's
    // 12 s limit (dump of 2026-11-25). The test is about 5057 (B)'s order, not the limit: it runs with 15 s
    on.limit = 15.0;
    CombatParams off = on;
    off.defender_waits_first_landing = false;
    size_t earlierOff = 0;
    for (uint64_t seed = 1; seed <= 6; ++seed) {
        on.seed = off.seed = seed;
        Clips c1, c2;
        c1.t[1440] = c2.t[1440] = Clips::timing(1.0f, {});   // the riders' run stop before their combat-ready entry
        // the riders have a planned death (40 damage): the defender has a need to strike for
        CombatResult r = choreograph(melee(40, 60), riders(), spearmen(soldier("S", 8)), c1, on);
        CombatResult q = choreograph(melee(40, 60), riders(), spearmen(soldier("S", 8)), c2, off);
        CHECK(r.status.ok() && q.status.ok() && !r.at_limit);
        const double attFirst = firstHitOf(r, 0, -1), defStrike = firstStrikeOf(r, 63);
        CHECK(attFirst >= 0);
        CHECK(defStrike < 0 || defStrike + 1e-9 >= attFirst);   // on: nothing of the defender before the first landing
        const double qAtt = firstHitOf(q, 0, -1), qDef = firstHitOf(q, 63, -1);
        if (qDef >= 0 && (qAtt < 0 || qDef < qAtt)) ++earlierOff;   // off: the defender may land first (today)
    }
    CHECK(earlierOff > 0);
    // an infantry type 2 (soldier on soldier, unplaced, the charge on) keeps the order too
    {
        Clips c1;
        CombatResult r = choreograph(melee(40, 60), unit(0, 1, {soldier("A", 6)}), unit(63, 2, {soldier("D", 6)}), c1,
                                     CombatParams());
        CHECK(r.status.ok() && !r.at_limit);
        const double attFirst = firstHitOf(r, 0, -1), defStrike = firstStrikeOf(r, 63);
        CHECK(attFirst >= 0 && (defStrike < 0 || defStrike + 1e-9 >= attFirst));
    }
    // not type 2: an archer defender answers as before, the same with both knobs on and off
    CombatParams all, none;
    none.rush_ride_through = false;
    none.defender_waits_first_landing = false;
    Clips c3, c4;
    CombatResult a = choreograph(melee(10, 60), unit(0, 1, {soldier("A", 6)}), unit(63, 2, {archer("R", 6)}), c3, all);
    CombatResult b = choreograph(melee(10, 60), unit(0, 1, {soldier("A", 6)}), unit(63, 2, {archer("R", 6)}), c4, none);
    CHECK(a.status.ok() && b.status.ok());
    CHECK_EQ(dump(a), dump(b));
}

// 5059 (CombatParams::victory_needs_word, unit-combat-server.md 18.36): stock takes victory only for a member whose
// EnableActions carry the word Victory; no VP member carries it, so stock plays no victory in VP. On (the default): a
// kill by members without the word draws no victory at all, every survivor ends Done; with the word about three in four
// as before. Off (the rule before 5059): the machine's 1800 alone, about three in four without the word. The knob changes
// nothing for a member with the word: on and off give the same fight byte for byte, and off with or without the word too.
C5R_TEST(a_victory_needs_the_enable_word) {
    CHECK(CombatParams().victory_needs_word);   // the default (lead-0042 GO #11696)
    long doneOn = 0, wonOn = 0, wonWord = 0, wonOff = 0, endsOff = 0;
    for (uint64_t s = 0; s < 300; ++s) {
        CombatParams on, off;
        on.charge_any = off.charge_any = false;   // the attackers keep 1600 / 1000 as their last action (as the 3-in-4 test)
        on.seed = off.seed = s;
        off.victory_needs_word = false;
        Clips c1, c2, c3, c4;
        CombatResult a = choreograph(melee(3, 100), unit(0, 1, {soldier("W", 4)}), unit(63, 2, {soldier("W", 3)}), c1, on);
        CombatResult b = choreograph(melee(3, 100), unit(0, 1, {soldier("W", 4)}), unit(63, 2, {soldier("W", 3)}), c2, off);
        CombatResult w = choreograph(melee(3, 100), unit(0, 1, {withVictoryWord(soldier("W", 4))}),
                                     unit(63, 2, {withVictoryWord(soldier("W", 3))}), c3, on);
        CombatResult wo = choreograph(melee(3, 100), unit(0, 1, {withVictoryWord(soldier("W", 4))}),
                                      unit(63, 2, {withVictoryWord(soldier("W", 3))}), c4, off);
        CHECK(a.status.ok() && b.status.ok() && w.status.ok() && wo.status.ok());
        CHECK(a.defender.killed && b.defender.killed);
        CHECK_EQ(count(a, 0, FigState::Victory) + count(a, 63, FigState::Victory), 0u);
        doneOn += static_cast<long>(count(a, 0, FigState::Done));
        wonOn += static_cast<long>(count(a, 0, FigState::Victory));
        wonWord += static_cast<long>(count(w, 0, FigState::Victory));
        wonOff += static_cast<long>(count(b, 0, FigState::Victory));
        endsOff += static_cast<long>(count(b, 0, FigState::Victory) + count(b, 0, FigState::Done));
        // the knob changes nothing for a member with the word, and off is the same with or without the word
        CHECK_EQ(dump(w), dump(wo));
        CHECK_EQ(dump(b), dump(wo));
    }
    CHECK_EQ(wonOn, 0L);
    CHECK_EQ(doneOn, 1200L);   // 4 attackers x 300 combats, each ends once, none in victory
    CHECK_EQ(endsOff, 1200L);
    const double pp = 0.74, sd = 3.2905 * std::sqrt(pp * (1 - pp) / 1200.0);
    CHECK(std::fabs(wonWord / 1200.0 - pp) <= sd);
    CHECK(std::fabs(wonOff / 1200.0 - pp) <= sd);
    // an attacker that wins with charge_any on (the default): no victory without the word either
    for (uint64_t s = 0; s < 40; ++s) {
        CombatParams on;
        on.seed = s;
        Clips c;
        CombatResult r = choreograph(melee(3, 100), unit(0, 1, {soldier("W", 4)}), unit(63, 2, {soldier("W", 3)}), c, on);
        CHECK(r.status.ok());
        CHECK_EQ(count(r, 0, FigState::Victory) + count(r, 63, FigState::Victory), 0u);
    }
}

// 5067 S1 (CombatParams::type2_phase2, unit-combat-server.md 18.29.3): stock starts a type 2 fight's charge only after its
// phase 2, 0.665 s [L W91 n 22], the defender's figures in 0xF meanwhile. On: no attacking figure requests a movement
// (1120 / 1400 / 1450) before type2_phase2_s, every defender figure with Walk and a 1450 clip requests 1450 (Turn) at the
// start, nothing of the defender strikes before the phase's end, and the fight ends later. Off (the default until the
// MC's word): the attackers move at the first step, as before 5067; the phase's length is not read. A defender without a
// 1450 clip waits with no stance. Not type 2 (an archer defender): the same fight on and off.
C5R_TEST(a_type_2_fight_waits_for_stock_s_phase_2_before_the_charge) {
    CombatParams off;
    CHECK(!off.type2_phase2);   // off until the MC's word (lead-0042 #12649)
    CHECK_NEAR(off.type2_phase2_s, 0.665, 1e-9);
    CombatParams on = off;
    on.type2_phase2 = true;
    auto firstMove = [](const CombatResult& r, int32_t player) {
        for (auto& s : r.steps)
            if (s.player == player && (s.code == 1120 || s.code == 1400 || s.code == 1450)) return s.time;
        return -1.0;
    };
    auto stancesAt = [](const CombatResult& r, int32_t player, double t) {
        size_t n = 0;
        for (auto& s : r.steps)
            if (s.player == player && s.state == FigState::Turn && s.code == 1450 && s.time <= t + 1e-9) ++n;
        return n;
    };
    for (uint64_t seed = 1; seed <= 4; ++seed) {
        on.seed = off.seed = seed;
        Clips c1, c2;
        c1.t[1450] = c2.t[1450] = Clips::timing(0.5f, {});
        CombatResult r = choreograph(melee(10, 60), riders(), spearmen(soldier("S", 8)), c1, on);
        CombatResult q = choreograph(melee(10, 60), riders(), spearmen(soldier("S", 8)), c2, off);
        CHECK(r.status.ok() && q.status.ok() && !r.at_limit && !q.at_limit);
        const double mOn = firstMove(r, 0), mOff = firstMove(q, 0);
        CHECK(mOff >= 0 && mOff < kH);                                    // off: the riders charge at once
        CHECK(mOn + 1e-9 >= on.type2_phase2_s && mOn < on.type2_phase2_s + kH + 1e-9);   // on: at the phase's end
        CHECK_EQ(stancesAt(r, 63, 0.0), static_cast<size_t>(8));          // every Spearman figure in the stance at once
        CHECK_EQ(stancesAt(q, 63, 100.0), static_cast<size_t>(0));
        const double dStrike = firstStrikeOf(r, 63);
        CHECK(dStrike < 0 || dStrike + 1e-9 >= on.type2_phase2_s);
        CHECK(r.end > q.end);
        CHECK_EQ(r.defender.died, q.defender.died);
        CHECK_EQ(r.attacker.died, q.attacker.died);
    }
    // off: the phase's length is not read (the fight before 5067, byte for byte)
    {
        CombatParams off2 = off;
        off2.type2_phase2_s = 3.0;
        Clips c1, c2;
        c1.t[1450] = c2.t[1450] = Clips::timing(0.5f, {});
        CHECK_EQ(dump(choreograph(melee(10, 60), riders(), spearmen(soldier("S", 8)), c1, off)),
                 dump(choreograph(melee(10, 60), riders(), spearmen(soldier("S", 8)), c2, off2)));
    }
    // no 1450 clip: the defender waits through the phase with no stance; the riders still wait for its end
    {
        Clips c1;
        CombatResult r = choreograph(melee(10, 60), riders(), spearmen(soldier("S", 8)), c1, on);
        CHECK(r.status.ok());
        CHECK_EQ(stancesAt(r, 63, 100.0), static_cast<size_t>(0));
        CHECK(firstMove(r, 0) + 1e-9 >= on.type2_phase2_s);
    }
    // an infantry type 2 (soldier on soldier, unplaced) waits too
    {
        Clips c1;
        c1.t[1450] = Clips::timing(0.5f, {});
        CombatResult r = choreograph(melee(40, 60), unit(0, 1, {soldier("A", 6)}), unit(63, 2, {soldier("D", 6)}), c1, on);
        CHECK(r.status.ok() && !r.at_limit);
        CHECK(firstMove(r, 0) + 1e-9 >= on.type2_phase2_s);
    }
    // not type 2: an archer defender's fight is the same on and off
    Clips c3, c4;
    c3.t[1450] = c4.t[1450] = Clips::timing(0.5f, {});
    CombatResult a = choreograph(melee(10, 60), unit(0, 1, {soldier("A", 6)}), unit(63, 2, {archer("R", 6)}), c3, on);
    CombatResult b = choreograph(melee(10, 60), unit(0, 1, {soldier("A", 6)}), unit(63, 2, {archer("R", 6)}), c4, off);
    CHECK(a.status.ok() && b.status.ok());
    CHECK_EQ(dump(a), dump(b));
}

// 5061 (CombatParams::defender_step, unit-combat-server.md 18.45): stock's type 2 defender steps in at the attacker's first
// landing [L W91 per figure: 8-9 of 12 figures, each run ending 16.8 units from the nearest attacker figure]. On (the
// default): the defender's figures make approaches or charges, none before the attacker's first landing, each ending
// within the two AttackRadius values (8 + 8) of an attacker figure, figures that never strike among them, and those that
// moved walk home; the deaths are the knob's off arm's. Off (the rule before 5061): no defender approach or charge, and
// defender_step_slack is not read. A rush defender, a defender with a ranged member (not type 2) and an unplaced fight
// are the same on and off.
namespace {
CombatUnitFigures footAttackers() {
    return placed(0, 1, soldier("A", 6), {{0, 0}, {0, 8}, {0, 16}, {0, 24}, {0, 32}, {0, 40}});
}
CombatUnitFigures footDefenders(const CombatMemberArt& m) {
    return placed(63, 2, m, {{64, 0}, {64, 10}, {64, 20}, {64, 30}, {64, 40}, {84, 5}, {84, 15}, {84, 25}, {84, 35}});
}
// where each figure of `player` stands at t: the end of its last move started at or before t, else its start
void standAt(const CombatResult& r, const CombatUnitFigures& u, double t, std::vector<std::pair<double, double>>& at) {
    at.clear();
    for (size_t i = 0; i < u.x.size(); ++i) at.push_back(std::make_pair(u.x[i], u.y[i]));
    for (auto& m : r.moves)
        if (m.player == u.player && m.t0 <= t + 1e-9 && m.figure < at.size()) at[m.figure] = std::make_pair(m.x1, m.y1);
}
bool isStepMove(const CombatResult& r, const FigureMove& m) {
    for (auto& s : r.steps)
        if (s.player == m.player && s.figure == m.figure && std::fabs(s.time - m.t0) < 1e-9 &&
            (s.state == FigState::Approach || s.state == FigState::Charge))
            return true;
    return false;
}
}  // namespace

C5R_TEST(a_type_2_defender_steps_in_at_the_first_landing) {
    CombatParams on;
    CHECK(on.defender_step);   // on by default (lead-0042 #13806)
    CHECK_NEAR(on.defender_step_slack, 1.0, 1e-9);
    // 5596: (b) is measured on 5061's fight, where the strikers aim at the doomed front figures; with striker_own_target
    // the struck figures differ and every stepping figure of this layout strikes, so the rule before 5596 is pinned
    on.striker_own_target = false;   // 5596-knob
    CombatParams off = on;
    off.defender_step = false;
    size_t movers = 0, nonStrikers = 0, walks = 0;
    for (uint64_t seed = 1; seed <= 4; ++seed) {
        on.seed = off.seed = seed;
        Clips c1, c2;
        const CombatUnitFigures A = footAttackers(), D = footDefenders(soldier("D", 9));
        CombatResult r = choreograph(melee(30, 60), A, D, c1, on);
        CombatResult q = choreograph(melee(30, 60), A, D, c2, off);
        CHECK(r.status.ok() && q.status.ok() && !r.at_limit && !q.at_limit);
        const double firstLanding = firstHitOf(r, 0, -1);
        CHECK(firstLanding > 0);
        std::set<uint16_t> moved, struck;
        for (auto& s : r.steps)
            if (s.player == 63 && s.state == FigState::Strike) struck.insert(s.figure);
        for (auto& m : r.moves) {
            if (m.player != 63 || !isStepMove(r, m)) continue;
            moved.insert(m.figure);
            CHECK(m.t0 + 1e-9 >= firstLanding);   // phase 4: not before the attacker's first landing
            std::vector<std::pair<double, double>> at;
            standAt(r, A, m.t0, at);
            double nearest = 1e30;
            for (auto& p : at) nearest = std::min(nearest, std::hypot(p.first - m.x1, p.second - m.y1));
            CHECK(nearest <= 16.0 + 1e-3);   // within the two AttackRadius values of an attacker figure
        }
        CHECK(!moved.empty());
        movers += moved.size();
        for (uint16_t f : moved)
            if (!struck.count(f)) ++nonStrikers;
        // the walk home takes the stepped figures back (4742's walk_home, on by default)
        for (auto& s : r.steps)
            if (s.player == 63 && s.state == FigState::Done && s.code == 1400 && moved.count(s.figure)) ++walks;
        // off: the defender never approaches or charges (it strikes from where it stands)
        for (auto& s : q.steps)
            CHECK(!(s.player == 63 && (s.state == FigState::Approach || s.state == FigState::Charge)));
        CHECK_EQ(r.defender.died, q.defender.died);
        CHECK_EQ(r.attacker.died, q.attacker.died);
    }
    CHECK(movers > 4);
    CHECK(nonStrikers > 0);   // (b): figures without a strike to hold step in too
    CHECK(walks > 0);
    // off: the slack is not read (the fight before 5061, byte for byte)
    {
        CombatParams off2 = off;
        off2.defender_step_slack = 9.0f;
        Clips c1, c2;
        CHECK_EQ(dump(choreograph(melee(30, 60), footAttackers(), footDefenders(soldier("D", 9)), c1, off)),
                 dump(choreograph(melee(30, 60), footAttackers(), footDefenders(soldier("D", 9)), c2, off2)));
    }
    // a rush defender, a defender with a ranged member (not type 2) and the fight without positions: on equals off
    {
        CombatMemberArt rush = soldier("D", 9);
        rush.rush = true;
        Clips c1, c2, c3, c4, c5, c6;
        CHECK_EQ(dump(choreograph(melee(30, 60), footAttackers(), footDefenders(rush), c1, on)),
                 dump(choreograph(melee(30, 60), footAttackers(), footDefenders(rush), c2, off)));
        CHECK_EQ(dump(choreograph(melee(30, 60), footAttackers(), footDefenders(archer("R", 9)), c3, on)),
                 dump(choreograph(melee(30, 60), footAttackers(), footDefenders(archer("R", 9)), c4, off)));
        CHECK_EQ(dump(choreograph(melee(30, 60), unit(0, 1, {soldier("A", 6)}), unit(63, 2, {soldier("D", 9)}), c5, on)),
                 dump(choreograph(melee(30, 60), unit(0, 1, {soldier("A", 6)}), unit(63, 2, {soldier("D", 9)}), c6, off)));
    }
}

// 5073 (CombatParams::rush_defender_makes_way; ticket 5073 Design 1-10): stock's defender of a mounted attack makes way in
// phase 3, as the riders start their charge [L W91: 2-4 runners per fight, every planned death but one in 1280]. On (the
// default): before the attacker's first landing some figures that do not die run toward the attacker (a forward run),
// no figure that dies moves before it, some figures that die take bombard defend (Defend) before it, the lowest-index one
// of them not; the deaths are the off arm's. Off (the rule before 5073): no defender move and no Defend before the first
// landing, and rush_defender_makes_way_stop / _min are not read. A foot attack's fight is the same on and off.
namespace {
CombatUnitFigures fiveRiders() {
    return placed(0, 1, rider("K", 5), {{0, 0}, {0, 10}, {0, 20}, {0, 30}, {0, 40}});
}
CombatUnitFigures twelveSpearmen() {   // figures 0-3 at the back (x 120), 8-11 in front (x 100): LastFirst dooms the front
    std::vector<std::pair<int, int>> at;
    for (int x : {120, 110, 100})
        for (int y : {5, 15, 25, 35}) at.push_back(std::make_pair(x, y));
    return placed(63, 2, soldier("S", 12), at);
}
}  // namespace

C5R_TEST(a_mounted_attacks_defender_makes_way_in_phase_3) {
    CombatParams on;
    CHECK(on.rush_defender_makes_way);   // on by default (D255: a parity fix)
    CHECK_NEAR(on.rush_defender_makes_way_stop, 14.0, 1e-6);   // 5073 step 2d: the live-facing pick (W201)
    CHECK_EQ(on.rush_defender_makes_way_match, 1);
    CHECK_EQ(on.rush_defender_makes_way_same_side, 1);
    CHECK_NEAR(on.rush_defender_makes_way_ahead, -1.0, 1e-6);
    CHECK_NEAR(on.rush_defender_makes_way_max, 19.5, 1e-6);
    on.rider_line_slots = false;   // 5073 (b)'s marks by LastFirst order (5088 F4 marks by path: its own test)
    CombatParams off = on;
    off.rush_defender_makes_way = false;
    size_t runners = 0, marked = 0;
    for (uint64_t seed = 1; seed <= 4; ++seed) {
        on.seed = off.seed = seed;
        Clips c1, c2;
        const CombatUnitFigures A = fiveRiders(), D = twelveSpearmen();
        CombatResult r = choreograph(melee(40, 60), A, D, c1, on);
        CombatResult q = choreograph(melee(40, 60), A, D, c2, off);
        CHECK(r.status.ok() && q.status.ok() && !r.at_limit && !q.at_limit);
        const double firstLanding = firstHitOf(r, 0, -1), qFirst = firstHitOf(q, 0, -1);
        CHECK(firstLanding > 0 && qFirst > 0);
        std::set<uint16_t> died, defended;
        for (auto& s : r.steps)
            if (s.player == 63 && s.state == FigState::Dying) died.insert(s.figure);
        CHECK(!died.empty());
        for (auto& s : r.steps)
            if (s.player == 63 && s.state == FigState::Defend && s.time < firstLanding - 1e-9) defended.insert(s.figure);
        size_t run = 0;
        for (auto& m : r.moves) {
            if (m.player != 63 || m.turn || !(m.t0 < firstLanding - 1e-9)) continue;
            CHECK(!died.count(m.figure));   // a figure that dies (a rider's target) never moves before the first landing
            CHECK(m.x1 < m.x0);             // toward the attacker (the riders stand at x 0)
            CHECK(std::hypot(m.x1 - m.x0, m.y1 - m.y0) <= on.rush_defender_makes_way_max + 1e-3);   // the cut (W198)
            ++run;
        }
        CHECK(run > 0);
        runners += run;
        CHECK(!defended.empty());
        for (uint16_t f : defended) {
            CHECK(died.count(f));   // only planned deaths take 1280
        }
        uint16_t lowest = 0xFFFF;
        for (uint16_t f : died) lowest = std::min(lowest, f);
        CHECK(!defended.count(lowest));   // the last by LastFirst order is not marked
        marked += defended.size();
        // off: the defender stands until the first landing, as before 5073
        for (auto& m : q.moves) {
            CHECK(!(m.player == 63 && !m.turn && m.t0 < qFirst - 1e-9));
        }
        for (auto& s : q.steps) {
            CHECK(!(s.player == 63 && s.state == FigState::Defend && s.time < qFirst - 1e-9));
        }
        CHECK_EQ(r.defender.died, q.defender.died);
        CHECK_EQ(r.attacker.died, q.attacker.died);
    }
    CHECK(runners >= 4);
    CHECK(marked >= 4);
    // off: the stop and the minimum are not read (the fight before 5073, byte for byte)
    {
        CombatParams off2 = off;
        off2.rush_defender_makes_way_stop = 0.0f;
        off2.rush_defender_makes_way_min = 50.0f;
        off2.rush_defender_makes_way_match = 2;   // W198: the calibration's knobs are not read either
        off2.rush_defender_makes_way_ahead = 30.0f;
        off2.rush_defender_makes_way_same_side = 1;
        off2.rush_defender_makes_way_max = 0.5f;
        Clips c1, c2;
        CHECK_EQ(dump(choreograph(melee(40, 60), fiveRiders(), twelveSpearmen(), c1, off)),
                 dump(choreograph(melee(40, 60), fiveRiders(), twelveSpearmen(), c2, off2)));
    }
    // a foot attack's type 2 fight (5061's figures) is the same on and off
    {
        Clips c1, c2;
        CHECK_EQ(dump(choreograph(melee(30, 60), footAttackers(), footDefenders(soldier("D", 9)), c1, on)),
                 dump(choreograph(melee(30, 60), footAttackers(), footDefenders(soldier("D", 9)), c2, off)));
    }
}

// 5073 step 2d (W201, ticket 5073; unit-combat-server.md 18.55): the defender's figures on the live facings. In the 4779
// sessions every unit is created at facing 2, so the defender stands 120 degrees off its attacker, and its figures start
// where stock's do per index within about 1.5 units [L W91 p3layout against trigger_scene --attacker-turn 1
// --defender-turn 4]. The twelve starts below are route S's wh_knight starts there (attack frame: forward to the attacker,
// left of forward), placed with the riders at x 0, so forward is -x and left is -y. Stock runs 2-4 figures per such fight
// [L W91]; W198's defaults (own index, stop 20, no side test) ran 6 here (W200's live row). On (the defaults): 2-4 runners,
// each toward the attacker or across, none of them a planned death, deaths as the off arm's, every run within the cut.
namespace {
CombatUnitFigures liveFacingSpearmen() {
    // route S's starts at the live facings, (forward, left) per figure 0-11, from trigger_scene's makeway_move lines
    const double s[12][2] = {{-10.0, 8.9}, {-1.6, 13.5}, {-19.8, 1.5}, {10.3, 17.1}, {-5.5, -1.9}, {4.7, 2.6},
                             {-14.2, -8.6}, {15.0, 7.6}, {0.8, -11.8}, {9.8, -6.7}, {-9.4, -18.5}, {20.0, -3.5}};
    std::vector<std::pair<int, int>> at;
    for (auto& p : s)
        at.push_back(std::make_pair(static_cast<int>(std::lround(110 - p[0])), static_cast<int>(std::lround(20 - p[1]))));
    return placed(63, 2, soldier("S", 12), at);
}
}  // namespace

namespace {
// the phase-3 runs (run > 2 units, as W91's sampler counts them) of the defender before the attacker's first landing
std::set<uint16_t> liveFacingRunners(const CombatParams& p, bool checkEach) {
    Clips c;
    CombatResult r = choreograph(melee(20, 36), fiveRiders(), liveFacingSpearmen(), c, p);
    CHECK(r.status.ok() && !r.at_limit);
    const double firstLanding = firstHitOf(r, 0, -1);
    CHECK(firstLanding > 0);
    std::set<uint16_t> died, ran;
    for (auto& s : r.steps)
        if (s.player == 63 && s.state == FigState::Dying) died.insert(s.figure);
    for (auto& m : r.moves) {
        if (m.player != 63 || m.turn || !(m.t0 < firstLanding - 1e-9)) continue;
        const double len = std::hypot(m.x1 - m.x0, m.y1 - m.y0);
        if (checkEach) {
            CHECK(!died.count(m.figure));
            CHECK(len <= p.rush_defender_makes_way_max + 1e-3);
            CHECK(m.x1 < m.x0 + 1.5);   // toward the attacker, or across (the -1 margin; stock's short runs)
        }
        if (len > 2.0) ran.insert(m.figure);
    }
    return ran;
}
}  // namespace

C5R_TEST(a_mounted_attacks_defender_makes_way_on_the_live_facings) {
    CombatParams on;
    on.rider_line_slots = false;   // 5073's calibration on LastFirst's marks (5088 F4's runners: its own test)
    CombatParams off = on;
    off.rush_defender_makes_way = false;
    for (uint64_t seed = 1; seed <= 4; ++seed) {
        on.seed = off.seed = seed;
        const std::set<uint16_t> ran = liveFacingRunners(on, true);
        CHECK(ran.size() >= 2 && ran.size() <= 4);   // stock: 2-4 per fight [L W91]
        Clips c1, c2;
        CombatResult r = choreograph(melee(20, 36), fiveRiders(), liveFacingSpearmen(), c1, on);
        CombatResult q = choreograph(melee(20, 36), fiveRiders(), liveFacingSpearmen(), c2, off);
        CHECK_EQ(r.defender.died, q.defender.died);
        CHECK_EQ(r.attacker.died, q.attacker.died);
    }
    // the regression: W198's step 2b pick (same side 0, ahead 0, stop 20) runs more than stock's 4 here (6 in W200's
    // live row and trigger_scene); the case fails on those defaults
    CombatParams w198 = on;
    w198.rush_defender_makes_way_same_side = 0;
    w198.rush_defender_makes_way_ahead = 0.0f;
    w198.rush_defender_makes_way_stop = 20.0f;
    w198.seed = 1;
    CHECK(liveFacingRunners(w198, false).size() > 4);
}

// 5068 (CombatParams::attacker_step, unit-combat-server.md 18.49): in stock's type 2 phase 3 all 12 attacking figures
// charge [L W91 per figure: 144 of 144 enter 0xC at the phase-3 start; those without a strike stand about one rank behind
// the strikers at the first landing and close to the reach in phase 4]. On (the default): every attacking figure moves
// before the first landing; each step without a target begun before it ends at the two AttackRadius values plus
// attacker_step_rank (8 + 8 + 10) of the nearest standing defender figure, no such step begins in the
// attacker_step_close_wait after it, and some step after that ends within the reach itself; the deaths are the off arm's.
// Off (the rule before 5068): no attacker move without a target, fewer movers before the first landing, and
// attacker_step_rank, attacker_step_slack and attacker_step_close_wait are not read. A rush attacker, a defender with a ranged member (not type 2) and
// the fight without positions are the same on and off.
namespace {
CombatUnitFigures twelveAttackers() {
    std::vector<std::pair<int, int>> at;
    for (int x : {0, -10, -20})
        for (int y : {0, 10, 20, 30}) at.push_back(std::make_pair(x, y));
    return placed(0, 1, soldier("A", 12), at);
}
bool isTargetlessStep(const CombatResult& r, const FigureMove& m) {
    for (auto& s : r.steps)
        if (s.player == m.player && s.figure == m.figure && std::fabs(s.time - m.t0) < 1e-9 &&
            (s.state == FigState::Approach || s.state == FigState::Charge) && s.target_player < 0)
            return true;
    return false;
}
}  // namespace

C5R_TEST(a_type_2_attacker_s_figures_all_charge_in_phase_3) {
    CombatParams on;
    CHECK(on.attacker_step);   // on by default (lead-0042 #17621)
    CHECK_NEAR(on.attacker_step_rank, 10.0, 1e-9);
    CHECK_NEAR(on.attacker_step_slack, 1.0, 1e-9);
    CHECK_NEAR(on.attacker_step_close_wait, 0.1, 1e-6);
    // 0883: 5068's close-in to the reach, without the rank hold (in this grid the hold keeps every close-in a rank short;
    // a_type_2_attacker_keeps_its_rank_when_it_closes_in checks the hold)
    on.attacker_step_hold = false;
    CombatParams off = on;
    off.attacker_step = false;
    size_t closeIns = 0;
    for (uint64_t seed = 1; seed <= 4; ++seed) {
        on.seed = off.seed = seed;
        Clips c1, c2;
        const CombatUnitFigures A = twelveAttackers(), D = footDefenders(soldier("D", 9));
        CombatResult r = choreograph(melee(30, 60), A, D, c1, on);
        CombatResult q = choreograph(melee(30, 60), A, D, c2, off);
        CHECK(r.status.ok() && q.status.ok() && !r.at_limit && !q.at_limit);
        const double landing = firstHitOf(r, 0, -1), landingOff = firstHitOf(q, 0, -1);
        CHECK(landing > 0 && landingOff > 0);
        std::set<uint16_t> early, earlyOff;
        for (auto& m : r.moves)
            if (m.player == 0 && m.t0 < landing - 1e-9) early.insert(m.figure);
        for (auto& m : q.moves)
            if (m.player == 0 && m.t0 < landingOff - 1e-9) earlyOff.insert(m.figure);
        CHECK_EQ(early.size(), A.x.size());   // every attacking figure charges in phase 3
        CHECK(earlyOff.size() < early.size());   // off: only the figures holding a strike
        size_t steps = 0;
        for (auto& m : r.moves) {
            if (m.player != 0 || !isTargetlessStep(r, m)) continue;
            ++steps;
            std::vector<std::pair<double, double>> at;
            standAt(r, D, m.t0, at);
            double nearest = 1e30;
            for (size_t i = 0; i < at.size(); ++i) nearest = std::min(nearest, std::hypot(at[i].first - m.x1, at[i].second - m.y1));
            if (m.t0 < landing - 1e-9) {
                CHECK(nearest >= 26.0 - 1e-3 && nearest <= 26.0 + 1e-3);   // a rank behind the strikers' reach
                continue;
            }
            CHECK(m.t0 + 1e-6 >= landing + on.attacker_step_close_wait);   // the close-in waits for the defender
            if (nearest <= 16.0 + 1e-3) {
                ++closeIns;   // phase 4: up to the reach
            }
        }
        CHECK(steps > 0);
        for (auto& m : q.moves) CHECK(!(m.player == 0 && isTargetlessStep(q, m)));   // off: no step without a target
        CHECK_EQ(r.defender.died, q.defender.died);
        CHECK_EQ(r.attacker.died, q.attacker.died);
    }
    CHECK(closeIns > 0);
    // off: the rank and the slack are not read (the fight before 5068, byte for byte)
    {
        CombatParams off2 = off;
        off2.attacker_step_rank = 3.0f;
        off2.attacker_step_slack = 9.0f;
        off2.attacker_step_close_wait = 2.0f;
        Clips c1, c2;
        CHECK_EQ(dump(choreograph(melee(30, 60), twelveAttackers(), footDefenders(soldier("D", 9)), c1, off)),
                 dump(choreograph(melee(30, 60), twelveAttackers(), footDefenders(soldier("D", 9)), c2, off2)));
    }
    // a rush attacker, a defender with a ranged member (not type 2) and the fight without positions: on equals off
    {
        CombatUnitFigures RA = twelveAttackers();
        RA.members[0].rush = true;
        Clips c1, c2, c3, c4, c5, c6;
        CHECK_EQ(dump(choreograph(melee(30, 60), RA, footDefenders(soldier("D", 9)), c1, on)),
                 dump(choreograph(melee(30, 60), RA, footDefenders(soldier("D", 9)), c2, off)));
        CHECK_EQ(dump(choreograph(melee(30, 60), twelveAttackers(), footDefenders(archer("R", 9)), c3, on)),
                 dump(choreograph(melee(30, 60), twelveAttackers(), footDefenders(archer("R", 9)), c4, off)));
        CHECK_EQ(dump(choreograph(melee(30, 60), unit(0, 1, {soldier("A", 12)}), unit(63, 2, {soldier("D", 9)}), c5, on)),
                 dump(choreograph(melee(30, 60), unit(0, 1, {soldier("A", 12)}), unit(63, 2, {soldier("D", 9)}), c6, off)));
    }
}

// 0883 (CombatParams::attacker_step_hold, unit-combat-server.md 18.57): stock's attacking figures keep their ranks when
// they close in after the first landing [L W91: at the walk home 64 of 113 walkers have an own figure about one rank in
// front]. On (the default): fewer figures close in to the reach after the first landing than off, the side's longest
// walk home is shorter over seeds 1-4, and the deaths are the off arm's. Off (the rule before 0883):
// attacker_step_hold_ahead is not read; with attacker_step off the knob is not read either.
C5R_TEST(a_type_2_attacker_keeps_its_rank_when_it_closes_in) {
    CombatParams on;
    CHECK(on.attacker_step_hold);   // on by default
    CHECK_NEAR(on.attacker_step_hold_ahead, 14.0, 1e-6);
    CombatParams off = on;
    off.attacker_step_hold = false;
    auto longestWalk = [](const CombatResult& x) {
        double w = 0;
        for (auto& m : x.moves) {
            if (m.player != 0) continue;
            for (auto& s : x.steps)
                if (s.player == 0 && s.figure == m.figure && s.state == FigState::Done && std::fabs(s.time - m.t0) < 1e-9)
                    w = std::max(w, std::hypot(static_cast<double>(m.x1) - m.x0, static_cast<double>(m.y1) - m.y0));
        }
        return w;
    };
    size_t closeOn = 0, closeOff = 0;
    double longOn = 0, longOff = 0;
    for (uint64_t seed = 1; seed <= 4; ++seed) {
        on.seed = off.seed = seed;
        Clips c1, c2;
        const CombatUnitFigures A = twelveAttackers(), D = footDefenders(soldier("D", 9));
        CombatResult r = choreograph(melee(30, 60), A, D, c1, on);
        CombatResult q = choreograph(melee(30, 60), A, D, c2, off);
        CHECK(r.status.ok() && q.status.ok() && !r.at_limit && !q.at_limit);
        CHECK_EQ(r.defender.died, q.defender.died);
        CHECK_EQ(r.attacker.died, q.attacker.died);
        for (int arm = 0; arm < 2; ++arm) {
            const CombatResult& x = arm ? q : r;
            const double landing = firstHitOf(x, 0, -1);
            CHECK(landing > 0);
            for (auto& m : x.moves) {
                if (m.player != 0 || m.t0 < landing - 1e-9 || !isTargetlessStep(x, m)) continue;
                std::vector<std::pair<double, double>> at;
                standAt(x, D, m.t0, at);
                double nearest = 1e30;
                for (auto& p : at) nearest = std::min(nearest, std::hypot(p.first - m.x1, p.second - m.y1));
                if (nearest <= 16.0 + 1e-3) ++(arm ? closeOff : closeOn);
            }
        }
        longOn += longestWalk(r);
        longOff += longestWalk(q);
    }
    if (!(closeOn < closeOff))
        c5r::test::fail(__FILE__, __LINE__, "close-ins on " + std::to_string(closeOn) + ", off " + std::to_string(closeOff));
    if (!(longOn < longOff))
        c5r::test::fail(__FILE__, __LINE__, "longest walks on " + std::to_string(longOn) + ", off " + std::to_string(longOff));
    // off: the distance is not read; attacker_step off: the knob is not read (the fight before 0883, byte for byte)
    {
        CombatParams off2 = off;
        off2.attacker_step_hold_ahead = 50.0f;
        CombatParams s0 = on, s1 = on;
        s0.attacker_step = s1.attacker_step = false;
        s1.attacker_step_hold = false;
        Clips c1, c2, c3, c4;
        CHECK_EQ(dump(choreograph(melee(30, 60), twelveAttackers(), footDefenders(soldier("D", 9)), c1, off)),
                 dump(choreograph(melee(30, 60), twelveAttackers(), footDefenders(soldier("D", 9)), c2, off2)));
        CHECK_EQ(dump(choreograph(melee(30, 60), twelveAttackers(), footDefenders(soldier("D", 9)), c3, s0)),
                 dump(choreograph(melee(30, 60), twelveAttackers(), footDefenders(soldier("D", 9)), c4, s1)));
    }
}

// 5561 (CombatParams::reach_cut_unclaimed, unit-combat-server.md 18.123): stock's melee figure strikes at the two
// AttackRadius values of ITS target and runs past a nearer figure another attacker has claimed [C 18.44; L 5183: 4 of 14
// phase-3 strikes stand 9.4-14.0 from such a figure, each claimed]; route S's melee_reach cut stopped every strike approach
// at the first standing opponent figure, so against a defender with one figure standing out every striker stopped 16 short
// of it. Twelve attackers on a defender of twelve in three columns with its last figure (doomed first by LastFirst) 14
// units out in front, seeds 1-6, before the attacker's first landing. On (the default): some strike approach ends nearer
// than 15.5 to a standing defender figure other than its target (a pass), none ends nearer than 16 to its own target
// minus 0.001, and the deaths are off's. Off (the rule before 5561): no pass. A defender of one figure (nothing to pass), a
// rush attacker and melee_reach off are the same on and off, byte for byte. Fails on the code before 5561 (no knob; and
// with it removed from the case, no pass).
namespace {
CombatUnitFigures cornerDefenders() {
    std::vector<std::pair<int, int>> at;
    for (int x : {64, 74, 84})
        for (int y : {0, 10, 20})
            if (!(x == 84 && y == 20)) at.push_back(std::make_pair(x, y));
    at.push_back(std::make_pair(84, 30));
    at.push_back(std::make_pair(74, 30));
    at.push_back(std::make_pair(64, 30));
    at.push_back(std::make_pair(50, 15));   // the corner: the last index, doomed first
    return placed(63, 2, soldier("D", 12), at);
}
// strike approaches (a move with a target) of player 0 begun before `before`: passes (an end nearer than 15.5 to a standing
// defender figure other than its target) and the least distance of an end to its own target
void passes(const CombatResult& r, const CombatUnitFigures& D, double before, size_t& n, double& own) {
    n = 0;
    own = 1e30;
    for (auto& m : r.moves) {
        if (m.player != 0 || m.t0 >= before - 1e-9) continue;
        int target = -1;
        for (auto& s : r.steps)
            if (s.player == 0 && s.figure == m.figure && std::fabs(s.time - m.t0) < 1e-9 &&
                (s.state == FigState::Approach || s.state == FigState::Charge) && s.target_player == 63)
                target = s.target_figure;
        if (target < 0) continue;
        std::vector<std::pair<double, double>> at;
        standAt(r, D, m.t1, at);
        bool pass = false;
        for (size_t i = 0; i < at.size(); ++i) {
            bool down = false;
            for (auto& s : r.steps)
                if (s.player == 63 && s.figure == i && s.time <= m.t1 + 1e-9 &&
                    (s.state == FigState::Dying || s.state == FigState::Removed))
                    down = true;
            const double d = std::hypot(at[i].first - m.x1, at[i].second - m.y1);
            if (static_cast<int>(i) == target) own = std::min(own, d);
            else if (!down && d < 15.5) pass = true;
        }
        if (pass) ++n;
    }
}
}  // namespace

C5R_TEST(a_striker_runs_past_a_claimed_figure_to_its_own_targets_reach) {
    CombatParams on;
    CHECK(on.reach_cut_unclaimed);   // on by default (a parity fix, D255) 5561-knob
    on.striker_own_target = false;   // 5596: its rule alone (5596's own target runs past every figure) 5596-knob
    CombatParams off = on;
    off.reach_cut_unclaimed = false;   // 5561-knob
    size_t passOn = 0, passOff = 0;
    for (uint64_t seed = 1; seed <= 6; ++seed) {
        on.seed = off.seed = seed;
        Clips c1, c2;
        const CombatUnitFigures A = twelveAttackers(), D = cornerDefenders();
        CombatResult r = choreograph(melee(30, 60), A, D, c1, on);
        CombatResult q = choreograph(melee(30, 60), A, D, c2, off);
        CHECK(r.status.ok() && q.status.ok() && !r.at_limit && !q.at_limit);
        CHECK_EQ(r.defender.died, q.defender.died);
        CHECK_EQ(r.attacker.died, q.attacker.died);
        size_t n = 0, n0 = 0;
        double own = 0, own0 = 0;
        passes(r, D, firstHitOf(r, 0, -1), n, own);
        passes(q, D, firstHitOf(q, 0, -1), n0, own0);
        CHECK(own >= 16.0 - 1e-3);   // never inside its own target's reach
        CHECK_EQ(n0, 0u);            // off: every approach is cut at the first standing figure
        passOn += n;
        passOff += n0;
        std::printf("5561 seed %llu: passes on %zu off %zu, own-target distance min %.2f (off %.2f)\n",
                    static_cast<unsigned long long>(seed), n, n0, own, own0);
    }
    if (!(passOn > 0))
        c5r::test::fail(__FILE__, __LINE__, "no strike approach ran past a claimed figure (off " + std::to_string(passOff) + ")");
    // no pass possible, or the rule not read: on equals off byte for byte
    {
        Clips c1, c2, c3, c4, c5, c6;
        const CombatUnitFigures one = placed(63, 2, soldier("D", 1), {{64, 15}});
        CHECK_EQ(dump(choreograph(melee(30, 60), twelveAttackers(), one, c1, on)),
                 dump(choreograph(melee(30, 60), twelveAttackers(), one, c2, off)));
        CombatUnitFigures RA = twelveAttackers();
        RA.members[0].rush = true;
        CHECK_EQ(dump(choreograph(melee(30, 60), RA, cornerDefenders(), c3, on)),
                 dump(choreograph(melee(30, 60), RA, cornerDefenders(), c4, off)));
        CombatParams on2 = on, off2 = off;
        on2.melee_reach = off2.melee_reach = false;
        CHECK_EQ(dump(choreograph(melee(30, 60), twelveAttackers(), cornerDefenders(), c5, on2)),
                 dump(choreograph(melee(30, 60), twelveAttackers(), cornerDefenders(), c6, off2)));
    }
}

// 5596 (CombatParams::striker_own_target, unit-combat-server.md 18.125): stock's striker reaches its OWN target [L 5183:
// 27 of 27 phase-3 strikes within the two AttackRadius values of the figure they aim at, 9 of them nearer to another
// standing figure], the chooser's nearest standing figure not yet claimed (18.44 [C]; the first striker of each fight
// [L 6 of 6]), and the struck figure dies [L 26 of 27]. Route S aimed at a doomed figure (LastFirst: the last indices, the
// rear) and melee_reach cut the run at the first figure it reached, so against a defender turned away every striker
// stopped 16 from a corner figure that was nobody's target. Twelve attackers on twelve defenders in three columns with an
// undoomed corner figure (index 1; index 0 is the protected survivor) 14 units out in front, seeds 1-6, the strike
// approaches before the attacker's first landing. On (the default): each ends at its own target's reach (16, within
// 0.001), the first aims at the nearest standing defender figure, every death an attacking figure's hit causes is the
// figure that figure strikes at, and the deaths are off's. Off (the rule before 5596): some approach ends farther than
// 16.5 from its own target. A defender of one figure, a rush attacker and melee_reach off are the same on and off, byte
// for byte. Fails on the code before 5596 (no knob: every approach is cut at the corner).
namespace {
CombatUnitFigures turnedDefenders() {
    std::vector<std::pair<int, int>> at;
    at.push_back(std::make_pair(64, 0));
    at.push_back(std::make_pair(50, 15));   // the corner: not doomed (LastFirst dooms the last indices)
    for (int x : {64, 74, 84})
        for (int y : {0, 10, 20, 30})
            if (!(x == 64 && y == 0) && !(x == 84 && y == 30)) at.push_back(std::make_pair(x, y));
    return placed(63, 2, soldier("D", 12), at);
}
// the strike approaches (a move with a target) of player 0 begun before `before`: the distance of each end from its own
// target, the first one's target and the nearest standing defender figure at its start
void ownReach(const CombatResult& r, const CombatUnitFigures& D, double before, std::vector<double>& own, int& firstTarget,
              int& firstNearest) {
    own.clear();
    firstTarget = firstNearest = -1;
    double first = 1e30;
    for (auto& m : r.moves) {
        if (m.player != 0 || m.t0 >= before - 1e-9) continue;
        int target = -1;
        for (auto& s : r.steps)
            if (s.player == 0 && s.figure == m.figure && std::fabs(s.time - m.t0) < 1e-9 &&
                (s.state == FigState::Approach || s.state == FigState::Charge) && s.target_player == 63)
                target = s.target_figure;
        if (target < 0) continue;
        std::vector<std::pair<double, double>> at;
        standAt(r, D, m.t1, at);
        own.push_back(std::hypot(at[target].first - m.x1, at[target].second - m.y1));
        if (m.t0 < first - 1e-9) {
            first = m.t0;
            firstTarget = target;
            standAt(r, D, m.t0, at);
            double nd = 1e30;
            for (size_t i = 0; i < at.size(); ++i) {
                const double d = std::hypot(at[i].first - m.x0, at[i].second - m.y0);
                if (d < nd) {
                    nd = d;
                    firstNearest = static_cast<int>(i);
                }
            }
        }
    }
}
// player 0's hits that kill: how many kill a figure other than the one their striker strikes at (its last Strike step)
size_t deathsOffTarget(const CombatResult& r) {
    size_t n = 0;
    for (auto& h : r.hits) {
        if (h.player != 0 || h.result != HitResult::Death || h.area) continue;
        int aimed = -1;
        double at = -1;
        for (auto& s : r.steps)
            if (s.player == 0 && s.figure == h.figure && s.state == FigState::Strike && s.time <= h.time + 1e-9 &&
                s.time >= at && s.target_player == 63) {
                at = s.time;
                aimed = s.target_figure;
            }
        if (aimed >= 0 && aimed != h.target_figure) ++n;
    }
    return n;
}
// 5596 (W357c): route S's Warrior x Spearman fight at kD 0 of 5186's stock geometry (trigger_scene's ws-1-5 runs, GAP
// part 1 2026-12-15): the attackers' first-move starts and the defender's slots (front rank 0-3 at x 243-246, middle 4-7,
// back 8-11 at x 267-269), rounded to whole units
CombatUnitFigures warriorKd0Attackers() {
    return placed(0, 1, soldier("W", 12),
                  {{177, 162}, {176, 171}, {179, 146}, {180, 187}, {191, 159}, {193, 172}, {193, 147}, {192, 186},
                   {206, 161}, {205, 172}, {206, 145}, {208, 184}});
}
CombatUnitFigures warriorKd0Defenders() {
    return placed(63, 2, soldier("S", 12),
                  {{244, 162}, {243, 171}, {245, 150}, {246, 183}, {255, 160}, {256, 172}, {257, 150}, {257, 183},
                   {267, 161}, {267, 172}, {268, 149}, {269, 182}});
}
// a figure's position at `t`: its start, then along each move begun by then
std::pair<double, double> figAt(const CombatResult& r, const CombatUnitFigures& u, size_t fig, double t) {
    std::pair<double, double> p(u.x[fig], u.y[fig]);
    for (auto& m : r.moves) {
        if (m.player != u.player || m.figure != fig || m.t0 > t + 1e-9) continue;
        const double s = t >= m.t1 - 1e-9 || m.t1 <= m.t0 ? 1.0 : (t - m.t0) / (m.t1 - m.t0);
        p = std::make_pair(m.x0 + (m.x1 - m.x0) * s, m.y0 + (m.y1 - m.y0) * s);
    }
    return p;
}
// player 0's strike approaches (a move with a defender target at its start) that pass a standing defender figure other
// than their target closer than 7 units (two MoveRadius values) more than 7 units before their end: path5596.py's count
size_t walkThroughs(const CombatResult& r, const CombatUnitFigures& D, double& minClear) {
    size_t n = 0;
    minClear = 1e30;
    std::map<uint16_t, double> dies;
    for (auto& s : r.steps)
        if (s.player == 63 && (s.state == FigState::Dying || s.state == FigState::Removed) && !dies.count(s.figure))
            dies[s.figure] = s.time;
    for (auto& m : r.moves) {
        if (m.player != 0) continue;
        int target = -1;
        for (auto& s : r.steps)
            if (s.player == 0 && s.figure == m.figure && std::fabs(s.time - m.t0) < 1e-9 &&
                (s.state == FigState::Approach || s.state == FigState::Charge) && s.target_player == 63)
                target = s.target_figure;
        if (target < 0) continue;
        const double len = std::hypot(m.x1 - m.x0, m.y1 - m.y0);
        bool through = false;
        for (int i = 0; i < 25; ++i) {
            const double u = i / 24.0;
            if (len * (1 - u) <= 7.0) break;
            const double t = m.t0 + (m.t1 - m.t0) * u, px = m.x0 + (m.x1 - m.x0) * u, py = m.y0 + (m.y1 - m.y0) * u;
            for (size_t k = 0; k < D.x.size(); ++k) {
                if (static_cast<int>(k) == target || (dies.count(static_cast<uint16_t>(k)) && dies[static_cast<uint16_t>(k)] <= t + 1e-6))
                    continue;
                const std::pair<double, double> q = figAt(r, D, k, t);
                const double d = std::hypot(q.first - px, q.second - py);
                minClear = std::min(minClear, d);
                if (d < 7.0) through = true;
            }
        }
        n += through;
    }
    return n;
}
}  // namespace

C5R_TEST(a_striker_reaches_its_own_target_the_nearest_figure) {
    CombatParams on;
    CHECK(on.striker_own_target);   // on by default (a parity fix, D255) 5596-knob
    CombatParams off = on;
    off.striker_own_target = false;   // 5596-knob
    size_t farOff = 0;
    for (uint64_t seed = 1; seed <= 6; ++seed) {
        on.seed = off.seed = seed;
        Clips c1, c2;
        const CombatUnitFigures A = twelveAttackers(), D = turnedDefenders();
        CombatResult r = choreograph(melee(30, 60), A, D, c1, on);
        CombatResult q = choreograph(melee(30, 60), A, D, c2, off);
        CHECK(r.status.ok() && q.status.ok() && !r.at_limit && !q.at_limit);
        CHECK_EQ(r.defender.died, q.defender.died);
        CHECK_EQ(r.attacker.died, q.attacker.died);
        std::vector<double> own, own0;
        int ft = -1, fn = -1, ft0 = -1, fn0 = -1;
        ownReach(r, D, firstHitOf(r, 0, -1), own, ft, fn);
        ownReach(q, D, firstHitOf(q, 0, -1), own0, ft0, fn0);
        CHECK(!own.empty() && !own0.empty());
        double lo = 1e30, hi = 0, hi0 = 0;
        for (double d : own) {
            lo = std::min(lo, d);
            hi = std::max(hi, d);
        }
        for (double d : own0) {
            hi0 = std::max(hi0, d);
            if (d > 16.5) ++farOff;
        }
        CHECK(lo >= 16.0 - 1e-3 && hi <= 16.0 + 1e-3);   // on: every approach ends at its own target's reach
        CHECK(ft >= 0 && ft == fn);                       // on: the first aims at the nearest standing figure
        CHECK_EQ(deathsOffTarget(r), 0u);                 // on: a striker's hit kills the figure it strikes at
        std::printf("5596 seed %llu: own-target distance on %.2f-%.2f (%zu approaches), off max %.2f (%zu); first target "
                    "%d nearest %d (off %d / %d); deaths off target on %zu off %zu\n",
                    static_cast<unsigned long long>(seed), lo, hi, own.size(), hi0, own0.size(), ft, fn, ft0, fn0,
                    deathsOffTarget(r), deathsOffTarget(q));
    }
    if (!(farOff > 0))
        c5r::test::fail(__FILE__, __LINE__, "off: no approach ended farther than 16.5 from its own target");
    // the rule not read: on equals off byte for byte
    {
        Clips c1, c2, c3, c4, c5, c6;
        const CombatUnitFigures one = placed(63, 2, soldier("D", 1), {{64, 15}});
        CHECK_EQ(dump(choreograph(melee(30, 60), twelveAttackers(), one, c1, on)),
                 dump(choreograph(melee(30, 60), twelveAttackers(), one, c2, off)));
        CombatUnitFigures RA = twelveAttackers();
        RA.members[0].rush = true;
        CHECK_EQ(dump(choreograph(melee(30, 60), RA, turnedDefenders(), c3, on)),
                 dump(choreograph(melee(30, 60), RA, turnedDefenders(), c4, off)));
        CombatParams on2 = on, off2 = off;
        on2.melee_reach = off2.melee_reach = false;
        CHECK_EQ(dump(choreograph(melee(30, 60), twelveAttackers(), turnedDefenders(), c5, on2)),
                 dump(choreograph(melee(30, 60), twelveAttackers(), turnedDefenders(), c6, off2)));
    }
}

// 5596 (W357c, lead-0042 #44010 (3); the gate "no striker walks through the defender's formation", 0743's beta 4 report):
// route S's Warrior x Spearman fight at kD 0 (GAP part 1: attacker 10 ran to back-rank target 10 and passed front figure
// 2 at 2.1 units). On (the default): no strike approach passes a standing non-target defender figure closer than 7 units
// more than 7 units before its end, every approach still ends at its own target's reach (16), the first striker aims at
// the nearest figure, and each side's deaths equal the rule off. Seeds 1-6, the two kD 0 cases' damages (38 / 31 and 33 /
// 27 of 100).
C5R_TEST(a_striker_s_approach_does_not_walk_through_the_defender_s_formation) {
    CombatParams on;
    CombatParams off = on;
    off.striker_own_target = false;   // 5596-knob
    size_t throughOn = 0, throughOff = 0;
    for (const auto& dmg : std::vector<std::pair<int, int>>{{38, 31}, {33, 27}}) {
        for (uint64_t seed = 1; seed <= 6; ++seed) {
            on.seed = off.seed = seed;
            Clips c1, c2;
            const CombatUnitFigures A = warriorKd0Attackers(), D = warriorKd0Defenders();
            CombatResult r = choreograph(melee(dmg.first, dmg.second), A, D, c1, on);
            CombatResult q = choreograph(melee(dmg.first, dmg.second), A, D, c2, off);
            CHECK(r.status.ok() && q.status.ok() && !r.at_limit && !q.at_limit);
            CHECK_EQ(r.defender.died, q.defender.died);
            CHECK_EQ(r.attacker.died, q.attacker.died);
            double clearOn = 0, clearOff = 0;
            const size_t wOn = walkThroughs(r, D, clearOn), wOff = walkThroughs(q, D, clearOff);
            throughOn += wOn;
            throughOff += wOff;
            std::vector<double> own;
            int ft = -1, fn = -1;
            ownReach(r, D, firstHitOf(r, 0, -1), own, ft, fn);
            // each approach whose figure's next step is a Strike at the same target: its end's distance from that target
            // (a figure that takes a claimed target and holds a rank behind its striker, 5068's step rule, waits instead:
            // the unblocked claimed choice of (d) makes such figures, e.g. 24.94 units out in this shape)
            double hi = 0;
            size_t strikers = 0, holders = 0;
            for (auto& m : r.moves) {
                if (m.player != 0) continue;
                int target = -1;
                for (auto& s : r.steps)
                    if (s.player == 0 && s.figure == m.figure && std::fabs(s.time - m.t0) < 1e-9 &&
                        (s.state == FigState::Approach || s.state == FigState::Charge) && s.target_player == 63)
                        target = s.target_figure;
                if (target < 0) continue;
                const FigureStep* next = nullptr;
                for (auto& s : r.steps)
                    if (s.player == 0 && s.figure == m.figure && s.time >= m.t1 - 1e-9 && (!next || s.time < next->time))
                        next = &s;
                if (!next || next->state != FigState::Strike || next->target_player != 63 || next->target_figure != target) {
                    ++holders;
                    continue;
                }
                std::vector<std::pair<double, double>> at;
                standAt(r, D, m.t1, at);
                hi = std::max(hi, std::hypot(at[target].first - m.x1, at[target].second - m.y1));
                ++strikers;
            }
            CHECK(strikers > 0 && hi <= 16.0 + 1e-3);   // on: every approach that ends in a strike ends at its target's reach
            CHECK(ft >= 0 && ft == fn);                 // on: the first striker aims at the nearest standing figure
            std::printf("5596 walk %d/%d seed %llu: walk-throughs on %zu (clearance min %.2f), off %zu (%.2f); own-target "
                        "max %.2f over %zu approaches that strike (%zu others); first target %d nearest %d\n",
                        dmg.first, dmg.second, static_cast<unsigned long long>(seed), wOn, clearOn, wOff, clearOff, hi,
                        strikers, holders, ft, fn);
        }
    }
    CHECK_EQ(throughOn, 0u);
    CHECK_EQ(throughOff, 0u);   // main's chooser (doomed targets) does not walk through here either
}

// 0989 (CombatParams::rush_phase3_to_lines, F1; unit-combat-server.md 18.64): stock's phase 3 of a rider fight ends when its
// last rider stands at its line [L 16 / 16 stock Knight fights]: no figure of either side strikes while a rider is still
// on its first ride. The shapes: three riders on eight spearmen (10 / 60), five riders on twelve (40 / 60, a kill 20 / 100,
// the live facings 20 / 36), each with and without a 1450 clip (5077's stand) and with 5067's phase 2 on and off, seeds
// 1-8. On (the default): no Strike step of either side begins while a rider move begun before it is still under way, no
// fight at the limit, every planned death paid and each side's deaths equal to the rule off. Off (the rule before 0989):
// some fight strikes while a rider still charges (the defender at the first landing, 5071's 1140). A foot type 2 fight is
// the same on and off.
namespace {
struct RiderShape {
    const char* name;
    CombatUnitFigures a, d;
    int32_t af, df;
};
std::vector<RiderShape> riderShapes() {
    return {{"kn3", riders(), spearmen(soldier("S", 8)), 10, 60},
            {"kn5", fiveRiders(), twelveSpearmen(), 40, 60},
            {"kn5-kill", fiveRiders(), twelveSpearmen(), 20, 100},
            {"kn5-live", fiveRiders(), liveFacingSpearmen(), 20, 36}};
}
// the end of the riders' first ride (phase 3): per rider (player 0) its first 1120 move and the ride-ons that follow it
// within a step of its arrival; the latest end of those chains (-1: no ride)
double firstRideEnd(const CombatResult& r, int& rider) {
    double end = -1;
    std::map<uint16_t, std::vector<const FigureMove*>> per;
    for (auto& m : r.moves)
        if (m.player == 0 && m.code == 1120 && !m.turn) per[m.figure].push_back(&m);
    for (auto& kv : per) {
        std::vector<const FigureMove*>& v = kv.second;
        std::stable_sort(v.begin(), v.end(), [](const FigureMove* a, const FigureMove* b) { return a->t0 < b->t0; });
        double t = v[0]->t1;
        for (size_t i = 1; i < v.size() && v[i]->t0 <= t + kH + 1e-6; ++i) t = std::max(t, v[i]->t1);
        if (t > end) {
            end = t;
            rider = kv.first;
        }
    }
    return end;
}
// Strike steps (either side) that begin before the riders' first ride has ended
size_t strikesWhileRiding(const CombatResult& r, std::string& where) {
    int rider = -1;
    const double end = firstRideEnd(r, rider);
    size_t n = 0;
    for (auto& s : r.steps)
        if (s.state == FigState::Strike && s.time < end - 1e-9) {
            ++n;
            where += " p" + std::to_string(s.player) + "f" + std::to_string(s.figure) + "@" + std::to_string(s.time) + "(" +
                     std::to_string(s.code) + ")";
        }
    if (n) where += "; rider " + std::to_string(rider) + "'s ride ends " + std::to_string(end);
    return n;
}
}  // namespace

C5R_TEST(a_rider_fight_strikes_after_every_rider_stands) {
    CHECK(CombatParams().rush_phase3_to_lines);   // on by default (D255: a parity fix)
    size_t offRiding = 0, fights = 0;
    for (const RiderShape& sh : riderShapes())
        for (int shuffle = 0; shuffle < 2; ++shuffle)
            for (int phase2 = 0; phase2 < 2; ++phase2)
                for (uint64_t seed = 1; seed <= 8; ++seed) {
                    CombatParams on, off;
                    on.seed = off.seed = seed;
                    on.type2_phase2 = off.type2_phase2 = phase2 != 0;
                    off.rush_phase3_to_lines = false;
                    // the test clips (1 s entries, a 2.5 s death) and kn3's rides from x 140 put a three-rider walk home
                    // at 11.9-12.0 s (kn3 phase2 seed 2: the last landing 4.1 s, the gate 4.2, the riders home at the
                    // limit, 2026-11-30); the test is about the order, not the limit (5072's test does the same)
                    on.limit = off.limit = 15.0;
                    Clips c1, c2;
                    if (shuffle) c1.t[1450] = c2.t[1450] = Clips::timing(0.5f, {});
                    CombatResult r = choreograph(melee(sh.af, sh.df), sh.a, sh.d, c1, on);
                    CombatResult q = choreograph(melee(sh.af, sh.df), sh.a, sh.d, c2, off);
                    const std::string tag = std::string(sh.name) + " shuffle " + std::to_string(shuffle) + " phase2 " +
                                            std::to_string(phase2) + " seed " + std::to_string(seed);
                    CHECK(r.status.ok() && q.status.ok());
                    if (r.at_limit) c5r::test::fail(__FILE__, __LINE__, tag + ": at the limit\n" + dump(r));
                    CHECK_EQ(r.defender.died, r.defender.planned);
                    CHECK_EQ(r.attacker.died, r.attacker.planned);
                    CHECK_EQ(r.defender.died, q.defender.died);
                    CHECK_EQ(r.attacker.died, q.attacker.died);
                    std::string w, wq;
                    if (strikesWhileRiding(r, w) != 0) c5r::test::fail(__FILE__, __LINE__, tag + ": strikes while riding:" + w);
                    if (strikesWhileRiding(q, wq) != 0) ++offRiding;
                    ++fights;
                }
    CHECK_EQ(fights, static_cast<size_t>(128));
    CHECK(offRiding > 0);   // the rule before 0989 strikes while riders still charge
    // a foot type 2 fight is the same on and off
    CombatParams on, off;
    off.rush_phase3_to_lines = false;
    for (uint64_t seed = 1; seed <= 4; ++seed) {
        on.seed = off.seed = seed;
        Clips c1, c2;
        CHECK_EQ(dump(choreograph(melee(30, 60), footAttackers(), footDefenders(soldier("D", 9)), c1, on)),
                 dump(choreograph(melee(30, 60), footAttackers(), footDefenders(soldier("D", 9)), c2, off)));
    }
}

// 0989 (CombatParams::rider_run_stand, F2; unit-combat-server.md 18.64; server/evidence/0989/stand-riders.txt): stock's rider
// stands before it runs: its charge move 0.634 s after its 1120 [L n 74], its walk-home move after max(0.30 s, the turn
// home at the member's mid TurnRate) [L n 55]. On (the default): in every shape and seed each rider's first 1120 move
// starts rider_run_stand_charge_s after its first 1120 request, and each rider's walk-home move (the move begun with its
// Done 1400) starts max(rider_run_stand_walk_min_s, angle / (360 x mid TurnRate)) after that request (the angle between
// its move before and the walk), some of them by the turn; no fight at the limit and the deaths equal to the rule off. Off
// (the rule before 0989): both moves start with their requests, and the stand times are not read. A foot fight is the
// same on and off.
C5R_TEST(riders_stand_before_their_runs) {
    const CombatParams dflt;
    CHECK(dflt.rider_run_stand);   // on by default (D255)
    CHECK_NEAR(dflt.rider_run_stand_charge_s, 0.634, 1e-9);
    CHECK_NEAR(dflt.rider_run_stand_walk_min_s, 0.30, 1e-9);
    const CombatMemberArt k = rider("K", 1);
    const double rate = k.motion.turn_rate_min + 0.5 * (k.motion.turn_rate_max - k.motion.turn_rate_min);
    size_t charges = 0, walks = 0, turned = 0, offStands = 0;
    for (const RiderShape& sh : riderShapes())
        for (uint64_t seed = 1; seed <= 8; ++seed)
            for (int arm = 0; arm < 2; ++arm) {
                CombatParams p;
                p.seed = seed;
                p.type2_phase2 = true;   // the live host's setting (render_units_type2_phase2 1)
                if (arm) p.rider_run_stand = false;
                Clips c;
                c.t[1450] = Clips::timing(0.5f, {});
                CombatResult r = choreograph(melee(sh.af, sh.df), sh.a, sh.d, c, p);
                const std::string tag = std::string(sh.name) + " seed " + std::to_string(seed) + (arm ? " off" : " on");
                CHECK(r.status.ok());
                if (r.at_limit) c5r::test::fail(__FILE__, __LINE__, tag + ": at the limit");
                for (uint16_t fig = 0; fig < sh.a.standing.size(); ++fig) {
                    double req = -1;   // its first 1120 request
                    for (auto& s : r.steps)
                        if (s.player == 0 && s.figure == fig && s.code == 1120) {
                            req = s.time;
                            break;
                        }
                    if (req >= 0) {
                        double t0 = -1;
                        for (auto& m : r.moves)
                            if (m.player == 0 && m.figure == fig && m.code == 1120 && m.t0 + 1e-9 >= req) {
                                t0 = m.t0;
                                break;
                            }
                        CHECK(t0 >= 0);
                        const double want = arm ? 0.0 : dflt.rider_run_stand_charge_s;
                        if (std::fabs(t0 - req - want) > 1e-6) {
                            if (arm) ++offStands;
                            c5r::test::fail(__FILE__, __LINE__, tag + ": rider " + std::to_string(fig) + " 1120 at " +
                                                                    std::to_string(req) + ", its move at " + std::to_string(t0));
                        }
                        if (!arm) ++charges;
                    }
                    // its walk home: the Done 1400 step and the move begun with it or after it (the first)
                    for (auto& s : r.steps) {
                        if (s.player != 0 || s.figure != fig || s.state != FigState::Done || s.code != 1400) continue;
                        int walk = -1, before = -1;
                        for (size_t i = 0; i < r.moves.size(); ++i) {
                            const FigureMove& m = r.moves[i];
                            if (m.player != 0 || m.figure != fig || m.turn) continue;
                            if (m.t0 + 1e-9 >= s.time && (m.code == 1400 || m.code == 1450)) {
                                walk = static_cast<int>(i);
                                break;
                            }
                            before = static_cast<int>(i);
                        }
                        CHECK(walk >= 0);
                        if (walk < 0) break;
                        const FigureMove& w = r.moves[walk];
                        double want = dflt.rider_run_stand_walk_min_s;
                        if (before >= 0 && std::hypot(static_cast<double>(r.moves[before].x1) - r.moves[before].x0,
                                                      static_cast<double>(r.moves[before].y1) - r.moves[before].y0) > 1e-6) {
                            const FigureMove& b = r.moves[before];
                            const double a0 = std::atan2(static_cast<double>(b.y1) - b.y0, static_cast<double>(b.x1) - b.x0);
                            const double a1 = std::atan2(static_cast<double>(w.y1) - w.y0, static_cast<double>(w.x1) - w.x0);
                            const double deg = std::fabs(std::remainder(a1 - a0, 6.283185307179586)) * 180.0 / 3.14159265358979;
                            const double byTurn = deg / (360.0 * rate);
                            if (byTurn > want) {
                                want = byTurn;
                                if (!arm) ++turned;
                            }
                        }
                        if (arm) want = 0.0;
                        if (std::fabs(w.t0 - s.time - want) > 1e-4) {
                            if (arm) ++offStands;
                            c5r::test::fail(__FILE__, __LINE__, tag + ": rider " + std::to_string(fig) + " walk at " +
                                                                    std::to_string(s.time) + ", its move at " +
                                                                    std::to_string(w.t0) + ", want +" + std::to_string(want));
                        }
                        if (!arm) ++walks;
                        break;
                    }
                }
            }
    CHECK(charges >= 64);
    CHECK(walks > 0);
    CHECK(turned > 0);
    CHECK_EQ(offStands, static_cast<size_t>(0));
    // off: the stand times are not read; a foot fight is the same on and off
    {
        CombatParams off, off2, on, foot;
        off.rider_run_stand = off2.rider_run_stand = foot.rider_run_stand = false;
        off2.rider_run_stand_charge_s = 3.0;
        off2.rider_run_stand_walk_min_s = 2.0;
        Clips c1, c2, c3, c4;
        CHECK_EQ(dump(choreograph(melee(40, 60), fiveRiders(), twelveSpearmen(), c1, off)),
                 dump(choreograph(melee(40, 60), fiveRiders(), twelveSpearmen(), c2, off2)));
        CHECK_EQ(dump(choreograph(melee(30, 60), footAttackers(), footDefenders(soldier("D", 9)), c3, on)),
                 dump(choreograph(melee(30, 60), footAttackers(), footDefenders(soldier("D", 9)), c4, foot)));
    }
}

// 0989 (CombatParams::rider_strike_in_reach, F3; unit-combat-server.md 18.64; server/evidence/0989/p4moves989.py): stock's
// riders strike phase 4 from where they stand: 61 of 74 do not move before their release, none sends 1140, the first
// rider 1100 one or two frames into phase 4 [L]. On (the default): over the four shapes (phase 2 on, a 1450 clip, seeds
// 1-8) the first rider strike after the riders' first ride comes within 5077's switch and stop-shuffle (0.20 + 0.15 s)
// plus two steps of its end in at least half of the fights where one comes, fewer rider re-charges (1120 moves begun
// after that end) than with F3 off, no fight at the limit and the deaths equal to F3 off. Off: F1 / F2's fight; with F1
// off the knob is not read.
C5R_TEST(riders_strike_from_where_they_stand_after_the_gate) {
    CHECK(CombatParams().rider_strike_in_reach);   // on by default (D255)
    size_t fights = 0, prompt = 0, rechOn = 0, rechOff = 0, struck = 0;
    std::string slow;
    for (const RiderShape& sh : riderShapes())
        for (uint64_t seed = 1; seed <= 8; ++seed) {
            CombatParams on, off;
            on.seed = off.seed = seed;
            on.type2_phase2 = off.type2_phase2 = true;
            off.rider_strike_in_reach = false;
            // 5088 F4's slots put the riders among the defender's figures, so both arms re-charge alike there (24 / 24
            // in these shapes, 2026-12-02); F3's comparison is made on the ride-on lines it was written for
            on.rider_line_slots = off.rider_line_slots = false;
            // 5350: F3's comparison is of its own rule (the re-charges F3 leaves); with 5350's stand the riders out of
            // reach wait, and on the old ride lines kn5-kill's walk home then meets the 12 s limit (seeds 1-2)
            on.rider_stands_out_of_reach = false;   // 5350-knob
            Clips c1, c2;
            c1.t[1450] = c2.t[1450] = Clips::timing(0.5f, {});
            CombatResult r = choreograph(melee(sh.af, sh.df), sh.a, sh.d, c1, on);
            CombatResult q = choreograph(melee(sh.af, sh.df), sh.a, sh.d, c2, off);
            const std::string tag = std::string(sh.name) + " seed " + std::to_string(seed);
            CHECK(r.status.ok() && q.status.ok());
            if (r.at_limit) c5r::test::fail(__FILE__, __LINE__, tag + ": at the limit\n" + dump(r));
            CHECK_EQ(r.defender.died, q.defender.died);
            CHECK_EQ(r.attacker.died, q.attacker.died);
            ++fights;
            for (int arm = 0; arm < 2; ++arm) {
                const CombatResult& x = arm ? q : r;
                int rider = -1;
                const double end = firstRideEnd(x, rider);
                size_t rech = 0;
                for (auto& m : x.moves)
                    if (m.player == 0 && m.code == 1120 && !m.turn && m.t0 > end + 1e-9) ++rech;
                (arm ? rechOff : rechOn) += rech;
                if (arm) continue;
                double first = -1;
                for (auto& s : x.steps)
                    if (s.player == 0 && s.state == FigState::Strike && s.time + 1e-9 >= end) {
                        first = s.time;
                        break;
                    }
                if (first < 0) continue;
                ++struck;
                // a rider stopping at its line looks again after 5077's switch and stop-shuffle
                if (first <= end + on.rider_stand_switch_s + on.attack_ready_s + 2 * kH + 1e-6) ++prompt;
                else slow += " " + tag + "(+" + std::to_string(first - end) + ")";
            }
        }
    CHECK_EQ(fights, static_cast<size_t>(32));
    if (!(struck > 0 && 2 * prompt >= struck))
        c5r::test::fail(__FILE__, __LINE__, "prompt rider strikes after the ride " + std::to_string(prompt) + " of " +
                                                std::to_string(struck) + ":" + slow);
    if (!(rechOn < rechOff))
        c5r::test::fail(__FILE__, __LINE__, "re-charges on " + std::to_string(rechOn) + ", off " + std::to_string(rechOff));
    // with F1 off the knob is not read (the fight before 0989's F1 and F3)
    {
        CombatParams a, b;
        a.rush_phase3_to_lines = b.rush_phase3_to_lines = false;
        b.rider_strike_in_reach = false;
        Clips c1, c2;
        CHECK_EQ(dump(choreograph(melee(40, 60), fiveRiders(), twelveSpearmen(), c1, a)),
                 dump(choreograph(melee(40, 60), fiveRiders(), twelveSpearmen(), c2, b)));
    }
}

// 5088 F4 (CombatParams::rider_line_slots; ticket 5088, server/evidence/5088/): stock's riders ride straight to fixed line
// slots on the defender's start centroid (attack frame: forward from the attacker's start centroid to the defender's,
// left of forward; A (+7.9, -12.3), B (-15.5, -5.8), C (+10.3, -1.5), D (-15.3, +6.4), E (+8.0, +11.5); five riders
// A B C D E, four A C E B in figure order) and the defender figures they mark at phase 3 (1280) are the ride's deaths
// [L W220: 20 stock Knight fight records, 91 riders, 74 / 74 marks]. Route S (before 5088) rode to doomed figures by
// index and rode on in line, so its rides crossed the lane and ended away from the slots. On (the default): each
// rider's phase-3 ride is straight (its path within 0.5 units of the straight distance) and ends within 2 units of its
// slot, the figures that take 1280 before phase 4 are exactly the figures that die in the ride, and every planned death
// is paid, in the shapes below (five riders on the live facings and on twelve in ranks, four riders, a kill), seeds 1-4.
namespace {
CombatUnitFigures fourRiders() { return placed(0, 1, rider("K", 4), {{0, 0}, {0, 12}, {0, 24}, {0, 36}}); }
struct SlotCheck {
    size_t riders = 0, straight = 0, atSlot = 0, fights = 0, marksAreRideDeaths = 0;
    std::string why;
};
void checkSlots(const char* name, const CombatInput& in, const CombatUnitFigures& a, const CombatUnitFigures& d,
                const CombatParams& p, SlotCheck& c) {
    static const double kSlot[5][2] = {{7.9, -12.3}, {-15.5, -5.8}, {10.3, -1.5}, {-15.3, 6.4}, {8.0, 11.5}};
    static const int kOrder5[5] = {0, 1, 2, 3, 4}, kOrder4[4] = {0, 2, 4, 1};
    Clips clips;
    CombatResult r = choreograph(in, a, d, clips, p);
    const std::string tag = std::string(name) + " seed " + std::to_string(p.seed);
    CHECK(r.status.ok());
    if (r.at_limit) c5r::test::fail(__FILE__, __LINE__, tag + ": at the limit");
    CHECK_EQ(r.defender.died, r.defender.planned);
    CHECK_EQ(r.attacker.died, r.attacker.planned);
    ++c.fights;
    int last = -1;
    const double end = firstRideEnd(r, last);
    CHECK(end > 0);
    // the frame on the start centroids
    double ax = 0, ay = 0, cx = 0, cy = 0;
    for (size_t i = 0; i < a.x.size(); ++i) {
        ax += a.x[i];
        ay += a.y[i];
    }
    for (size_t i = 0; i < d.x.size(); ++i) {
        cx += d.x[i];
        cy += d.y[i];
    }
    ax /= a.x.size();
    ay /= a.x.size();
    cx /= d.x.size();
    cy /= d.x.size();
    double fx = cx - ax, fy = cy - ay;
    const double fl = std::hypot(fx, fy);
    fx /= fl;
    fy /= fl;
    const double lx = -fy, ly = fx;
    const size_t n = a.x.size();
    for (uint16_t k = 0; k < n; ++k) {
        std::vector<const FigureMove*> ride;   // its 1120 moves of phase 3
        for (auto& m : r.moves)
            if (m.player == 0 && m.figure == k && m.code == 1120 && !m.turn && m.t0 < end + 1e-9) ride.push_back(&m);
        std::stable_sort(ride.begin(), ride.end(), [](const FigureMove* x, const FigureMove* y) { return x->t0 < y->t0; });
        if (ride.empty()) {
            c.why += " " + tag + " rider " + std::to_string(k) + ": no ride;";
            continue;
        }
        ++c.riders;
        double path = 0;
        for (auto* m : ride) path += std::hypot(m->x1 - m->x0, m->y1 - m->y0);
        const double sx = ride.front()->x0, sy = ride.front()->y0, ex = ride.back()->x1, ey = ride.back()->y1;
        const double straight = std::hypot(ex - sx, ey - sy);
        if (path <= straight + 0.5) ++c.straight;
        else c.why += " " + tag + " rider " + std::to_string(k) + ": path " + std::to_string(path) + " straight " +
                      std::to_string(straight) + ";";
        const double* s = kSlot[n == 5 ? kOrder5[k] : kOrder4[k]];
        const double tx = cx + fx * s[0] + lx * s[1], ty = cy + fy * s[0] + ly * s[1];
        const double off = std::hypot(ex - tx, ey - ty);
        if (off <= 2.0) ++c.atSlot;
        else c.why += " " + tag + " rider " + std::to_string(k) + ": ends " + std::to_string(off) + " from its slot;";
    }
    std::set<uint16_t> marked, rideDeaths;
    for (auto& s : r.steps) {
        // a landing at the end of the last leg comes in the first step at or after its arrival
        if (s.player != 63 || s.time > end + kH + 1e-9) continue;
        if (s.state == FigState::Defend && s.code == 1280) marked.insert(s.figure);
        if (s.state == FigState::Dying) rideDeaths.insert(s.figure);
    }
    if (marked == rideDeaths) ++c.marksAreRideDeaths;
    else {
        std::string m, k;
        for (uint16_t f : marked) m += " " + std::to_string(f);
        for (uint16_t f : rideDeaths) k += " " + std::to_string(f);
        c.why += " " + tag + ": marked" + m + ", ride deaths" + k + ";";
    }
}
std::vector<RiderShape> slotShapes() {
    std::vector<RiderShape> v = riderShapes();
    v.erase(v.begin());   // kn3: three riders in a column (no stock record of three riders)
    v.push_back({"kn4-live", fourRiders(), liveFacingSpearmen(), 20, 36});
    v.push_back({"kn4-kill", fourRiders(), twelveSpearmen(), 20, 100});
    return v;
}
}  // namespace

C5R_TEST(riders_ride_straight_to_stock_s_line_slots) {
    SlotCheck c;
    for (const RiderShape& sh : slotShapes())
        for (uint64_t seed = 1; seed <= 4; ++seed) {
            CombatParams p;
            p.seed = seed;
            p.limit = 15.0;
            checkSlots(sh.name, melee(sh.af, sh.df), sh.a, sh.d, p, c);
        }
    CHECK_EQ(c.fights, static_cast<size_t>(20));
    // off (the rule before 5088): the riders ride on as before (some ride is not straight or ends off its slot), and the
    // knobs are not read (byte for byte the same fight)
    SlotCheck o;
    for (const RiderShape& sh : slotShapes())
        for (uint64_t seed = 1; seed <= 4; ++seed) {
            CombatParams p;
            p.seed = seed;
            p.limit = 15.0;
            p.rider_line_slots = false;
            checkSlots(sh.name, melee(sh.af, sh.df), sh.a, sh.d, p, o);
        }
    CHECK(o.atSlot < o.riders);
    for (const RiderShape& sh : slotShapes()) {
        CombatParams a, b;
        a.rider_line_slots = b.rider_line_slots = false;
        b.rider_line_slots_path = 50.0f;
        b.rider_line_slots_pass = 0.0f;
        Clips c1, c2;
        CHECK_EQ(dump(choreograph(melee(sh.af, sh.df), sh.a, sh.d, c1, a)),
                 dump(choreograph(melee(sh.af, sh.df), sh.a, sh.d, c2, b)));
    }
    // a foot type 2 fight is the same on and off
    {
        CombatParams on, off;
        off.rider_line_slots = false;
        Clips c1, c2;
        CHECK_EQ(dump(choreograph(melee(30, 60), footAttackers(), footDefenders(soldier("D", 9)), c1, on)),
                 dump(choreograph(melee(30, 60), footAttackers(), footDefenders(soldier("D", 9)), c2, off)));
    }
    if (!(c.riders > 0 && c.straight == c.riders && c.atSlot == c.riders && c.marksAreRideDeaths == c.fights))
        c5r::test::fail(__FILE__, __LINE__, "riders " + std::to_string(c.riders) + ", straight " +
                                                std::to_string(c.straight) + ", at the slot " + std::to_string(c.atSlot) +
                                                ", fights with marks = ride deaths " +
                                                std::to_string(c.marksAreRideDeaths) + " of " + std::to_string(c.fights) +
                                                ":" + c.why);
}

// 5088 F5 (CombatParams::rider_advance_stay; W220's cause (5) (b)): after a kill stock's riders stay at their slots in the
// defender's plot [L: 6 stock kill records]; route S (before 5088) walked them home. On (the default), a kill with
// CombatInput's end home: no rider ends at its start; each standing rider ends within 2 units of a slot of the first m
// entries of the slot order (m riders standing), no two at one slot; deaths as the off arm. Off: the riders walk home
// (each ends within 1 unit of its start or a start place). With rider_stay_without_advance off, a fight without the end
// home is the same on and off (byte for byte), as is a fight without a kill.
// 5130 (CombatParams::rider_stay_without_advance): the same kills WITHOUT the end home (no advance: stock's 6 kill records
// all are such [L]). On (the default): the riders stay as with the end home and each is listed in CombatResult::stays;
// off: they walk home, byte for byte the fight with rider_advance_stay off (the rule before 5130), nothing listed.
namespace {
std::string moveDump(const CombatResult& r) {
    std::ostringstream o;
    for (auto& m : r.moves)
        o << m.t0 << "," << m.t1 << "," << m.player << "," << m.figure << "," << m.code << "," << m.x0 << "," << m.y0
          << "," << m.x1 << "," << m.y1 << ";";
    return o.str();
}

void checkRidersStay(bool endHome) {
    CHECK(CombatParams().rider_advance_stay);   // on by default (D255)
    static const double kSlot[5][2] = {{7.9, -12.3}, {-15.5, -5.8}, {10.3, -1.5}, {-15.3, 6.4}, {8.0, 11.5}};
    static const int kOrder5[5] = {0, 1, 2, 3, 4}, kOrder4[4] = {0, 2, 4, 1};
    struct Kill {
        const char* name;
        CombatUnitFigures a, d;
        int32_t af;
    };
    const std::vector<Kill> kills = {{"kn5-kill", fiveRiders(), twelveSpearmen(), 20},
                                     {"kn4-kill", fourRiders(), twelveSpearmen(), 20},
                                     {"kn5-kill-loss", fiveRiders(), twelveSpearmen(), 60}};
    size_t stayed = 0, walkedOff = 0, riders = 0, snapped = 0;
    std::string why;
    for (const Kill& k : kills)
        for (uint64_t seed = 1; seed <= 4; ++seed) {
            CombatInput in = melee(k.af, 100);
            if (endHome) {
                in.has_attacker_end_home = true;
                in.attacker_end_x = 110;
                in.attacker_end_y = 20;
            }
            CombatParams on, off;
            on.seed = off.seed = seed;
            on.limit = off.limit = 15.0;
            if (endHome) off.rider_advance_stay = false;
            CHECK(on.rider_stay_without_advance);                                // 5130-knob: on by default (D255)
            if (!endHome) off.rider_stay_without_advance = false;                // 5130-knob
            Clips c1, c2;
            CombatResult r = choreograph(in, k.a, k.d, c1, on);
            CombatResult q = choreograph(in, k.a, k.d, c2, off);
            const std::string tag = std::string(k.name) + (endHome ? "" : " no-advance") + " seed " + std::to_string(seed);
            CHECK(r.status.ok() && q.status.ok());
            if (!endHome) {   // off: byte for byte the fight with F5 off (the rule before 5130)
                CombatParams f5off = off;
                f5off.rider_advance_stay = false;
                Clips c5;
                const CombatResult z = choreograph(in, k.a, k.d, c5, f5off);
                CHECK(dump(q) == dump(z) && moveDump(q) == moveDump(z));
            }
            if (r.at_limit || q.at_limit) c5r::test::fail(__FILE__, __LINE__, tag + ": at the limit");
            CHECK(r.defender.died == r.defender.planned && r.defender.planned > 0);
            CHECK_EQ(r.defender.died, q.defender.died);
            CHECK_EQ(r.attacker.died, q.attacker.died);
            // the frame of rider_line_slots (no roots in these fixtures: the standing figures' centroids)
            double ax = 0, ay = 0, cx = 0, cy = 0;
            for (size_t i = 0; i < k.a.x.size(); ++i) {
                ax += k.a.x[i] / k.a.x.size();
                ay += k.a.y[i] / k.a.x.size();
            }
            for (size_t i = 0; i < k.d.x.size(); ++i) {
                cx += k.d.x[i] / k.d.x.size();
                cy += k.d.y[i] / k.d.x.size();
            }
            double fx = cx - ax, fy = cy - ay;
            const double fl = std::hypot(fx, fy);
            fx /= fl;
            fy /= fl;
            const size_t n = k.a.x.size();
            std::set<uint16_t> dead;
            for (auto& s : r.steps)
                if (s.player == 0 && s.state == FigState::Dying) dead.insert(s.figure);
            const size_t m = n - dead.size();
            std::set<size_t> used;
            for (int arm = 0; arm < 2; ++arm) {
                const CombatResult& x = arm ? q : r;
                for (uint16_t f = 0; f < n; ++f) {
                    if (dead.count(f)) continue;
                    double ex = k.a.x[f], ey = k.a.y[f];   // where it ends: its last move's end
                    double last = -1;
                    for (auto& mv : x.moves)
                        if (mv.player == 0 && mv.figure == f && mv.t1 > last) {
                            last = mv.t1;
                            ex = mv.x1;
                            ey = mv.y1;
                        }
                    double home = 1e9;   // the nearest start place
                    for (size_t i = 0; i < n; ++i) home = std::min(home, std::hypot(ex - k.a.x[i], ey - k.a.y[i]));
                    if (arm) {
                        if (home <= 1.0) ++walkedOff;
                        continue;
                    }
                    ++riders;
                    int at = -1;
                    for (size_t j = 0; j < m; ++j) {
                        const double* s = kSlot[n == 5 ? kOrder5[j] : kOrder4[j]];
                        if (std::hypot(ex - (cx + fx * s[0] - fy * s[1]), ey - (cy + fy * s[0] + fx * s[1])) <= 2.0)
                            at = static_cast<int>(j);
                    }
                    if (at >= 0 && !used.count(static_cast<size_t>(at)) && home > 1.0) {
                        used.insert(static_cast<size_t>(at));
                        ++stayed;
                    } else {
                        why += " " + tag + " rider " + std::to_string(f) + " ends (" + std::to_string(ex) + ", " +
                               std::to_string(ey) + "), slot " + std::to_string(at) + ", home " + std::to_string(home) + ";";
                    }
                }
            }
            if (endHome) {   // without the end home and rider_stay_without_advance off: the same fight on and off
                CombatInput noHome = melee(k.af, 100);
                CombatParams on0 = on, off0 = off;
                on0.rider_stay_without_advance = off0.rider_stay_without_advance = false;   // 5130-knob
                Clips c3, c4;
                CHECK_EQ(dump(choreograph(noHome, k.a, k.d, c3, on0)), dump(choreograph(noHome, k.a, k.d, c4, off0)));
            }
            // 5130: the riders that stayed are listed (only without the end home), nothing with the knob off; after the
            // end FightMotion places them home at once (stock's snap at the removal), where the same result without the
            // list walks them back
            CHECK(q.stays.empty());                                                         // 5130-knob
            const size_t listed = r.stays.size();                                           // 5130-knob
            CHECK_EQ(listed, endHome ? size_t(0) : m);                                      // 5130-knob
            if (!endHome) {
                FightMotion fm, walk;
                CombatResult w = r;
                w.stays.clear();                                                            // 5130-knob
                CHECK(fm.build(r, k.a, k.d).ok() && walk.build(w, k.a, k.d).ok());
                c5r::units::UnitPlacement pl;
                pl.figures = static_cast<uint32_t>(n);
                pl.living = static_cast<uint32_t>(m);
                for (uint32_t i = 0; i < m; ++i) {
                    c5r::units::FigurePlacement fp;
                    fp.figure = static_cast<uint16_t>(i);
                    fp.slot = static_cast<uint16_t>(i);
                    fp.x = static_cast<float>(k.a.x[i]);
                    fp.y = static_cast<float>(k.a.y[i]);
                    pl.placed.push_back(fp);
                }
                std::vector<c5r::units::FigureOffset> offs, woffs;
                const bool fmWalks = fm.offsets(r.end + 0.05, 0, 1, pl, offs);
                const bool listWalks = walk.offsets(r.end + 0.05, 0, 1, pl, woffs);
                if (!fmWalks && offs.empty() && listWalks && !woffs.empty())
                    ++snapped;
                else
                    why += " " + tag + ": after the end snap " + std::to_string(!fmWalks) + ", walk without the list " +
                           std::to_string(listWalks) + ";";
            }
        }
    if (!(riders > 0 && stayed == riders))
        c5r::test::fail(__FILE__, __LINE__, "riders " + std::to_string(riders) + ", stayed at a slot " +
                                                std::to_string(stayed) + ":" + why);
    CHECK_EQ(walkedOff, riders);   // off: every rider walks home
    if (!endHome && snapped != kills.size() * 4)
        c5r::test::fail(__FILE__, __LINE__, "snapped after the end " + std::to_string(snapped) + " of " +
                                                std::to_string(kills.size() * 4) + ":" + why);
    // no kill: the same on and off
    {
        CombatParams on, off;
        if (endHome) off.rider_advance_stay = false;
        if (!endHome) off.rider_stay_without_advance = false;                       // 5130-knob
        CombatInput in = melee(20, 36);
        if (endHome) {
            in.has_attacker_end_home = true;
            in.attacker_end_x = 110;
            in.attacker_end_y = 20;
        }
        Clips c1, c2;
        CHECK_EQ(dump(choreograph(in, fiveRiders(), liveFacingSpearmen(), c1, on)),
                 dump(choreograph(in, fiveRiders(), liveFacingSpearmen(), c2, off)));
    }
}
}  // namespace

C5R_TEST(riders_stay_at_their_slots_after_a_kill) { checkRidersStay(true); }

C5R_TEST(riders_stay_at_their_slots_after_a_kill_without_the_advance_and_snap_home_after_the_end) {
    checkRidersStay(false);
}

// 5350 (CombatParams::rider_stands_out_of_reach; unit-combat-server.md 18.101, 18.75 gap (h)): stock's riders do not
// re-charge in phase 4: no rider asks 1120 or 1140 between phase 4's start and its release in the request-sampled stock
// records (w208u, w212u: 8 Knight fights, 36 riders [L]); a rider out of reach stands combat ready where it is. Route S's
// F3 rider out of reach re-charged (1120) and struck 1140 from its run on arrival. On (the default): after the riders'
// first ride no rider of the attacker starts a 1120 move or a 1140 strike, unless the rule's guard let a re-charge
// through (noted "5350 re-charge"); every planned death is paid, no fight reaches the limit, and the deaths equal off's.
// Off: the re-charges come back (some in these shapes). With F3 off the knob is not read.
C5R_TEST(riders_out_of_reach_stand_after_the_gate_and_send_no_1140) {
    CHECK(CombatParams().rider_stands_out_of_reach);   // 5350-knob: on by default (D255)
    std::vector<RiderShape> shapes = riderShapes();
    shapes.push_back({"kn4-kill", fourRiders(), twelveSpearmen(), 20, 100});
    size_t fights = 0, rechOn = 0, rechOff = 0, s1140On = 0, s1140Off = 0, noted = 0;
    std::string why;
    for (const RiderShape& sh : shapes)
        for (int shuffle = 0; shuffle < 2; ++shuffle)
            for (uint64_t seed = 1; seed <= 8; ++seed) {
                CombatParams on, off;
                on.seed = off.seed = seed;
                on.type2_phase2 = off.type2_phase2 = true;
                on.limit = off.limit = 15.0;   // as a_rider_fight_strikes_after_every_rider_stands (the test clips)
                off.rider_stands_out_of_reach = false;   // 5350-knob
                Clips c1, c2;
                if (shuffle) c1.t[1450] = c2.t[1450] = Clips::timing(0.5f, {});
                CombatResult r = choreograph(melee(sh.af, sh.df), sh.a, sh.d, c1, on);
                CombatResult q = choreograph(melee(sh.af, sh.df), sh.a, sh.d, c2, off);
                const std::string tag = std::string(sh.name) + " shuffle " + std::to_string(shuffle) + " seed " +
                                        std::to_string(seed);
                CHECK(r.status.ok() && q.status.ok());
                if (r.at_limit) c5r::test::fail(__FILE__, __LINE__, tag + ": at the limit\n" + dump(r));
                CHECK_EQ(r.defender.died, r.defender.planned);
                CHECK_EQ(r.attacker.died, r.attacker.planned);
                CHECK_EQ(r.defender.died, q.defender.died);
                CHECK_EQ(r.attacker.died, q.attacker.died);
                ++fights;
                for (int arm = 0; arm < 2; ++arm) {
                    const CombatResult& x = arm ? q : r;
                    int rider = -1;
                    const double end = firstRideEnd(x, rider);
                    size_t rech = 0, s1140 = 0;
                    for (auto& m : x.moves)
                        if (m.player == 0 && m.code == 1120 && !m.turn && m.t0 > end + 1e-9) ++rech;
                    for (auto& st : x.steps)
                        if (st.player == 0 && st.state == FigState::Strike && st.code == 1140 && st.time > end + 1e-9)
                            ++s1140;
                    size_t n = 0;
                    for (auto& nt : x.notes)
                        if (nt.text.find("5350 re-charge") != std::string::npos) ++n;
                    if (arm) {
                        rechOff += rech;
                        s1140Off += s1140;
                        continue;
                    }
                    noted += n;
                    rechOn += rech;
                    s1140On += s1140;
                    if (rech > n || s1140 > n)
                        why += " " + tag + "(1120 " + std::to_string(rech) + ", 1140 " + std::to_string(s1140) +
                               ", noted " + std::to_string(n) + ")";
                }
            }
    CHECK_EQ(fights, static_cast<size_t>(80));
    if (!why.empty()) c5r::test::fail(__FILE__, __LINE__, "re-charges after the gate on:" + why);
    if (!(rechOff > 0 && s1140Off > 0))
        c5r::test::fail(__FILE__, __LINE__, "off: re-charges " + std::to_string(rechOff) + ", 1140 strikes " +
                                                std::to_string(s1140Off) + " (the rule before 5350 re-charges)");
    std::printf("5350: fights %zu, after the gate on 1120 %zu / 1140 %zu (noted %zu), off 1120 %zu / 1140 %zu\n", fights,
                rechOn, s1140On, noted, rechOff, s1140Off);
    // with F3 off the knob is not read
    {
        CombatParams a, b;
        a.rider_strike_in_reach = b.rider_strike_in_reach = false;
        b.rider_stands_out_of_reach = false;   // 5350-knob
        a.type2_phase2 = b.type2_phase2 = true;
        Clips c1, c2;
        CHECK_EQ(dump(choreograph(melee(20, 100), fiveRiders(), twelveSpearmen(), c1, a)),
                 dump(choreograph(melee(20, 100), fiveRiders(), twelveSpearmen(), c2, b)));
    }
}

// 5356 (CombatParams::rider_deepest_dies; unit-combat-server.md 18.102, 18.75 gap (a)): which rider dies in phase 4, and a
// killed defender's spare figure. Stock [L, 20 Knight fight records]: the deepest rider dies (6 of 6 kills; LastFirst 0
// of 6), and in every kill the lone striker first makes way at the riders' charge start, to (17.2-17.8, 9.6-10.8) on the
// slot frame, within reach of both deep riders' slots, so none re-charges and the front rider walks to the dead deep
// rider's slot. On (the default), over kills and non-kills on the line slots (kn4-kill, kn5-kill, kn_kill_b's shape:
// four riders on the live-facing defender with figures 0-4 standing and its root; kn5, kn5-live, kn4-live, and kn_kill's
// shape kn-live: kn_kill_b's at 93 damage, not a kill, where route S's ride picks leave a spare that only the doomed C
// rider reaches), seeds 1-4, no end home: the dead riders are the deepest by their slot (C, E, A, D, B; ties lower
// index); in a kill exactly one defender figure moves before the attacker's first landing, it ends within 0.5 units of
// the place, before the riders stand, and dies in phase 4; in no fight does a rider start a 1120 move or a 1140 strike
// after the gate, nor is anything noted "5350 re-charge"; in a kill a rider runs (1400 or 1450) after the release and the fight ends within a frame of the last such
// arrival; every planned death is paid, nothing at the limit, the deaths' counts equal off's. Off: the last rider by
// index dies (LastFirst), in a kill no defender move before the first landing, and the place is not read. With rider_line_slots
// off the knob is not read.
namespace {
CombatUnitFigures liveKillSpearmen() {   // kn_kill_b's defender: 5 of its 12 figures standing (60 damage), its root
    CombatUnitFigures u = liveFacingSpearmen();
    u.standing = {0, 1, 2, 3, 4};
    u.x.resize(5);
    u.y.resize(5);
    u.has_centre = true;
    u.centre_x = 110;
    u.centre_y = 20;
    return u;
}
}  // namespace

C5R_TEST(the_deepest_rider_dies_and_a_killed_defender_s_spare_makes_way) {
    static const double kSlot[5][2] = {{7.9, -12.3}, {-15.5, -5.8}, {10.3, -1.5}, {-15.3, 6.4}, {8.0, 11.5}};
    static const int kOrder5[5] = {0, 1, 2, 3, 4}, kOrder4[4] = {0, 2, 4, 1};
    CHECK(CombatParams().rider_deepest_dies);                          // 5356-knob: on by default (D255)
    CHECK_NEAR(CombatParams().rider_kill_spare_fwd, 17.6, 1e-5);       // 5356-knob
    CHECK_NEAR(CombatParams().rider_kill_spare_left, 10.0, 1e-5);      // 5356-knob
    struct Shape {
        const char* name;
        CombatUnitFigures a, d;
        int32_t af, df;
        bool kill;
    };
    const std::vector<Shape> shapes = {{"kn4-kill", fourRiders(), twelveSpearmen(), 20, 100, true},
                                       {"kn5-kill", fiveRiders(), twelveSpearmen(), 20, 100, true},
                                       {"knb-live", fourRiders(), liveKillSpearmen(), 20, 100, true},
                                       {"kn5", fiveRiders(), twelveSpearmen(), 40, 60, false},
                                       {"kn5-live", fiveRiders(), liveFacingSpearmen(), 20, 36, false},
                                       {"kn4-live", fourRiders(), liveFacingSpearmen(), 20, 36, false},
                                       {"kn-live", fourRiders(), liveKillSpearmen(), 20, 93, false}};
    size_t fights = 0, deepOn = 0, deathsOn = 0, lastOff = 0, deathsOff = 0, spares = 0, kills = 0, ends = 0;
    std::set<std::string> cutShapes;   // 5377: the shapes whose spare's run is cut at 5073's longest
    std::string why;
    for (const Shape& sh : shapes)
        for (uint64_t seed = 1; seed <= 4; ++seed) {
            CombatParams on, off;
            on.seed = off.seed = seed;
            on.type2_phase2 = off.type2_phase2 = true;
            on.limit = off.limit = 15.0;
            off.rider_deepest_dies = false;   // 5356-knob
            // 5398: the synthetic kn5 (two attacker deaths, no stock record) with stock's corridor marks left as its
            // phase-4 death the figure nearest the E slot, whose riders both die, so a surviving rider re-charged to it;
            // 5519 (rider_spare_first_strike) gives that death to the first rider's target: kn5 runs with the corridor
            // (until 5519 it kept main's picks)
            Clips c1, c2;
            const CombatResult r = choreograph(melee(sh.af, sh.df), sh.a, sh.d, c1, on);
            const CombatResult q = choreograph(melee(sh.af, sh.df), sh.a, sh.d, c2, off);
            const std::string tag = std::string(sh.name) + " seed " + std::to_string(seed);
            CHECK(r.status.ok() && q.status.ok());
            if (r.at_limit) c5r::test::fail(__FILE__, __LINE__, tag + ": at the limit");
            CHECK_EQ(r.defender.died, r.defender.planned);
            CHECK_EQ(r.attacker.died, r.attacker.planned);
            CHECK_EQ(r.defender.died, q.defender.died);
            CHECK_EQ(r.attacker.died, q.attacker.died);
            CHECK(r.attacker.planned > 0);
            ++fights;
            // the slot frame: forward from the attacker's start centroid to the defender's centre (its root, else the
            // standing figures' centroid), left of forward
            const size_t n = sh.a.x.size();
            double ax = 0, ay = 0, cx = 0, cy = 0;
            for (size_t i = 0; i < n; ++i) {
                ax += sh.a.x[i] / n;
                ay += sh.a.y[i] / n;
            }
            if (sh.d.has_centre) {
                cx = sh.d.centre_x;
                cy = sh.d.centre_y;
            } else {
                for (size_t i = 0; i < sh.d.x.size(); ++i) {
                    cx += sh.d.x[i] / sh.d.x.size();
                    cy += sh.d.y[i] / sh.d.x.size();
                }
            }
            double fx = cx - ax, fy = cy - ay;
            const double fl = std::hypot(fx, fy);
            fx /= fl;
            fy /= fl;
            const double lx = -fy, ly = fx;
            // the riders by depth: their slot's forward value, deepest first, ties lower index
            std::vector<uint16_t> deep;
            for (uint16_t k = 0; k < n; ++k) deep.push_back(k);
            auto fwdOf = [&](uint16_t k) { return kSlot[n == 5 ? kOrder5[k] : kOrder4[k]][0]; };
            std::stable_sort(deep.begin(), deep.end(), [&](uint16_t a, uint16_t b) { return fwdOf(a) > fwdOf(b); });
            for (int arm = 0; arm < 2; ++arm) {
                const CombatResult& x = arm ? q : r;
                std::set<uint16_t> dead;
                for (auto& s : x.steps)
                    if (s.player == 0 && s.state == FigState::Dying) dead.insert(s.figure);
                const std::set<uint16_t> deepest(deep.begin(), deep.begin() + dead.size());
                std::set<uint16_t> last;
                for (size_t k = 0; k < dead.size(); ++k) last.insert(static_cast<uint16_t>(n - 1 - k));
                if (arm) {
                    deathsOff += dead.size();
                    if (dead == last) lastOff += dead.size();
                    continue;
                }
                deathsOn += dead.size();
                if (dead == deepest) deepOn += dead.size();
                else {
                    why += " " + tag + ": dead";
                    for (uint16_t f : dead) why += " " + std::to_string(f);
                    why += ", deepest";
                    for (uint16_t f : deepest) why += " " + std::to_string(f);
                    why += ";";
                }
            }
            // no re-charge after the gate (on)
            int rider = -1;
            const double rideEnd = firstRideEnd(r, rider);
            CHECK(rideEnd > 0);
            size_t rech = 0;
            for (auto& m : r.moves)
                if (m.player == 0 && m.code == 1120 && !m.turn && m.t0 > rideEnd + 1e-9) ++rech;
            for (auto& st : r.steps)
                if (st.player == 0 && st.state == FigState::Strike && st.code == 1140 && st.time > rideEnd + 1e-9) ++rech;
            for (auto& nt : r.notes)
                if (nt.text.find("5350 re-charge") != std::string::npos) ++rech;
            if (rech) why += " " + tag + ": " + std::to_string(rech) + " re-charges or 1140s after the gate;";
            if (!sh.kill) continue;
            ++kills;
            // the spare: the one defender figure that moves before the attacker's first landing (5061's step-in comes at
            // it), to the place, arriving before the riders stand, and dies in phase 4
            const double px = cx + fx * 17.6 + lx * 10.0, py = cy + fy * 17.6 + ly * 10.0;   // stock's mean [L]
            const double landing = firstHitOf(r, 0, -1), qLanding = firstHitOf(q, 0, -1);
            CHECK(landing > 0 && qLanding > 0);
            std::vector<const FigureMove*> early;
            for (auto& m : r.moves)
                if (m.player == 63 && !m.turn && m.t0 < landing - 1e-9) early.push_back(&m);
            for (auto& m : q.moves)
                if (m.player == 63 && !m.turn && m.t0 < qLanding - 1e-9)
                    why += " " + tag + ": off, defender figure " + std::to_string(m.figure) + " moves before the first landing;";
            if (early.size() != 1) {
                why += " " + tag + ": " + std::to_string(early.size()) + " defender moves before the first landing;";
            } else {
                const FigureMove& m = *early[0];
                double died = -1;
                for (auto& s : r.steps)
                    if (s.player == 63 && s.figure == m.figure && s.state == FigState::Dying) died = s.time;
                const double dist = std::hypot(m.x1 - px, m.y1 - py);
                // 5377: or a run cut at 5073's longest straight toward the place (on twelveSpearmen's facings the place
                // can lie beyond it: 5377's picks leave figure 11, at the front, as the spare). The synthetic kills
                // kn4-kill and kn5-kill take this branch, and only they (checked below: a real case moving onto it shows)
                const double run = std::hypot(m.x1 - m.x0, m.y1 - m.y0), from = std::hypot(px - m.x0, py - m.y0);
                const bool cut = dist > 0.5 && std::fabs(run - CombatParams().rush_defender_makes_way_max) < 0.01 &&
                                 std::fabs(run + dist - from) < 0.01;
                if (cut) cutShapes.insert(sh.name);
                if ((dist <= 0.5 || cut) && m.t1 < rideEnd && died > rideEnd) ++spares;
                else
                    why += " " + tag + ": spare " + std::to_string(m.figure) + " ends " + std::to_string(dist) +
                           " from the place at " + std::to_string(m.t1) + " (riders stand " + std::to_string(rideEnd) +
                           "), dies " + std::to_string(died) + ";";
            }
            // after the release a rider runs to a slot and the fight ends within a frame of the last arrival
            double release = -1;
            for (auto& s : r.steps)
                if (s.player == 0 && (s.state == FigState::Done || s.state == FigState::Victory) &&
                    (release < 0 || s.time < release))
                    release = s.time;
            double lastRun = -1;
            for (auto& m : r.moves)
                if (m.player == 0 && (m.code == 1400 || m.code == 1450) && !m.turn && m.t0 + 1e-9 >= release)
                    lastRun = std::max(lastRun, m.t1);
            if (release > 0 && lastRun > 0 && r.end <= lastRun + kH + 1e-6) ++ends;
            else
                why += " " + tag + ": release " + std::to_string(release) + ", last run arrives " + std::to_string(lastRun) +
                       ", end " + std::to_string(r.end) + ";";
        }
    CHECK_EQ(fights, static_cast<size_t>(28));
    std::printf("5356: fights %zu, deaths on %zu (deepest %zu), off %zu (last by index %zu), kills %zu, spares %zu, "
                "ends at the walker %zu\n",
                fights, deathsOn, deepOn, deathsOff, lastOff, kills, spares, ends);
    if (!why.empty()) c5r::test::fail(__FILE__, __LINE__, "5356:" + why);
    CHECK_EQ(deepOn, deathsOn);
    CHECK_EQ(lastOff, deathsOff);   // off: LastFirst, the rule before 5356
    CHECK_EQ(spares, kills);
    CHECK_EQ(ends, kills);
    CHECK(cutShapes == (std::set<std::string>{"kn4-kill", "kn5-kill"}));   // 5377-knob: the cut branch above
    // off: the place is not read; with rider_line_slots off the knob is not read
    {
        CombatParams a, b, c, d;
        a.rider_deepest_dies = b.rider_deepest_dies = false;   // 5356-knob
        b.rider_kill_spare_fwd = -30.0f;                         // 5356-knob
        b.rider_kill_spare_left = 40.0f;                         // 5356-knob
        c.rider_line_slots = d.rider_line_slots = false;
        d.rider_deepest_dies = false;                            // 5356-knob
        a.type2_phase2 = b.type2_phase2 = c.type2_phase2 = d.type2_phase2 = true;
        Clips c1, c2, c3, c4;
        CHECK_EQ(dump(choreograph(melee(20, 100), fourRiders(), liveKillSpearmen(), c1, a)),
                 dump(choreograph(melee(20, 100), fourRiders(), liveKillSpearmen(), c2, b)));
        CHECK_EQ(dump(choreograph(melee(20, 100), fourRiders(), liveKillSpearmen(), c3, c)),
                 dump(choreograph(melee(20, 100), fourRiders(), liveKillSpearmen(), c4, d)));
    }
}

// 5377 (CombatParams::rider_picks_by_index; unit-combat-server.md 18.105, 18.102 (7)): which defender figures the riders'
// paths take. Stock [L, the 8 kn_kill / kn_kill_b sampler records on the live facings]: the marked (1280) figures, the
// ride's deaths, are the lowest-index standing figures within 7 units of a rider's straight path: kn_kill (60 -> 93, not
// a kill) {0, 1, 3}, its phase-4 death figure 4 (6.3 units from the C slot, 8.9 from E) and figure 2 stands to the end
// without a run; kn_kill_b (a kill) {0, 1, 3, 4}, figure 2 the spare. Route S's F4 (its turn over the riders) took
// figure 4 on the C path and left figure 2, which 5356's S2 then ran 11 units in kn_kill. The shapes: kn_kill's riders
// (four, at stock's start places in w208u's record relative to their unit's root) against kn_kill_b's defender
// (liveKillSpearmen: figures 0-4 standing, its root) at 93 (kn-stock) and 100 (knb-stock), and 5356's kn-live / knb-live
// (fourRiders in a column), seeds 1-4, phase 2 on, no end home. On (the default): in the stock-placed shapes the 1280
// figures before the riders stand are stock's and each is landed on by stock's rider (the one within the path width
// whose landing lies earliest along its ride: the A rider takes 0, 1 and 3, the C rider 4 in the kill [L 68 of 68
// stock killers]), every planned death is paid, in kn-stock figure 4 dies after the riders
// stand (phase 4) and figure 2 neither dies nor runs (no defender move over 2 units before the first landing), and in
// knb-stock figure 2 is the one figure that runs; in every shape the marks are the ride's deaths, no rider 1120 or 1140
// after the gate and nothing noted "5350 re-charge". Off: kn-stock's marks are not stock's (F4's turn). With
// rider_line_slots off the knob is not read.
namespace {
CombatUnitFigures stockKnRiders() {   // w208u kn_kill's four riders (attack frame from their unit's root: 5.8/-11.3,
    // -6.1/-13.5, 14.5/-1.1, -12.6/10.2; the defender's root 63.8 ahead), placed against liveKillSpearmen's root (110, 20)
    CombatUnitFigures u = placed(0, 1, rider("K", 4), {{52, 9}, {40, 7}, {61, 19}, {34, 30}});
    u.has_centre = true;
    u.centre_x = 46;
    u.centre_y = 20;
    return u;
}
}  // namespace

C5R_TEST(the_ride_picks_take_the_figures_on_the_paths_in_figure_order) {
    CHECK(CombatParams().rider_picks_by_index);   // 5377-knob: on by default (D255)
    struct Shape {
        const char* name;
        CombatUnitFigures a, d;
        int32_t df;
        bool stock;
        std::set<uint16_t> marks;   // stock's (the stock-placed shapes only)
        int p4;                     // stock's phase-4 defender death (-1: none named)
        std::map<int, int> killer;  // stock's: ride death -> the rider that lands on it (w208u's records [L])
    };
    const std::vector<Shape> shapes = {
        {"kn-stock", stockKnRiders(), liveKillSpearmen(), 93, true, {0, 1, 3}, 4, {{0, 0}, {1, 0}, {3, 0}}},
        {"knb-stock", stockKnRiders(), liveKillSpearmen(), 100, true, {0, 1, 3, 4}, 2, {{0, 0}, {1, 0}, {3, 0}, {4, 1}}},
        {"kn-live", fourRiders(), liveKillSpearmen(), 93, false, {}, -1, {}},
        {"knb-live", fourRiders(), liveKillSpearmen(), 100, false, {}, -1, {}}};
    size_t fights = 0, stockMarks = 0, offStock = 0, stockFights = 0;
    std::string why;
    for (const Shape& sh : shapes)
        for (uint64_t seed = 1; seed <= 4; ++seed) {
            CombatParams on, off;
            on.seed = off.seed = seed;
            on.type2_phase2 = off.type2_phase2 = true;
            on.limit = off.limit = 15.0;
            off.rider_picks_by_index = false;   // 5377-knob
            // 5520: the figure order is read for a damaged defender only with rider_corridor_damaged off; these shapes
            // lay the defender with seed 0 (liveKillSpearmen), where the corridor gives kn-stock {0, 1, 4} (18.118), so
            // the case keeps main's seed-0 damaged rule and the 5520 case covers the corridor there
            on.rider_corridor_damaged = off.rider_corridor_damaged = false;   // 5520-knob
            Clips c1, c2;
            const CombatResult r = choreograph(melee(20, sh.df), sh.a, sh.d, c1, on);
            const CombatResult q = choreograph(melee(20, sh.df), sh.a, sh.d, c2, off);
            const std::string tag = std::string(sh.name) + " seed " + std::to_string(seed);
            CHECK(r.status.ok() && q.status.ok());
            if (r.at_limit) c5r::test::fail(__FILE__, __LINE__, tag + ": at the limit");
            CHECK_EQ(r.defender.died, r.defender.planned);
            CHECK_EQ(r.attacker.died, r.attacker.planned);
            CHECK_EQ(r.defender.died, q.defender.died);
            ++fights;
            int rider = -1;
            const double rideEnd = firstRideEnd(r, rider), qRideEnd = firstRideEnd(q, rider);
            CHECK(rideEnd > 0 && qRideEnd > 0);
            std::set<uint16_t> marked, rideDeaths, qMarked;
            std::map<uint16_t, double> died;
            for (auto& s : r.steps) {
                if (s.player != 63) continue;
                if (s.state == FigState::Dying && !died.count(s.figure)) died[s.figure] = s.time;
                if (s.time > rideEnd + kH + 1e-9) continue;
                if (s.state == FigState::Defend && s.code == 1280) marked.insert(s.figure);
                if (s.state == FigState::Dying) rideDeaths.insert(s.figure);
            }
            for (auto& s : q.steps)
                if (s.player == 63 && s.time <= qRideEnd + kH + 1e-9 && s.state == FigState::Defend && s.code == 1280)
                    qMarked.insert(s.figure);
            auto list = [](const std::set<uint16_t>& v) {
                std::string o;
                for (uint16_t f : v) o += " " + std::to_string(f);
                return o;
            };
            if (marked != rideDeaths) why += " " + tag + ": marked" + list(marked) + ", ride deaths" + list(rideDeaths) + ";";
            // no re-charge after the gate
            size_t rech = 0;
            for (auto& m : r.moves)
                if (m.player == 0 && m.code == 1120 && !m.turn && m.t0 > rideEnd + 1e-9) ++rech;
            for (auto& st : r.steps)
                if (st.player == 0 && st.state == FigState::Strike && st.code == 1140 && st.time > rideEnd + 1e-9) ++rech;
            for (auto& nt : r.notes)
                if (nt.text.find("5350 re-charge") != std::string::npos) ++rech;
            if (rech) why += " " + tag + ": " + std::to_string(rech) + " re-charges or 1140s after the gate;";
            if (!sh.stock) continue;
            ++stockFights;
            if (marked == sh.marks) ++stockMarks;
            else why += " " + tag + ": marked" + list(marked) + ", stock's" + list(sh.marks) + ";";
            if (qMarked != sh.marks) ++offStock;
            // which rider lands on each ride death: the first attacker hit on it before the riders stand
            std::map<int, int> killer;
            for (auto& h : r.hits)
                if (h.player == 0 && h.target_player == 63 && h.time <= rideEnd + kH + 1e-9 && rideDeaths.count(
                        static_cast<uint16_t>(h.target_figure)) && !killer.count(h.target_figure))
                    killer[h.target_figure] = h.figure;
            if (killer != sh.killer) {
                why += " " + tag + ": killers";
                for (auto& kv : killer) why += " " + std::to_string(kv.first) + "<-r" + std::to_string(kv.second);
                why += ";";
            }
            // the phase-4 death and, in kn_kill, figure 2 standing without a run
            if (!died.count(static_cast<uint16_t>(sh.p4)) || died[static_cast<uint16_t>(sh.p4)] <= rideEnd)
                why += " " + tag + ": figure " + std::to_string(sh.p4) + " does not die in phase 4;";
            const double landing = firstHitOf(r, 0, -1);
            CHECK(landing > 0);
            std::set<uint16_t> ran;
            for (auto& m : r.moves)
                if (m.player == 63 && !m.turn && m.t0 < landing - 1e-9 && std::hypot(m.x1 - m.x0, m.y1 - m.y0) > 2.0)
                    ran.insert(m.figure);
            if (sh.df == 93) {
                if (died.count(2)) why += " " + tag + ": figure 2 dies;";
                if (ran.count(2)) why += " " + tag + ": figure 2 runs before the first landing;";
            } else if (ran != std::set<uint16_t>{2}) {
                why += " " + tag + ": runners before the first landing" + list(ran) + " (stock: 2);";
            }
        }
    CHECK_EQ(fights, static_cast<size_t>(16));
    std::printf("5377: fights %zu, stock-placed %zu, stock's marks %zu, off not stock's %zu\n", fights, stockFights,
                stockMarks, offStock);
    if (!why.empty()) c5r::test::fail(__FILE__, __LINE__, "5377:" + why);
    CHECK_EQ(stockMarks, stockFights);
    CHECK(offStock > 0);   // off: F4's turn over the riders, the rule before 5377
    // 5073's make-way places: a whole unit keeps them on its standing figures' centroid even with its root given 4 units
    // off it (only a damaged unit's stand on the root): every run before the first landing that is not 5356's spare
    // heads for its own index's place of 5073's table on the centroid frame (forward to the attacker's centroid), and at
    // least one run would miss the root frame's place by more than 0.5 units
    {
        static const double kPlace[12][2] = {{27.6, -16.9}, {16.8, -13.7}, {13.6, -24.5}, {2.7, -21.3}, {-0.5, -32.2},
                                             {28.5, 15.4},  {17.5, 12.8},  {14.8, 23.8},  {3.8, 21.1},  {1.2, 32.1},
                                             {-0.8, -32.3}, {-3.4, -21.3}};
        CombatUnitFigures d = liveFacingSpearmen();
        d.has_centre = true;
        d.centre_x = 110;
        d.centre_y = 24;
        const CombatUnitFigures a = fiveRiders();
        size_t runs = 0, onCentroid = 0, offRoot = 0;
        for (uint64_t seed = 1; seed <= 4; ++seed) {
            CombatParams p;
            p.seed = seed;
            p.type2_phase2 = true;
            Clips c;
            const CombatResult r = choreograph(melee(20, 36), a, d, c, p);
            CHECK(r.status.ok() && !r.at_limit);
            const double landing = firstHitOf(r, 0, -1);
            CHECK(landing > 0);
            double ax = 0, ay = 0, cx = 0, cy = 0;
            for (size_t i = 0; i < a.x.size(); ++i) {
                ax += a.x[i] / a.x.size();
                ay += a.y[i] / a.x.size();
            }
            for (size_t i = 0; i < d.x.size(); ++i) {
                cx += d.x[i] / d.x.size();
                cy += d.y[i] / d.x.size();
            }
            std::set<uint16_t> dies;
            for (auto& s : r.steps)
                if (s.player == 63 && s.state == FigState::Dying) dies.insert(s.figure);
            for (auto& m : r.moves) {
                if (m.player != 63 || m.turn || !(m.t0 < landing - 1e-9)) continue;
                const double len = std::hypot(m.x1 - m.x0, m.y1 - m.y0);
                if (len < 1e-3 || dies.count(m.figure)) continue;   // 5356's spare is doomed; 5073 runs no doomed figure
                ++runs;
                auto missBy = [&](double ox, double oy) {   // the run's end from the line start -> its place on frame o
                    double fx = ax - ox, fy = ay - oy;
                    const double fl = std::hypot(fx, fy);
                    fx /= fl;
                    fy /= fl;
                    const double px = ox + fx * kPlace[m.figure][0] - fy * kPlace[m.figure][1];
                    const double py = oy + fy * kPlace[m.figure][0] + fx * kPlace[m.figure][1];
                    const double vx = px - m.x0, vy = py - m.y0, vl = std::hypot(vx, vy);
                    return std::fabs((m.x1 - m.x0) * vy - (m.y1 - m.y0) * vx) / vl;
                };
                if (missBy(cx, cy) < 0.05) ++onCentroid;
                if (missBy(d.centre_x, d.centre_y) > 0.5) ++offRoot;
            }
        }
        std::printf("5377: whole unit, root 4 off: runs %zu, toward the centroid frame's place %zu, off the root frame's "
                    "%zu\n", runs, onCentroid, offRoot);
        CHECK(runs > 0);
        CHECK_EQ(onCentroid, runs);
        CHECK(offRoot > 0);
    }
    // with rider_line_slots off the knob is not read
    {
        CombatParams c, d;
        c.rider_line_slots = d.rider_line_slots = false;
        d.rider_picks_by_index = false;   // 5377-knob
        c.type2_phase2 = d.type2_phase2 = true;
        Clips c3, c4;
        CHECK_EQ(dump(choreograph(melee(20, 93), stockKnRiders(), liveKillSpearmen(), c3, c)),
                 dump(choreograph(melee(20, 93), stockKnRiders(), liveKillSpearmen(), c4, d)));
    }
}

// 5398 (CombatParams::rider_picks_by_corridor; unit-combat-server.md 18.114; server/evidence/0042/5398/): which figures
// stock's riders mark in a WHOLE 12-figure defender. Stock's phase-3 entry [C, static read of EXE 4390913, behaviour
// only]: per rider (figure order) a list of every participant's figures (attacker first, then defender, each in figure
// order; not the rider) inside its corridor toward its slot (along the way at least 0 and less than its length plus
// the figure's MoveRadius; off it less than the rider's MoveRadius plus the figure's), then the marks round over the
// riders by depth (each rider's first entry, then each one's second, ...; an attacker entry or a figure already marked
// gives nothing). Route S's slot is where stock's rider reached its line; stock's slot lies further along the ride, by
// rider_corridor_beyond (2.25 [I]: every one of the 20 Knight records is named exactly for 1.75-2.75). The shapes: four
// stock records [L], the riders and the standing defender figures at their start places in the attack frame (forward
// from the attacker's root to the defender's, left of forward), the defender's root at the record's distance: W91 run 1
// wh_knight (12 standing, 7 deaths: stock's marks {0, 1, 4, 7, 8, 9}; main's rule on route S's slot table
// {0, 1, 3, 4, 5, 6}), W91 run 2 wh_knight_pike (12 standing, 4 deaths: {0, 1, 8} against {0, 1, 2}), and w208u's
// kn_kill (5 of 12 standing, 4 deaths, four riders: {0, 1, 3}) and kn_kill_b (a kill: {0, 1, 3, 4}): a DAMAGED defender
// takes the corridor too since 5520 (rider_corridor_damaged; its case below), which names stock's marks here as 5377's
// figure order does; *5520, 2026-12-12: was "keeps 5377's figure order (the switch acts on a whole defender only, a
// product compromise [I] ...)": the seed-0 starts that named kn_kill {0, 1, 4} were the offline formation seed*;
// seeds 1-4, phase 2 on. On (the default): the 1280 marks before the riders stand are stock's
// and are the ride's deaths, every planned death is paid, no rider 1120 or 1140 after the gate. Off: the marks are
// main's. With rider_line_slots off the switch is not read.
namespace {
// the figures at their attack-frame places (world = frame: x forward, y left), the unit's root at (cx, cy)
CombatUnitFigures placed5398(int32_t player, int32_t id, CombatMemberArt m, const double (*at)[2], size_t n, double cx,
                             double cy) {
    m.count = static_cast<int>(n);
    CombatUnitFigures u = unit(player, id, {m});
    for (size_t i = 0; i < n; ++i) {
        u.x.push_back(static_cast<float>(at[i][0]));
        u.y.push_back(static_cast<float>(at[i][1]));
    }
    u.has_centre = true;
    u.centre_x = static_cast<float>(cx);
    u.centre_y = static_cast<float>(cy);
    return u;
}
// the attack frame's places (forward, left) of server/evidence/0042/5377/pick-stock.txt (the 'new' record's starts)
const double kW91KnightA[5][2] = {{4.6, -10.4}, {-5.3, -14.1}, {14.2, -0.7}, {-12.7, 9.9}, {-0.9, 15.4}};
const double kW91KnightD[12][2] = {{72.9, -7.4}, {64.1, -14.0}, {82.9, -0.2}, {53.5, -16.9}, {68.6, 2.3}, {59.9, -3.0},
                                   {77.7, 9.4},  {49.0, -7.5},  {63.3, 10.5}, {53.7, 6.0},   {73.0, 17.9}, {42.7, 2.7}};
const double kW91PikeA[5][2] = {{4.5, -9.9}, {-5.4, -14.6}, {14.6, -1.7}, {-12.4, 9.2}, {-1.2, 17.0}};
const double kW91PikeD[12][2] = {{71.4, -7.3}, {64.7, -11.3}, {78.0, 1.1}, {54.1, -12.6}, {84.0, 9.4}, {43.6, -11.4},
                                 {65.9, 4.0},  {57.5, -0.0},  {72.2, 10.4}, {49.1, -1.7}, {77.4, 20.6}, {38.7, -1.1}};
const double kW208KnA[4][2] = {{5.8, -11.3}, {-6.1, -13.5}, {14.5, -1.1}, {-12.6, 10.2}};
const double kW208KnD[5][2] = {{73.5, -8.0}, {65.0, -13.4}, {82.9, -0.7}, {53.7, -17.1}, {69.5, 2.9}};
const double kW208KnbA[4][2] = {{4.6, -10.4}, {-5.3, -14.1}, {14.2, -0.7}, {-12.7, 9.9}};
const double kW208KnbD[5][2] = {{72.9, -7.4}, {64.1, -14.0}, {82.9, -0.2}, {53.5, -16.9}, {68.6, 2.3}};
// a damaged 12-figure defender with figures 0-4 standing at `at`
CombatUnitFigures damaged5398(const double (*at)[2], double cx) {
    CombatUnitFigures u = placed5398(63, 2, soldier("S", 5), at, 5, cx, 0);
    u.members[0].count = 12;
    u.standing = {0, 1, 2, 3, 4};
    return u;
}
}  // namespace

C5R_TEST(the_ride_marks_take_stock_s_corridor_lists_by_depth_in_a_whole_unit) {
    CHECK(CombatParams().rider_picks_by_corridor);                       // 5398-knob: on by default (D255)
    CHECK_NEAR(CombatParams().rider_corridor_beyond, 2.25, 1e-6);        // 5398-knob
    struct Shape {
        const char* name;
        CombatUnitFigures a, d;
        int32_t df;
        uint32_t deaths;
        std::set<uint16_t> marks, offMarks;   // stock's; main's rule (5377's figure order) on route S's slot table
    };
    const std::vector<Shape> shapes = {
        {"w91-1 wh_knight", placed5398(0, 1, rider("K", 5), kW91KnightA, 5, 0, 0),
         placed5398(63, 2, soldier("S", 12), kW91KnightD, 12, 63.4, 0), 60, 7, {0, 1, 4, 7, 8, 9}, {0, 1, 3, 4, 5, 6}},
        {"w91-2 wh_knight_pike", placed5398(0, 1, rider("K", 5), kW91PikeA, 5, 0, 0),
         placed5398(63, 2, soldier("S", 12), kW91PikeD, 12, 63.1, 0), 35, 4, {0, 1, 8}, {0, 1, 2}},
        {"w208u kn_kill", placed5398(0, 1, rider("K", 4), kW208KnA, 4, 0, 0), damaged5398(kW208KnD, 63.8), 93, 4,
         {0, 1, 3}, {0, 1, 3}},
        {"w208u kn_kill_b", placed5398(0, 1, rider("K", 4), kW208KnbA, 4, 0, 0), damaged5398(kW208KnbD, 63.4), 100, 5,
         {0, 1, 3, 4}, {0, 1, 3, 4}}};
    size_t fights = 0, stockMarks = 0, offMain = 0;
    std::string why;
    auto list = [](const std::set<uint16_t>& v) {
        std::string o;
        for (uint16_t f : v) o += " " + std::to_string(f);
        return o;
    };
    for (const Shape& sh : shapes)
        for (uint64_t seed = 1; seed <= 4; ++seed) {
            CombatParams on, off;
            on.seed = off.seed = seed;
            on.type2_phase2 = off.type2_phase2 = true;
            on.limit = off.limit = 15.0;
            off.rider_picks_by_corridor = false;   // 5398-knob
            Clips c1, c2;
            const CombatResult r = choreograph(melee(20, sh.df), sh.a, sh.d, c1, on);
            const CombatResult q = choreograph(melee(20, sh.df), sh.a, sh.d, c2, off);
            const std::string tag = std::string(sh.name) + " seed " + std::to_string(seed);
            CHECK(r.status.ok() && q.status.ok());
            if (r.at_limit) c5r::test::fail(__FILE__, __LINE__, tag + ": at the limit");
            CHECK_EQ(r.defender.planned, sh.deaths);
            CHECK_EQ(r.defender.died, r.defender.planned);
            CHECK_EQ(r.attacker.died, r.attacker.planned);
            ++fights;
            int rider = -1;
            const double rideEnd = firstRideEnd(r, rider), qRideEnd = firstRideEnd(q, rider);
            CHECK(rideEnd > 0 && qRideEnd > 0);
            std::set<uint16_t> marked, rideDeaths, qMarked;
            for (auto& s : r.steps) {
                if (s.player != 63 || s.time > rideEnd + kH + 1e-9) continue;
                if (s.state == FigState::Defend && s.code == 1280) marked.insert(s.figure);
                if (s.state == FigState::Dying) rideDeaths.insert(s.figure);
            }
            for (auto& s : q.steps)
                if (s.player == 63 && s.time <= qRideEnd + kH + 1e-9 && s.state == FigState::Defend && s.code == 1280)
                    qMarked.insert(s.figure);
            if (marked != rideDeaths) why += " " + tag + ": marked" + list(marked) + ", ride deaths" + list(rideDeaths) + ";";
            if (marked == sh.marks) ++stockMarks;
            else why += " " + tag + ": marked" + list(marked) + ", stock's" + list(sh.marks) + ";";
            if (qMarked == sh.offMarks) ++offMain;
            else why += " " + tag + ": off marked" + list(qMarked) + ", main's" + list(sh.offMarks) + ";";
            size_t rech = 0;
            for (auto& m : r.moves)
                if (m.player == 0 && m.code == 1120 && !m.turn && m.t0 > rideEnd + 1e-9) ++rech;
            for (auto& st : r.steps)
                if (st.player == 0 && st.state == FigState::Strike && st.code == 1140 && st.time > rideEnd + 1e-9) ++rech;
            if (rech) why += " " + tag + ": " + std::to_string(rech) + " re-charges or 1140s after the gate;";
        }
    CHECK_EQ(fights, static_cast<size_t>(16));
    std::printf("5398: fights %zu, stock's marks %zu, off = main's %zu\n", fights, stockMarks, offMain);
    if (!why.empty()) c5r::test::fail(__FILE__, __LINE__, "5398:" + why);
    CHECK_EQ(stockMarks, fights);
    CHECK_EQ(offMain, fights);
    // with rider_line_slots off the switch is not read
    {
        CombatParams c, d;
        c.rider_line_slots = d.rider_line_slots = false;
        d.rider_picks_by_corridor = false;   // 5398-knob
        c.type2_phase2 = d.type2_phase2 = true;
        Clips c3, c4;
        CHECK_EQ(dump(choreograph(melee(20, 60), shapes[0].a, shapes[0].d, c3, c)),
                 dump(choreograph(melee(20, 60), shapes[0].a, shapes[0].d, c4, d)));
    }
}

// 5520 (CombatParams::rider_corridor_damaged; unit-combat-server.md 18.118; render/evidence/0042/5520/): 5398's corridor
// lists for a DAMAGED defender too. Route S's live-facing defender starts lay 0.9-1.5 units off stock's only by the
// formation seed [L: every one of the 20 Knight records' defender starts is the formation slot rule with its own seed,
// rms 0.003-0.004, fitdef-stock.txt]; with each record's seed the corridor names kn 8 of 8 for every defender
// [C: prod-slot.txt], so stock's one loop [C 18.114 (2)] serves both cases and 5398's whole-unit split goes. The shapes
// (shapes5520.py, attack frame as 5398's, on 5088's slot table: no facing given): w208u kn_kill's four riders against
// its damaged defender (figures 0-4 standing, 60 -> 93, four deaths) laid by route S's placement rule (Phalanx, all 12
// members) with the record's seed 43 (stock's starts: corridor and figure order both {0, 1, 3}, stock's) and with seed 0
// (what trigger_scene and test_combat laid before 5520: the corridor {0, 1, 4}, stock's rule on that geometry [C];
// main's figure order {0, 1, 3}); seeds 1-4, phase 2 on. On (the default): the 1280 marks before the riders stand are
// the corridor's and the ride's deaths, every planned death paid, no rider 1120 or 1140 after the gate. Off: main's
// figure order in both. With rider_picks_by_corridor off the switch is not read.
namespace {
const double kW208KnSeed0D[5][2] = {{73.7, -9.0}, {65.4, -13.7}, {83.4, -1.6}, {53.4, -17.4}, {69.1, 1.7}};
}  // namespace

C5R_TEST(the_ride_marks_take_the_corridor_lists_in_a_damaged_unit_too) {
    CHECK(CombatParams().rider_corridor_damaged);   // 5520-knob: on by default (D255)
    struct Shape {
        const char* name;
        CombatUnitFigures a, d;
        std::set<uint16_t> marks, offMarks;   // the corridor's (on); main's figure order (off)
    };
    const std::vector<Shape> shapes = {
        {"w208u kn_kill seed 43", placed5398(0, 1, rider("K", 4), kW208KnA, 4, 0, 0), damaged5398(kW208KnD, 63.8),
         {0, 1, 3}, {0, 1, 3}},
        {"w208u kn_kill seed 0", placed5398(0, 1, rider("K", 4), kW208KnA, 4, 0, 0), damaged5398(kW208KnSeed0D, 63.8),
         {0, 1, 4}, {0, 1, 3}}};
    size_t fights = 0, onMarks = 0, offMain = 0;
    std::string why;
    auto list = [](const std::set<uint16_t>& v) {
        std::string o;
        for (uint16_t f : v) o += " " + std::to_string(f);
        return o;
    };
    for (const Shape& sh : shapes)
        for (uint64_t seed = 1; seed <= 4; ++seed) {
            CombatParams on, off;
            on.seed = off.seed = seed;
            on.type2_phase2 = off.type2_phase2 = true;
            on.limit = off.limit = 15.0;
            off.rider_corridor_damaged = false;   // 5520-knob
            Clips c1, c2;
            const CombatResult r = choreograph(melee(20, 93), sh.a, sh.d, c1, on);
            const CombatResult q = choreograph(melee(20, 93), sh.a, sh.d, c2, off);
            const std::string tag = std::string(sh.name) + " seed " + std::to_string(seed);
            CHECK(r.status.ok() && q.status.ok());
            if (r.at_limit) c5r::test::fail(__FILE__, __LINE__, tag + ": at the limit");
            CHECK_EQ(r.defender.planned, 4u);
            CHECK_EQ(r.defender.died, r.defender.planned);
            CHECK_EQ(r.attacker.died, r.attacker.planned);
            ++fights;
            int rider = -1;
            const double rideEnd = firstRideEnd(r, rider), qRideEnd = firstRideEnd(q, rider);
            CHECK(rideEnd > 0 && qRideEnd > 0);
            std::set<uint16_t> marked, rideDeaths, qMarked;
            for (auto& s : r.steps) {
                if (s.player != 63 || s.time > rideEnd + kH + 1e-9) continue;
                if (s.state == FigState::Defend && s.code == 1280) marked.insert(s.figure);
                if (s.state == FigState::Dying) rideDeaths.insert(s.figure);
            }
            for (auto& s : q.steps)
                if (s.player == 63 && s.time <= qRideEnd + kH + 1e-9 && s.state == FigState::Defend && s.code == 1280)
                    qMarked.insert(s.figure);
            if (marked != rideDeaths) why += " " + tag + ": marked" + list(marked) + ", ride deaths" + list(rideDeaths) + ";";
            if (marked == sh.marks) ++onMarks;
            else why += " " + tag + ": marked" + list(marked) + ", the corridor's" + list(sh.marks) + ";";
            if (qMarked == sh.offMarks) ++offMain;
            else why += " " + tag + ": off marked" + list(qMarked) + ", main's" + list(sh.offMarks) + ";";
            size_t rech = 0;
            for (auto& m : r.moves)
                if (m.player == 0 && m.code == 1120 && !m.turn && m.t0 > rideEnd + 1e-9) ++rech;
            for (auto& st : r.steps)
                if (st.player == 0 && st.state == FigState::Strike && st.code == 1140 && st.time > rideEnd + 1e-9) ++rech;
            if (rech) why += " " + tag + ": " + std::to_string(rech) + " re-charges or 1140s after the gate;";
        }
    CHECK_EQ(fights, static_cast<size_t>(8));
    std::printf("5520: fights %zu, the corridor's marks %zu, off = main's %zu\n", fights, onMarks, offMain);
    if (!why.empty()) c5r::test::fail(__FILE__, __LINE__, "5520:" + why);
    CHECK_EQ(onMarks, fights);
    CHECK_EQ(offMain, fights);
    // with rider_picks_by_corridor off the switch is not read
    {
        CombatParams c, d;
        c.rider_picks_by_corridor = d.rider_picks_by_corridor = false;
        d.rider_corridor_damaged = false;   // 5520-knob
        c.type2_phase2 = d.type2_phase2 = true;
        Clips c3, c4;
        CHECK_EQ(dump(choreograph(melee(20, 93), shapes[1].a, shapes[1].d, c3, c)),
                 dump(choreograph(melee(20, 93), shapes[1].a, shapes[1].d, c4, d)));
    }
}

// 5517 (CombatParams::rider_slots_formation; unit-combat-server.md 18.116; render/evidence/0042/5517/): WHERE stock's
// rider slot table stands per fight. W91's sampler wrote the attacker's table (participant + 0x2B8C) at the phase-3 line:
// the attacker's own formation layout (its start places, figure i in slot i) turned from its facing to face the defender
// and moved onto the defender's root [L: 12 of 12 W91 Knight records within 0.03 units]; each rider stops short of its
// entry by the step rule (the first step within MoveRadius at MoveRate x 64) and 5398's corridor runs to the entry. The
// shapes: four stock records [L] in the plot frame (x from the attacker's plot centre to the defender's, y left), both
// roots the plot centres, the attacker's facing 30 degrees (its yaw, every record): w208u wh_knight (12 standing, 4
// deaths; stock's marks {0, 4, 6}; 5088's fixed table named {0, 4, 8}), W91-2 wh_knight (7 deaths; {0, 1, 4, 7, 8, 11}),
// W91-1 wh_knight (7 deaths; {0, 1, 4, 7, 8, 9}) and w208u kn_kill (four riders of five, a damaged defender: 5377's figure
// order, {0, 1, 3}); seeds 1-4, phase 2 on. On (the default): the 1280 marks before the riders stand are stock's and are
// the ride's deaths, every rider's ride ends within 0.5 units of the line the record's rider reached, every planned death
// is paid, no rider 1120 or 1140 after the gate. Off: every ride ends on 5088's table on the roots (main's). Main's table
// for the fight (the same result as off) without the attacker's facing, without either root, with a rider's member
// missing (one rider of five standing) and with a rider's entry within MoveRadius + 1 of it; with rider_line_slots off
// the switch is not read.
namespace {
// a unit of `count` figures whose standing figures 0 .. n-1 stand at `at` (the plot frame), its root at (cx, 0); with a
// facing of 30 degrees (the stock records' attacker yaw) when `facing`
CombatUnitFigures placed5517(int32_t player, int32_t id, CombatMemberArt m, int count, const double (*at)[2], size_t n,
                             double cx, bool facing) {
    m.count = count;
    CombatUnitFigures u = unit(player, id, {m});
    u.standing.clear();
    for (size_t i = 0; i < n; ++i) {
        u.standing.push_back(static_cast<uint16_t>(i));
        u.x.push_back(static_cast<float>(at[i][0]));
        u.y.push_back(static_cast<float>(at[i][1]));
    }
    u.has_centre = true;
    u.centre_x = static_cast<float>(cx);
    u.centre_y = 0.0f;
    if (facing) {
        u.has_facing = true;
        u.facing_yaw = 0.52359877559829887f;
    }
    return u;
}
// render/evidence/0042/5517/shapes5517.py (the 'new' record's starts and each rider's line, the plot frame)
const double k5517W208KnightA[5][2] = {{6.21, -12.24}, {-6.16, -14.12}, {16.41, -3.55}, {-10.96, 9.07}, {-1.95, 14.77}};
const double k5517W208KnightD[12][2] = {{74.02, -8.58}, {64.44, -12.40}, {83.41, -0.14}, {54.94, -16.10},
                                        {69.76, 2.26},  {58.60, -3.88},  {77.93, 9.07},  {48.91, -7.27},
                                        {63.61, 11.53}, {53.51, 5.41},   {72.01, 19.05}, {44.21, 1.73}};
const double k5517W208KnightL[5][2] = {{71.19, -12.38}, {48.12, -5.36}, {74.67, -0.87}, {47.27, 5.88}, {73.02, 12.52}};
const double k5517W912KnightA[5][2] = {{4.91, -10.00}, {-4.46, -17.44}, {15.73, -2.01}, {-11.46, 7.35}, {-1.20, 14.48}};
const double k5517W912KnightD[12][2] = {{73.73, -7.90}, {64.52, -12.68}, {83.48, 0.28}, {54.48, -17.47},
                                        {69.06, 1.06},  {59.18, -3.00},  {77.45, 7.84}, {49.89, -7.48},
                                        {64.04, 12.25}, {54.84, 5.73},   {72.93, 18.41}, {43.23, 2.21}};
const double k5517W912KnightL[5][2] = {{74.89, -12.51}, {49.54, -6.72}, {72.43, -0.80}, {48.56, 6.25}, {70.41, 12.71}};
const double k5517W911KnightA[5][2] = {{5.37, -11.90}, {-4.38, -15.88}, {14.73, -1.97}, {-12.49, 7.85}, {-0.84, 13.71}};
const double k5517W911KnightD[12][2] = {{73.51, -6.94}, {64.94, -13.79}, {83.37, 0.51}, {54.44, -16.99},
                                        {68.99, 2.64},  {60.46, -2.87},  {77.88, 10.02}, {49.68, -7.72},
                                        {63.42, 10.72}, {53.99, 5.93},   {72.95, 18.35}, {43.05, 2.30}};
const double k5517W911KnightL[5][2] = {{73.69, -11.73}, {48.26, -7.32}, {74.75, -1.31}, {49.14, 6.21}, {70.82, 11.84}};
const double k5517W208KnA[4][2] = {{6.50, -12.21}, {-5.34, -14.65}, {14.92, -1.85}, {-12.35, 8.90}};
const double k5517W208KnD[5][2] = {{74.10, -7.46}, {65.71, -13.01}, {83.30, 0.03}, {54.53, -16.96}, {69.88, 3.34}};
const double k5517W208KnL[4][2] = {{71.52, -11.95}, {75.14, -0.92}, {70.03, 11.28}, {47.60, -5.61}};
// per rider figure: the end of its phase-3 ride (its 1120 moves before the riders' first ride ends; false: none)
bool rideEnd5517(const CombatResult& r, uint16_t figure, double end, double& x, double& y) {
    const FigureMove* last = nullptr;
    for (auto& m : r.moves)
        if (m.player == 0 && m.figure == figure && m.code == 1120 && !m.turn && m.t0 < end + 1e-9 &&
            (!last || m.t0 >= last->t0))
            last = &m;
    if (!last) return false;
    x = last->x1;
    y = last->y1;
    return true;
}
}  // namespace

C5R_TEST(the_rider_slot_table_is_the_attacker_s_layout_on_the_defender_s_root) {
    CHECK(CombatParams().rider_slots_formation);   // 5517-knob: on by default (D255)
    struct Shape {
        const char* name;
        CombatUnitFigures a, d;
        int32_t df;
        uint32_t deaths;
        std::set<uint16_t> marks;     // stock's
        const double (*lines)[2];     // per rider figure: stock's reached line
    };
    const std::vector<Shape> shapes = {
        {"w208u wh_knight", placed5517(0, 1, rider("K", 5), 5, k5517W208KnightA, 5, 0, true),
         placed5517(63, 2, soldier("S", 12), 12, k5517W208KnightD, 12, 64, false), 35, 4, {0, 4, 6}, k5517W208KnightL},
        {"w91-2 wh_knight", placed5517(0, 1, rider("K", 5), 5, k5517W912KnightA, 5, 0, true),
         placed5517(63, 2, soldier("S", 12), 12, k5517W912KnightD, 12, 64, false), 60, 7, {0, 1, 4, 7, 8, 11},
         k5517W912KnightL},
        {"w91-1 wh_knight", placed5517(0, 1, rider("K", 5), 5, k5517W911KnightA, 5, 0, true),
         placed5517(63, 2, soldier("S", 12), 12, k5517W911KnightD, 12, 64, false), 60, 7, {0, 1, 4, 7, 8, 9},
         k5517W911KnightL},
        {"w208u kn_kill", placed5517(0, 1, rider("K", 5), 5, k5517W208KnA, 4, 0, true),
         placed5517(63, 2, soldier("S", 12), 12, k5517W208KnD, 5, 64, false), 93, 4, {0, 1, 3}, k5517W208KnL}};
    static const double kSlot[5][2] = {{7.9, -12.3}, {-15.5, -5.8}, {10.3, -1.5}, {-15.3, 6.4}, {8.0, 11.5}};
    static const int kOrder5[5] = {0, 1, 2, 3, 4}, kOrder4[4] = {0, 2, 4, 1};
    size_t fights = 0, stockMarks = 0, atLines = 0, riders = 0, offOnTable = 0, offRiders = 0;
    std::string why;
    auto list = [](const std::set<uint16_t>& v) {
        std::string o;
        for (uint16_t f : v) o += " " + std::to_string(f);
        return o;
    };
    for (const Shape& sh : shapes)
        for (uint64_t seed = 1; seed <= 4; ++seed) {
            CombatParams on, off;
            on.seed = off.seed = seed;
            on.type2_phase2 = off.type2_phase2 = true;
            on.limit = off.limit = 15.0;
            off.rider_slots_formation = false;   // 5517-knob
            // 5518: the kn_kill record has a rider death (18.114: all 20 Knight records do), the shape's attacker (4 of 5
            // standing at final damage 20) none: the record's count (planned - 1) is main's rule
            if (std::string(sh.name) == "w208u kn_kill") on.rider_marks_all_without_attacker_deaths = false;    // 5518-knob
            if (std::string(sh.name) == "w208u kn_kill") off.rider_marks_all_without_attacker_deaths = false;   // 5518-knob
            Clips c1, c2;
            const CombatResult r = choreograph(melee(20, sh.df), sh.a, sh.d, c1, on);
            const CombatResult q = choreograph(melee(20, sh.df), sh.a, sh.d, c2, off);
            const std::string tag = std::string(sh.name) + " seed " + std::to_string(seed);
            CHECK(r.status.ok() && q.status.ok());
            if (r.at_limit) c5r::test::fail(__FILE__, __LINE__, tag + ": at the limit");
            CHECK_EQ(r.defender.planned, sh.deaths);
            CHECK_EQ(r.defender.died, r.defender.planned);
            CHECK_EQ(r.attacker.died, r.attacker.planned);
            ++fights;
            int last = -1;
            const double end = firstRideEnd(r, last), qEnd = firstRideEnd(q, last);
            CHECK(end > 0 && qEnd > 0);
            std::set<uint16_t> marked, rideDeaths, qMarked;
            for (auto& s : r.steps) {
                if (s.player != 63 || s.time > end + kH + 1e-9) continue;
                if (s.state == FigState::Defend && s.code == 1280) marked.insert(s.figure);
                if (s.state == FigState::Dying) rideDeaths.insert(s.figure);
            }
            for (auto& s : q.steps)
                if (s.player == 63 && s.time <= qEnd + kH + 1e-9 && s.state == FigState::Defend && s.code == 1280)
                    qMarked.insert(s.figure);
            if (marked != rideDeaths) why += " " + tag + ": marked" + list(marked) + ", ride deaths" + list(rideDeaths) + ";";
            if (marked == sh.marks) ++stockMarks;
            else why += " " + tag + ": marked" + list(marked) + ", stock's" + list(sh.marks) + " (off" + list(qMarked) + ");";
            const size_t n = sh.a.standing.size();
            for (uint16_t k = 0; k < n; ++k) {
                double x = 0, y = 0;
                ++riders;
                if (!rideEnd5517(r, k, end, x, y)) {
                    why += " " + tag + " rider " + std::to_string(k) + ": no ride;";
                    continue;
                }
                const double off5517 = std::hypot(x - sh.lines[k][0], y - sh.lines[k][1]);
                if (off5517 <= 0.5) ++atLines;
                else why += " " + tag + " rider " + std::to_string(k) + ": ends " + std::to_string(off5517) +
                            " from stock's line;";
                // off: main's table (5088's slots on the roots: forward +x from the attacker's root, left +y)
                ++offRiders;
                const double* s = kSlot[n == 5 ? kOrder5[k] : kOrder4[k]];
                if (rideEnd5517(q, k, qEnd, x, y) && std::hypot(x - (64.0 + s[0]), y - s[1]) <= 0.01) ++offOnTable;
                else why += " " + tag + " rider " + std::to_string(k) + ": off does not end on 5088's slot;";
            }
            size_t rech = 0;
            for (auto& m : r.moves)
                if (m.player == 0 && m.code == 1120 && !m.turn && m.t0 > end + 1e-9) ++rech;
            for (auto& st : r.steps)
                if (st.player == 0 && st.state == FigState::Strike && st.code == 1140 && st.time > end + 1e-9) ++rech;
            if (rech) why += " " + tag + ": " + std::to_string(rech) + " re-charges or 1140s after the gate;";
        }
    CHECK_EQ(fights, static_cast<size_t>(16));
    std::printf("5517: fights %zu, stock's marks %zu, riders %zu at stock's lines %zu, off on 5088's table %zu of %zu\n",
                fights, stockMarks, riders, atLines, offOnTable, offRiders);
    if (!why.empty()) c5r::test::fail(__FILE__, __LINE__, "5517:" + why);
    CHECK_EQ(stockMarks, fights);
    CHECK_EQ(atLines, riders);
    CHECK_EQ(offOnTable, offRiders);
    // main's table for the fight (the result equals off's) where the per-fight table cannot be built
    struct Fallback {
        const char* name;
        CombatUnitFigures a, d;
    };
    std::vector<Fallback> falls;
    {
        Fallback f{"no facing", shapes[0].a, shapes[0].d};
        f.a.has_facing = false;
        falls.push_back(f);
    }
    {
        Fallback f{"no attacker root", shapes[0].a, shapes[0].d};
        f.a.has_centre = false;
        falls.push_back(f);
    }
    {
        Fallback f{"no defender root", shapes[0].a, shapes[0].d};
        f.d.has_centre = false;
        falls.push_back(f);
    }
    {   // one rider of five standing: its slot (A) is the layout's member 1, which has no start place
        falls.push_back({"a member without a start place", placed5517(0, 1, rider("K", 5), 5, k5517W208KnightA, 1, 0, true),
                         shapes[0].d});
    }
    {   // the attacker facing the defender's root (no turn of the layout), that root where the first rider's entry (its
        // slot A: member 1's place moved by the roots' offset) lies 0.5 units ahead of the first rider
        Fallback f{"an entry within MoveRadius + 1", shapes[0].a, shapes[0].d};
        const float ox = static_cast<float>(k5517W208KnightA[0][0] - k5517W208KnightA[1][0] + 0.5);
        const float oy = static_cast<float>(k5517W208KnightA[0][1] - k5517W208KnightA[1][1]);
        f.d.centre_x = ox;
        f.d.centre_y = oy;
        f.a.facing_yaw = yawFacing(ox, oy);
        falls.push_back(f);
    }
    for (const Fallback& f : falls) {
        CombatParams on, off;
        on.seed = off.seed = 2;
        on.type2_phase2 = off.type2_phase2 = true;
        on.limit = off.limit = 15.0;
        off.rider_slots_formation = false;   // 5517-knob
        Clips c3, c4;
        const CombatResult r = choreograph(melee(20, 35), f.a, f.d, c3, on);
        CHECK(r.status.ok());
        if (dump(r) != dump(choreograph(melee(20, 35), f.a, f.d, c4, off)))
            c5r::test::fail(__FILE__, __LINE__, std::string("5517 fallback '") + f.name + "': on differs from off");
    }
    // with rider_line_slots off the switch is not read
    {
        CombatParams c, d;
        c.rider_line_slots = d.rider_line_slots = false;
        d.rider_slots_formation = false;   // 5517-knob
        c.type2_phase2 = d.type2_phase2 = true;
        Clips c5, c6;
        CHECK_EQ(dump(choreograph(melee(20, 35), shapes[0].a, shapes[0].d, c5, c)),
                 dump(choreograph(melee(20, 35), shapes[0].a, shapes[0].d, c6, d)));
    }
}

// 5519 (CombatParams::rider_spare_first_strike; unit-combat-server.md 18.117; render/evidence/0042/5519/): WHICH defender
// figure dies in phase 4 of a rider fight that is not a kill. Stock: every standing rider strikes at the phase-4 entry;
// the rider that reached its line first strikes first [L: req-stock.txt] and its target, 18.44's chooser (the nearest
// standing figure not taken by a rider before it in figure order), dies [L: p4rule-stock.txt]. Shapes: 5517's three
// stock records (stock's phase-4 death: w208u wh_knight 7, W91-1 wh_knight 5; w208u kn_kill, a damaged defender, 4) and
// 5356's synthetic kn5 (a whole unit, two attacker deaths, no record) with 5398's corridor marks; seeds 1-4, phase 2
// on. On (the default): the defender's death after the riders' gate is stock's (the records), exactly one, every
// planned death paid, the protected survivor stands, no rider 1120 or 1140 after the gate (kn5 included); a move is
// noted "5519 spare". Off: nothing noted, and in a fight with the move the phase-4 death is main's (another figure).
// With rider_line_slots off the switch is not read.
C5R_TEST(the_phase4_death_is_the_target_of_the_rider_that_reached_its_line_first) {
    CHECK(CombatParams().rider_spare_first_strike);   // 5519-knob: on by default (D255)
    struct Shape {
        const char* name;
        CombatUnitFigures a, d;
        int32_t af, df;
        int stock;   // stock's phase-4 death (-1: no record)
    };
    const std::vector<Shape> shapes = {
        {"w208u wh_knight", placed5517(0, 1, rider("K", 5), 5, k5517W208KnightA, 5, 0, true),
         placed5517(63, 2, soldier("S", 12), 12, k5517W208KnightD, 12, 64, false), 20, 35, 7},
        {"w91-1 wh_knight", placed5517(0, 1, rider("K", 5), 5, k5517W911KnightA, 5, 0, true),
         placed5517(63, 2, soldier("S", 12), 12, k5517W911KnightD, 12, 64, false), 20, 60, 5},
        {"w208u kn_kill", placed5517(0, 1, rider("K", 5), 5, k5517W208KnA, 4, 0, true),
         placed5517(63, 2, soldier("S", 12), 12, k5517W208KnD, 5, 64, false), 20, 93, 4},
        {"kn5", fiveRiders(), twelveSpearmen(), 40, 60, -1}};
    size_t fights = 0, stockHits = 0, stockFights = 0, moved = 0, offMain = 0;
    std::string why;
    for (const Shape& sh : shapes)
        for (uint64_t seed = 1; seed <= 4; ++seed) {
            CombatParams on, off;
            on.seed = off.seed = seed;
            on.type2_phase2 = off.type2_phase2 = true;
            on.limit = off.limit = 15.0;
            off.rider_spare_first_strike = false;   // 5519-knob
            // 5518: the kn_kill record has a rider death (18.114), the shape's attacker none: main's count, as in 5517's case
            if (std::string(sh.name) == "w208u kn_kill") on.rider_marks_all_without_attacker_deaths = false;    // 5518-knob
            if (std::string(sh.name) == "w208u kn_kill") off.rider_marks_all_without_attacker_deaths = false;   // 5518-knob
            Clips c1, c2;
            const CombatResult r = choreograph(melee(sh.af, sh.df), sh.a, sh.d, c1, on);
            const CombatResult q = choreograph(melee(sh.af, sh.df), sh.a, sh.d, c2, off);
            const std::string tag = std::string(sh.name) + " seed " + std::to_string(seed);
            CHECK(r.status.ok() && q.status.ok());
            if (r.at_limit) c5r::test::fail(__FILE__, __LINE__, tag + ": at the limit");
            CHECK_EQ(r.defender.died, r.defender.planned);
            CHECK_EQ(r.attacker.died, r.attacker.planned);
            CHECK_EQ(r.defender.died, q.defender.died);
            ++fights;
            int last = -1;
            const double end = firstRideEnd(r, last), qEnd = firstRideEnd(q, last);
            CHECK(end > 0 && qEnd > 0);
            std::set<uint16_t> p4, qp4;
            for (auto& s : r.steps)
                if (s.player == 63 && s.state == FigState::Dying && s.time > end + kH + 1e-9) p4.insert(s.figure);
            for (auto& s : q.steps)
                if (s.player == 63 && s.state == FigState::Dying && s.time > qEnd + kH + 1e-9) qp4.insert(s.figure);
            if (p4.size() != 1) why += " " + tag + ": " + std::to_string(p4.size()) + " phase-4 deaths;";
            if (r.defender.protected_figure >= 0 && p4.count(static_cast<uint16_t>(r.defender.protected_figure)))
                why += " " + tag + ": the protected survivor died;";
            bool noted = false, qNoted = false;
            for (auto& nt : r.notes) noted = noted || nt.text.find("5519 spare") != std::string::npos;
            for (auto& nt : q.notes) qNoted = qNoted || nt.text.find("5519 spare") != std::string::npos;
            if (qNoted) why += " " + tag + ": off noted a move;";
            if (noted) {
                ++moved;
                if (p4 != qp4) ++offMain;
                else why += " " + tag + ": moved, yet off's phase-4 death is the same;";
            }
            if (sh.stock >= 0) {
                ++stockFights;
                if (p4.size() == 1 && *p4.begin() == sh.stock) ++stockHits;
                else {
                    std::string got, offs;
                    for (uint16_t f : p4) got += " " + std::to_string(f);
                    for (uint16_t f : qp4) offs += " " + std::to_string(f);
                    why += " " + tag + ": phase-4 death" + got + ", stock's " + std::to_string(sh.stock) + " (off" + offs + ");";
                }
            }
            size_t rech = 0;
            for (auto& m : r.moves)
                if (m.player == 0 && m.code == 1120 && !m.turn && m.t0 > end + 1e-9) ++rech;
            for (auto& st : r.steps)
                if (st.player == 0 && st.state == FigState::Strike && st.code == 1140 && st.time > end + 1e-9) ++rech;
            if (rech) why += " " + tag + ": " + std::to_string(rech) + " re-charges or 1140s after the gate;";
        }
    CHECK_EQ(fights, static_cast<size_t>(16));
    std::printf("5519: fights %zu, stock's phase-4 death %zu of %zu, moved %zu (off another figure %zu)\n", fights,
                stockHits, stockFights, moved, offMain);
    if (!why.empty()) c5r::test::fail(__FILE__, __LINE__, "5519:" + why);
    CHECK_EQ(stockHits, stockFights);
    CHECK(moved > 0);
    // with rider_line_slots off the switch is not read
    {
        CombatParams c, d;
        c.rider_line_slots = d.rider_line_slots = false;
        d.rider_spare_first_strike = false;   // 5519-knob
        c.type2_phase2 = d.type2_phase2 = true;
        Clips c5, c6;
        CHECK_EQ(dump(choreograph(melee(20, 60), shapes[1].a, shapes[1].d, c5, c)),
                 dump(choreograph(melee(20, 60), shapes[1].a, shapes[1].d, c6, d)));
    }
}

// 5576 (CombatParams::rider_stand_by_turn; unit-combat-server.md 18.131, 18.130 (5); render/evidence/0042/5540/ and
// 5576/): stock's rider stands by its turn from the unit's facing to its ride, 10 + ceil((turn - 2.74) / 6.69) steps to
// its move flag, and its ride begins one step before that flag [L: 88 of 91 riders; 54 of 54]; so it stands at its line
// at its 1120 + (n - 1) steps + its ride, the legs run on in time. Shapes: 5517's four stock records (phase 2 on, seeds
// 1-4, the attacker's facing 30 degrees): per rider stock's n (stand-stock.txt) and its line step from phase 3's start
// (time-stock.txt), and stock's phase-4 death (w208u wh_knight 7, W91-2 wh_knight 6, W91-1 wh_knight 5, w208u kn_kill 4).
// On (the default): every rider's first 1120 move starts n - 1 steps after its 1120 request, it stands at its line in
// stock's step (19 of 19 riders), and the phase-4 death is stock's in every fight (W91-2 wh_knight's 6 is the one the
// rule adds: there the C rider stands at its line a step before the B rider, whose ride is the shorter). Off: every
// first move 0.634 s after its request (F2's one time), and W91-2 wh_knight's phase-4 death is not stock's. Without the
// attacker's facing (5088's table), and with rider_run_stand off, the switch is not read.
C5R_TEST(riders_stand_by_their_turn_and_reach_their_lines_in_stock_s_step) {
    CHECK(CombatParams().rider_stand_by_turn);   // 5576-knob: on by default (D255)
    struct Shape {
        const char* name;
        CombatUnitFigures a, d;
        int32_t df;
        int stock;                  // stock's phase-4 death
        std::vector<int> n, line;   // per rider figure: stock's move flag step and line step from phase 3's start
    };
    const std::vector<Shape> shapes = {
        {"w208u wh_knight", placed5517(0, 1, rider("K", 5), 5, k5517W208KnightA, 5, 0, true),
         placed5517(63, 2, soldier("S", 12), 12, k5517W208KnightD, 12, 64, false), 35, 7, {19, 20, 19, 19, 19},
         {57, 52, 53, 53, 63}},
        {"w91-2 wh_knight", placed5517(0, 1, rider("K", 5), 5, k5517W912KnightA, 5, 0, true),
         placed5517(63, 2, soldier("S", 12), 12, k5517W912KnightD, 12, 64, false), 60, 6, {19, 21, 19, 19, 19},
         {60, 53, 52, 54, 61}},
        {"w91-1 wh_knight", placed5517(0, 1, rider("K", 5), 5, k5517W911KnightA, 5, 0, true),
         placed5517(63, 2, soldier("S", 12), 12, k5517W911KnightD, 12, 64, false), 60, 5, {19, 20, 19, 19, 19},
         {59, 51, 54, 55, 61}},
        {"w208u kn_kill", placed5517(0, 1, rider("K", 5), 5, k5517W208KnA, 4, 0, true),
         placed5517(63, 2, soldier("S", 12), 12, k5517W208KnD, 5, 64, false), 93, 4, {19, 21, 21, 17}, {57, 69, 54, 53}}};
    auto run = [](const Shape& sh, uint64_t seed, bool on) {
        CombatParams p;
        p.seed = seed;
        p.type2_phase2 = true;
        p.limit = 15.0;
        if (!on) p.rider_stand_by_turn = false;   // 5576-knob
        // 5518: the kn_kill record has a rider death (18.114), the shape's attacker none: main's count, as in 5517's case
        if (std::string(sh.name) == "w208u kn_kill") p.rider_marks_all_without_attacker_deaths = false;   // 5518-knob
        Clips c;
        return choreograph(melee(20, sh.df), sh.a, sh.d, c, p);
    };
    // per rider: its first 1120 request, its first 1120 move's start and the step it first stands (Wait) after it
    auto times = [](const CombatResult& r, uint16_t fig, double& req, double& t0, double& line) {
        req = t0 = line = -1;
        for (auto& s : r.steps)
            if (s.player == 0 && s.figure == fig && s.code == 1120) {
                req = s.time;
                break;
            }
        for (auto& m : r.moves)
            if (req >= 0 && m.player == 0 && m.figure == fig && m.code == 1120 && !m.turn && m.t0 + 1e-9 >= req) {
                t0 = m.t0;
                break;
            }
        for (auto& s : r.steps)
            if (req >= 0 && s.player == 0 && s.figure == fig && s.state == FigState::Wait && s.time > req + 1e-9) {
                line = s.time;
                break;
            }
    };
    auto phase4 = [](const CombatResult& r) {
        int last = -1;
        const double end = firstRideEnd(r, last);
        std::set<uint16_t> p4;
        for (auto& s : r.steps)
            if (s.player == 63 && s.state == FigState::Dying && s.time > end + kH + 1e-9) p4.insert(s.figure);
        return p4;
    };
    size_t fights = 0, riders = 0, stands = 0, lines = 0, deaths = 0, offStands = 0, offW912 = 0;
    std::string why;
    for (const Shape& sh : shapes)
        for (uint64_t seed = 1; seed <= 4; ++seed) {
            const CombatResult r = run(sh, seed, true), q = run(sh, seed, false);
            const std::string tag = std::string(sh.name) + " seed " + std::to_string(seed);
            CHECK(r.status.ok() && q.status.ok());
            if (r.at_limit || q.at_limit) c5r::test::fail(__FILE__, __LINE__, tag + ": at the limit");
            CHECK_EQ(r.defender.died, r.defender.planned);
            CHECK_EQ(r.attacker.died, r.attacker.planned);
            ++fights;
            for (uint16_t k = 0; k < sh.n.size(); ++k) {
                double req, t0, line, qreq, qt0, qline;
                times(r, k, req, t0, line);
                times(q, k, qreq, qt0, qline);
                ++riders;
                if (req < 0 || t0 < 0 || line < 0) {
                    why += " " + tag + " rider " + std::to_string(k) + ": no ride;";
                    continue;
                }
                const long st = std::lround((t0 - req) / kH);
                if (st == sh.n[k] - 1 && std::fabs(t0 - req - st * kH) < 1e-6) ++stands;
                else why += " " + tag + " rider " + std::to_string(k) + ": stands " + std::to_string(t0 - req) + " s, stock's n - 1 " +
                            std::to_string(sh.n[k] - 1) + " steps;";
                const long ln = std::lround((line - req) / kH);
                if (ln == sh.line[k]) ++lines;
                else why += " " + tag + " rider " + std::to_string(k) + ": at its line in step " + std::to_string(ln) +
                            ", stock's " + std::to_string(sh.line[k]) + ";";
                if (qreq >= 0 && qt0 >= 0 && std::fabs(qt0 - qreq - CombatParams().rider_run_stand_charge_s) < 1e-6) ++offStands;
            }
            const std::set<uint16_t> p4 = phase4(r), qp4 = phase4(q);
            if (p4.size() == 1 && *p4.begin() == sh.stock) ++deaths;
            else {
                std::string got;
                for (uint16_t f : p4) got += " " + std::to_string(f);
                why += " " + tag + ": phase-4 death" + got + ", stock's " + std::to_string(sh.stock) + ";";
            }
            if (std::string(sh.name) == "w91-2 wh_knight" && !(qp4.size() == 1 && *qp4.begin() == sh.stock)) ++offW912;
        }
    std::printf("5576: fights %zu, riders %zu: stands n - 1 %zu, at stock's line step %zu; stock's phase-4 death %zu; off: "
                "0.634 s stands %zu, w91-2 wh_knight not stock's %zu\n",
                fights, riders, stands, lines, deaths, offStands, offW912);
    if (!why.empty()) c5r::test::fail(__FILE__, __LINE__, "5576:" + why);
    CHECK_EQ(fights, static_cast<size_t>(16));
    CHECK_EQ(riders, static_cast<size_t>(76));
    CHECK_EQ(stands, riders);
    CHECK_EQ(lines, riders);
    CHECK_EQ(deaths, fights);
    CHECK_EQ(offStands, riders);   // 5576-knob
    CHECK_EQ(offW912, static_cast<size_t>(4));   // 5576-knob
    // not read: without the attacker's facing (5088's table), and with rider_run_stand off
    {
        CombatParams c, d;
        c.type2_phase2 = d.type2_phase2 = true;
        c.limit = d.limit = 15.0;
        d.rider_stand_by_turn = false;   // 5576-knob
        CombatUnitFigures a = shapes[1].a;
        a.has_facing = false;
        Clips c1, c2;
        CHECK_EQ(dump(choreograph(melee(20, 60), a, shapes[1].d, c1, c)),
                 dump(choreograph(melee(20, 60), a, shapes[1].d, c2, d)));
        c.rider_run_stand = d.rider_run_stand = false;
        Clips c3, c4;
        CHECK_EQ(dump(choreograph(melee(20, 60), shapes[1].a, shapes[1].d, c3, c)),
                 dump(choreograph(melee(20, 60), shapes[1].a, shapes[1].d, c4, d)));
    }
}

// 5518 (CombatParams::rider_marks_all_without_attacker_deaths; unit-combat-server.md 18.114 and 5518's section;
// render/evidence/0042/5518/): HOW MANY of the defender's planned deaths the ride marks. Stock marks all of them, capped
// by its corridor lists, when the attacker has no planned deaths, and planned - 1 when it has [L: W348's 40 stock
// fights, result-w348.txt]; route S on main marked planned - 1 in every fight and killed the one left in phase 4.
// Shapes: W348's ten records (acc5518.cpp's attack-frame starts of the riders and of the standing defender figures,
// 0.1 units; acc-lib-main.txt names main's marks), six without an attacker death (afinal 5) and four with one (afinal
// 20), the defender's damage giving the record's planned deaths; seeds 1-4, phase 2 on. On (the default), in every
// fight: every planned death is paid, no fight holds to the limit, the End within 2.5 s of the last removal (the after
// phase, main 1.9-2.2 s), and the counts of marks and of phase-4 defender deaths are stock's (all 10 fights; nothing
// tuned). Without an attacker death: the marks are the ride's deaths and the deaths left (the corridor's cap) die
// after the riders' gate, each a spare (no stall); hs-ar0-3 (9 planned): all 9 marked, no phase-4 death (main: 8 marks
// and one phase-4 death); hs-ar0b-2 (10 planned): two spares, each dies in phase 4 (Sim::land's planned-death victim
// rule). With an attacker death: on = off byte for byte. Off: main's marks and phase-4 deaths (acc-lib-main.txt). With
// rider_line_slots off the switch is not read.
namespace {
const double k5518Hs3A[5][2] = {{6.2, 10.2}, {14.5, 0.7}, {-6.1, 13.8}, {-1.1, -14.9}, {-13.5, -9.8}};
const double k5518Hs3D[12][2] = {{64.2, 6.5},  {70.9, 6.2},  {56.0, 10.9}, {79.4, -1.8}, {47.1, 14.3}, {84.3, -8.9},
                                 {57.0, 0.4},  {65.5, -4.2}, {51.0, 2.2},  {73.5, -12.9}, {39.3, 3.3}, {79.2, -15.9}};
const double k5518Hs2A[5][2] = {{11.9, -0.4}, {7.7, -12.3}, {9.1, 12.0}, {-13.6, -6.3}, {-15.1, 7.1}};
const double k5518Hs2D[12][2] = {{68.3, 3.0},  {71.3, -3.0},  {68.1, 12.3}, {68.4, -14.4}, {66.7, 21.7}, {64.7, -22.1},
                                 {59.4, 6.3},  {59.5, -3.4},  {58.1, 12.3}, {55.9, -14.6}, {53.4, 23.1}, {56.0, -21.1}};
const double k5518B0A[5][2] = {{-6.7, -9.8}, {-14.5, 0.1}, {5.3, -14.1}, {1.9, 14.9}, {14.0, 9.0}};
const double k5518B0D[12][2] = {{63.5, -6.5}, {56.8, -5.8}, {71.5, -11.4}, {48.7, 2.7}, {80.2, -15.1}, {44.2, 10.0},
                                {71.0, -0.8}, {62.8, 4.3},  {76.9, -2.9},  {55.3, 13.4}, {88.5, -4.6}, {49.8, 16.7}};
const double k5518B1A[5][2] = {{5.3, -10.7}, {-7.2, -12.6}, {14.9, -2.3}, {-12.0, 8.9}, {-1.0, 16.7}};
const double k5518B1D[12][2] = {{67.9, -3.7}, {64.1, -9.2}, {76.1, 0.9}, {52.7, -12.1}, {83.6, 6.6}, {44.1, -12.5},
                                {66.6, 5.7},  {58.2, 1.0},  {71.3, 9.7}, {46.6, -1.2},  {78.6, 19.0}, {41.0, -4.3}};
const double k5518B5A[5][2] = {{-11.9, 0.7}, {-7.4, 12.5}, {-9.4, -11.8}, {13.7, 6.0}, {14.9, -7.4}};
const double k5518B5D[12][2] = {{59.7, -2.8}, {56.8, 3.3}, {59.6, -12.2}, {59.9, 14.6}, {60.7, -21.6}, {63.9, 22.2},
                                {68.4, -6.3}, {68.6, 3.3}, {69.6, -12.4}, {72.5, 14.5}, {74.1, -23.3}, {72.5, 20.9}};
const double k5518Kn3A[5][2] = {{6.5, 10.0}, {14.5, 0.2}, {-5.6, 14.0}, {-1.6, -14.9}, {-13.9, -9.3}};
const double k5518Kn3D[6][2] = {{62.2, 5.4}, {70.0, 5.5}, {52.1, 11.0}, {80.2, -5.6}, {55.3, -4.3}, {61.4, -12.1}};
const double k5518Kn2A[5][2] = {{11.9, -0.7}, {7.4, -12.5}, {9.4, 11.8}, {-13.7, -6.0}, {-15.0, 7.4}};
const double k5518Kn2D[6][2] = {{68.2, 3.9}, {72.2, -2.9}, {68.1, 15.4}, {67.7, -17.2}, {56.3, 5.0}, {52.6, -4.2}};
const double k5518Kn5A[5][2] = {{-11.9, 0.5}, {-7.7, 12.3}, {-9.1, -12.0}, {13.6, 6.3}, {15.1, -7.1}};
const double k5518Kn5D[6][2] = {{59.9, -3.9}, {55.7, 2.7}, {60.2, -15.4}, {60.0, 17.2}, {71.8, -4.9}, {75.3, 4.4}};
}  // namespace

C5R_TEST(the_ride_marks_every_planned_death_when_the_attacker_has_none) {
    CHECK(CombatParams().rider_marks_all_without_attacker_deaths);   // on by default (D255): 5518-knob
    struct Shape {
        const char* name;
        CombatUnitFigures a, d;
        int32_t af, df;
        uint32_t aPlanned, dPlanned;
        std::set<uint16_t> mainMarks, mainP4;   // acc-lib-main.txt (main 10c40c492, seeds 1-4 equal)
        size_t stockMarks, stockP4;             // W348's record: marks and phase-4 defender deaths
    };
    auto sh = [](const char* name, const double (*a)[2], const double (*d)[2], size_t nd, double cx, int32_t af,
                 int32_t df, uint32_t ap, uint32_t dp, std::set<uint16_t> mm, std::set<uint16_t> mp, size_t sm, size_t sp) {
        return Shape{name, placed5398(0, 1, rider("K", 5), a, 5, 0, 0), placed5398(63, 2, soldier("S", 12), d, nd, cx, 0),
                     af, df, ap, dp, mm, mp, sm, sp};
    };
    const std::vector<Shape> shapes = {
        sh("kn-sc0-3", k5518Kn3A, k5518Kn3D, 6, 63.5, 5, 75, 0, 5, {0, 2, 4, 5}, {1}, 5, 0),
        sh("kn-sc0-2", k5518Kn2A, k5518Kn2D, 6, 64.2, 5, 75, 0, 5, {0, 1, 3, 5}, {2}, 5, 0),
        sh("hs-ar0-3", k5518Hs3A, k5518Hs3D, 12, 63.9, 5, 71, 0, 9, {0, 1, 2, 3, 7, 8, 9, 10}, {6}, 9, 0),
        sh("hs-ar0b-0", k5518B0A, k5518B0D, 12, 64.1, 5, 80, 0, 10, {0, 1, 2, 3, 5, 6, 7, 8, 9}, {11}, 10, 0),
        sh("hs-ar0b-1", k5518B1A, k5518B1D, 12, 62.6, 5, 88, 0, 11, {0, 1, 2, 3, 5, 6, 7, 8, 9, 11}, {4}, 10, 1),
        sh("hs-ar0b-2", k5518Hs2A, k5518Hs2D, 12, 62.5, 5, 80, 0, 10, {0, 1, 2, 3, 4, 6, 7, 8, 9}, {11}, 8, 2),
        sh("kn-sc0-5", k5518Kn5A, k5518Kn5D, 6, 63.8, 20, 59, 1, 4, {0, 1, 2}, {3}, 3, 1),
        sh("hs-ar0-2", k5518Hs2A, k5518Hs2D, 12, 62.5, 20, 71, 1, 9, {0, 1, 2, 3, 6, 7, 8, 9}, {5}, 8, 1),
        sh("hs-ar0b-3", k5518Hs3A, k5518Hs3D, 12, 63.9, 20, 71, 1, 9, {0, 1, 2, 3, 7, 8, 9, 10}, {6}, 8, 1),
        sh("hs-ar0b-5", k5518B5A, k5518B5D, 12, 65.5, 20, 71, 1, 9, {0, 1, 2, 3, 6, 7, 8, 9}, {5}, 8, 1)};
    auto list = [](const std::set<uint16_t>& v) {
        std::string o;
        for (uint16_t f : v) o += " " + std::to_string(f);
        return o.empty() ? std::string(" -") : o;
    };
    size_t fights = 0, offMain = 0, sameOneDeath = 0, allMarked = 0, spareFights = 0, multiSpare = 0, stockCount = 0;
    std::string why, table;
    for (const Shape& s : shapes)
        for (uint64_t seed = 1; seed <= 4; ++seed) {
            CombatParams on, off;
            on.seed = off.seed = seed;
            on.type2_phase2 = off.type2_phase2 = true;
            off.rider_marks_all_without_attacker_deaths = false;   // 5518-knob
            Clips c1, c2;
            const CombatResult r = choreograph(melee(s.af, s.df), s.a, s.d, c1, on);
            const CombatResult q = choreograph(melee(s.af, s.df), s.a, s.d, c2, off);
            const std::string tag = std::string(s.name) + " seed " + std::to_string(seed);
            CHECK(r.status.ok() && q.status.ok());
            CHECK_EQ(r.attacker.planned, s.aPlanned);
            CHECK_EQ(r.defender.planned, s.dPlanned);
            if (r.at_limit) why += " " + tag + ": at the limit;";
            if (q.at_limit) why += " " + tag + ": off at the limit;";
            CHECK_EQ(r.defender.died, r.defender.planned);
            CHECK_EQ(r.attacker.died, r.attacker.planned);
            ++fights;
            int rider = -1;
            const double ride = firstRideEnd(r, rider), qRide = firstRideEnd(q, rider);
            CHECK(ride > 0 && qRide > 0);
            std::set<uint16_t> marks, rideDeaths, p4, qMarks, qP4;
            double lastRemoval = -1;
            for (auto& st : r.steps) {
                if (st.state == FigState::Removed) lastRemoval = std::max(lastRemoval, st.time);
                if (st.player != 63) continue;
                const bool inRide = st.time <= ride + kH + 1e-9;
                if (inRide && st.state == FigState::Defend && st.code == 1280) marks.insert(st.figure);
                if (st.state == FigState::Dying) (inRide ? rideDeaths : p4).insert(st.figure);
            }
            for (auto& st : q.steps) {
                if (st.player != 63) continue;
                const bool inRide = st.time <= qRide + kH + 1e-9;
                if (inRide && st.state == FigState::Defend && st.code == 1280) qMarks.insert(st.figure);
                if (st.state == FigState::Dying && !inRide) qP4.insert(st.figure);
            }
            if (qMarks == s.mainMarks && qP4 == s.mainP4) ++offMain;
            else why += " " + tag + ": off marked" + list(qMarks) + " p4" + list(qP4) + ", main's" + list(s.mainMarks) +
                        " p4" + list(s.mainP4) + ";";
            if (marks.size() == s.stockMarks && p4.size() == s.stockP4) ++stockCount;
            else why += " " + tag + ": " + std::to_string(marks.size()) + " marks, " + std::to_string(p4.size()) +
                        " phase-4 deaths, stock's " + std::to_string(s.stockMarks) + " and " + std::to_string(s.stockP4) + ";";
            const double after = r.end - lastRemoval;
            if (!(after > 0 && after <= 2.5)) why += " " + tag + ": End " + std::to_string(after) + " s after the last removal;";
            if (seed == 1)
                table += std::string("  ") + s.name + ": marks " + std::to_string(marks.size()) + list(marks) + ", p4" +
                         list(p4) + " (off " + std::to_string(qMarks.size()) + ", p4" + list(qP4) + "), End-removal " +
                         std::to_string(after) + "\n";
            if (s.aPlanned > 0) {   // an attacker death: main's rule, byte for byte
                if (dump(r) == dump(q)) ++sameOneDeath;
                else why += " " + tag + ": on differs from off with an attacker death;";
                continue;
            }
            if (marks != rideDeaths) why += " " + tag + ": marked" + list(marks) + ", ride deaths" + list(rideDeaths) + ";";
            if (marks.size() + p4.size() != r.defender.planned)
                why += " " + tag + ": " + std::to_string(marks.size()) + " marks + " + std::to_string(p4.size()) +
                       " phase-4 deaths against " + std::to_string(r.defender.planned) + " planned;";
            if (p4.empty()) ++allMarked;
            else ++spareFights;
            if (p4.size() > 1) ++multiSpare;
            if (r.defender.protected_figure >= 0 && (marks.count(static_cast<uint16_t>(r.defender.protected_figure)) ||
                                                     p4.count(static_cast<uint16_t>(r.defender.protected_figure))))
                why += " " + tag + ": the protected survivor died;";
            if (std::string(s.name) == "hs-ar0-3" && (marks.size() != 9 || !p4.empty()))
                why += " " + tag + ": " + std::to_string(marks.size()) + " marks, phase-4" + list(p4) + " (want 9, none);";
            if (std::string(s.name) == "hs-ar0b-2" && p4.size() < 2)
                why += " " + tag + ": phase-4" + list(p4) + " (want two or more spares);";
        }
    CHECK_EQ(fights, static_cast<size_t>(40));
    std::printf("5518: fights %zu, stock's counts %zu, off = main %zu, one-death on = off %zu, all marked %zu, with spares "
                "%zu (2+: %zu)\n%s",
                fights, stockCount, offMain, sameOneDeath, allMarked, spareFights, multiSpare, table.c_str());
    if (!why.empty()) c5r::test::fail(__FILE__, __LINE__, "5518:" + why);
    CHECK_EQ(stockCount, fights);
    CHECK_EQ(offMain, fights);
    CHECK_EQ(sameOneDeath, static_cast<size_t>(16));
    CHECK(allMarked > 0);
    CHECK(multiSpare > 0);
    // with rider_line_slots off the switch is not read
    {
        CombatParams c, d;
        c.rider_line_slots = d.rider_line_slots = false;
        d.rider_marks_all_without_attacker_deaths = false;   // 5518-knob
        c.type2_phase2 = d.type2_phase2 = true;
        Clips c3, c4;
        CHECK_EQ(dump(choreograph(melee(5, 71), shapes[2].a, shapes[2].d, c3, c)),
                 dump(choreograph(melee(5, 71), shapes[2].a, shapes[2].d, c4, d)));
    }
    // 5517's and 5519's w208u kn_kill shape (run there with the switch off: at final damage 20 its attacker has no
    // planned death, its record one) given its record's rider death (the first final damage with one attacker planned
    // death): on = off byte for byte
    {
        const CombatUnitFigures ka = placed5517(0, 1, rider("K", 5), 5, k5517W208KnA, 4, 0, true);
        const CombatUnitFigures kd = placed5517(63, 2, soldier("S", 12), 12, k5517W208KnD, 5, 64, false);
        int32_t af = -1;
        for (int32_t x = 21; x < 100 && af < 0; ++x) {
            CombatParams p;
            p.type2_phase2 = true;
            Clips c;
            if (choreograph(melee(x, 93), ka, kd, c, p).attacker.planned == 1) af = x;
        }
        CHECK(af > 0);
        for (uint64_t seed = 1; seed <= 4 && af > 0; ++seed) {
            CombatParams on, off;
            on.seed = off.seed = seed;
            on.type2_phase2 = off.type2_phase2 = true;
            on.limit = off.limit = 15.0;
            off.rider_marks_all_without_attacker_deaths = false;   // 5518-knob
            Clips c5, c6;
            const CombatResult r = choreograph(melee(af, 93), ka, kd, c5, on);
            CHECK(r.status.ok() && r.attacker.planned == 1 && r.defender.planned < 5);
            CHECK_EQ(dump(r), dump(choreograph(melee(af, 93), ka, kd, c6, off)));
        }
        std::printf("5518: w208u kn_kill with its rider death at final damage %d: on = off\n", af);
    }
}

// 5600 (CombatParams::rider_marks_all_in_kill_without_attacker_deaths; unit-combat-server.md 18.126;
// render/evidence/0042/5600/): 5518's rule in a KILL. Stock marks every planned death up to its corridor lists' cap in
// a kill too when the attacker has no planned death [L: W348's 13 mounted kills, marks-w348.txt]; route S on main marked
// planned - 1 (stock's count in 1 of 13). Shapes: the 13 kills (acc5600.cpp's attack-frame starts, 0.1 units; five
// share 5518's arrays), the attacker at final damage 5 (no planned death), the defender at 100 (every standing figure a
// planned death); seeds 1-4, phase 2 on. On (the default): every planned death paid, no fight at the limit, the marks
// are the ride's deaths and marks + phase-4 deaths = planned; stock's mark count in 8 of 13 (the gate of MC-B #43858
// (3)), each miss one of the five acc-kills-lib.txt names with its cause (kn-w0-0 and kn-sc0-1 the slot table, kn-ar0-3
// and kn-ar0-4 a figure at a corridor's end, kn-ar0-5 the library's own order); no fight ends later than off (main's
// rule, MC-B #43858 (4), D211). Off: main's marks (planned - 1, one phase-4 death). With rider_line_slots off the
// switch is not read; 5518's fights (not killed) are not touched by it.
namespace {
const double k5600W0A[5][2] = {{-6.7, -9.8}, {-14.5, 0.1}, {5.3, -14.1}, {1.9, 14.9}, {14.0, 9.0}};
const double k5600W0D[12][2] = {{61.6, -13.1}, {52.1, -10.3}, {73.4, -19.5}, {40.5, 0.8}, {68.4, -3.6}, {59.7, 4.3},
                                {82.3, -11.8}, {48.4, 9.0},   {74.3, 6.4},   {64.5, 15.1}, {89.4, 2.1},  {56.0, 20.5}};
const double k5600W3A[5][2] = {{6.2, 10.2}, {14.5, 0.7}, {-6.1, 13.8}, {-1.1, -14.9}, {-13.5, -9.8}};
const double k5600W3D[12][2] = {{65.7, 13.3}, {75.4, 10.9}, {53.6, 18.9}, {87.6, 0.5},  {59.5, 3.4},   {68.6, -4.1},
                                {45.1, 10.8}, {80.1, -8.1}, {54.1, -7.0}, {64.4, -15.1}, {38.8, -3.5}, {73.2, -20.0}};
const double k5600Sc0A[5][2] = {{-6.4, -10.1}, {-14.5, -0.4}, {5.8, -13.9}, {1.4, 14.9}, {13.7, 9.5}};
const double k5600Sc0D[6][2] = {{65.9, -5.3}, {58.1, -5.6}, {76.0, -10.9}, {47.7, 5.3}, {72.7, 4.4}, {66.5, 12.1}};
const double k5600Ar4A[5][2] = {{-5.6, 10.5}, {6.8, 12.8}, {-15.0, 1.8}, {12.3, -8.6}, {1.5, -16.6}};
const double k5600Ar4D[12][2] = {{60.0, 3.5},  {63.7, 9.1},  {52.0, -1.3}, {74.9, 12.4}, {44.6, -7.2}, {83.5, 13.0},
                                 {61.6, -5.8}, {69.9, -0.9}, {57.0, -10.0}, {81.4, 1.6}, {50.0, -19.5}, {86.9, 4.9}};
const double k5600Sc1A[5][2] = {{5.4, -10.6}, {-7.0, -12.7}, {14.9, -2.1}, {-12.1, 8.8}, {-1.2, 16.6}};
const double k5600Sc1D[6][2] = {{70.0, -1.5}, {66.2, -8.4}, {79.9, 4.4}, {51.6, -11.7}, {65.0, 9.3}, {55.2, 7.9}};
const double k5600Sc4A[5][2] = {{-5.5, 10.6}, {6.9, 12.7}, {-14.9, 2.0}, {12.2, -8.7}, {1.3, -16.6}};
const double k5600Sc4D[6][2] = {{58.0, 1.5}, {61.7, 8.4}, {48.2, -4.5}, {76.4, 11.8}, {63.0, -9.3}, {72.8, -7.8}};
}  // namespace

C5R_TEST(the_ride_marks_every_planned_death_in_a_kill_when_the_attacker_has_none) {
    CHECK(CombatParams().rider_marks_all_in_kill_without_attacker_deaths);   // on by default (D255): 5600-knob
    struct Shape {
        const char* name;
        CombatUnitFigures a, d;
        uint32_t dPlanned;
        size_t stockMarks;   // W348's record (marks-w348.txt)
        const char* miss;    // "" or the named cause when the library does not give stock's count
    };
    auto sh = [](const char* name, const double (*a)[2], const double (*d)[2], size_t nd, double cx, size_t sm,
                 const char* miss) {
        return Shape{name, placed5398(0, 1, rider("K", 5), a, 5, 0, 0), placed5398(63, 2, soldier("S", 12), d, nd, cx, 0),
                     static_cast<uint32_t>(nd), sm, miss};
    };
    const std::vector<Shape> shapes = {
        sh("kn-w0-0", k5600W0A, k5600W0D, 12, 64.2, 9, "the slot table's corridor ends"),
        sh("kn-w0-3", k5600W3A, k5600W3D, 12, 63.8, 9, ""),
        sh("kn-sc0-0", k5600Sc0A, k5600Sc0D, 6, 64.5, 6, ""),
        sh("kn-ar0-0", k5518B0A, k5518B0D, 12, 64.1, 10, ""),
        sh("kn-ar0-1", k5518B1A, k5518B1D, 12, 62.6, 10, ""),
        sh("kn-ar0-2", k5518Hs2A, k5518Hs2D, 12, 62.5, 8, ""),
        sh("kn-ar0-3", k5518Hs3A, k5518Hs3D, 12, 63.9, 10, "a figure at a corridor's end"),
        sh("kn-ar0-4", k5600Ar4A, k5600Ar4D, 12, 65.4, 10, "a figure at a corridor's end (figure 9)"),
        sh("kn-ar0-5", k5518B5A, k5518B5D, 12, 65.5, 8, "the library's own rider order"),
        sh("kn-sc0-1", k5600Sc1A, k5600Sc1D, 6, 64.6, 5, "the slot table's corridor ends"),
        sh("kn-sc0-4", k5600Sc4A, k5600Sc4D, 6, 63.4, 6, ""),
        sh("hs-ar0-0", k5518B0A, k5518B0D, 12, 64.1, 10, ""),
        sh("hs-ar0-1", k5518B1A, k5518B1D, 12, 62.6, 10, "")};
    auto list = [](const std::set<uint16_t>& v) {
        std::string o;
        for (uint16_t f : v) o += " " + std::to_string(f);
        return o.empty() ? std::string(" -") : o;
    };
    size_t fights = 0, stockShapes = 0, offMain = 0;
    std::string why, table;
    for (const Shape& s : shapes) {
        bool stockAll = true;
        for (uint64_t seed = 1; seed <= 4; ++seed) {
            CombatParams on, off;
            on.seed = off.seed = seed;
            on.type2_phase2 = off.type2_phase2 = true;
            off.rider_marks_all_in_kill_without_attacker_deaths = false;   // 5600-knob
            Clips c1, c2;
            const CombatResult r = choreograph(melee(5, 100), s.a, s.d, c1, on);
            const CombatResult q = choreograph(melee(5, 100), s.a, s.d, c2, off);
            const std::string tag = std::string(s.name) + " seed " + std::to_string(seed);
            CHECK(r.status.ok() && q.status.ok());
            CHECK_EQ(r.attacker.planned, 0u);
            CHECK_EQ(r.defender.planned, s.dPlanned);
            CHECK_EQ(r.defender.died, r.defender.planned);
            CHECK_EQ(q.defender.died, q.defender.planned);
            if (r.at_limit) why += " " + tag + ": at the limit;";
            if (q.at_limit) why += " " + tag + ": off at the limit;";
            ++fights;
            int rider = -1;
            const double ride = firstRideEnd(r, rider), qRide = firstRideEnd(q, rider);
            CHECK(ride > 0 && qRide > 0);
            std::set<uint16_t> marks, rideDeaths, p4, qMarks, qP4;
            double lastRemoval = -1;
            for (auto& st : r.steps) {
                if (st.state == FigState::Removed) lastRemoval = std::max(lastRemoval, st.time);
                if (st.player != 63) continue;
                const bool inRide = st.time <= ride + kH + 1e-9;
                if (inRide && st.state == FigState::Defend && st.code == 1280) marks.insert(st.figure);
                if (st.state == FigState::Dying) (inRide ? rideDeaths : p4).insert(st.figure);
            }
            for (auto& st : q.steps) {
                if (st.player != 63) continue;
                const bool inRide = st.time <= qRide + kH + 1e-9;
                if (inRide && st.state == FigState::Defend && st.code == 1280) qMarks.insert(st.figure);
                if (st.state == FigState::Dying && !inRide) qP4.insert(st.figure);
            }
            // off: main's rule (planned - 1 marks, the one left a phase-4 death)
            if (qMarks.size() + 1 == s.dPlanned && qP4.size() == 1) ++offMain;
            else why += " " + tag + ": off marked" + list(qMarks) + " p4" + list(qP4) + ";";
            if (marks != rideDeaths) why += " " + tag + ": marked" + list(marks) + ", ride deaths" + list(rideDeaths) + ";";
            if (marks.size() + p4.size() != r.defender.planned)
                why += " " + tag + ": " + std::to_string(marks.size()) + " marks + " + std::to_string(p4.size()) +
                       " phase-4 deaths against " + std::to_string(r.defender.planned) + " planned;";
            if (marks.size() != s.stockMarks) stockAll = false;
            // D211 (MC-B #43858 (4)): no kill ends later than main's rule
            if (r.end > q.end + 1e-9)
                why += " " + tag + ": End " + std::to_string(r.end) + " s, later than off's " + std::to_string(q.end) + ";";
            if (seed == 1)
                table += std::string("  ") + s.name + ": marks " + std::to_string(marks.size()) + list(marks) + ", p4" +
                         list(p4) + " (stock " + std::to_string(s.stockMarks) + "; off " + std::to_string(qMarks.size()) +
                         ", p4" + list(qP4) + "), End " + std::to_string(r.end) + " (off " + std::to_string(q.end) + ")\n";
        }
        if (stockAll) ++stockShapes;
        else if (!*s.miss) why += std::string(" ") + s.name + ": not stock's count and not a named miss;";
    }
    CHECK_EQ(fights, static_cast<size_t>(52));
    std::printf("5600: fights %zu, shapes with stock's mark count %zu of 13, off = main's rule %zu\n%s", fights,
                stockShapes, offMain, table.c_str());
    if (!why.empty()) c5r::test::fail(__FILE__, __LINE__, "5600:" + why);
    CHECK(stockShapes >= 8);   // the gate (MC-B #43858 (3)); main: 1 of 13
    CHECK_EQ(offMain, fights);
    // with rider_line_slots off the switch is not read
    {
        CombatParams c, d;
        c.rider_line_slots = d.rider_line_slots = false;
        d.rider_marks_all_in_kill_without_attacker_deaths = false;   // 5600-knob
        c.type2_phase2 = d.type2_phase2 = true;
        Clips c3, c4;
        CHECK_EQ(dump(choreograph(melee(5, 100), shapes[5].a, shapes[5].d, c3, c)),
                 dump(choreograph(melee(5, 100), shapes[5].a, shapes[5].d, c4, d)));
    }
    // 5518's fight (not killed: hs-ar0-3 at 71) is not touched by this switch
    {
        CombatParams c, d;
        d.rider_marks_all_in_kill_without_attacker_deaths = false;   // 5600-knob
        c.type2_phase2 = d.type2_phase2 = true;
        Clips c3, c4;
        CHECK_EQ(dump(choreograph(melee(5, 71), shapes[6].a, shapes[6].d, c3, c)),
                 dump(choreograph(melee(5, 71), shapes[6].a, shapes[6].d, c4, d)));
    }
}

// 5600 (W358e, 2026-12-16; MC #45085 (1)): trigger_scene's Knight kills a full-strength Warrior (formation seed 0,
// attacker turn 1, defender turn 4: both headings 30 degrees; the roots the stand-in grid's plot centres (10,10) and
// (11,10)), the figures' start places from W358d's GAP 2 run (render/evidence/0042/5600/gap2.txt, c_kn_wa, 0.01 units).
// In the product the 5600 rule (8 marks, spares 2, 3, 6, 10, each struck by its own rider after that rider's stand
// shuffle) ended 0.30 s LATER than main's (11 marks, spare 2: End 4.633 against 4.333 s, 6 of 6 runs; D211). The
// library's 13 kills do not show it: their riders strike at the F1 gate together (no 1450 in the test clips). Here the
// clips that shape the product's phase 4: the riders' stand shuffle 1450 (rider_stand_by_shuffle: each rider strikes
// after its own stand), the strike's hit 0.337 s after its start, a death of 1.0 s. On (the default) against off (main's
// rule), seeds 1-4: a kill, every planned death paid, no fight at the limit, and no fight ends later than off's.
namespace {
const double k5600PrWaA[5][2] = {{197.48, 153.98}, {187.62, 150.22}, {207.80, 162.54}, {179.11, 174.28}, {190.44, 180.71}};
const double k5600PrWaD[12][2] = {{267.58, 155.27}, {259.46, 150.20}, {280.13, 164.82}, {243.88, 145.39},
                                  {262.73, 169.16}, {250.26, 164.18}, {272.53, 177.00}, {238.57, 156.13},
                                  {253.44, 180.90}, {244.03, 174.61}, {267.16, 188.82}, {232.57, 170.82}};
class Clips5600Product : public Clips {
public:
    Clips5600Product() {
        t[1100] = Clips::timing(1.0f, {0.337f});
        t[1200] = Clips::timing(1.0f, {});
        t[1450] = Clips::timing(0.6667f, {});
    }
    ActionTiming timing(int32_t player, int32_t id, const CombatMemberArt& m, int32_t code) override {
        if (m.rush && code == 1450) return Clips::timing(1.3333f, {});   // the rider's shuffle
        return Clips::timing(player, id, m, code);
    }
};
CombatUnitFigures headed5600(CombatUnitFigures u) {
    u.has_facing = true;
    u.facing_yaw = 0.52359877559829887f;
    return u;
}
}  // namespace

C5R_TEST(a_kill_in_trigger_scenes_geometry_ends_no_later_than_main) {
    const CombatUnitFigures a = headed5600(placed5398(0, 1, rider("K", 5), k5600PrWaA, 5, 192.0, 166.272));
    const CombatUnitFigures d = headed5600(placed5398(63, 2, soldier("S", 12), k5600PrWaD, 12, 256.0, 166.272));
    std::string why;
    for (uint64_t seed = 1; seed <= 4; ++seed) {
        CombatParams on, off;
        on.seed = off.seed = seed;
        on.type2_phase2 = off.type2_phase2 = true;
        off.rider_marks_all_in_kill_without_attacker_deaths = false;   // 5600-knob
        Clips5600Product c1, c2;
        const CombatResult r = choreograph(melee(5, 100), a, d, c1, on);
        const CombatResult q = choreograph(melee(5, 100), a, d, c2, off);
        CHECK(r.status.ok() && q.status.ok());
        CHECK_EQ(r.attacker.planned, 0u);
        CHECK_EQ(r.defender.planned, 12u);
        CHECK_EQ(r.defender.died, r.defender.planned);
        CHECK_EQ(q.defender.died, q.defender.planned);
        CHECK(!r.at_limit && !q.at_limit);
        std::printf("5600 trigger_scene's Warrior kill seed %llu: End %.3f s (off %.3f s)\n",
                    static_cast<unsigned long long>(seed), r.end, q.end);
        // D211 (MC #45085 (2), #43858 (4)): no kill ends later than main's rule
        if (r.end > q.end + 1e-9)
            why += " seed " + std::to_string(seed) + ": End " + std::to_string(r.end) + " s, later than off's " +
                   std::to_string(q.end) + ";";
    }
    if (!why.empty()) c5r::test::fail(__FILE__, __LINE__, "5600 trigger_scene's Warrior kill:" + why);
}

// 5600 (W358e; MC #45085 (2), lead-0042 #45096 (a)-(c)): D211's guard in CombatRun::start on trigger_scene's Warrior
// geometry (the case above). The full-strength kill: the rule's End is later, the guard plays cap 1 (one spare), which
// is main's result (dump equal to off). The Warrior at 25 damage (figures 0-8 stand; old rule 6 marks + 3 later than
// main): cap 2, 7 marks + 2 phase-4 deaths against main's 8 + 1, End not later. The Warrior at 50 damage (figures 0-5):
// no guard step (the rule's 4 marks + 2 end with main's 5 + 1). The probes are pure: the guarded start equals a direct
// run at the chosen cap (rider_kill_spare_cap_fixed), and two starts of one fight are byte-equal. Off is never guarded.
C5R_TEST(no_kill_ends_later_than_main_by_the_guard_in_trigger_scenes_geometry) {
    struct G {
        const char* name;
        size_t n;
        int32_t cap;            // the guard's choice
        size_t marks, p4;       // on
        size_t offMarks, offP4; // main
        bool sameAsOff;
    };
    const std::vector<G> gs = {{"full", 12, 1, 11, 1, 11, 1, true},
                               {"at 25", 9, 2, 7, 2, 8, 1, false},
                               {"at 50", 6, -1, 4, 2, 5, 1, false}};
    const CombatUnitFigures a = headed5600(placed5398(0, 1, rider("K", 5), k5600PrWaA, 5, 192.0, 166.272));
    std::string why;
    for (const G& g : gs) {
        CombatUnitFigures d = headed5600(placed5398(63, 2, soldier("S", 12), k5600PrWaD, g.n, 256.0, 166.272));
        d.members[0].count = 12;   // a damaged unit: figures 0 .. n-1 of 12 stand
        for (uint64_t seed = 1; seed <= 4; ++seed) {
            CombatParams on, off, fixed;
            on.seed = off.seed = fixed.seed = seed;
            on.type2_phase2 = off.type2_phase2 = fixed.type2_phase2 = true;
            off.rider_marks_all_in_kill_without_attacker_deaths = false;   // 5600-knob
            Clips5600Product c1, c2, c3, c4;
            const CombatResult r = choreograph(melee(5, 100), a, d, c1, on);
            const CombatResult r2 = choreograph(melee(5, 100), a, d, c2, on);
            const CombatResult q = choreograph(melee(5, 100), a, d, c3, off);
            const std::string tag = std::string(g.name) + " seed " + std::to_string(seed);
            CHECK(r.status.ok() && q.status.ok());
            CHECK_EQ(r.defender.died, static_cast<uint32_t>(g.n));
            CHECK(!r.at_limit && !q.at_limit);
            CHECK_EQ(dump(r), dump(r2));   // two starts of one fight: byte-equal
            // the guard's members: lines tagged 5600-knob (main has no such member; allb5600.sh's ff drops them)
            CHECK_EQ(q.kill_spare_cap, -1);   // off: never guarded (main byte for byte); 5600-knob
            if (r.kill_spare_cap != g.cap)   // 5600-knob
                why += " " + tag + ": cap " + std::to_string(r.kill_spare_cap) + ", expected " + std::to_string(g.cap) + ";";   // 5600-knob
            if (r.kill_spare_cap >= 1) {   // the guarded start = a direct run at that cap; 5600-knob
                fixed.rider_kill_spare_cap_fixed = r.kill_spare_cap;   // 5600-knob
                CHECK_EQ(dump(r), dump(choreograph(melee(5, 100), a, d, c4, fixed)));   // 5600-knob
            }   // 5600-knob
            if (r.end > q.end + 1e-9)
                why += " " + tag + ": End " + std::to_string(r.end) + " later than off's " + std::to_string(q.end) + ";";
            int rider = -1;
            const double ride = firstRideEnd(r, rider), qRide = firstRideEnd(q, rider);
            size_t marks = 0, p4 = 0, qMarks = 0, qP4 = 0;
            for (auto& st : r.steps)
                if (st.player == 63) {
                    if (st.state == FigState::Defend && st.code == 1280 && st.time <= ride + kH + 1e-9) ++marks;
                    if (st.state == FigState::Dying && st.time > ride + kH + 1e-9) ++p4;
                }
            for (auto& st : q.steps)
                if (st.player == 63) {
                    if (st.state == FigState::Defend && st.code == 1280 && st.time <= qRide + kH + 1e-9) ++qMarks;
                    if (st.state == FigState::Dying && st.time > qRide + kH + 1e-9) ++qP4;
                }
            if (marks != g.marks || p4 != g.p4 || qMarks != g.offMarks || qP4 != g.offP4)
                why += " " + tag + ": on " + std::to_string(marks) + " + " + std::to_string(p4) + ", off " +
                       std::to_string(qMarks) + " + " + std::to_string(qP4) + ";";
            if ((dump(r) == dump(q)) != g.sameAsOff) why += " " + tag + ": equal to off " + (g.sameAsOff ? "expected;" : "not expected;");
            if (seed == 1)   // 5600-knob
                std::printf("5600 guard, the Warrior %s: cap %d, on %zu marks + %zu, End %.3f s; off %zu + %zu, End %.3f s\n",   // 5600-knob
                            g.name, r.kill_spare_cap, marks, p4, r.end, qMarks, qP4, q.end);   // 5600-knob
        }
    }
    if (!why.empty()) c5r::test::fail(__FILE__, __LINE__, "5600 guard:" + why);
}

C5R_TEST(frames_round_trip_through_the_file_and_replay_through_the_controller) {
    Clips clips;
    CombatParams p;
    p.seed = 3;
    CombatResult r = choreograph(melee(19, 38), unit(0, 1, {soldier("M", 5)}), unit(63, 2, {soldier("M", 5)}), clips, p);
    CHECK(r.status.ok());
    std::vector<TimelineFrame> frames = combatFrames(r, kH, 100);
    CHECK(frames.size() >= static_cast<size_t>(r.end / kH));
    size_t n = 0;
    for (size_t i = 0; i < frames.size(); ++i) {
        CHECK_EQ(frames[i].seq, 100 + i);
        for (auto& e : frames[i].events) {
            (void)e;
            ++n;
        }
    }
    CHECK_EQ(n, r.events.size());
    CHECK(combatFrames(r, 0, 1).empty());   // a bad dt gives nothing
    // the timeline file: written and read back equal
    c5r::units::UnitScene sc;
    for (int32_t pl : {0, 63}) {
        c5r::units::PlayerInput pi;
        pi.player = pl;
        pi.colour = "PLAYERCOLOR_ROME";
        pi.art_style = "ARTSTYLE_EUROPEAN";
        pi.era = "ERA_ANCIENT";
        sc.players.push_back(pi);
    }
    sc.units.push_back(Rig::unit(0, 1));
    sc.units.push_back(Rig::unit(63, 2));
    Timeline tl;
    tl.seed = 3;
    tl.frames = frames;
    std::string text;
    TimelineStatus st = writeTimeline(tl, &sc, text);
    CHECK(st.ok());
    Timeline back;
    CHECK(parseTimeline(text, &sc, back).ok());
    CHECK_EQ(back.frames.size(), frames.size());
    std::string again;
    CHECK(writeTimeline(back, &sc, again).ok());
    CHECK_EQ(again, text);
    // replay through the controller with the ActionBridge: every unit stays Ok, the killed figures are dead
    Rig rig;
    BridgeTables t;
    t.words["M"] = words(kSoldier);
    ActionBridge bridge(t);
    rig.opt.bridge = &bridge;
    rig.open(5);
    rig.c.start(sc);
    for (auto& f : back.frames) {
        CHECK_ANIM(rig.c.apply(f), AnimCode::Ok);
        for (auto& s : rig.c.statuses()) CHECK_ANIM(s.status, AnimCode::Ok);
    }
    CHECK(rig.prog(0, 1, 0) != nullptr);
    CHECK(rig.prog(63, 2, 4) != nullptr);   // a killed figure keeps its program (the death clip) until remove
}

// 5121 (unit-combat-server.md, "5121"): a strike whose clip has no hit trigger (no Action, no Transfer under its code:
// VP's Scout's 1140, the Mobile SAM's 1160) never landed, and the fight held to its 12 s limit. With
// CombatParams::hitless_strike_lands (on by default) such a strike lands at the member's 1100 hit moments, clamped into
// its own clip, with no trigger id; its code and clip stay. Off: the rule before 5121 (the fight at the limit).
namespace {
bool noteHas(const CombatResult& r, const std::string& s) {
    for (auto& n : r.notes)
        if (n.text.find(s) != std::string::npos) return true;
    return false;
}
}  // namespace

C5R_TEST(a_city_attack_whose_1160_has_no_hit_trigger_lands_at_the_1100_moments) {
    CHECK(CombatParams().hitless_strike_lands);
    CombatInput in = melee(12, 70);
    in.kind = kCombatKindCity;
    in.defender.unit = -1;
    in.defender.city = 7;
    in.defender.max_hp = 258;
    // the Mobile SAM's shape: the 1160 clip (here 1.2 s) has no Action and no Transfer; 1100 has two Action triggers
    Clips off;
    off.t[1160] = Clips::timing(1.2f, {});
    off.t[1100] = Clips::timing(1.0f, {0.3111f, 0.6667f});
    CombatParams p0;
    p0.hitless_strike_lands = false;
    CombatResult q = choreograph(in, unit(0, 1, {soldier("M", 3)}), CombatUnitFigures(), off, p0);
    CHECK(q.status.ok());
    CHECK(q.at_limit);   // the rule before 5121: the city's owed hit is never paid
    CHECK(q.hits.empty());
    CHECK(noteHas(q, "NoHitTrigger M code 1160"));
    CHECK(!noteHas(q, "lands at"));
    Clips on = off;
    CombatResult r = choreograph(in, unit(0, 1, {soldier("M", 3)}), CombatUnitFigures(), on, CombatParams());
    CHECK(r.status.ok());
    CHECK(!r.at_limit);
    CHECK_EQ(r.defender.paid, 1u);
    CHECK(noteHas(r, "NoHitTrigger M code 1160: lands at 1100's 0.3111 0.6667 s"));
    CHECK(!r.hits.empty());
    for (auto& h : r.hits) {
        CHECK_EQ(h.code, 1160);    // the strike keeps its code (and clip)
        CHECK_EQ(h.trigger, -1);   // no trigger id: the moment is lent
        CHECK(!h.projectile);      // an Action moment, not a Transfer: no flight
        double start = -1;
        for (auto& s : r.steps)
            if (s.player == 0 && s.figure == h.figure && s.state == FigState::Strike && s.time <= h.launch + 1e-9)
                start = s.time;
        CHECK(start >= 0);
        const double d = h.launch - start;
        CHECK((d + 1e-6 >= 0.3111 && d < 0.3111 + kH + 1e-6) || (d + 1e-6 >= 0.6667 && d < 0.6667 + kH + 1e-6));
    }
    for (auto& s : r.steps)
        if (s.player == 0 && s.state == FigState::Strike) CHECK_EQ(s.code, 1160);
    // a 1100 clip without a hit either: the rule before 5121
    Clips none = off;
    none.t[1100] = Clips::timing(1.0f, {});
    CombatResult n = choreograph(in, unit(0, 1, {soldier("M", 3)}), CombatUnitFigures(), none, CombatParams());
    CHECK(n.at_limit);
    CHECK(n.hits.empty());
    // a hit moment past the strike's own clip is clamped to its end
    Clips longer = off;
    longer.t[1160] = Clips::timing(0.5f, {});
    CombatResult c = choreograph(in, unit(0, 1, {soldier("M", 3)}), CombatUnitFigures(), longer, CombatParams());
    CHECK(!c.at_limit);
    CHECK(noteHas(c, "lands at 1100's 0.3111 0.5 s"));
    // a fight whose clips all have hit triggers is the same on and off
    Clips a, b;
    CombatResult x = choreograph(in, unit(0, 1, {soldier("W", 4)}), CombatUnitFigures(), a, p0);
    CombatResult y = choreograph(in, unit(0, 1, {soldier("W", 4)}), CombatUnitFigures(), b, CombatParams());
    CHECK_EQ(dump(x), dump(y));
}

C5R_TEST(a_charge_attack_whose_1140_has_no_hit_trigger_lands_at_the_1100_moment) {
    // the Scout's shape: RunCharge and AttackCharge, a 1140 clip (1.0 s) with sounds only; 1100's Action at 0.4889 s;
    // placed figures facing the defenders (the 4780 soak's fight, seq 175995, has six against eleven)
    Clips off;
    off.t[1140] = Clips::timing(1.0f, {});
    CombatParams p0;
    p0.hitless_strike_lands = false;
    const CombatUnitFigures att = placed(0, 1, soldier("S", 6), {{0, 0}, {0, 12}, {0, 24}, {-12, 0}, {-12, 12}, {-12, 24}});
    const CombatUnitFigures def = spearmen(soldier("W", 8));
    CombatResult q = choreograph(melee(20, 25), att, def, off, p0);
    CHECK(q.status.ok());
    CHECK(noteHas(q, "NoHitTrigger S code 1140"));
    for (auto& h : q.hits) CHECK(!(h.player == 0 && h.code == 1140));   // before 5121: a 1140 never lands
    // (here the off arm ends by its 1100 strikes: the soak fight's hold to the limit needs its figures' zero-length
    // re-charges, a float tie at another figure's reach, server/evidence/5121/main-failing-case.txt; trigger_scene shows it)
    Clips on = off;
    CombatParams p1;
    p1.hitless_charge_lands_at_end = false;   // 5276-knob: 5121's lending of the 1100 moment (5276 lands the 1140 at its end)
    CombatResult r = choreograph(melee(20, 25), att, def, on, p1);
    CHECK(r.status.ok());
    CHECK(!r.at_limit);
    CHECK(noteHas(r, "NoHitTrigger S code 1140: lands at 1100's 0.4889 s"));
    size_t h1140 = 0;
    for (auto& h : r.hits)
        if (h.player == 0 && h.code == 1140) {
            ++h1140;
            CHECK_EQ(h.trigger, -1);
        }
    CHECK(h1140 > 0);
    CHECK_EQ(r.attacker.died, r.attacker.planned);
    CHECK_EQ(r.defender.died, r.defender.planned);
    CHECK(r.end <= q.end + 1e-9);
}

// 5159 (CombatParams::hitless_city_strike_lands, the player's [Extras] FixHitlessCityStrike; unit-combat-server.md
// 18.79, "5159"): stock holds the Mobile SAM's hitless 1160 on a city to its limit (5156 [L]), so 5121's landing there is
// keyed. Off: the 1160 holds to the limit as before 5121 (stock's); on (the default): as 5121. The Scout's 1140 lands
// with the key off too (parity per 5156), and a fight whose clips all have hits is the same either way.
C5R_TEST(a_hitless_city_strike_holds_to_the_limit_with_its_key_off_and_lands_with_it_on) {
    CHECK(CombatParams().hitless_city_strike_lands);   // D169/D170: a bugfix, on by default
    CombatInput in = melee(12, 70);
    in.kind = kCombatKindCity;
    in.defender.unit = -1;
    in.defender.city = 7;
    in.defender.max_hp = 258;
    Clips sam;
    sam.t[1160] = Clips::timing(1.2f, {});
    sam.t[1100] = Clips::timing(1.0f, {0.3111f, 0.6667f});
    CombatParams k0;
    k0.hitless_city_strike_lands = false;
    CombatResult q = choreograph(in, unit(0, 1, {soldier("M", 3)}), CombatUnitFigures(), sam, k0);
    CHECK(q.status.ok());
    CHECK(q.at_limit);   // stock's hold: the city's owed hit is never paid
    CHECK(q.hits.empty());
    CHECK_EQ(q.defender.paid, 0u);
    CHECK(noteHas(q, "NoHitTrigger M code 1160"));
    CHECK(!noteHas(q, "lands at"));
    // key 0 is byte for byte 5121's own off for this fight
    CombatParams off5121;
    off5121.hitless_strike_lands = false;
    Clips sam2 = sam;
    CHECK_EQ(dump(q), dump(choreograph(in, unit(0, 1, {soldier("M", 3)}), CombatUnitFigures(), sam2, off5121)));
    Clips sam3 = sam;
    CombatResult r = choreograph(in, unit(0, 1, {soldier("M", 3)}), CombatUnitFigures(), sam3, CombatParams());
    CHECK(r.status.ok());
    CHECK(!r.at_limit);
    CHECK_EQ(r.defender.paid, 1u);
    CHECK(noteHas(r, "NoHitTrigger M code 1160: lands at 1100's 0.3111 0.6667 s"));
    CHECK(r.end < q.end);
    // the Scout's hitless 1140 lands with the key off as with it on (5156: parity)
    const CombatUnitFigures att = placed(0, 1, soldier("S", 6), {{0, 0}, {0, 12}, {0, 24}, {-12, 0}, {-12, 12}, {-12, 24}});
    const CombatUnitFigures def = spearmen(soldier("W", 8));
    Clips sc0, sc1;
    sc0.t[1140] = Clips::timing(1.0f, {});
    sc1.t[1140] = Clips::timing(1.0f, {});
    CombatParams sk0 = k0, sk1;
    sk0.hitless_charge_lands_at_end = false;   // 5276-knob: 5121's lending (5276's own case checks the key leaves it too)
    sk1.hitless_charge_lands_at_end = false;   // 5276-knob
    CombatResult s0 = choreograph(melee(20, 25), att, def, sc0, sk0);
    CombatResult s1 = choreograph(melee(20, 25), att, def, sc1, sk1);
    CHECK(noteHas(s0, "NoHitTrigger S code 1140: lands at 1100's 0.4889 s"));
    size_t h1140 = 0;
    for (auto& h : s0.hits)
        if (h.player == 0 && h.code == 1140) ++h1140;
    CHECK(h1140 > 0);
    CHECK_EQ(dump(s0), dump(s1));
    // a fight whose clips all have hit triggers is the same with the key on and off
    Clips a, b;
    CHECK_EQ(dump(choreograph(in, unit(0, 1, {soldier("W", 4)}), CombatUnitFigures(), a, k0)),
             dump(choreograph(in, unit(0, 1, {soldier("W", 4)}), CombatUnitFigures(), b, CombatParams())));
}

// 5276 (CombatParams::hitless_charge_lands_at_end, the comment there; unit-combat-server.md 18.104): stock's Scout lands
// its hitless charge attack (1140) by its own hit at its clip's end, 1.033-1.099 s after the strike's start (18.88 [L]),
// where 5121 lent it the member's 1100 moment (0.4889 s here, the Scout's 0.548 s live). The failing case (fails on main:
// its 1140 hits launch 0.4889 s in): 5121's Scout shape (a 1.0 s 1140 clip with no trigger), seeds 1-6. On (the default):
// every 1140 hit launches at its strike's start + 1.0 s (the step the clip ends), once per strike, with no trigger id and
// no flight; the deaths are the planned ones and no fight is at the limit. Off: 5121's lent moment. The knob changes
// nothing in the Mobile SAM's 1160 (either way of 5159's key), in a fight whose clips all have hits, or with
// hitless_strike_lands off.
namespace {
// the start of the strike that launched `h`: the striker's last Strike step at or before the launch
double strikeStart(const CombatResult& r, const CombatHit& h) {
    double start = -1;
    for (auto& s : r.steps)
        if (s.player == h.player && s.figure == h.figure && s.state == FigState::Strike && s.time <= h.launch + 1e-9)
            start = s.time;
    return start;
}
}  // namespace

C5R_TEST(a_hitless_charge_attack_lands_at_its_own_clip_s_end) {
    CHECK(CombatParams().hitless_charge_lands_at_end);   // 5276-knob: a parity fix (D255), on by default
    const CombatUnitFigures att = placed(0, 1, soldier("S", 6), {{0, 0}, {0, 12}, {0, 24}, {-12, 0}, {-12, 12}, {-12, 24}});
    const CombatUnitFigures def = spearmen(soldier("W", 8));
    size_t hits1140 = 0, strikes1140 = 0, offHits = 0;
    for (uint64_t seed = 1; seed <= 6; ++seed) {
        const std::string tag = "seed " + std::to_string(seed);
        CombatParams on;
        on.seed = seed;
        CombatParams off = on;
        off.hitless_charge_lands_at_end = false;   // 5276-knob
        Clips c1, c2;
        c1.t[1140] = Clips::timing(1.0f, {});
        c2.t[1140] = Clips::timing(1.0f, {});
        CombatResult r = choreograph(melee(20, 25), att, def, c1, on);
        CombatResult q = choreograph(melee(20, 25), att, def, c2, off);
        CHECK(r.status.ok() && q.status.ok());
        if (r.at_limit) c5r::test::fail(__FILE__, __LINE__, tag + ": on is at the limit");
        CHECK_EQ(r.attacker.died, r.attacker.planned);
        CHECK_EQ(r.defender.died, r.defender.planned);
        if (!noteHas(r, "NoHitTrigger S code 1140: lands at its clip's end 1 s"))
            c5r::test::fail(__FILE__, __LINE__, tag + ": on, no note of the landing at the clip's end");
        std::set<std::pair<uint16_t, double>> starts;   // (figure, strike start) of each landed 1140
        for (auto& s : r.steps)
            if (s.player == 0 && s.state == FigState::Strike && s.code == 1140) ++strikes1140;
        for (auto& h : r.hits) {
            if (!(h.player == 0 && h.code == 1140)) continue;
            ++hits1140;
            CHECK_EQ(h.trigger, -1);   // no trigger id: the clip has none
            CHECK(!h.projectile);      // no Transfer: no flight
            CHECK_NEAR(h.time, h.launch, 1e-9);
            const double start = strikeStart(r, h);
            CHECK(start >= 0);
            const double d = h.launch - start;
            if (!(d + 1e-6 >= 1.0 && d < 1.0 + kH + 1e-6))
                c5r::test::fail(__FILE__, __LINE__, tag + ": on, a 1140 of figure " + std::to_string(h.figure) +
                                                        " lands " + std::to_string(d) + " s after its start, not at its end");
            if (!starts.insert(std::make_pair(h.figure, start)).second)
                c5r::test::fail(__FILE__, __LINE__, tag + ": on, a 1140 strike landed twice");
        }
        // off: 5121's lent 1100 moment
        if (!noteHas(q, "NoHitTrigger S code 1140: lands at 1100's 0.4889 s"))
            c5r::test::fail(__FILE__, __LINE__, tag + ": off, not 5121's lent moment");
        for (auto& h : q.hits) {
            if (!(h.player == 0 && h.code == 1140)) continue;
            ++offHits;
            const double d = h.launch - strikeStart(q, h);
            if (!(d + 1e-6 >= 0.4889 && d < 0.4889 + kH + 1e-6))
                c5r::test::fail(__FILE__, __LINE__, tag + ": off, a 1140 lands " + std::to_string(d) + " s in");
        }
    }
    CHECK(hits1140 > 0);
    CHECK(hits1140 <= strikes1140);
    CHECK(offHits > 0);
    // the Mobile SAM's hitless 1160 on a city: the knob changes nothing, with 5159's key on (5121's lending) and off
    // (stock's hold to the limit)
    CombatInput city = melee(12, 70);
    city.kind = kCombatKindCity;
    city.defender.unit = -1;
    city.defender.city = 7;
    city.defender.max_hp = 258;
    for (int key = 0; key <= 1; ++key) {
        CombatParams a, b;
        a.hitless_city_strike_lands = b.hitless_city_strike_lands = key == 1;
        b.hitless_charge_lands_at_end = false;   // 5276-knob
        Clips s1, s2;
        s1.t[1160] = s2.t[1160] = Clips::timing(1.2f, {});
        s1.t[1100] = s2.t[1100] = Clips::timing(1.0f, {0.3111f, 0.6667f});
        CombatResult x = choreograph(city, unit(0, 1, {soldier("M", 3)}), CombatUnitFigures(), s1, a);
        CombatResult y = choreograph(city, unit(0, 1, {soldier("M", 3)}), CombatUnitFigures(), s2, b);
        CHECK_EQ(dump(x), dump(y));
        CHECK_EQ(x.at_limit, key == 0);
        CHECK(!noteHas(x, "clip's end"));
    }
    // a fight whose clips all have hits (the Swordsman's 1140 lands at its own trigger): the knob changes nothing
    {
        CombatParams a, b;
        b.hitless_charge_lands_at_end = false;   // 5276-knob
        Clips s1, s2;
        CHECK_EQ(dump(choreograph(melee(20, 25), att, def, s1, a)), dump(choreograph(melee(20, 25), att, def, s2, b)));
    }
    // hitless_strike_lands off (the rule before 5121): the 1140 never lands, whatever the knob says
    {
        CombatParams a, b;
        a.hitless_strike_lands = b.hitless_strike_lands = false;
        b.hitless_charge_lands_at_end = false;   // 5276-knob
        Clips s1, s2;
        s1.t[1140] = s2.t[1140] = Clips::timing(1.0f, {});
        CombatResult x = choreograph(melee(20, 25), att, def, s1, a);
        CHECK_EQ(dump(x), dump(choreograph(melee(20, 25), att, def, s2, b)));
        for (auto& h : x.hits) CHECK(!(h.player == 0 && h.code == 1140));
    }
}

// ---- 5136 (CombatParams::limit_cut_walker_refaces, the comment there; unit-combat-server.md, "5136"): the limit cuts a
// returning figure (Done with 1400) where it stands; before 5136 nothing after it replaced its run request, so its
// machine looped the run in place after the fight (fork #34's symptom, 18.76)
namespace {
using FigKey = std::pair<int32_t, uint16_t>;   // (player, figure)
// each figure's last request: its last step with a code (server/evidence/0042/5127/lastreq5127.py's reading)
std::map<FigKey, FigureStep> lastRequests(const CombatResult& r) {
    std::map<FigKey, FigureStep> last;
    for (auto& s : r.steps)
        if (s.code != 0) last[std::make_pair(s.player, s.figure)] = s;
    return last;
}
// the figures whose last request is a movement (1400 run, 1450 shuffle): a controller keeps looping it after the fight
std::set<FigKey> leftMoving(const CombatResult& r) {
    std::set<FigKey> k;
    for (auto& kv : lastRequests(r))
        if (kv.second.code == 1400 || kv.second.code == 1450) k.insert(kv.first);
    return k;
}
// `r` without the last step of each figure in `figs`
CombatResult withoutLast(CombatResult r, const std::set<FigKey>& figs) {
    for (const FigKey& k : figs)
        for (size_t i = r.steps.size(); i-- > 0;)
            if (r.steps[i].player == k.first && r.steps[i].figure == k.second) {
                r.steps.erase(r.steps.begin() + static_cast<std::ptrdiff_t>(i));
                break;
            }
    return r;
}
// the stub: member X's strike clip (1100, and 1140 from the charge) lasts 1000 s with no hit, so its strike never
// completes and holds the fight to its limit; the other members' strikes land `hit` seconds in and end 0.2 s later, so
// the planned deaths, and with them the survivors' finish and walk home, come late
class StubStrike : public Clips {
public:
    float hit = 10.0f;
    ActionTiming timing(int32_t player, int32_t id, const CombatMemberArt& m, int32_t code) override {
        if (code == 1100 || code == 1140)
            return m.member == "X" ? Clips::timing(1000.0f, {}) : Clips::timing(hit + 0.2f, {hit});
        return Clips::timing(player, id, m, code);
    }
};
// the stub X (figure 0) and three soldiers S, placed at x 0, on four soldiers W (x 100); the defender's 75 % damage
// plans three deaths, one for each S
CombatUnitFigures stubAttacker() {
    CombatUnitFigures u = unit(0, 1, {soldier("X", 1), soldier("S", 3)});
    for (int y : {0, 12, 24, 36}) {
        u.x.push_back(0.f);
        u.y.push_back(static_cast<float>(y));
    }
    return u;
}
// checks one pair of arms with a cut: off (main's rule) leaves `cut` on 1400, on leaves none, each of them refaces (7,
// 1000) at the limit as its last step, and on without those steps is off byte for byte
void checkCut(const std::string& tag, const CombatResult& on, const CombatResult& off, size_t& cutWalkers) {
    std::set<FigKey> cut;
    for (const FigKey& k : leftMoving(off)) {
        const FigureStep s = lastRequests(off)[k];
        if (off.at_limit && s.state == FigState::Done && s.code == 1400) cut.insert(k);
    }
    cutWalkers += cut.size();
    if (!leftMoving(on).empty()) c5r::test::fail(__FILE__, __LINE__, tag + ": a figure left moving with the rule on");
    for (const FigKey& k : cut) {
        const FigureStep* last = nullptr;
        for (auto& s : on.steps)
            if (s.player == k.first && s.figure == k.second) last = &s;
        if (!(last && last->state == FigState::Reface && last->code == 1000 && std::fabs(last->time - on.end) < 1e-9))
            c5r::test::fail(__FILE__, __LINE__, tag + ": cut walker " + std::to_string(k.second) + " not refaced at the limit");
    }
    CHECK_EQ(on.steps.size(), off.steps.size() + cut.size());
    if (dump(withoutLast(on, cut)) != dump(off))
        c5r::test::fail(__FILE__, __LINE__, tag + ": on without the limit refaces is not off");
}
}  // namespace

// (1) The failing case of 5136 (fails on main: its cut walkers' last step is Done 1400). A placed foot fight held to the
// 12 s limit by a stub member whose strike never completes; the other attackers' strikes land 6.0-9.6 s into their clips
// (from 1.7 s), so the survivors finish after the last death clip (2.5 s) and walk home from 10.2-11.9 s: the later ones
// inside their walk's length of the limit. Seeds 1-4. Off (main's rule): some fight at the limit leaves a walker on its
// run request. On (the default): none; each cut walker refaces (Reface, 1000) at the limit as its last step, and that
// step is the only difference from off.
C5R_TEST(a_limit_cut_walk_home_ends_with_the_reface) {
    CHECK(CombatParams().limit_cut_walker_refaces);   // the default (a fault fix, D255)
    size_t atLimit = 0, cutWalkers = 0, runs = 0;
    const CombatUnitFigures A = stubAttacker();
    const CombatUnitFigures D = placed(63, 2, soldier("W", 4), {{100, 0}, {100, 12}, {100, 24}, {100, 36}});
    for (uint64_t seed = 1; seed <= 4; ++seed)
        for (int h = 60; h <= 96; ++h) {
            CombatParams on, off;
            on.seed = off.seed = seed;
            off.limit_cut_walker_refaces = false;
            on.melee_stock_waves = off.melee_stock_waves = false;   // 5190-knob: 5136's fixture is the fight before 5190
            StubStrike c1, c2;
            c1.hit = c2.hit = static_cast<float>(h) / 10.0f;
            const CombatResult r = choreograph(melee(0, 75), A, D, c1, on);
            const CombatResult q = choreograph(melee(0, 75), A, D, c2, off);
            CHECK(r.status.ok() && q.status.ok());
            CHECK_EQ(r.at_limit, q.at_limit);
            ++runs;
            if (!q.at_limit) {
                CHECK_EQ(dump(r), dump(q));
                continue;
            }
            ++atLimit;
            checkCut("stub seed " + std::to_string(seed) + " hit " + std::to_string(h / 10.0), r, q, cutWalkers);
        }
    CHECK(runs > 0);
    CHECK(atLimit > 0);
    CHECK(cutWalkers > 0);   // main's rule leaves a cut walker on 1400 (the failing case)
}

// (1) The other returning walkers by the same limit branch: 5088 F5's riders running to their slots after a kill
// (rider_advance_stay, CombatInput's end home) with the limit set inside the riders' runs (the steps before it are the
// fight's own). Off leaves riders on 1400; on refaces each at the limit. (0987's ship run: test_combat_special.cpp.)
C5R_TEST(a_limit_cut_run_to_a_slot_ends_with_the_reface) {
    size_t cutWalkers = 0, runs = 0;
    for (uint64_t seed = 1; seed <= 4; ++seed) {
        CombatInput in = melee(20, 100);
        in.has_attacker_end_home = true;
        in.attacker_end_x = 110;
        in.attacker_end_y = 20;
        CombatParams full;
        full.seed = seed;
        full.limit = 15.0;
        // 5350: in this shape only a rider that re-charged after the gate leaves its slot; with 5350's stand none does
        // and no rider runs to a slot (nothing for the limit to cut), so the rule before 5350 gives the runs to cut
        full.rider_stands_out_of_reach = false;   // 5350-knob
        Clips c0;
        const CombatResult f = choreograph(in, fiveRiders(), twelveSpearmen(), c0, full);
        CHECK(f.status.ok() && !f.at_limit);
        double ts = -1;   // the first rider's run (Done with 1400)
        for (auto& s : f.steps)
            if (s.player == 0 && s.state == FigState::Done && s.code == 1400) {
                ts = s.time;
                break;
            }
        CHECK(ts > 0);
        if (ts < 0) continue;
        for (double into : {0.1, 0.3}) {
            CombatParams on = full, off = full;
            on.limit = off.limit = ts + into;
            off.limit_cut_walker_refaces = false;
            Clips c1, c2;
            const CombatResult r = choreograph(in, fiveRiders(), twelveSpearmen(), c1, on);
            const CombatResult q = choreograph(in, fiveRiders(), twelveSpearmen(), c2, off);
            CHECK(r.status.ok() && q.status.ok() && r.at_limit && q.at_limit);
            ++runs;
            checkCut("slots seed " + std::to_string(seed) + " +" + std::to_string(into), r, q, cutWalkers);
        }
    }
    CHECK(runs > 0);
    CHECK(cutWalkers > 0);
}

// (1) Live, against 5122's MountedMachine: a rider's walk home cut by the limit in steady frames meets its reface in the
// run loop, which reads 1000: on, the rider is idle after the fight's end frame; off (main's rule), it is still in its
// run loop with nothing left to read (it runs on). And 5160's family, the residual named in the research: when the walk's
// 1400 and the cut fall into one frame while the rider's machine is still in its shuffle state (forced here: a rider
// that stood at its line with the shuffle), path 4 keeps the last request of the frame; the shuffle state reads 1400
// (off: it runs on) but not 1000 (on: it stays in the shuffle). Both stay stuck; 5160 owns that case.
C5R_TEST(a_limit_cut_walk_home_live_meets_the_run_loop) {
    for (uint64_t seed = 1; seed <= 3; ++seed) {
        CombatParams full;
        full.seed = seed;
        MountedMachine m0;
        const CombatResult f = mountedFight(full, m0, -1, 0);
        CHECK(f.status.ok() && !f.at_limit);
        double ts = -1, t1 = -1;   // the first walk home and its arrival
        uint16_t walker = 0;
        for (auto& s : f.steps)
            if (s.player == 0 && s.state == FigState::Done && s.code == 1400) {
                ts = s.time;
                walker = s.figure;
                break;
            }
        for (auto& mv : f.moves)
            if (mv.player == 0 && mv.figure == walker && std::fabs(mv.t0 - ts) < 1.0 && mv.t0 + 1e-9 >= ts) t1 = mv.t1;
        if (!(ts > 0 && t1 > ts + 0.4)) {
            c5r::test::fail(__FILE__, __LINE__, "seed " + std::to_string(seed) + ": no walk home long enough to cut");
            continue;
        }
        for (int arm = 0; arm < 2; ++arm)
            for (int force = 0; force < 2; ++force) {
                CombatParams p = full;
                p.limit = ts + 0.3;
                p.limit_cut_walker_refaces = arm == 0;
                Clips clips;
                clips.t[1450] = Clips::timing(0.15f, {});
                clips.t[1440] = Clips::timing(1.0f, {});
                MountedMachine fb;
                fb.counts[0] = 3;
                fb.counts[63] = 8;
                CombatRun run;
                CHECK(run.start(melee(10, 60), riders(), spearmen(soldier("S", 8)), clips, p, &fb).ok());
                std::vector<TimedEvent> evs;
                double clock = 0;
                MountedMachine::St before = MountedMachine::kDead;
                for (int k = 0; k < 3000; ++k) {
                    evs.clear();
                    double dt = kH;
                    if (force && clock + kH + 1e-9 >= ts - kH) {
                        // one frame from just before the walk's start past the cut, the rider still in its shuffle
                        MountedMachine::F& w = fb.figs[std::make_pair(0, walker)];
                        w.st = MountedMachine::kShuffle;
                        w.t = 0;
                        w.p4 = 1450;
                        dt = 0.5;
                    }
                    const bool done = run.advance(dt, evs);
                    clock += dt;
                    if (done) before = fb.figs[std::make_pair(0, walker)].st;
                    fb.frame(evs, dt, done);
                    if (done) break;
                }
                const CombatResult& r = run.result();
                const MountedMachine::St after = fb.figs[std::make_pair(0, walker)].st;
                const std::string tag =
                    "seed " + std::to_string(seed) + (arm == 0 ? " on" : " off") + (force ? " forced" : "");
                CHECK(r.status.ok() && r.at_limit);
                if (!force) {
                    if (before != MountedMachine::kRun)
                        c5r::test::fail(__FILE__, __LINE__, tag + ": the cut walker is not in its run loop at the cut");
                    if (after != (arm == 0 ? MountedMachine::kIdle : MountedMachine::kRun))
                        c5r::test::fail(__FILE__, __LINE__, tag + ": after the end frame " + std::to_string(after));
                } else if (after != (arm == 0 ? MountedMachine::kShuffle : MountedMachine::kRun)) {
                    // 5160's family: stuck in the shuffle (on) or in the run loop (off); a change here is 5160's
                    // 5160's product test (the controller): test_held_request's the_end_batch_run_then_stand_in_one_frame_ends_idle
                    c5r::test::fail(__FILE__, __LINE__, tag + ": 5160's residual changed, after the end frame " +
                                                            std::to_string(after));
                }
            }
    }
}

// ---- 5157 (CombatParams::charge_tie_in_reach, the comment there; unit-combat-server.md, "5157"): moveTo cuts a run where
// it first comes within the two AttackRadius values of a standing opponent figure (0743), and the figure's position is
// kept as float. When it looks again after its strike, the reach test can come out a hair outside (a float tie), against
// the figure it was cut at or against its own target, and before 5157 moveTo sent a run charge of no length (1120,
// t0 = t1): its last request was 1120 again, so its next strike was a charge attack (1140) instead of 1100. The Scout's
// shape (RunCharge, AttackCharge; the default clips, whose 1140 has a hit), placed, over a fixed scan of sub-unit offsets
// of the attacking figures, in two layouts: (A) the two columns of spearmen(), where a runner aims at a doomed figure of
// the rear column (LastFirst) and is cut at the reach of a front one; (B) one column whose figures all die, where it aims
// at the nearest figure and is cut at its own target's reach.
namespace {
const double kTie5157 = 0.01;   // world units: kReachTie in combat.cpp
CombatUnitFigures placedAt(int32_t player, int32_t id, CombatMemberArt m, const std::vector<std::pair<float, float>>& at) {
    m.count = static_cast<int>(at.size());
    CombatUnitFigures u = unit(player, id, {m});
    for (auto& p : at) {
        u.x.push_back(p.first);
        u.y.push_back(p.second);
    }
    return u;
}
double moveLength(const FigureMove& m) {
    const double dx = static_cast<double>(m.x1) - m.x0, dy = static_cast<double>(m.y1) - m.y0;
    return std::sqrt(dx * dx + dy * dy);
}
// where figure `fig` of `player` stands at `t` (its moves, else its placed position)
void standsAt(const CombatResult& r, const CombatUnitFigures& u, uint16_t fig, double t, double& x, double& y) {
    x = u.x[fig];
    y = u.y[fig];
    for (auto& m : r.moves) {
        if (m.player != u.player || m.figure != fig || m.turn || m.t0 > t + 1e-9) continue;
        const double k = (m.t1 > m.t0 && t < m.t1) ? (t - m.t0) / (m.t1 - m.t0) : 1.0;
        x = m.x0 + (m.x1 - m.x0) * k;
        y = m.y0 + (m.y1 - m.y0) * k;
    }
}
struct Ties {
    size_t at_target = 0, at_other = 0;   // the attacker's run charges under the tie, by the figure it stands at the reach of
    size_t recharged = 0;                 // its 1140 strikes with no run charge of at least the tie since its last strike
    double longest = 0;                   // the longest of those charges (world units)
    double shortest_real = 1e9;           // the shortest of its other run charges
};
// the run charges of side `own`'s figures, `opp` the other side (its figures' targets)
Ties ties(const CombatResult& r, const CombatUnitFigures& own, const CombatUnitFigures& opp) {
    Ties k;
    const int32_t pl = own.player;
    for (auto& m : r.moves) {
        if (m.player != pl || m.code != 1120 || m.turn) continue;
        const double len = moveLength(m);
        if (len >= kTie5157) {
            k.shortest_real = std::min(k.shortest_real, len);
            continue;
        }
        k.longest = std::max(k.longest, len);
        int target = -1;
        for (auto& s : r.steps)
            if (s.player == pl && s.figure == m.figure && s.state == FigState::Charge && std::fabs(s.time - m.t0) < 1e-9)
                target = s.target_figure;
        double tx = 0, ty = 0;
        if (target >= 0) standsAt(r, opp, static_cast<uint16_t>(target), m.t0, tx, ty);
        const double d = std::sqrt((tx - m.x0) * (tx - m.x0) + (ty - m.y0) * (ty - m.y0));
        if (target >= 0 && std::fabs(d - 16.0) < 1e-3) ++k.at_target;
        else ++k.at_other;
    }
    std::map<uint16_t, double> last;   // figure -> its previous strike's start
    for (auto& s : r.steps) {
        if (s.player != pl || s.state != FigState::Strike) continue;
        if (s.code == 1140) {
            const double since = last.count(s.figure) ? last[s.figure] : -1.0;   // its previous strike, or the start
            bool real = false;
            for (auto& m : r.moves)
                real = real || (m.player == pl && m.figure == s.figure && m.code == 1120 && !m.turn &&
                                m.t0 + 1e-9 >= since && m.t0 <= s.time + 1e-9 && moveLength(m) >= kTie5157);
            if (!real) ++k.recharged;
        }
        last[s.figure] = s.time;
    }
    return k;
}
}  // namespace

C5R_TEST(a_charge_cut_at_a_reach_sends_no_zero_length_recharge) {
    CHECK(CombatParams().charge_tie_in_reach);   // a fault fix (D255), on by default
    Ties off_sum[2], on_sum[2];
    size_t same = 0, runs = 0;
    for (int layout = 0; layout < 2; ++layout)
        for (int k = 0; k < 48; ++k) {
            const float o = 0.137f * static_cast<float>(k);
            const float q = 0.071f * static_cast<float>(k % 7);
            const CombatUnitFigures att =
                placedAt(0, 1, soldier("S", 6),
                         {{q, o}, {q, 12 + o}, {q, 24 + o}, {-12 + q, o}, {-12 + q, 12 + o}, {-12 + q, 24 + o}});
            const CombatUnitFigures def =
                layout == 0 ? spearmen(soldier("W", 8))
                            : placedAt(63, 2, soldier("W", 4), {{100.0f, 0.0f}, {100.0f, 8.0f}, {100.0f, 16.0f}, {100.0f, 24.0f}});
            const CombatInput in = layout == 0 ? melee(30, k % 2 ? 40 : 60) : melee(30, 100);
            CombatParams off;
            off.charge_tie_in_reach = false;
            Clips c0, c1;
            const CombatResult q0 = choreograph(in, att, def, c0, off);
            const CombatResult q1 = choreograph(in, att, def, c1, CombatParams());
            CHECK(q0.status.ok());
            CHECK(q1.status.ok());
            for (int side = 0; side < 2; ++side) {   // the attacker's runs, then the defender's (5061's phase 4)
                const CombatUnitFigures& own = side == 0 ? att : def;
                const CombatUnitFigures& opp = side == 0 ? def : att;
                const Ties t0 = ties(q0, own, opp), t1 = ties(q1, own, opp);
                Ties& s0 = off_sum[layout];
                s0.at_target += t0.at_target;
                s0.at_other += t0.at_other;
                s0.recharged += t0.recharged;
                s0.longest = std::max(s0.longest, t0.longest);
                s0.shortest_real = std::min(s0.shortest_real, t0.shortest_real);
                Ties& s1 = on_sum[layout];
                s1.at_target += t1.at_target;
                s1.at_other += t1.at_other;
                s1.recharged += t1.recharged;
            }
            const Ties a0 = ties(q0, att, def), d0 = ties(q0, def, att);
            const Ties t0{a0.at_target + d0.at_target, a0.at_other + d0.at_other, 0, 0, 0};
            // on: the fight still ends by itself with its deaths
            CHECK(!q1.at_limit);
            CHECK_EQ(q1.attacker.died, q1.attacker.planned);
            CHECK_EQ(q1.defender.died, q1.defender.planned);
            // a run without a tie is the same on and off (off is the rule before 5157)
            ++runs;
            if (t0.at_target + t0.at_other == 0) {
                ++same;
                CHECK_EQ(dump(q0), dump(q1));
            }
        }
    const std::string sums = "off A: target " + std::to_string(off_sum[0].at_target) + " other " +
                             std::to_string(off_sum[0].at_other) + " re-1140 " + std::to_string(off_sum[0].recharged) +
                             " longest " + std::to_string(off_sum[0].longest) + " shortest real " +
                             std::to_string(off_sum[0].shortest_real) + "; off B: target " +
                             std::to_string(off_sum[1].at_target) + " other " + std::to_string(off_sum[1].at_other) +
                             " re-1140 " + std::to_string(off_sum[1].recharged) + " longest " +
                             std::to_string(off_sum[1].longest) + " shortest real " +
                             std::to_string(off_sum[1].shortest_real) + "; untied runs " + std::to_string(same) + " of " +
                             std::to_string(runs);
    std::printf("5157 scan: %s\n", sums.c_str());   // the numbers unit-combat-server.md "5157" quotes
    // off (the rule before 5157, failing first): both ties happen, each is far under the tie and far under any real
    // charge, and its re-charges are followed by a charge attack
    if (!(off_sum[0].at_other + off_sum[1].at_other > 0 && off_sum[0].at_target + off_sum[1].at_target > 0 &&
          off_sum[0].recharged + off_sum[1].recharged > 0))
        c5r::test::fail(__FILE__, __LINE__, "the scan did not show both ties off: " + sums);
    for (int l = 0; l < 2; ++l) {
        if (!(off_sum[l].longest < 1e-3 && off_sum[l].shortest_real > 10 * kTie5157))
            c5r::test::fail(__FILE__, __LINE__, "the tie's size: " + sums);
        // on: no run charge under the tie, and every charge attack follows a real charge
        CHECK_EQ(on_sum[l].at_target + on_sum[l].at_other, 0u);
        CHECK_EQ(on_sum[l].recharged, 0u);
    }
}

// ---- 5183 (folds 5179; unit-combat-server.md 18.88): stock plays the charge attack (1140) where route S does (its machine
// takes 1140 only in its run loop, 17 -> 14 ATTACKS, and the EXE's figure field +0x78 is that state's action attribute,
// 1100), and after it the omni machine goes back to combat ready by itself (14 -> 20 -> 12 on the 1140 clip's end). The
// EXE's state setter (0x512DE0) gives a figure whose last action was not a movement no new stance request, so stock's next
// strike, a 1100 from standing, comes with no 1450 and no 1600 [L 5178 / 5184 records; C the .fsmxml]. Route S before the
// fix: the figure's first Ready after its charge strike takes 5050 (b)'s stance (1450) and then 1600 (5157 arm E: 0.47 s
// + 0.17 s per Scout). The Scout's shape (RunCharge, AttackCharge), placed as 5157's scan, layout A, in two forms: the
// default clips (its 1140 has a hit: each figure's charge strike lands and few strike again) and 5157's arm E (VP's
// Scout: a 1140 clip without a hit and 5121's lent moment off, so a figure strikes its target again, a 1100 from where it
// stands: the shape 5179 was filed from).
namespace {
struct AfterCharge {
    size_t pairs = 0;     // a 1140 strike followed by the same figure's next strike, a 1100
    size_t stances = 0;   // of those, the ones with a 1450 or a 1600 request in between
    double longest = 0;   // the longest time from such a 1140's start to the 1100's start (s)
    std::string first;    // the first such figure's steps between the two strikes
};
AfterCharge afterCharge(const CombatResult& r, int32_t player) {
    AfterCharge a;
    std::map<uint16_t, std::vector<const FigureStep*>> by;
    for (auto& s : r.steps)
        if (s.player == player) by[s.figure].push_back(&s);
    for (auto& kv : by) {
        const std::vector<const FigureStep*>& v = kv.second;
        for (size_t i = 0; i < v.size(); ++i) {
            if (v[i]->state != FigState::Strike || v[i]->code != 1140) continue;
            size_t j = i + 1;
            while (j < v.size() && v[j]->state != FigState::Strike && v[j]->state != FigState::Charge &&
                   v[j]->state != FigState::Dying)
                ++j;
            if (j >= v.size() || v[j]->state != FigState::Strike || v[j]->code != 1100) continue;
            ++a.pairs;
            a.longest = std::max(a.longest, v[j]->time - v[i]->time);
            bool stance = false;
            std::ostringstream o;
            for (size_t k = i; k <= j; ++k) {
                stance = stance || (k > i && k < j && (v[k]->code == 1450 || v[k]->code == 1600));
                o << v[k]->time << ":" << static_cast<int>(v[k]->state) << "/" << v[k]->code << " ";
            }
            if (stance) {
                ++a.stances;
                if (a.first.empty()) a.first = "figure " + std::to_string(kv.first) + ": " + o.str();
            }
        }
    }
    return a;
}
}  // namespace

C5R_TEST(a_strike_after_a_charge_attack_takes_no_stance_and_no_combat_ready_entry) {
    CHECK(CombatParams().charge_strike_leaves_ready);   // a fault fix (D255), on by default
    // forms 0 / 1: on (the default clips, arm E); form 2: arm E with the switch off (the rule before 5183)
    AfterCharge sum[3];
    size_t runs = 0, same = 0;
    for (int form = 0; form < 3; ++form)
        for (int k = 0; k < 48; ++k) {
            const float o = 0.137f * static_cast<float>(k);
            const float q = 0.071f * static_cast<float>(k % 7);
            const CombatUnitFigures att = placedAt(0, 1, soldier("S", 6),
                                                   {{q, o}, {q, 12 + o}, {q, 24 + o}, {-12 + q, o}, {-12 + q, 12 + o},
                                                    {-12 + q, 24 + o}});
            Clips c;
            CombatParams p;
            p.melee_stock_waves = false;   // 5190-knob: 5183's scan is the fight before 5190 (5190 strikes again by itself)
            if (form >= 1) {   // 5157's arm E
                c.t[1140] = Clips::timing(1.0f, {});
                p.hitless_strike_lands = false;
            }
            if (form == 2) p.charge_strike_leaves_ready = false;
            const CombatInput in = melee(30, k % 2 ? 40 : 60);
            const CombatResult r = choreograph(in, att, spearmen(soldier("W", 8)), c, p);
            CHECK(r.status.ok());
            CHECK(!r.at_limit);
            ++runs;
            const AfterCharge a = afterCharge(r, 0);
            sum[form].pairs += a.pairs;
            sum[form].stances += a.stances;
            sum[form].longest = std::max(sum[form].longest, a.longest);
            if (sum[form].first.empty()) sum[form].first = a.first;
            if (form == 0) {   // with the default clips nothing strikes twice after a 1140: the switch changes nothing
                CombatParams off;
                off.charge_strike_leaves_ready = false;
                off.melee_stock_waves = false;   // 5190-knob
                Clips c0;
                const CombatResult r0 = choreograph(in, att, spearmen(soldier("W", 8)), c0, off);
                if (a.pairs == 0 && dump(r0) == dump(r)) ++same;
            }
        }
    const char* names[3] = {"on, default clips", "on, arm E (hitless 1140, no lent moment)", "off, arm E"};
    for (int form = 0; form < 3; ++form)
        std::printf("5183 scan, %s: %zu charge strikes followed by a 1100, %zu of them with a 1450 or 1600 between, "
                    "longest 1140 -> 1100 %.3f s%s%s\n",
                    names[form], sum[form].pairs, sum[form].stances, sum[form].longest,
                    sum[form].first.empty() ? "" : "; first: ", sum[form].first.c_str());
    CHECK_EQ(runs, 144u);
    CHECK_EQ(same, 48u);
    if (sum[1].pairs == 0) c5r::test::fail(__FILE__, __LINE__, "arm E has no 1140 strike followed by a 1100");
    // on: no stance and no 1600 between, and the 1100 follows the 1140's clip (1.0 s here) within a step
    CHECK_EQ(sum[0].stances + sum[1].stances, 0u);
    CHECK(sum[1].longest <= 1.0 + 2 * kH + 1e-6);
    // off (the rule before 5183, failing first): every such pair takes the stance and the 1600 entry
    CHECK_EQ(sum[2].pairs, sum[2].stances);
    CHECK(sum[2].stances > 0);
}

// ---- 5190 (folds 5189; unit-combat-server.md 18.103, from 18.92 [L: 24 stock fights, every strike's target] and 18.90 E
// [L]): stock's type 2 melee kills in two waves. Stock has no reservation in melee: the front attackers strike in phase 3
// (the others run on a friendly figure), a striker strikes again when its own clip ends while the opponent still has
// deaths open, and a figure struck while its strike clip plays finishes the clip (its hit lands) before it dies. Route S
// before 5190: open() let planned + 1 strikers go once, so all deaths fell in one wave (288 of 288 runs). The fight: twelve
// foot attackers in three rows of four (indices 8-11 in front at x 0) against twelve foot defenders (8-11 in front at
// x 100), both placed, LastFirst dooming each side's front row first.
namespace {
CombatUnitFigures twelveAttackersFrontLast() {
    std::vector<std::pair<int, int>> at;
    for (int x : {-20, -10, 0})
        for (int y : {5, 15, 25, 35}) at.push_back(std::make_pair(x, y));
    return placed(0, 1, soldier("A", 12), at);
}
struct Waves {
    size_t strikesA = 0, strikesD = 0;   // strike entries (Strike steps) per side
    size_t restrikes = 0;                // a figure's strike within two steps of its previous strike clip's end (1.0 s)
    size_t twoWaves = 0;                 // fights whose attacker strike entries have a gap of 0.5 s or more
    size_t earlyBack = 0;                // attacker strikes before its first landing by a figure not in the front row
    size_t struck = 0;                   // figures killed while their strike clip played (a Death hit inside it)
    size_t struckLate = 0;               // ... whose Dying step comes at their clip's end (not at the hit)
    size_t struckReady = 0;              // ... with one step of 1600 at the clip's end, then the 1200 (stock's one frame)
    size_t landedAfter = 0;              // ... whose own hit lands after the hit that killed them
    size_t sameStep = 0;                 // a hit on a figure killed by another hit in the same step
    size_t sameStepKills = 0;            // ... that kills a figure all the same (a death moved to another figure)
    size_t backFront = 0;                // phase-4 strikes by a back figure with no standing own figure in front of it
    size_t backBlocked = 0;              // phase-4 strikes by a back figure while its own front figure stands in front
};
// where figure `fig` of `u` stands at t (the end of its last move begun by t, else its start)
std::pair<double, double> standAtOne(const CombatResult& r, const CombatUnitFigures& u, uint16_t fig, double t) {
    std::pair<double, double> at(u.x[fig], u.y[fig]);
    for (auto& m : r.moves)
        if (m.player == u.player && m.figure == fig && m.t0 <= t + 1e-9) at = std::make_pair(m.x1, m.y1);
    return at;
}
void waves(const CombatResult& r, const CombatUnitFigures& A, Waves& w) {
    std::vector<double> att;
    std::map<std::pair<int32_t, uint16_t>, std::vector<const FigureStep*>> by;
    for (auto& s : r.steps) {
        by[std::make_pair(s.player, s.figure)].push_back(&s);
        if (s.state != FigState::Strike) continue;
        if (s.player == 0) {
            ++w.strikesA;
            att.push_back(s.time);
        } else {
            ++w.strikesD;
        }
    }
    std::sort(att.begin(), att.end());
    for (size_t i = 1; i < att.size(); ++i)
        if (att[i] - att[i - 1] >= 0.5 - 1e-9) {
            ++w.twoWaves;
            break;
        }
    const double landing = firstHitOf(r, 0, -1);
    std::map<std::pair<int32_t, uint16_t>, double> deathHit;   // the hit that killed a figure
    for (auto& h : r.hits)
        if (h.result == HitResult::Death && !deathHit.count(std::make_pair(h.target_player, static_cast<uint16_t>(h.target_figure))))
            deathHit[std::make_pair(h.target_player, static_cast<uint16_t>(h.target_figure))] = h.time;
    for (auto& kv : by) {
        const std::vector<const FigureStep*>& v = kv.second;
        double lastStrike = -1;
        for (const FigureStep* s : v) {
            if (s->state != FigState::Strike) continue;
            if (lastStrike >= 0 && s->time >= lastStrike + 1.0 - 1e-6 && s->time <= lastStrike + 1.0 + 2 * kH + 1e-6)
                ++w.restrikes;
            lastStrike = s->time;
            if (kv.first.first == 0 && s->time < landing - 1e-9 && kv.first.second < 8) ++w.earlyBack;
            // phase 4: a back figure's strike (not in the front row at the start) and its own figures in front of it then
            if (kv.first.first == 0 && kv.first.second < 8 && s->time > landing + 1e-9) {
                const std::pair<double, double> me = standAtOne(r, A, kv.first.second, s->time);
                bool blocked = false;
                for (uint16_t o = 0; o < A.x.size(); ++o) {
                    if (o == kv.first.second) continue;
                    auto dh = deathHit.find(std::make_pair(0, o));
                    if (dh != deathHit.end() && dh->second <= s->time + 1e-9) continue;   // dead by then
                    const std::pair<double, double> p = standAtOne(r, A, o, s->time);
                    const double dx = p.first - me.first, dy = p.second - me.second;
                    // in front: toward +x (the defender), within 14 units and 60 degrees of +x
                    if (dx > 0 && std::hypot(dx, dy) <= 14.0 && dx / std::hypot(dx, dy) >= 0.5) blocked = true;
                }
                if (blocked) ++w.backBlocked;
                else ++w.backFront;
            }
        }
    }
    // a figure killed while its strike clip plays (1.0 s here): its Dying step and its own hits
    for (auto& dk : deathHit) {
        const std::vector<const FigureStep*>& v = by[dk.first];
        double strike = -1, dying = -1, ready = -1;
        for (const FigureStep* s : v) {
            if (s->state == FigState::Strike && s->time <= dk.second + 1e-9) strike = s->time;
            if (s->state == FigState::Dying && s->code == 1200 && dying < 0) dying = s->time;   // its death request
            if (s->state == FigState::Dying && s->code == 1600 && ready < 0) ready = s->time;   // its combat-ready step
        }
        if (!(strike >= 0 && dk.second < strike + 1.0 - 1e-6 && dk.second > strike + kH - 1e-6)) continue;
        ++w.struck;
        if (dying >= strike + 1.0 - 1e-6) ++w.struckLate;
        if (ready >= strike + 1.0 - 1e-6 && dying > ready + 1e-9 && dying <= ready + kH + 1e-6) ++w.struckReady;
        for (auto& h : r.hits)
            if (h.player == dk.first.first && h.figure == dk.first.second && h.launch >= dk.second - 1e-9 &&
                h.launch < strike + 1.0 + 1e-6)
                ++w.landedAfter;
    }
    // two hits in one step on one figure: the aimed figure of the second is the first's victim
    for (size_t i = 0; i < r.hits.size(); ++i) {
        const CombatHit& h = r.hits[i];
        if (h.result != HitResult::Death || h.city) continue;
        for (size_t j = 0; j < r.hits.size(); ++j) {
            const CombatHit& g = r.hits[j];
            if (j == i || g.city || std::fabs(g.time - h.time) > 1e-9 || g.player == h.target_player) continue;
            if (g.figure == h.figure && g.player == h.player) continue;
            // g's aimed figure: its striker's Strike step at or before g's launch
            int aim = -1;
            for (const FigureStep* s : by[std::make_pair(g.player, g.figure)])
                if (s->state == FigState::Strike && s->time <= g.launch + 1e-9) aim = s->target_figure;
            if (aim != h.target_figure || j < i) continue;
            ++w.sameStep;
            if (g.result == HitResult::Death) ++w.sameStepKills;
        }
    }
}
}  // namespace

C5R_TEST(a_type_2_foot_fight_kills_in_stock_s_two_waves) {
    CHECK(CombatParams().melee_stock_waves);     // 5190-knob: a parity fix (D255), on by default
    CHECK(CombatParams().melee_waves_front4);    // 5190-knob
    CombatParams on;
    on.struck_1100_dies_at_hit = false;   // 5391-knob: 5190 (5) as written (a struck 1100 plays its clip on)
    CombatParams off = on;
    off.melee_stock_waves = false;   // 5190-knob
    Waves won, woff;
    for (uint64_t seed = 1; seed <= 6; ++seed)
        for (int dmg : {50, 70}) {
            on.seed = off.seed = seed;
            const CombatUnitFigures A = twelveAttackersFrontLast(), D = twelveSpearmen();
            Clips c1, c2;
            const CombatResult r = choreograph(melee(25, dmg), A, D, c1, on);
            const CombatResult q = choreograph(melee(25, dmg), A, D, c2, off);
            CHECK(r.status.ok() && q.status.ok() && !r.at_limit && !q.at_limit);
            CHECK_EQ(r.defender.died, r.defender.planned);
            CHECK_EQ(r.attacker.died, r.attacker.planned);
            CHECK_EQ(r.defender.died, q.defender.died);
            CHECK_EQ(r.attacker.died, q.attacker.died);
            waves(r, A, won);
            waves(q, A, woff);
        }
    std::printf("5190 waves, on: strikes A %zu D %zu, restrikes %zu, two waves %zu of 12, early back %zu, struck strikers %zu "
                "(late death %zu, one 1600 step %zu, own hit after %zu), same-step hits %zu (kills %zu), phase-4 back strikes front %zu "
                "blocked %zu\n",
                won.strikesA, won.strikesD, won.restrikes, won.twoWaves, won.earlyBack, won.struck, won.struckLate,
                won.struckReady, won.landedAfter, won.sameStep, won.sameStepKills, won.backFront, won.backBlocked);
    std::printf("5190 waves, off: strikes A %zu D %zu, restrikes %zu, two waves %zu of 12, early back %zu, struck strikers %zu "
                "(late death %zu, one 1600 step %zu, own hit after %zu), same-step hits %zu (kills %zu), phase-4 back strikes front %zu "
                "blocked %zu\n",
                woff.strikesA, woff.strikesD, woff.restrikes, woff.twoWaves, woff.earlyBack, woff.struck, woff.struckLate,
                woff.struckReady, woff.landedAfter, woff.sameStep, woff.sameStepKills, woff.backFront, woff.backBlocked);
    // (1) only the front row strikes before the first landing (off: any figure holding a reservation); the defender strikes
    // more often than the reservation let it
    CHECK_EQ(won.earlyBack, 0u);
    CHECK(won.strikesD > woff.strikesD);
    // (3) a figure strikes again one clip after its strike; (d) the attacker's strikes come in two waves in some fights
    CHECK(won.restrikes > 0);
    CHECK(won.twoWaves > 0);
    // (5) a struck striker finishes its clip: its death request at the clip's end
    CHECK(won.struck > 0);
    CHECK_EQ(won.struckLate, won.struck);
    // ... and shows one step of combat ready (1600) at the clip's end before its death request (stock's one frame of 1600,
    // 18.92; lead-0042 #36331); off: no struck striker, no such step
    CHECK_EQ(won.struckReady, won.struck);
    CHECK_EQ(woff.struckReady, 0u);
    // (4) a second hit in the step of a figure's death kills no other figure
    CHECK_EQ(won.sameStepKills, 0u);
    // (c) phase 4: a back figure strikes only once no own figure stands in front of it
    CHECK(won.backFront > 0);
    CHECK_EQ(won.backBlocked, 0u);
}

// 5190 (melee_stock_waves (1), the phase-4 front test [I]): with melee_waves_front4 off every attacking wave figure takes a
// target from the first landing on, so back figures strike while their front figure stands; on (the default), a back
// figure strikes only once the figure in front of it has fallen (or moved away).
C5R_TEST(a_back_figure_comes_to_the_front_when_its_front_figure_falls) {
    CombatParams on;
    // 5596: the off arm's count of free back strikes is 5190's fight; with striker_own_target both arms strike front 36
    // times here (blocked on 0, off 60), so the rule before 5596 is pinned for the comparison
    on.striker_own_target = false;   // 5596-knob
    CombatParams off4 = on;
    off4.melee_waves_front4 = false;   // 5190-knob
    Waves won, woff;
    for (uint64_t seed = 1; seed <= 6; ++seed)
        for (int dmg : {50, 70}) {
            on.seed = off4.seed = seed;
            const CombatUnitFigures A = twelveAttackersFrontLast(), D = twelveSpearmen();
            Clips c1, c2;
            const CombatResult r = choreograph(melee(25, dmg), A, D, c1, on);
            const CombatResult q = choreograph(melee(25, dmg), A, D, c2, off4);
            CHECK(r.status.ok() && q.status.ok() && !r.at_limit && !q.at_limit);
            CHECK_EQ(q.defender.died, q.defender.planned);
            CHECK_EQ(q.attacker.died, q.attacker.planned);
            waves(r, A, won);
            waves(q, A, woff);
        }
    std::printf("5190 front4: on back strikes front %zu blocked %zu, two waves %zu; off back strikes front %zu blocked %zu, "
                "two waves %zu\n",
                won.backFront, won.backBlocked, won.twoWaves, woff.backFront, woff.backBlocked, woff.twoWaves);
    CHECK_EQ(won.backBlocked, 0u);
    CHECK(won.backFront < woff.backFront);   // off: every back figure may strike from the first landing on
}

// 5190 (melee_stock_waves (4)): two strikers on one doomed figure land in the same step (A0 and A2 stand mirrored about
// it); the first kills it, the second kills no other figure (before 5190 the last doomed figure standing, far away, died
// instead); that figure dies by its own striker later.
C5R_TEST(a_second_hit_in_the_same_step_kills_no_other_figure) {
    CombatParams on;
    CombatParams off = on;
    off.melee_stock_waves = false;   // 5190-knob
    const CombatUnitFigures A = placed(0, 1, soldier("A", 3), {{0, -5}, {-30, 95}, {0, 5}});
    const CombatUnitFigures D = placed(63, 2, soldier("D", 3), {{200, 50}, {40, 0}, {40, 100}});
    size_t same[2] = {0, 0}, remote[2] = {0, 0};
    for (int arm = 0; arm < 2; ++arm) {
        Clips c;
        const CombatResult r = choreograph(melee(0, 70), A, D, c, arm == 0 ? on : off);
        CHECK(r.status.ok() && !r.at_limit);
        CHECK_EQ(r.defender.planned, 2u);
        CHECK_EQ(r.defender.died, 2u);
        for (size_t i = 0; i < r.hits.size(); ++i)
            for (size_t j = i + 1; j < r.hits.size(); ++j) {
                const CombatHit& h = r.hits[i];
                const CombatHit& g = r.hits[j];
                if (h.player != 0 || g.player != 0 || std::fabs(h.time - g.time) > 1e-9) continue;
                if (h.result != HitResult::Death || h.target_figure != 1) continue;
                ++same[arm];
                if (g.result == HitResult::Death) ++remote[arm];
            }
    }
    std::printf("5190 same step: on %zu pairs, %zu kill again; off %zu pairs, %zu kill again\n", same[0], remote[0], same[1],
                remote[1]);
    CHECK(same[0] > 0);
    CHECK_EQ(remote[0], 0u);
    CHECK(remote[1] > 0);   // 5190-knob: the rule before 5190 moves the death to the far doomed figure
}

// 5190: off is the rule before 5190 byte for byte (the knob's own setting is the only difference), and a rider fight, a
// fight with a ranged member (not type 2) and an unplaced fight are the same on and off.
C5R_TEST(melee_stock_waves_off_is_the_rule_before_and_other_fights_are_unchanged) {
    CombatParams on;
    CombatParams off = on;
    off.melee_stock_waves = false;   // 5190-knob
    CombatParams off2 = off;
    off2.melee_waves_front4 = false;   // 5190-knob: not read with the rule off
    Clips c1, c2;
    CHECK_EQ(dump(choreograph(melee(25, 50), twelveAttackersFrontLast(), twelveSpearmen(), c1, off)),
             dump(choreograph(melee(25, 50), twelveAttackersFrontLast(), twelveSpearmen(), c2, off2)));
    Clips c3, c4, c5, c6, c7, c8;
    CHECK_EQ(dump(choreograph(melee(10, 60), riders(), spearmen(soldier("S", 8)), c3, on)),
             dump(choreograph(melee(10, 60), riders(), spearmen(soldier("S", 8)), c4, off)));
    CHECK_EQ(dump(choreograph(melee(25, 50), twelveAttackersFrontLast(), footDefenders(archer("R", 9)), c5, on)),
             dump(choreograph(melee(25, 50), twelveAttackersFrontLast(), footDefenders(archer("R", 9)), c6, off)));
    CHECK_EQ(dump(choreograph(melee(25, 50), unit(0, 1, {soldier("A", 12)}), unit(63, 2, {soldier("D", 12)}), c7, on)),
             dump(choreograph(melee(25, 50), unit(0, 1, {soldier("A", 12)}), unit(63, 2, {soldier("D", 12)}), c8, off)));
}

// ---- 5396 (CombatParams::struck_hits_stop_at_death, the comment there; unit-combat-server.md 18.106): stock lands no hit
// of a struck striker that falls due after its death [L: 5183's sampler record, 100 struck strikers; 5188's strike tables];
// 5190 (5) landed them at the clip's triggers, and with 5276 a hitless 1140 at its clip's end. The failing case (fails on
// main: struck strikers' hits launch after their death): 5190's twelve-by-twelve foot fight (seeds 1-6 x damages 25 / 50,
// 25 / 70 and 70 / 50) with the default clips (1100's hit at 0.4889 s, 1140's at 0.363 s) and with stock's hit moments
// per member (StockClips: Swordsman-like attackers on Spearman-like defenders). On (the default): no struck striker's hit
// launches in the step of its death or later (of two strikers due on each other in one step only the first lands: stock
// shows no mutual landing in one frame); a struck striker whose hit launched before still lands it and some never land;
// every planned death is paid, no fight is at the limit, and the struck strikers still finish their clip (5190 (5)'s 1600
// step, then 1200). Off: 5190's landings after the death. With melee_stock_waves off the switch is not read (dumps
// equal), and a rider fight is the same on and off. The Scout's hitless 1140 (5276) is checked in trigger_scene's Scout
// set (fights5276.sh): this fixture's Scout shape has no struck striker.
namespace {
// stock's hit moments per member (18.106 (1), land - c0 of unstruck strikes [L]): member `sword` strikes as the
// Swordsman (1100 at 0.733 s, 1140 at 0.266 s), member `spear` as the Spearman (1100 at 0.400 s, 1140 at 0.333 s of a
// 1.1 s clip), so a striker is often struck before its own hit (with the default clips both sides hit at one moment and a
// struck striker's hit falls in the step of its death)
class StockClips : public Clips {
public:
    StockClips(const std::string& sword, const std::string& spear) {
        by[sword][1100] = timing(1.0f, {0.733f});
        by[sword][1140] = timing(1.0f, {0.266f});
        by[spear][1100] = timing(1.0f, {0.400f});
        by[spear][1140] = timing(1.1f, {0.333f});
    }
    std::map<std::string, std::map<int32_t, ActionTiming>> by;
    ActionTiming timing(int32_t pl, int32_t id, const CombatMemberArt& m, int32_t code) override {
        auto i = by.find(m.member);
        if (i != by.end() && i->second.count(code)) return i->second[code];
        return Clips::timing(pl, id, m, code);
    }
    using Clips::timing;
};
struct Struck {
    size_t struck = 0;        // figures stepped Dying with no request (5190 (5): struck while their strike clip plays)
    size_t after = 0;         // hits of theirs launched after the step of their death
    size_t atDeath = 0;       // hits of theirs launched in the step of their death
    size_t landedBefore = 0;  // struck strikers whose own hit launched in their strike before the step of their death
    size_t finished = 0;      // struck strikers with 5190 (5)'s 1600 step after their death and their 1200 after it
};
void struckHits(const CombatResult& r, Struck& s) {
    for (size_t i = 0; i < r.steps.size(); ++i) {
        const FigureStep& d = r.steps[i];
        if (d.state != FigState::Dying || d.code != 0) continue;
        double strike = -1, ready = -1, req = -1;
        for (auto& x : r.steps) {
            if (x.player != d.player || x.figure != d.figure) continue;
            if (x.state == FigState::Strike && x.time <= d.time + 1e-9) strike = x.time;
            if (x.state == FigState::Dying && x.code == 1600 && x.time > d.time && ready < 0) ready = x.time;
            if (x.state == FigState::Dying && x.code == 1200 && x.time > d.time && req < 0) req = x.time;
        }
        if (strike < 0) continue;
        ++s.struck;
        if (ready > 0 && req > ready) ++s.finished;
        bool before = false;
        for (auto& h : r.hits) {
            if (h.player != d.player || h.figure != d.figure || h.launch < strike - 1e-9) continue;
            if (h.launch > d.time + 1e-9) ++s.after;
            else if (h.launch > d.time - 1e-9) ++s.atDeath;
            else before = true;
        }
        if (before) ++s.landedBefore;
    }
}
}  // namespace

C5R_TEST(a_struck_striker_lands_no_hit_due_after_its_death) {
    CHECK(CombatParams().struck_hits_stop_at_death);   // 5396-knob: a parity fix (D255), on by default
    // per fixture: [0] on, [1] off. dflt: the default clips; stock: StockClips (Swordsman-like attackers on Spearman-like
    // defenders). The struck strikers whose hit falls due after their death come with the attacker's damage 70 / the
    // defender's 50 (the defenders kill 8 attackers: some while their strike clip plays, before its hit)
    Struck dflt[2], stock[2];
    for (uint64_t seed = 1; seed <= 6; ++seed) {
        const std::string tag = "seed " + std::to_string(seed);
        CombatParams arm[2];
        arm[0].seed = arm[1].seed = seed;
        arm[1].struck_hits_stop_at_death = false;   // 5396-knob
        arm[0].struck_1100_dies_at_hit = arm[1].struck_1100_dies_at_hit = false;   // 5391-knob: 5396 as written
        for (std::pair<int, int> dmg : {std::make_pair(25, 50), std::make_pair(25, 70), std::make_pair(70, 50)}) {
            const CombatUnitFigures A = twelveAttackersFrontLast(), D = twelveSpearmen();
            for (int k = 0; k < 2; ++k) {
                Clips c;
                StockClips s("A", "S");
                const CombatResult r = choreograph(melee(dmg.first, dmg.second), A, D, c, arm[k]);
                const CombatResult q = choreograph(melee(dmg.first, dmg.second), A, D, s, arm[k]);
                CHECK(r.status.ok() && q.status.ok());
                if (k == 0 && (r.at_limit || q.at_limit))
                    c5r::test::fail(__FILE__, __LINE__, tag + ": on, a foot fight at the limit");
                CHECK_EQ(r.defender.died, r.defender.planned);
                CHECK_EQ(r.attacker.died, r.attacker.planned);
                CHECK_EQ(q.defender.died, q.defender.planned);
                CHECK_EQ(q.attacker.died, q.attacker.planned);
                struckHits(r, dflt[k]);
                struckHits(q, stock[k]);
            }
        }
    }
    std::printf("5396 struck strikers (on / off): default clips %zu / %zu (hits after the death %zu / %zu, in its step %zu / "
                "%zu, landed before %zu / %zu, finished %zu / %zu); stock clips %zu / %zu (after %zu / %zu, in the step %zu "
                "/ %zu, before %zu / %zu, finished %zu / %zu)\n",
                dflt[0].struck, dflt[1].struck, dflt[0].after, dflt[1].after, dflt[0].atDeath, dflt[1].atDeath,
                dflt[0].landedBefore, dflt[1].landedBefore, dflt[0].finished, dflt[1].finished, stock[0].struck,
                stock[1].struck, stock[0].after, stock[1].after, stock[0].atDeath, stock[1].atDeath, stock[0].landedBefore,
                stock[1].landedBefore, stock[0].finished, stock[1].finished);
    CHECK(dflt[0].struck > 0 && stock[0].struck > 0);
    for (const Struck* s : {&dflt[0], &stock[0]})
        if (s->after + s->atDeath != 0)
            c5r::test::fail(__FILE__, __LINE__, "5396: on, " + std::to_string(s->after) + " hits of struck strikers launch "
                                                    "after their death and " + std::to_string(s->atDeath) +
                                                    " in its step (stock: none)");
    CHECK(dflt[0].landedBefore > 0);               // a hit launched before the death still lands
    CHECK(stock[0].landedBefore > 0);
    CHECK(dflt[0].struck > dflt[0].landedBefore);  // ... and one due later never does
    CHECK_EQ(dflt[0].finished, dflt[0].struck);    // 5190 (5)'s clip end: one 1600 step, then the 1200
    CHECK_EQ(stock[0].finished, stock[0].struck);
    CHECK(dflt[1].after > 0);                      // off: 5190 (5)'s landings after the death
    // with melee_stock_waves off there is no struck striker: the switch is not read; a rider fight is the same on and off
    {
        CombatParams a, b;
        a.melee_stock_waves = b.melee_stock_waves = false;
        b.struck_hits_stop_at_death = false;   // 5396-knob
        Clips c1, c2;
        CHECK_EQ(dump(choreograph(melee(25, 50), twelveAttackersFrontLast(), twelveSpearmen(), c1, a)),
                 dump(choreograph(melee(25, 50), twelveAttackersFrontLast(), twelveSpearmen(), c2, b)));
        CombatParams e, g;
        g.struck_hits_stop_at_death = false;   // 5396-knob
        Clips c3, c4;
        CHECK_EQ(dump(choreograph(melee(10, 60), riders(), spearmen(soldier("S", 8)), c3, e)),
                 dump(choreograph(melee(10, 60), riders(), spearmen(soldier("S", 8)), c4, g)));
    }
}

// ---- 5391 (CombatParams::struck_1100_dies_at_hit, the comment there; unit-combat-server.md, the 5391 section): stock asks
// a struck striker's death (1200) in the frame of the hit, and only a struck charge attack (1140) plays its clip on; a
// struck 1100 is cut there and its death clip starts 1-2 frames later [L: 5183's sampler record, 18.106 (1): 47 of 47
// cut, the played action leaving 11xx 0.032-0.067 s after the hit; its death clip ends 0.73-0.83 / 1.50-1.60 s after
// that for the Spearman's A / B]. A fight's survivors finish when the last dying figure's death clip has played, in stock
// (23 of 24 fights to the frame, the 24th one frame later) and in route S, so a struck 1100 played on to its clip's end
// holds the survivors up to a clip longer. 5190 (5) played every struck strike on. The failing case (fails on main: a
// struck 1100 steps Dying with no request and asks 1200 only at its clip's end): 5396's twelve-by-twelve foot fight with
// the default clips, with stock's hit moments (StockClips) and with StockClips whose 1100 hits late (0.9 s), seeds 1-6 x
// damages 25 / 50, 25 / 70 and 70 / 50. On (the default): every struck 1100
// asks 1200 in the step of the hit that kills it (no step of 1600, no hit of its own after it); every struck 1140 keeps
// 5190 (5)'s clip end (no request at the hit, one step of 1600, then 1200); every planned death is paid and no fight is at
// the limit. Off: 5190 (5) for both (a struck 1100 plays on). With melee_stock_waves off the switch is not read.
namespace {
struct Struck1100 {
    size_t s1100 = 0;      // figures killed while their 1100's clip played (a Death hit inside it)
    size_t s1100Hit = 0;   // ... whose death request (Dying with 1200) is their first Dying step, in the step of the hit
    size_t s1100On = 0;    // ... whose first Dying step has no request (5190 (5): it plays the 1100 on)
    size_t s1100Ready = 0; // ... with a Dying step of 1600 (5190 (5)'s clip end)
    size_t s1100After = 0; // own hits launched after the step of the death
    size_t s1140 = 0;      // the same for a struck 1140
    size_t s1140On = 0;    // ... whose first Dying step has no request and whose 1200 follows a 1600 step
    double end = 0;        // the fights' ends, summed
};
// stock: StockClips (every 1100 and the attacker's 1140 last 1.0 s, the defender's (member "S") 1140 1.1 s); else the
// default clips (every strike 1.0 s)
void struck1100(const CombatResult& r, Struck1100& s, bool stock) {
    s.end += r.end;
    std::map<std::pair<int32_t, uint16_t>, std::vector<const FigureStep*>> by;
    for (auto& x : r.steps) by[std::make_pair(x.player, x.figure)].push_back(&x);
    for (auto& kv : by) {
        // its first Dying step (the step of the hit that kills it) and the step before it: a strike whose clip still plays
        // there (Sim::die's test: the step's time - the strike's < the clip's length)
        const FigureStep* strike = nullptr;
        const FigureStep* dying = nullptr;
        bool ready = false;
        double req = -1;
        for (const FigureStep* x : kv.second) {
            if (!dying && x->state != FigState::Dying) {
                strike = x->state == FigState::Strike ? x : nullptr;
                continue;
            }
            if (x->state != FigState::Dying) continue;
            if (!dying) dying = x;
            if (x->code == 1600) ready = true;
            if (x->code == 1200 && req < 0) req = x->time;
        }
        if (!strike || !dying) continue;
        const double len = stock && strike->code == 1140 && strike->player != 0 ? 1.1 : 1.0;
        if (!(dying->time - strike->time + 1e-9 < len)) continue;
        if (strike->code == 1100) {
            ++s.s1100;
            if (dying->code == 1200) ++s.s1100Hit;
            if (dying->code == 0) ++s.s1100On;
            if (ready) ++s.s1100Ready;
            for (auto& h : r.hits)
                if (h.player == kv.first.first && h.figure == kv.first.second && h.launch > dying->time + 1e-9 &&
                    h.launch < strike->time + len + 1e-6)
                    ++s.s1100After;
        } else if (strike->code == 1140) {
            ++s.s1140;
            if (dying->code == 0 && ready && req > dying->time + 1e-9) ++s.s1140On;
        }
    }
}
}  // namespace

C5R_TEST(a_struck_1100_asks_its_death_at_the_hit_and_a_struck_1140_plays_on) {
    CHECK(CombatParams().struck_1100_dies_at_hit);   // 5391-knob: a parity fix (D255), on by default
    Struck1100 arm[2];   // [0] on, [1] off
    for (uint64_t seed = 1; seed <= 6; ++seed) {
        const std::string tag = "seed " + std::to_string(seed);
        CombatParams p[2];
        p[0].seed = p[1].seed = seed;
        p[1].struck_1100_dies_at_hit = false;   // 5391-knob
        for (std::pair<int, int> dmg : {std::make_pair(25, 50), std::make_pair(25, 70), std::make_pair(70, 50)}) {
            const CombatUnitFigures A = twelveAttackersFrontLast(), D = twelveSpearmen();
            for (int k = 0; k < 2; ++k)
                for (int set = 0; set < 3; ++set) {
                    // 0: the default clips; 1: StockClips; 2: StockClips with both members' 1100 hit late (0.9 s of 1.0),
                    // so that a striker is often struck in its 1100 before its own hit
                    Clips c;
                    StockClips s("A", "S");
                    if (set == 2) s.by["A"][1100] = s.by["S"][1100] = Clips::timing(1.0f, {0.9f});
                    const CombatResult r = set == 0 ? choreograph(melee(dmg.first, dmg.second), A, D, c, p[k])
                                                    : choreograph(melee(dmg.first, dmg.second), A, D, s, p[k]);
                    CHECK(r.status.ok());
                    if (k == 0 && r.at_limit)
                        c5r::test::fail(__FILE__, __LINE__, tag + ", set " + std::to_string(set) + ": on, a foot fight at the limit");
                    CHECK_EQ(r.defender.died, r.defender.planned);
                    CHECK_EQ(r.attacker.died, r.attacker.planned);
                    struck1100(r, arm[k], set != 0);
                }
        }
    }
    std::printf("5391 struck 1100s (on / off): %zu / %zu (1200 at the hit %zu / %zu, played on %zu / %zu, a 1600 step %zu / "
                "%zu, own hits after the death %zu / %zu); struck 1140s %zu / %zu (played on %zu / %zu); fights' end, mean "
                "%.3f / %.3f s\n",
                arm[0].s1100, arm[1].s1100, arm[0].s1100Hit, arm[1].s1100Hit, arm[0].s1100On, arm[1].s1100On,
                arm[0].s1100Ready, arm[1].s1100Ready, arm[0].s1100After, arm[1].s1100After, arm[0].s1140, arm[1].s1140,
                arm[0].s1140On, arm[1].s1140On, arm[0].end / 54.0, arm[1].end / 54.0);
    CHECK(arm[0].s1100 > 0 && arm[1].s1100 > 0);
    if (arm[0].s1100Hit != arm[0].s1100)
        c5r::test::fail(__FILE__, __LINE__, "5391: on, " + std::to_string(arm[0].s1100 - arm[0].s1100Hit) + " of " +
                                                std::to_string(arm[0].s1100) + " struck 1100s do not ask 1200 at the hit "
                                                "(stock: every one)");
    CHECK_EQ(arm[0].s1100Ready, 0u);
    CHECK_EQ(arm[0].s1100After, 0u);
    CHECK(arm[0].s1140 > 0);
    CHECK_EQ(arm[0].s1140On, arm[0].s1140);   // a struck 1140 keeps 5190 (5)'s clip end
    CHECK_EQ(arm[1].s1100On, arm[1].s1100);   // off: 5190 (5), a struck 1100 plays on
    CHECK_EQ(arm[1].s1140On, arm[1].s1140);
    // with melee_stock_waves off the switch is not read (no struck striker is kept in its clip)
    {
        CombatParams a, b;
        a.melee_stock_waves = b.melee_stock_waves = false;
        b.struck_1100_dies_at_hit = false;   // 5391-knob
        StockClips c1("A", "S"), c2("A", "S");
        CHECK_EQ(dump(choreograph(melee(70, 50), twelveAttackersFrontLast(), twelveSpearmen(), c1, a)),
                 dump(choreograph(melee(70, 50), twelveAttackersFrontLast(), twelveSpearmen(), c2, b)));
    }
}

// ---- 5186 (unit-combat-server.md, the section after 18.106): stock's type 2 phase 2 lasts the DEFENDER's turn, from the
// fight's start, not a fixed 0.665 s [L: 46 stock fights, 5183's sampler (24, W248), W91's (10) and 5184's st-live.tsv
// (12); every defender figure leaves 0xF in the same frame; the defender's turn is its unit heading (SE for a Lua-made
// unit) to the bearing of the attacker's centre]. The charge (phase 3) starts at 0.106 / 0.444 / 0.704 / 0.945 s (group
// means, n 6 / 12 / 22 / 6) for a turn of 0 / 60 / 120 / 180 degrees, the same to a frame for one direction; after an
// attacker's reform that outlasted the turn phase 2 lasts one frame (W91's sp_warrior: reform 0.734 s, charge 0.800 s).
namespace {
// a placed type 2 fight: 6 soldiers about (0, 0), 12 about (64, 0) whose heading is `turn` radians off facing the
// attacker; the attacker faces the defender
struct Type2Turn {
    CombatUnitFigures a, d;
};
Type2Turn type2Turn(double turn, float attackerSpread = 10.0f, int attackerReform = 0, int defenderReform = 0) {
    CombatMemberArt am = soldier("A", 6), dm = soldier("S", 12);
    am.motion.reform = attackerReform;
    dm.motion.reform = defenderReform;
    std::vector<std::pair<float, float>> at, dt;
    for (float x : {-6.0f, 6.0f})
        for (float y : {-1.0f, 0.0f, 1.0f}) at.push_back({x, y * attackerSpread});
    for (float x : {52.0f, 60.0f, 68.0f, 76.0f})
        for (float y : {-8.0f, 0.0f, 8.0f}) dt.push_back({x, y});
    Type2Turn f{placedAt(0, 1, am, at), placedAt(63, 2, dm, dt)};
    f.a.has_facing = f.d.has_facing = true;
    f.a.facing_yaw = yawFacing(1.0f, 0.0f);
    f.d.facing_yaw = static_cast<float>(yawFacing(-1.0f, 0.0f) + turn);
    return f;
}
double firstCharge(const CombatResult& r, int32_t player) {
    for (auto& s : r.steps)
        if (s.player == player && (s.code == 1120 || s.code == 1400 || s.code == 1450) && s.state != FigState::Reform)
            return s.time;
    return -1.0;
}
}  // namespace

C5R_TEST(a_type_2_charge_waits_for_the_defender_s_turn_as_stock) {
    const double kPi = 3.14159265358979;
    const double stock[4] = {0.106, 0.444, 0.704, 0.945};   // [L] group means for 0, 60, 120, 180 degrees
    CombatParams p;
    p.type2_phase2 = true;   // the product's setting (18.91: UnitsOptions::type2Phase2)
    for (int k = 0; k <= 3; ++k)
        for (int sign : {1, -1}) {
            if (k == 0 && sign < 0) continue;
            for (uint64_t seed = 1; seed <= 2; ++seed) {
                p.seed = seed;
                Clips c;
                c.t[1450] = Clips::timing(0.5f, {});
                Type2Turn f = type2Turn(sign * k * kPi / 3.0);
                CombatResult r = choreograph(melee(20, 40), f.a, f.d, c, p);
                CHECK(r.status.ok() && !r.at_limit);
                const double m = firstCharge(r, 0);
                std::printf("5186 turn %+4d deg seed %llu: charge %.3f s (stock %.3f)\n", sign * 60 * k,
                            static_cast<unsigned long long>(seed), m, stock[k]);
                if (!(m >= 0 && std::fabs(m - stock[k]) <= 0.05))
                    c5r::test::fail(__FILE__, __LINE__, "5186: turn " + std::to_string(sign * 60 * k) + " deg: charge at " +
                                                            std::to_string(m) + " s, stock " + std::to_string(stock[k]));
            }
        }
    // an attacker's reform that outlasts the defender's turn: phase 2 ends with phase 1 (stock: one frame after it)
    {
        Clips c;
        c.t[1450] = Clips::timing(0.5f, {});
        // a column 100 units long facing a quarter turn off: its re-laid slots form a row (a half turn would map the
        // symmetric layout onto itself: nobody runs); the end figures run about 62 units (1.2 s)
        Type2Turn f = type2Turn(2.0 * kPi / 3.0, 50.0f, 1, 0);
        f.a.facing_yaw = yawFacing(0.0f, 1.0f);
        p.seed = 1;
        CombatResult r = choreograph(melee(20, 40), f.a, f.d, c, p);
        CHECK(r.status.ok() && !r.at_limit);
        double arrive = -1;
        for (auto& mv : r.moves)
            if (mv.player == 0 && !mv.turn && mv.code != 1120 && mv.t0 < 0.5)   // the reform's runs (from the start)
                arrive = std::max(arrive, static_cast<double>(mv.t1));
        const double m = firstCharge(r, 0);
        std::printf("5186 reform: last arrival %.3f s, charge %.3f s\n", arrive, m);
        CHECK(arrive > 0.80);   // the reform outlasts the 120 degree turn
        if (!(m + 1e-9 >= arrive && m <= arrive + 2 * kH + 1e-6))
            c5r::test::fail(__FILE__, __LINE__, "5186: after a reform to " + std::to_string(arrive) + " s the charge at " +
                                                    std::to_string(m) + " s (stock: one frame after phase 1)");
    }
    // a defender that reforms (its figures re-laid to face the attacker) keeps the fixed phase 2 after its reform
    // (W91's rf_lancer [L]: 0.667 s after a 1.13 s reform)
    {
        Clips c;
        c.t[1450] = Clips::timing(0.5f, {});
        Type2Turn f = type2Turn(kPi / 2.0, 10.0f, 0, 2);   // a quarter turn: its 4 x 3 block re-lays as 3 x 4
        p.seed = 1;
        CombatResult r = choreograph(melee(20, 40), f.a, f.d, c, p);
        CHECK(r.status.ok() && !r.at_limit);
        double arrive = -1;
        for (auto& mv : r.moves)
            if (mv.player == 63 && !mv.turn && mv.t0 < 0.5) arrive = std::max(arrive, static_cast<double>(mv.t1));
        const double m = firstCharge(r, 0);
        std::printf("5186 defender reform: last arrival %.3f s, charge %.3f s\n", arrive, m);
        CHECK(arrive > 0);
        CHECK(m + 1e-9 >= arrive + p.type2_phase2_s && m <= arrive + p.type2_phase2_s + 2 * kH + 1e-6);
    }
    // the switch: on by default; off, its constants are not read and the charge comes at main's fixed phase (lines
    // tagged 5186-knob: allb5186.sh ff strips them for main's code, which has no such member)
    CHECK(CombatParams().type2_phase2_turn);   // 5186-knob
    for (int k = 0; k <= 3; ++k) {   // 5186-knob
        CombatParams off = p, off2 = p;   // 5186-knob
        off.type2_phase2_turn = off2.type2_phase2_turn = false;   // 5186-knob
        off2.type2_turn_base_s = 3.0;   // 5186-knob
        off2.type2_turn_rate_deg = 1.0;   // 5186-knob
        off2.type2_turn_accel_deg = 0.0;   // 5186-knob
        Clips c1, c2;   // 5186-knob
        c1.t[1450] = c2.t[1450] = Clips::timing(0.5f, {});   // 5186-knob
        Type2Turn f = type2Turn(k * kPi / 3.0);   // 5186-knob
        CombatResult a = choreograph(melee(20, 40), f.a, f.d, c1, off);   // 5186-knob
        CombatResult b = choreograph(melee(20, 40), f.a, f.d, c2, off2);   // 5186-knob
        CHECK_EQ(dump(a), dump(b));   // 5186-knob
        const double m = firstCharge(a, 0);   // 5186-knob
        CHECK(m + 1e-9 >= p.type2_phase2_s && m < p.type2_phase2_s + kH + 1e-9);   // 5186-knob
    }   // 5186-knob
}

// ---- 5514 (unit-combat-server.md, the section after 18.118; render/evidence/0042/5514/): live, a charge attack (1140)
// waits for the controller's figure to play its clip (4782's live wait: its machine finishes the run first). A wave
// figure struck in that wait was taken for one struck standing: it asked 1200 at the hit while its machine still had the
// 1140 to play, and the core removed it before the controller began its death clip (5499's product runs: one attacker
// death in each of 60). CombatParams::struck_waiting_charge_plays_on (on by default): it is kept in its strike as
// 5190 (5)'s struck 1140; the clip's clock starts when the controller plays it, then one 1600 step and the 1200.
namespace {
// a feedback double with the omni machine's charge rule (RunLoopMachine's, 4743) and a wait: a 1140 taken in the run
// loop begins `delay` seconds later (the defender's; the attacker's `delay0`; < 0: never); every clip lasts StockClips' length; a death request (1200) that
// reaches a figure whose 1140 is queued or playing is counted (`asked`) and taken at the clip's end, as the
// controller's machine does (5499's trigger logs); any other one is taken at once. Clock: min(dt, 0.2) per frame.
class ChargeWaitMachine : public CombatFeedback {
public:
    enum { kReady, kStarting, kRun, kPend, kAttack, kDead };
    struct F {
        int state = kReady;
        double t = 0;
        int32_t code = 0;
        bool dies = false;     // a death request reached it in its 1140
        double pend = -1;      // the clock when its last 1140 was taken
        double attack = -1;    // ... and when that 1140's clip began
    };
    ChargeWaitMachine(double d, double d0) : delay(d), delay0(d0) {}
    double delay, delay0;
    double clock = 0;
    size_t asked = 0;   // death requests that reached a figure with its 1140 queued or playing
    size_t taken = 0, begun = 0, ignored = 0;   // 1140s taken in the run loop, begun, asked outside it
    std::map<std::pair<int32_t, uint16_t>, F> figs;   // (player, figure)
    static double len(int32_t player, int32_t code) { return player == 63 && code == 1140 ? 1.1 : 1.0; }
    bool accepts(int32_t player, int32_t, uint16_t figure, int32_t code) override {
        const F& f = figs[std::make_pair(player, figure)];
        return code == 1140 ? f.state == kRun : f.state == kReady;
    }
    bool playing(int32_t player, int32_t, uint16_t figure, int32_t code) override {
        const F& f = figs[std::make_pair(player, figure)];
        return f.state == kAttack && f.code == code;
    }
    int32_t playingVariant(int32_t player, int32_t, uint16_t figure, int32_t code) override {
        const F& f = figs[std::make_pair(player, figure)];
        return code == 1200 && f.state == kDead ? 1200 : 0;
    }
    void frame(const std::vector<TimedEvent>& evs, double dt) {
        std::map<std::pair<int32_t, uint16_t>, int32_t> last;
        for (auto& e : evs) {
            int32_t c = 0;
            if (e.ev.kind == EventKind::Kill) c = 1200;
            else if (e.ev.kind == EventKind::Action) c = RunLoopMachine::codeOf(e.ev.action);
            else continue;
            std::vector<uint16_t> who = e.ev.figures.figures;
            if (e.ev.figures.all)
                for (uint16_t i = 0; i < 12; ++i) who.push_back(i);
            for (uint16_t x : who) last[std::make_pair(e.ev.player, x)] = c;
        }
        for (auto& kv : last) {
            F& f = figs[kv.first];
            const int32_t c = kv.second;
            if (f.state == kDead) continue;
            if (c == 1200) {
                if (f.state == kPend || (f.state == kAttack && f.code == 1140)) {
                    if (!f.dies) ++asked;
                    f.dies = true;
                } else {
                    f.state = kDead;
                }
            } else if (f.dies) {
                continue;
            } else if (c == 1120 && f.state == kReady) {
                f.state = kStarting;
                f.t = 0;
            } else if (c == 1140 && f.state != kRun) {
                ++ignored;
            } else if (c == 1140 && f.state == kRun) {
                ++taken;
                f.state = kPend;
                f.t = 0;
                f.code = 1140;
                f.pend = clock;
                f.attack = -1;
            } else if (c == 1100 && f.state == kReady) {
                f.state = kAttack;
                f.t = 0;
                f.code = 1100;
            } else if (c != 1120 && c != 1140 && c != 1100 && (f.state == kStarting || f.state == kRun)) {
                f.state = kReady;
            }
        }
        clock += dt;
        for (auto& kv : figs) {
            F& f = kv.second;
            f.t += std::min(dt, 0.2);
            if (f.state == kStarting && f.t >= 0.1) {
                f.state = kRun;
                f.t = 0;
            }
            const double wait = kv.first.first == 0 ? delay0 : delay;
            if (f.state == kPend && wait >= 0 && f.t >= wait) {
                f.state = kAttack;
                f.t = 0;
                f.attack = clock;
                ++begun;
            }
            if (f.state == kAttack && f.t >= len(kv.first.first, f.code)) {
                f.state = f.dies ? kDead : kReady;
                f.t = 0;
            }
        }
    }
};
struct Waiting {
    size_t waited = 0;     // figures struck in their 1140 before the controller began its clip
    size_t atOnce = 0;     // ... whose first Dying step is the death request (the rule before 5514)
    size_t kept = 0;       // ... whose first Dying step has no request, then one 1600 step, then 1200
    size_t afterClip = 0;  // ... whose 1200 comes when the controller's clip has played (its start + its length)
    size_t guard = 0;      // ... whose 1200 comes one clip length after the hit (the controller never played it)
    size_t asked = 0;      // death requests that reached a figure with its 1140 queued or playing (the double's count)
    size_t limit = 0;      // fights at the limit
    size_t strikes1140 = 0, taken = 0, begun = 0, ignored = 0, dead = 0;   // the core's 1140 strikes; the double's counts
};
CombatResult runWaiting(const CombatParams& p, ChargeWaitMachine& fb, int32_t afinal, int32_t dfinal) {
    StockClips clips("A", "S");
    CombatRun run;
    CHECK(run.start(melee(afinal, dfinal), twelveAttackersFrontLast(), twelveSpearmen(), clips, p, &fb).ok());
    std::vector<TimedEvent> evs;
    for (int k = 0; k < 2000; ++k) {
        evs.clear();
        const bool done = run.advance(kH, evs);
        fb.frame(evs, kH);
        if (done) break;
    }
    return run.result();
}
void waiting(const CombatResult& r, const ChargeWaitMachine& fb, Waiting& w) {
    w.asked += fb.asked;
    w.taken += fb.taken;
    w.begun += fb.begun;
    w.ignored += fb.ignored;
    if (r.at_limit) ++w.limit;
    for (auto& x : r.steps) {
        if (x.state == FigState::Strike && x.code == 1140) ++w.strikes1140;
        if (x.state == FigState::Dying && x.code == 1200) ++w.dead;
    }
    std::map<std::pair<int32_t, uint16_t>, std::vector<const FigureStep*>> by;
    for (auto& x : r.steps) by[std::make_pair(x.player, x.figure)].push_back(&x);
    for (auto& kv : by) {
        const FigureStep* strike = nullptr;
        const FigureStep* dying = nullptr;
        double ready = -1, req = -1;
        for (const FigureStep* x : kv.second) {
            if (!dying && x->state != FigState::Dying) {
                strike = x->state == FigState::Strike ? x : nullptr;
                continue;
            }
            if (x->state != FigState::Dying) continue;
            if (!dying) dying = x;
            if (x->code == 1600 && ready < 0) ready = x->time;
            if (x->code == 1200 && req < 0) req = x->time;
        }
        if (!strike || !dying || strike->code != 1140) continue;
        auto i = fb.figs.find(kv.first);
        if (i == fb.figs.end() || i->second.pend < 0) continue;
        const double attack = i->second.attack;
        // the core's step at the hit read the double as of the frame before: a clip begun at that frame's end or later
        // had not begun for it
        if (attack >= 0 && attack < dying->time - 1e-9) continue;
        ++w.waited;
        if (dying->code == 1200) ++w.atOnce;
        if (dying->code == 0 && ready > dying->time && req > ready) ++w.kept;
        const double len = ChargeWaitMachine::len(kv.first.first, 1140);
        if (attack >= 0 && req + 1e-9 >= attack + len) ++w.afterClip;
        if (attack < 0 && req + 1e-9 >= dying->time + len && req < dying->time + len + 2 * kH + 1e-6) ++w.guard;
    }
}
}  // namespace

C5R_TEST(a_charge_attack_struck_while_it_waits_for_its_clip_plays_it_before_its_death) {
    // the double's 1140 begins 0.5 s after it is taken for the attacker and 1.8 s for the defender (5499's product runs:
    // 0.085 s, the hit 0.066 s after the request [C, accept-diag.txt]). In this fixture the defenders charge after the
    // attacker's first landing and the attacker's second wave strikes them about 1.1-1.9 s after their 1140 request, so
    // the defender's long wait is what puts hits in it; the rule is the same for any wait

    Waiting on, off;
    for (uint64_t seed = 1; seed <= 6; ++seed)
        for (std::pair<int, int> dmg : {std::make_pair(25, 50), std::make_pair(25, 70), std::make_pair(70, 50)}) {
            CombatParams p;
            p.seed = seed;
            ChargeWaitMachine m(1.8, 0.5);
            const CombatResult r = runWaiting(p, m, dmg.first, dmg.second);
            CHECK(r.status.ok());
            CHECK_EQ(r.defender.died, r.defender.planned);
            CHECK_EQ(r.attacker.died, r.attacker.planned);
            waiting(r, m, on);
            CombatParams q = p;   // 5514-knob
            q.struck_waiting_charge_plays_on = false;   // 5514-knob
            ChargeWaitMachine m2(1.8, 0.5);   // 5514-knob
            waiting(runWaiting(q, m2, dmg.first, dmg.second), m2, off);   // 5514-knob
        }
    std::printf("5514 struck in the 1140's wait (on / off): %zu / %zu; 1200 at the hit %zu / %zu; kept in the strike %zu / %zu; "
                "1200 after the controller's clip %zu / %zu; deaths asked while the 1140 is queued or playing %zu / %zu; "
                "at the limit %zu / %zu; 1140 strikes %zu / %zu (taken %zu / %zu, begun %zu / %zu, asked outside the run loop "
                "%zu / %zu); deaths %zu / %zu\n",
                on.waited, off.waited, on.atOnce, off.atOnce, on.kept, off.kept, on.afterClip, off.afterClip, on.asked,
                off.asked, on.limit, off.limit, on.strikes1140, off.strikes1140, on.taken, off.taken, on.begun, off.begun,
                on.ignored, off.ignored, on.dead, off.dead);
    CHECK(on.waited > 0);
    if (on.asked != 0 || on.atOnce != 0)
        c5r::test::fail(__FILE__, __LINE__, "5514: " + std::to_string(on.atOnce) + " of " + std::to_string(on.waited) +
                                                " figures struck while their 1140 waits ask 1200 at the hit; " +
                                                std::to_string(on.asked) + " death requests reach a queued or playing 1140");
    CHECK_EQ(on.kept, on.waited);
    CHECK_EQ(on.afterClip, on.waited);
    CHECK_EQ(on.limit, 0u);
    CHECK(CombatParams().struck_waiting_charge_plays_on);   // 5514-knob: a parity fix (D255), on by default
    CHECK(off.waited > 0);   // 5514-knob
    CHECK_EQ(off.atOnce, off.waited);   // 5514-knob: off, the rule before 5514
    CHECK(off.asked > 0);   // 5514-knob
    // a controller that never plays the defender's 1140 (the attacker's after 0.5 s): a struck defender asks 1200 one clip
    // length after the hit (the guard)
    {
        Waiting g;
        for (uint64_t seed = 1; seed <= 3; ++seed) {
            CombatParams p;
            p.seed = seed;
            ChargeWaitMachine m(-1, 0.5);
            const CombatResult r = runWaiting(p, m, 70, 50);
            CHECK(r.status.ok());
            waiting(r, m, g);
        }
        std::printf("5514 never played: struck in the wait %zu, 1200 one clip after the hit %zu; 1140 strikes %zu (taken %zu); "
                    "at the limit %zu\n", g.waited, g.guard, g.strikes1140, g.taken, g.limit);
        CHECK(g.waited > 0);
        CHECK_EQ(g.guard, g.waited);
    }
    // self-timed (no feedback) the switch is not read
    {
        CombatParams a, b;   // 5514-knob
        b.struck_waiting_charge_plays_on = false;   // 5514-knob
        StockClips c1("A", "S"), c2("A", "S");   // 5514-knob
        CHECK_EQ(dump(choreograph(melee(70, 50), twelveAttackersFrontLast(), twelveSpearmen(), c1, a)),   // 5514-knob
                 dump(choreograph(melee(70, 50), twelveAttackersFrontLast(), twelveSpearmen(), c2, b)));   // 5514-knob
    }
}

C5R_TEST_MAIN
