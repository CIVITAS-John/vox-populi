// render/tests/unitanim/test_combat_shape_units.cpp - ticket 5528 (unit-combat-server.md 18.136): the walk home by stock's
// pairing (CombatParams::walk_home_by_shape) for the units test_combat_shape.cpp has not: a side of two members, one
// survivor whose place belongs to a figure that does not stand, and the layout combatPositions names for such a figure.
#include "combat_shape_kit.h"

#include <cstdlib>

#include "c5r/heightfield/heightfield.h"

using namespace shape_test;

namespace {

// side s of `r` against the rule: the survivors at the side's first walk home, paired with the first places of `lay` turned to
// the opponent; each ends on its place. False: the side has no walk home in this fight (or the fight met its limit)
bool homeByShape(const CombatResult& r, const CombatUnitFigures& u, const Points& lay, double sx, double sy, double ox, double oy,
                 const std::string& what) {
    if (r.at_limit) return false;
    std::vector<const HomePlace*> h;
    for (auto& x : r.homes)
        if (x.player == u.player) h.push_back(&x);
    double t = 1e9;
    for (auto& x : r.steps)
        if (x.player == u.player && x.state == FigState::Done && x.code == 1400) t = std::min(t, x.time);
    if (h.empty() || t > 1e8) return false;
    Points slots = entriesOf(lay, kYaw30, ox - sx, oy - sy, h.size()), at;   // about the opponent; back to the own root
    for (auto& p : slots) {
        p.first += 2 * sx - ox;
        p.second += 2 * sy - oy;
    }
    for (const HomePlace* x : h) {
        double px = 0, py = 0;
        standsAt(r, u, x->figure, t, px, py);
        at.push_back(std::make_pair(px, py));
    }
    const std::vector<int> col = pairByShape(at, slots);
    for (size_t i = 0; i < h.size(); ++i) {
        double px = 0, py = 0;
        standsAt(r, u, h[i]->figure, r.end, px, py);
        const double away = dist(px, py, slots[col[i]].first, slots[col[i]].second);
        if (h[i]->place != col[i] || away > 0.05 + CombatParams().walk_home_min_move)
            c5r::test::fail(__FILE__, __LINE__, what + " figure " + std::to_string(h[i]->figure) + ": place " +
                                                    std::to_string(h[i]->place) + ", want " + std::to_string(col[i]) + ", ends " +
                                                    std::to_string(away) + " from it");
    }
    return true;
}
// survivors of `player` on a place of a figure of the other member; the first member has figures 0 .. first-1
size_t crossed(const CombatResult& r, int32_t player, int first) {
    size_t n = 0;
    for (auto& h : r.homes)
        if (h.player == player && (static_cast<int>(h.figure) < first) != (h.place < first)) ++n;
    return n;
}

// how many must: the first member's survivors against its places among the first m
size_t mustCross(const CombatResult& r, int32_t player, int first) {
    int m = 0, own = 0;
    for (auto& h : r.homes)
        if (h.player == player) {
            ++m;
            if (static_cast<int>(h.figure) < first) ++own;
        }
    return static_cast<size_t>(std::abs(own - std::min(first, m)));
}

}  // namespace

// Stock's pairing does not ask which member a figure is of (static-read.txt 3 [C]). An attacker of two riders and three foot
// figures, a defender of two foot members. Off: 5069's penalty keeps the members apart where the unit has not turned.
C5R_TEST(a_side_of_two_members_walks_home_by_the_same_pairing) {
    size_t seen = 0, across = 0;
    for (int k = 0; k < 6; ++k)
        for (int who = 0; who < 2; ++who) {
            double dx = 0, dy = 0;
            plotAt(k, dx, dy);
            CombatUnitFigures a = unitAt(0, 1, soldier("A", 12), who ? kSpears : kRiders, firstOf(who ? 12 : 5), 0, 0, kYaw30);
            CombatUnitFigures d = unitAt(63, 2, soldier("S", 12), kSpears, firstOf(12), dx, dy, kYaw30);
            if (who) d.members = {soldier("S", 6), soldier("T", 6)};
            else a.members = {rider(2), soldier("A", 3)};
            const int first = who ? 6 : 2;
            const CombatInput in = melee(who ? damageFor(12, 10) : damageFor(5, 4), damageFor(12, 8));
            CombatParams off = product();
            off.walk_home_by_shape = false;   // 5528-knob
            Clips c1, c2;
            const CombatResult r = choreograph(in, a, d, c1, product()), q = choreograph(in, a, d, c2, off);
            CHECK(r.status.ok() && q.status.ok());
            const std::string what = "turn " + std::to_string(60 * k) + (who ? " defender" : " attacker");
            if (who ? homeByShape(r, d, kSpears, dx, dy, 0, 0, what) : homeByShape(r, a, kRiders, 0, 0, dx, dy, what)) ++seen;
            across += crossed(r, who ? 63 : 0, first);
            if (k == (who ? 3 : 0))   // it already faces its opponent: no turn
                CHECK_EQ(crossed(q, who ? 63 : 0, first), mustCross(q, who ? 63 : 0, first));
        }
    std::printf("5528 two members: %zu of 12 sides walk home, %zu survivors on a place of the other member\n", seen, across);
    CHECK(seen >= 6);
    CHECK(across > 0);
}

// Figures 2 and 3 of four stand and one dies: the one left goes to place 0, whose figure is absent, not to its own start slot
// (what the switch off does, 4742's gap rule)
C5R_TEST(one_survivor_walks_to_the_first_place_of_the_layout) {
    const Points lay(kSpears.begin(), kSpears.begin() + 4);
    size_t seen = 0, differ = 0;
    for (int k = 0; k < 6; ++k) {
        double dx = 0, dy = 0;
        plotAt(k, dx, dy);
        const CombatUnitFigures a = unitAt(0, 1, soldier("A", 4), lay, {2, 3}, 0, 0, kYaw30);
        const CombatUnitFigures d = unitAt(63, 2, soldier("S", 4), lay, {2, 3}, dx, dy, kYaw30);
        const CombatInput in = melee(damageFor(4, 1), damageFor(4, 1));
        CombatParams off = product();
        off.walk_home_by_shape = false;   // 5528-knob
        Clips c1, c2;
        const CombatResult r = choreograph(in, a, d, c1, product()), q = choreograph(in, a, d, c2, off);
        CHECK(r.status.ok() && q.status.ok());
        const std::string what = "one left, turn " + std::to_string(60 * k);
        if (homeByShape(r, a, lay, 0, 0, dx, dy, what + " attacker")) ++seen;
        if (homeByShape(r, d, lay, dx, dy, 0, 0, what + " defender")) ++seen;
        if (dump(r) != dump(q)) ++differ;
    }
    std::printf("5528 one survivor: %zu of 12 sides walk home, off otherwise in %zu of 6 fights\n", seen, differ);
    CHECK(seen >= 6);
    CHECK(differ > 0);
}

// combatPositions names every figure's place, the absent ones' too, whatever the unit's damage; the standing figures' are as before
C5R_TEST(combat_positions_name_the_absent_figure_s_place) {
    c5r::units::FormationTable table;
    CHECK(table.parse("<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<Formations>\n<Formation><Name>Line</Name><SpacingX>8</SpacingX>"
                      "<SpacingY>9</SpacingY><UnitRandomness>0</UnitRandomness><TotalWidth>4</TotalWidth><YOffsetCurved>0"
                      "</YOffsetCurved><YOffsetInc>0</YOffsetInc></Formation>\n</Formations>\n")
              .ok());
    c5r::heightfield::HeightGrid g;   // test_fight_motion.cpp's stand-in field, flat
    g.mapW = 6;
    g.mapH = 8;
    g.samplesX = g.mapW * 64;
    g.samplesY = g.mapH * 64;
    g.ox = static_cast<float>(g.mapW * 32);
    g.oy = static_cast<float>(g.mapH * 32) * g.sy;
    g.waterZ = 0;
    const float m[16] = {64, 0, 0, 0, 32, 64, 0, 0, 0, 0, 1, 0, 32, 128, 0, 1};
    for (int k = 0; k < 16; ++k) g.hexToWorld[k] = m[k];
    g.h.resize(static_cast<size_t>(g.samplesX) * g.samplesY);
    c5r::units::PlacementInput in;
    in.formation = "Line";
    in.zOffset.assign(5, 0.f);
    in.plotX = in.plotY = 1;
    in.facing = 1;
    in.seed = 7;
    c5r::units::UnitPlacement whole;
    CHECK(c5r::units::placeUnit(table, g, in, whole).ok());
    CHECK_EQ(whole.placed.size(), static_cast<size_t>(5));
    in.damage = 60;
    CombatUnitFigures u;
    u.members = {soldier("A", 5)};
    u.standing = {0, 2, 3, 4};
    CHECK(combatPositions(table, g, in, u).ok());
    CHECK(u.layout_x.size() == 5 && u.layout_y.size() == 5 && u.x.size() == 4 && u.y.size() == 4 && whole.placed.size() == 5);
    if (u.layout_x.size() != 5 || u.layout_y.size() != 5 || u.x.size() != 4 || u.y.size() != 4 || whole.placed.size() != 5) return;
    for (size_t i = 0; i < 5; ++i) CHECK(u.layout_x[i] == whole.placed[i].x && u.layout_y[i] == whole.placed[i].y);
    for (size_t j = 0; j < 4; ++j)
        CHECK(u.x[j] == u.layout_x[u.standing[j]] && u.y[j] == u.layout_y[u.standing[j]]);
}

C5R_TEST_MAIN
