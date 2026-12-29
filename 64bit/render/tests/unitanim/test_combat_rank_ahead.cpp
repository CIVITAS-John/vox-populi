// render/tests/unitanim/test_combat_rank_ahead.cpp - ticket 5964 (unit-combat-server.md 18.103): an attacking foot figure waits
// behind an own figure only when that one is nearer to the enemy (CombatParams::wave_front_nearer). Without it two figures on
// either side of the last defender are each "in front of" the other, nobody strikes, and the fight stands still to its limit.
// Failing first: a line that ends in "5964-knob" names the switch; without those lines the file builds against main and fails.
#include "combat_shape_kit.h"

using namespace shape_test;

namespace {

// Two of stock's recorded starts [L; rows 5 and 11 of 5528's stock74 list: Swordsman and Warrior, 12 on 12, the attack going west],
// world units about the attacker's plot; the defender's plot is one plot west
struct Start {
    const char* name;
    Points a, d;
};
const std::vector<Start> kStarts = {
    {"Swordsman",
     {{12.22, -9.40}, {0.51, -14.74}, {22.89, -0.83}, {-10.85, -20.54}, {7.00, 3.60}, {-5.53, -4.51},
      {16.71, 10.01}, {-17.42, -9.65}, {-1.20, 14.02}, {-10.90, 7.49}, {10.54, 22.93}, {-23.95, 1.66}},
     {{-54.22, -7.22}, {-61.96, -12.93}, {-45.21, -0.49}, {-73.69, -16.90}, {-59.13, 1.99}, {-68.62, -2.39},
      {-49.03, 9.12}, {-77.90, -7.54}, {-64.45, 10.98}, {-74.41, 6.31}, {-55.53, 19.34}, {-83.40, 2.37}}},
    {"Warrior",
     {{11.87, -10.05}, {-0.29, -14.23}, {22.83, -0.92}, {-10.88, -20.83}, {7.93, 4.70}, {-5.87, -5.03},
      {16.96, 9.51}, {-17.52, -10.31}, {-1.95, 14.28}, {-10.10, 7.71}, {11.13, 24.09}, {-24.09, 1.05}},
     {{-54.02, -6.90}, {-61.76, -12.61}, {-45.01, -0.17}, {-73.49, -16.58}, {-58.93, 2.31}, {-68.42, -2.07},
      {-48.83, 9.44}, {-77.70, -7.22}, {-64.25, 11.30}, {-74.21, 6.63}, {-55.33, 19.66}, {-83.20, 2.69}}}};

CombatParams paramsOf(bool nearer) {
    CombatParams p;
    p.wave_front_nearer = nearer;   // 5964-knob
    (void)nearer;
    return p;
}
// the recorded places, no root and no facing: nobody turns first, as in the reading the case comes from
CombatResult fight(const Start& s, uint32_t ka, uint32_t kd, const CombatParams& p) {
    CombatUnitFigures u[2] = {unitAt(0, 1, soldier("A", 12), s.a, firstOf(12), 0, 0, 0),
                              unitAt(63, 2, soldier("S", 12), s.d, firstOf(12), 0, 0, 0)};
    for (CombatUnitFigures& x : u) x.has_centre = x.has_facing = false;
    Clips c;
    return choreograph(melee(damageFor(12, 12 - ka), damageFor(12, 12 - kd)), u[0], u[1], c, p);
}
int open(const CombatResult& r) {
    return static_cast<int>(r.attacker.planned + r.defender.planned) - static_cast<int>(r.attacker.died + r.defender.died);
}
// the last moment a figure moves or begins a strike before the fight's end
double lastDeed(const CombatResult& r) {
    double t = 0;
    for (auto& m : r.moves) t = std::max(t, m.t1);
    for (auto& s : r.steps)
        if (s.state == FigState::Strike) t = std::max(t, s.time);
    return t;
}

}  // namespace

// The fault itself: 10 or 11 of 12 defenders planned to die, no attacker. On main (and with the switch off) one or two deaths
// stay open from about 2.8 s to the 12 s limit.
C5R_TEST(two_figures_on_either_side_of_one_enemy_do_not_block_each_other) {
    for (const Start& s : kStarts)
        for (uint32_t kd : {10u, 11u}) {
            const std::string what = std::string(s.name) + ", " + std::to_string(kd) + " deaths";
            const CombatResult r = fight(s, 0, kd, paramsOf(true)), q = fight(s, 0, kd, paramsOf(false));
            CHECK(r.status.ok() && q.status.ok());
            CHECK_EQ(r.defender.planned, kd);
            std::printf("5964 %s: on end %.3f open %d; off end %.3f open %d, last deed %.3f\n", what.c_str(), r.end, open(r), q.end,
                        open(q), lastDeed(q));
            if (r.at_limit || open(r) != 0) c5r::test::fail(__FILE__, __LINE__, what + ": not every planned death is played");
            CHECK(q.at_limit && open(q) == static_cast<int>(kd) - 9);
            CHECK(lastDeed(q) < 4.0);   // eight seconds of standing still
        }
}

// Every planned death is played, whatever the numbers; and before the first landing nothing differs, since the two lines
// stand farther apart than the 14 units a figure looks ahead
C5R_TEST(no_count_of_deaths_leaves_one_open) {
    size_t fights = 0, stalled = 0, other = 0;
    for (const Start& s : kStarts)
        for (uint32_t ka : {0u, 1u, 3u, 5u})
            for (uint32_t kd = 1; kd <= 12; ++kd) {
                const CombatResult r = fight(s, ka, kd, paramsOf(true)), q = fight(s, ka, kd, paramsOf(false));
                CHECK(r.status.ok() && q.status.ok());
                ++fights;
                const bool stall = q.at_limit || open(q) != 0;
                stalled += stall;
                other += !stall && dump(r) != dump(q);
                if (r.at_limit || open(r) != 0)
                    c5r::test::fail(__FILE__, __LINE__, std::string(s.name) + " deaths " + std::to_string(ka) + "/" +
                                                            std::to_string(kd) + ": " + std::to_string(open(r)) + " open, end " +
                                                            std::to_string(r.end));
                CHECK(!r.hits.empty() && !q.hits.empty());
                if (!r.hits.empty() && !q.hits.empty())
                    CHECK(r.hits[0].time == q.hits[0].time && r.hits[0].figure == q.hits[0].figure &&
                          r.hits[0].target_figure == q.hits[0].target_figure);
            }
    std::printf("5964 sweep: %zu fights, off stalls in %zu, another fight by the switch in %zu more\n", fights, stalled, other);
    CHECK(stalled > 0);
}

// Riders never ask who stands in front of them: the switch does not touch their fights
C5R_TEST(a_mounted_attack_does_not_ask) {
    for (int k = 0; k < 6; ++k)
        for (uint32_t left : {8u, 2u, 1u}) {
            double dx = 0, dy = 0;
            plotAt(k, dx, dy);
            const CombatUnitFigures a = unitAt(0, 1, rider(5), kRiders, firstOf(5), 0, 0, kYaw30);
            const CombatUnitFigures d = unitAt(63, 2, soldier("S", 12), kSpears, firstOf(12), dx, dy, kYaw30);
            const CombatInput in = melee(0, damageFor(12, left));
            CombatParams on = paramsOf(true), off = paramsOf(false);
            on.type2_phase2 = off.type2_phase2 = true;
            Clips c1, c2;
            CHECK_EQ(dump(choreograph(in, a, d, c1, on)), dump(choreograph(in, a, d, c2, off)));
        }
}

C5R_TEST_MAIN
