// render/tests/unitanim/test_combat_shape.cpp - ticket 5528 (unit-combat-server.md 18.136; render/evidence/0042/5528/):
// how stock pairs a unit's figures with the slots of a layout (pairByShape), and the walk home by it (CombatParams::
// walk_home_by_shape). The geometry: 5591's recorded Knight on Spearman fights [L] (both units at yaw 30 degrees, one
// layout each, six attack directions) and 5517's four recorded shapes [L]. The riders' phase-3 slots by the same rule
// (switch S1) and the early step's print-only field are at commit 29555392b8 (not landed: rule-early.txt, STATE.md).
#include "combat_shape_kit.h"

using namespace shape_test;

C5R_TEST(pair_by_shape_names_stock_s_slot_for_every_rider) {
    for (int k = 0; k < 6; ++k) {
        double dx = 0, dy = 0;
        plotAt(k, dx, dy);
        const std::vector<int> got = pairByShape(kRiders, entriesOf(kRiders, kYaw30, dx, dy, 5));
        if (got != std::vector<int>(kStock5591[k], kStock5591[k] + 5))
            c5r::test::fail(__FILE__, __LINE__, "5591 turn " + std::to_string(k * 60) + ": not stock's pairing");
    }
    // 5517's four recorded shapes (test_combat.cpp's k5517...A, the attack along the map's x): A B C D E = members 1 3 0 4 2,
    // and with four riders A C E B = 1 0 2 3
    const Points w208 = {{6.21, -12.24}, {-6.16, -14.12}, {16.41, -3.55}, {-10.96, 9.07}, {-1.95, 14.77}};
    const Points w912 = {{4.91, -10.00}, {-4.46, -17.44}, {15.73, -2.01}, {-11.46, 7.35}, {-1.20, 14.48}};
    const Points w911 = {{5.37, -11.90}, {-4.38, -15.88}, {14.73, -1.97}, {-12.49, 7.85}, {-0.84, 13.71}};
    const Points kn = {{6.50, -12.21}, {-5.34, -14.65}, {14.92, -1.85}, {-12.35, 8.90}};
    CHECK(pairByShape(w208, entriesOf(w208, kYaw30, 64, 0, 5)) == std::vector<int>({1, 3, 0, 4, 2}));
    CHECK(pairByShape(w912, entriesOf(w912, kYaw30, 64, 0, 5)) == std::vector<int>({1, 3, 0, 4, 2}));
    CHECK(pairByShape(w911, entriesOf(w911, kYaw30, 64, 0, 5)) == std::vector<int>({1, 3, 0, 4, 2}));
    CHECK(pairByShape(kn, entriesOf(kn, kYaw30, 64, 0, 4)) == std::vector<int>({1, 0, 2, 3}));
    // neither a whole shift of one set nor its place counts; every slot is taken once; other counts give nothing
    Points moved = kRiders;
    for (auto& p : moved) p.first += 500.0;
    CHECK(pairByShape(kRiders, moved) == firstOf(5));
    CHECK(pairByShape({{3, 4}}, {{-90, 7}}) == firstOf(1));
    CHECK(pairByShape({}, {}).empty());
    CHECK(pairByShape(kRiders, kSpears).empty());
}

// The survivors of both sides walk to pairByShape's places of the slots 0 .. m-1 turned with the unit (5508), an absent
// figure's place taken from the layout; off: 5069's pairing, which differs somewhere
C5R_TEST(survivors_walk_home_by_stock_s_pairing) {
    CHECK(CombatParams().walk_home_by_shape);   // 5528-knob: on by default (D255)
    size_t sides = 0, differ = 0;
    for (int k = 0; k < 6; ++k)
        for (int foot = 0; foot < 2; ++foot)
            for (int gap = 0; gap < 2; ++gap) {
                double dx = 0, dy = 0;
                plotAt(k, dx, dy);
                const std::vector<int> ast = foot ? (gap ? std::vector<int>{0, 1, 3, 4, 6, 7, 9, 11} : firstOf(12))
                                                  : (gap ? std::vector<int>{0, 2, 3, 4} : firstOf(5));
                const Points& alay = foot ? kSpears : kRiders;
                CombatUnitFigures u[2] = {unitAt(0, 1, foot ? soldier("A", 12) : rider(5), alay, ast, 0, 0, kYaw30),
                                          unitAt(63, 2, soldier("S", 12), kSpears, firstOf(12), dx, dy, kYaw30)};
                const uint32_t n = static_cast<uint32_t>(alay.size()), st = static_cast<uint32_t>(ast.size());
                const CombatInput in = melee(damageFor(n, st - 1), damageFor(12, 8));
                CombatParams off = product();
                off.walk_home_by_shape = false;   // 5528-knob
                Clips c1, c2;
                const CombatResult r = choreograph(in, u[0], u[1], c1, product()), q = choreograph(in, u[0], u[1], c2, off);
                CHECK(r.status.ok() && !r.at_limit && q.status.ok());
                for (int s = 0; s < 2; ++s) {
                    std::vector<const HomePlace*> h;
                    for (auto& x : r.homes)
                        if (x.player == u[s].player) h.push_back(&x);
                    CHECK_EQ(h.size(), static_cast<size_t>(s ? 8 : st - 1));
                    // the slots: the unit's layout about its root turned to its opponent
                    const double sx = s ? dx : 0, sy = s ? dy : 0, ox = s ? -dx : dx, oy = s ? -dy : dy;
                    Points slots = entriesOf(s ? kSpears : alay, kYaw30, ox, oy, h.size());
                    for (auto& p : slots) {
                        p.first += sx - ox;
                        p.second += sy - oy;
                    }
                    double t = 1e9;   // the first walk home of the side
                    for (auto& x : r.steps)
                        if (x.player == u[s].player && x.state == FigState::Done && x.code == 1400) t = std::min(t, x.time);
                    if (t > 1e8) continue;   // nobody walked
                    Points at;
                    for (const HomePlace* x : h) {
                        double px = 0, py = 0;
                        standsAt(r, u[s], x->figure, t, px, py);
                        at.push_back(std::make_pair(px, py));
                    }
                    const std::vector<int> col = pairByShape(at, slots);
                    ++sides;
                    for (size_t i = 0; i < h.size(); ++i) {
                        double px = 0, py = 0;
                        standsAt(r, u[s], h[i]->figure, r.end, px, py);
                        const double off5528 = dist(px, py, slots[col[i]].first, slots[col[i]].second);
                        if (h[i]->place != col[i] || off5528 > 0.05 + CombatParams().walk_home_min_move)
                            c5r::test::fail(__FILE__, __LINE__,
                                            "turn " + std::to_string(60 * k) + (foot ? " foot" : " riders") + (gap ? " gap" : "") +
                                                " side " + std::to_string(s) + " figure " + std::to_string(h[i]->figure) + ": place " +
                                                std::to_string(h[i]->place) + ", want " + std::to_string(col[i]) + ", ends " +
                                                std::to_string(off5528) + " from it");
                    }
                    std::map<uint16_t, int> pr, pq;
                    for (auto& x : r.homes)
                        if (x.player == u[s].player) pr[x.figure] = x.place;
                    for (auto& x : q.homes)
                        if (x.player == u[s].player) pq[x.figure] = x.place;
                    if (pr != pq) ++differ;
                }
            }
    std::printf("5528 walk home: sides %zu, off pairs otherwise in %zu\n", sides, differ);
    CHECK(sides >= 24);
    CHECK(differ > 0);
    // an absent figure's place not known (no layout): that side pairs as with the switch off
    {
        double dx = 0, dy = 0;
        plotAt(2, dx, dy);
        const std::vector<int> gap = {0, 1, 3, 4, 6, 7, 9, 11};
        const CombatUnitFigures a = unitAt(0, 1, soldier("A", 12), kSpears, gap, 0, 0, kYaw30, false);
        const CombatUnitFigures d = unitAt(63, 2, soldier("S", 12), kSpears, gap, dx, dy, kYaw30, false);
        CombatParams off = product();
        off.walk_home_by_shape = false;   // 5528-knob
        Clips c1, c2;
        const CombatInput in = melee(damageFor(12, 7), damageFor(12, 5));
        const CombatResult r = choreograph(in, a, d, c1, product());
        CHECK(r.status.ok() && !r.homes.empty());
        CHECK_EQ(dump(r), dump(choreograph(in, a, d, c2, off)));
    }
}

// Stock does not pair a side that can answer at range and has played no death (static-read.txt 4 [C]; its figures stay: the
// ranged attackers of w209u, w213u and 5591's record, the gun unit's melee of w215u [L]): the pairing before 5528, so the
// switch changes nothing for it. With one death it is paired like any other side. That is the rule with 5968's
// walk_home_shooter_stays off, as it was before 5968: such a side walks. On (the default) neither side walks nor turns.
C5R_TEST(a_shooter_s_side_without_a_death_pairs_as_before) {
    size_t walked = 0, differ = 0;
    for (int k = 0; k < 6; ++k)
        for (int lost = 0; lost < 2; ++lost) {
            double dx = 0, dy = 0;
            plotAt(k, dx, dy);
            CombatMemberArt a = soldier("A", 12), d = soldier("S", 12);
            a.weapons[0].projectile = d.weapons[0].projectile = true;
            const CombatUnitFigures ua = unitAt(0, 1, a, kSpears, firstOf(12), 0, 0, kYaw30);
            const CombatUnitFigures ud = unitAt(63, 2, d, kSpears, firstOf(12), dx, dy, kYaw30);
            CombatParams on = product();
            on.walk_home_shooter_stays = false;   // 5968-knob
            CombatParams off = on;
            off.walk_home_by_shape = false;   // 5528-knob
            Clips c1, c2;
            const CombatInput in = melee(damageFor(12, 12 - lost), damageFor(12, 12 - lost));
            const CombatResult r = choreograph(in, ua, ud, c1, on), q = choreograph(in, ua, ud, c2, off);
            CHECK(r.status.ok() && q.status.ok() && !r.at_limit);
            CHECK_EQ(r.attacker.died, static_cast<uint32_t>(lost));
            CHECK_EQ(r.defender.died, static_cast<uint32_t>(lost));
            Clips c3;
            const CombatResult s = choreograph(in, ua, ud, c3, product());   // 5968 on
            if (lost) {
                if (dump(r) != dump(q)) ++differ;
                CHECK_EQ(dump(s), dump(r));   // it lost a figure: 5968 leaves it alone
                continue;
            }
            CHECK_EQ(dump(r), dump(q));
            CHECK(s.status.ok() && !s.at_limit && s.turns.empty());
            CHECK_EQ(s.attacker.died + s.defender.died, 0u);
            CHECK(std::none_of(s.steps.begin(), s.steps.end(), [](const FigureStep& x) { return x.state == FigState::Done && x.code == 1400; }));
            for (auto& x : r.steps)
                if (x.state == FigState::Done && x.code == 1400) {
                    ++walked;
                    break;
                }
        }
    std::printf("5528 shooters, 5968 off: %zu of 6 fights without a death walk home, off otherwise in %zu of 6 with one\n", walked, differ);
    CHECK(walked >= 1);   // else the case above tests nothing
    CHECK(differ >= 1);
}

C5R_TEST_MAIN
