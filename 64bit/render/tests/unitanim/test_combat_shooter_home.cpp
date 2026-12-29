// render/tests/unitanim/test_combat_shooter_home.cpp - ticket 5591 with 5968 (unit-combat-server.md 18.133, 18.137): where the
// survivors of a side that re-laid itself before the fight, that shot, or that was shot at stand when the fight ends.
// Failing first: a line that ends in "5591-knob" names a switch; without those lines the file builds against main and fails.
#include "combat_shape_kit.h"

using namespace shape_test;

namespace {

const double kSixth = kPi / 3.0;
// 5591's Archer has its Spearmen's formation of 12 (kSpears); w215u's Rifleman and Tank, with their opponents, about the two plots'
// centres, both facing yaw 30 degrees, the attack going east [L; simulations 4 and 2]
const Points kRifle = {{6.13, -12.95}, {1.08, -17.52}, {14.69, -6.32}, {-10.01, -19.56}, {23.04, 2.32}, {-0.43, -2.05}, {4.14, -0.16},
                       {-9.75, -4.92}, {11.66, 6.44}, {-20.91, -9.02}, {18.35, 13.53}, {-4.75, 11.76}, {4.02, 16.12}, {-15.13, 9.48}};
const Points kRifleFoe = {{5.89, -15.57}, {1.18, -18.37}, {13.71, -6.30}, {-11.05, -20.38}, {22.73, -2.34}, {-5.36, -0.88}, {3.19, 1.37},
                          {-14.48, -5.47}, {10.69, 4.31}, {-19.83, -9.36}, {16.84, 14.62}, {-5.63, 12.22}, {-0.63, 18.75}, {-14.63, 4.08}};
const Points kTank = {{1.88, -6.74}, {-19.39, -3.30}, {12.91, 14.59}};
const Points kTankFoe = {{10.06, 5.13}, {-12.51, -5.28}};

CombatMemberArt shooter(int n, int reform = 0) {   // it can answer at range; reform: ReformBeforeCombat (1 attacking, 2 defending)
    CombatMemberArt m = soldier("R", n);
    m.weapons[0].projectile = true;
    m.weapons[0].sound = "BULLET";
    m.motion.reform = reform;
    return m;
}
CombatParams off() {   // main's rule
    CombatParams p;
    p.walk_home_relaid = false;   // 5591-knob
    p.walk_home_turned_ranged = false;   // 5591-knob
    p.walk_home_shooter_stays = false;   // 5591-knob
    return p;
}
CombatParams nearestSlots() {   // the reform before 5971
    CombatParams p;
    p.reform_stock_slots = false;
    return p;
}
struct Fight {
    CombatInput in;
    CombatUnitFigures a, d;
    CombatResult on, off;
};
Fight play(const CombatInput& in, const CombatUnitFigures& a, const CombatUnitFigures& d, const CombatParams& p = CombatParams()) {
    Fight f;
    f.in = in;
    f.a = a;
    f.d = d;
    Clips c1, c2;
    f.on = choreograph(in, a, d, c1, p);
    f.off = choreograph(in, a, d, c2, off());
    CHECK(f.on.status.ok() && f.off.status.ok());
    return f;
}
CombatInput ranged(int32_t dfinal) {
    CombatInput in = melee(0, dfinal);
    in.flags = kCombatVisualize | kCombatRanged | kCombatGameFlagsRead;
    return in;
}
// everything the core gives, the turns too (dump() leaves them out)
std::string whole(const CombatResult& r) {
    std::ostringstream o;
    o.precision(9);
    o << dump(r);
    for (auto& t : r.turns) o << "|" << t.player << "," << t.yaw0 << "," << t.turn;
    for (auto& e : r.events) o << "|" << e.time;
    return o.str();
}
std::string hitsOf(const CombatResult& r) {
    std::ostringstream o;
    o.precision(9);
    for (auto& h : r.hits) o << h.time << "," << h.figure << "," << h.target_figure << "," << static_cast<int>(h.result) << ";";
    return o.str();
}
// the figures that walk home inside the fight (a run begun by a figure that is done)
int walkers(const CombatResult& r, int32_t player) {
    int n = 0;
    for (auto& s : r.steps) {
        if (s.player != player || s.state != FigState::Done) continue;
        for (auto& m : r.moves)
            if (!m.turn && m.player == player && m.figure == s.figure && m.t0 == s.time) {
                ++n;
                break;
            }
    }
    return n;
}
std::vector<uint16_t> alive(const CombatResult& r, const CombatUnitFigures& u) {
    std::set<uint16_t> gone;
    for (auto& s : r.steps)
        if (s.player == u.player && (s.state == FigState::Dying || s.state == FigState::Removed)) gone.insert(s.figure);
    std::vector<uint16_t> v;
    for (uint16_t f : u.standing)
        if (!gone.count(f)) v.push_back(f);
    return v;
}
// the layout turned by `turn` about the unit's root
Points turned(const CombatUnitFigures& u, double turn) {
    Points p;
    const double c = std::cos(turn), s = std::sin(turn);
    for (size_t i = 0; i < u.layout_x.size(); ++i) {
        const double ex = u.layout_x[i] - u.centre_x, ey = u.layout_y[i] - u.centre_y;
        p.push_back(std::make_pair(u.centre_x + c * ex - s * ey, u.centre_y + s * ex + c * ey));
    }
    return p;
}
// the survivors stand one to one on the places 0 .. m-1 of `at` at the fight's end; else the worst distance is printed
bool standOn(const CombatResult& r, const CombatUnitFigures& u, const Points& at, double limit) {
    const std::vector<uint16_t> v = alive(r, u);
    std::set<size_t> taken;
    double worst = 0;
    for (uint16_t f : v) {
        double x = 0, y = 0, bd = 1e9;
        size_t best = 0;
        standsAt(r, u, f, r.end + 1.0, x, y);
        for (size_t k = 0; k < v.size(); ++k) {
            const double d = dist(x, y, at[k].first, at[k].second);
            if (d < bd) {
                bd = d;
                best = k;
            }
        }
        taken.insert(best);
        worst = std::max(worst, bd);
    }
    if (worst <= limit && taken.size() == v.size()) return true;
    std::printf("5591: %zu survivors on %zu places, the worst %.2f off\n", v.size(), taken.size(), worst);
    return false;
}
// how far any survivor of `u` goes in the 2 s after the fight's end, the unit laid as the server lays it: at the heading the
// fight gives it (CombatResult::turns), else at its old one
double driftAfterEnd(const Fight& f, const CombatResult& r, const CombatUnitFigures& u) {
    FightMotion fm;
    CHECK(fm.build(r, f.a, f.d).ok());
    float yaw = 0, turn = 0;
    fm.homeTurn(u.player, u.id, yaw, turn);
    const Points at = turned(u, turn);
    c5r::units::UnitPlacement p;
    p.rootX = u.centre_x;
    p.rootY = u.centre_y;
    p.yaw = u.facing_yaw + turn;
    p.figures = u.figures();
    p.living = static_cast<uint32_t>(alive(r, u).size());
    for (uint32_t i = 0; i < p.living; ++i) {
        c5r::units::FigurePlacement g;
        g.figure = g.slot = static_cast<uint16_t>(i);
        g.x = static_cast<float>(at[i].first);
        g.y = static_cast<float>(at[i].second);
        g.yaw = p.yaw;
        p.placed.push_back(g);
    }
    auto drawn = [&](double t) {   // the picture: the places with the offsets laid on them, in the unit's own frame
        std::vector<c5r::units::FigureOffset> offs;
        fm.offsets(t, u.player, u.id, p, offs);
        Points v = at;
        v.resize(p.living);
        const double c = std::cos(static_cast<double>(p.yaw)), s = std::sin(static_cast<double>(p.yaw));
        for (auto& o : offs)
            if (o.figure < v.size()) {
                v[o.figure].first += c * o.dx - s * o.dy;
                v[o.figure].second += s * o.dx + c * o.dy;
            }
        return v;
    };
    double worst = 0;
    const Points v0 = drawn(r.end + 1e-3);
    for (int k = 1; k <= 60; ++k) {
        const Points v = drawn(r.end + 1e-3 + k / 30.0);
        for (size_t i = 0; i < v.size(); ++i) worst = std::max(worst, dist(v0[i].first, v0[i].second, v[i].first, v[i].second));
    }
    return worst;
}
double degrees(double rad) { return rad * 180.0 / kPi; }
double ownTurn(const CombatResult& r, int32_t player) {   // the turn the fight gave the side; 0: none
    for (auto& t : r.turns)
        if (t.player == player) return t.turn;
    return 0;
}
// the angle the re-lay aimed by before 5971 (reform_stock_slots off): from the side's heading to the mean of the opponent's start places, from the side's root
double aimTurn(const CombatUnitFigures& u, const CombatUnitFigures& foe) {
    double x = 0, y = 0;
    for (size_t i = 0; i < foe.layout_x.size(); ++i) {
        x += foe.layout_x[i];
        y += foe.layout_y[i];
    }
    const double n = static_cast<double>(foe.layout_x.size());
    return std::remainder(std::atan2(x / n - u.centre_x, -(y / n - u.centre_y)) - u.facing_yaw, 2 * kPi);
}

}  // namespace

// T1. 5591's Archer, two facings away from its target: it runs into line, shoots and stays there [L: 19 of 19 volleys]. Main runs
// all of it back to the start slots.
C5R_TEST(archers_stay_on_the_line_they_shot_from) {
    double dx = 0, dy = 0;
    plotAt(2, dx, dy);
    const Fight f = play(ranged(damageFor(12, 9)), unitAt(0, 1, shooter(12, 1), kSpears, firstOf(12), 0, 0, kYaw30),
                         unitAt(63, 2, soldier("S", 12), kSpears, firstOf(12), dx, dy, kYaw30));
    CHECK_EQ(hitsOf(f.on), hitsOf(f.off));
    CHECK_EQ(walkers(f.on, 0), 0);
    CHECK(walkers(f.off, 0) >= 8);
    CHECK(!f.on.at_limit);
    // the End against the re-lay's switch alone: with walk_home_turned_ranged the target walks to its turned places and ends later
    CombatParams alone, target = off();
    alone.walk_home_turned_ranged = false;   // 5591-knob
    alone.walk_home_shooter_stays = false;   // 5591-knob
    target.walk_home_turned_ranged = true;   // 5591-knob
    const double endA = play(f.in, f.a, f.d, alone).on.end, endD = play(f.in, f.a, f.d, target).on.end;
    std::printf("5591 T1: End off %.3f, the re-lay alone %.3f, the turned target alone %.3f, all %.3f\n", f.off.end, endA, endD, f.on.end);
    CHECK(endA <= f.off.end + 1e-9);
    // it stays where the reform put it, on the layout turned by 120 degrees (5971: from plot to plot; the rule before it aimed at the
    // target's figures, 120.185 here); a figure within reform_min_move (1 unit) of its new place does not go there
    CHECK(standOn(f.on, f.a, turned(f.a, 2 * kSixth), 2.0));
    size_t mine = 0;
    for (auto& t : f.on.turns)
        if (t.player == 0) {
            ++mine;
            CHECK_NEAR(degrees(t.turn), 120.0, 0.05);
        }
    CHECK_EQ(mine, 1u);
    CHECK_NEAR(degrees(ownTurn(play(f.in, f.a, f.d, nearestSlots()).on, 0)), degrees(aimTurn(f.a, f.d)), 0.05);   // 5971 off
    CHECK(standOn(f.on, f.a, turned(f.a, ownTurn(f.on, 0)), 1.0 + 1e-6));   // by its own turn only the minimum move is left
    CHECK_EQ(std::count_if(f.on.homes.begin(), f.on.homes.end(), [](const HomePlace& h) { return h.player == 0; }), 12);
    // the figures were crossed by the reform: without the pairing they would walk to other places after the end
    const double drift = driftAfterEnd(f, f.on, f.a);
    std::printf("5591 T1: walkers %d (off %d), end %.3f (off %.3f), after the end %.3f units\n", walkers(f.on, 0), walkers(f.off, 0),
                f.on.end, f.off.end, drift);
    CHECK(drift <= 1.0 + 1e-6);   // the figures the reform left within reform_min_move of their place; the others: the next check
    int moved = 0;
    for (auto& s : f.on.steps) moved += s.player == 0 && s.state == FigState::Reform && s.code == 1400;
    if (moved >= 12) CHECK(drift <= 0.05);
}

// T2. w215u's Tank in a melee, turned 60 degrees, nobody lost: it stays [L: simulation 2]
C5R_TEST(a_tank_that_turned_and_lost_nobody_stays) {
    const Fight f = play(melee(0, damageFor(2, 1)), unitAt(0, 1, shooter(3, 1), kTank, firstOf(3), 0, 0, kYaw30),
                         unitAt(63, 2, shooter(2), kTankFoe, firstOf(2), 64, 0, kYaw30));
    CHECK_EQ(f.on.attacker.died, 0u);
    CHECK_EQ(hitsOf(f.on), hitsOf(f.off));
    CHECK_EQ(walkers(f.on, 0), 0);
    CHECK(walkers(f.off, 0) > 0);
    CHECK(standOn(f.on, f.a, turned(f.a, kSixth), 2.0));
}

// T3. w215u's Rifleman with three deaths: the eleven end on the layout they re-laid (stock: 24 of 24 survivors of three
// such fights on places 0 .. m-1 [L]; which places this test cannot tell: T3b, T3c)
C5R_TEST(riflemen_with_deaths_close_up_in_the_line_they_shot_from) {
    const Fight f = play(melee(damageFor(14, 11), damageFor(14, 11)), unitAt(0, 1, shooter(14, 1), kRifle, firstOf(14), 0, 0, kYaw30),
                         unitAt(63, 2, shooter(14), kRifleFoe, firstOf(14), 64, 0, kYaw30));
    CHECK_EQ(f.on.attacker.died, 3u);
    CHECK_EQ(hitsOf(f.on), hitsOf(f.off));
    CHECK_NEAR(degrees(ownTurn(f.on, 0)), 60.0, 0.05);   // the aim, then the places of that turn, then stock's places
    CHECK_NEAR(degrees(ownTurn(play(f.in, f.a, f.d, nearestSlots()).on, 0)), degrees(aimTurn(f.a, f.d)), 0.05);   // 5971 off: 58.513
    CHECK(standOn(f.on, f.a, turned(f.a, ownTurn(f.on, 0)), 1.0 + 1e-6));
    CHECK(standOn(f.on, f.a, turned(f.a, kSixth), 2.0));
    CHECK(!standOn(f.off, f.a, turned(f.a, kSixth), 2.0));
    CHECK(driftAfterEnd(f, f.on, f.a) <= 1.0 + 1e-6);
}

// T3b. An input the game does not make: a unit that starts with gaps (a hurt unit's figures are 0 .. n-1 again before its next
// fight). A guard for the choice of places in the code: 0 .. 6 again, not the survivors' own. In T3 the last figures fall
// (DeathPick::LastFirst), so there the survivors' own places are the same set.
C5R_TEST(riflemen_with_gaps_take_the_first_places_of_the_line_they_shot_from) {
    const Fight f = play(melee(damageFor(14, 7), damageFor(14, 11)),
                         unitAt(0, 1, shooter(14, 1), kRifle, {0, 1, 3, 4, 6, 7, 9, 10, 12, 13}, 0, 0, kYaw30),
                         unitAt(63, 2, shooter(14), kRifleFoe, firstOf(14), 64, 0, kYaw30));
    CHECK_EQ(f.on.attacker.died, 3u);
    CHECK_EQ(hitsOf(f.on), hitsOf(f.off));
    CHECK(!f.on.at_limit);
    CHECK_EQ(static_cast<int>(alive(f.on, f.a).back()), 9);   // a survivor whose own place is none of 0 .. 6
    CHECK_NEAR(degrees(ownTurn(f.on, 0)), 60.0, 0.05);   // without a turn the line below would hold on main too
    CHECK_NEAR(degrees(ownTurn(play(f.in, f.a, f.d, nearestSlots()).on, 0)), degrees(aimTurn(f.a, f.d)), 0.05);   // 5971 off
    CHECK(standOn(f.on, f.a, turned(f.a, ownTurn(f.on, 0)), 1.0 + 1e-6));
    CHECK(!standOn(f.off, f.a, turned(f.a, kSixth), 2.0));
    CHECK(driftAfterEnd(f, f.on, f.a) <= 1.0 + 1e-6);
}

// T3c. The case the game can make: riders attack riders that re-lay as defenders, and the figures on their paths fall, not the last
// ones (decideSlots). The survivors take the places 0 .. m-1 of the re-laid layout. No stock record of such a fight.
C5R_TEST(riders_that_relaid_and_lost_a_middle_figure_close_up) {
    size_t gaps = 0, fights = 0;
    for (int k = 1; k <= 5; ++k)
        for (uint32_t dead = 1; dead <= 3; ++dead)
            for (uint32_t lost = 0; lost <= 1; ++lost) {
                const double yaw = kYaw30 + kPi - k * kSixth, by = yaw - kYaw30;   // the attack goes east along yaw 30
                Points lay;
                for (auto& p : kRiders)
                    lay.push_back(std::make_pair(std::cos(by) * p.first - std::sin(by) * p.second,
                                                 std::sin(by) * p.first + std::cos(by) * p.second));
                double dx = 0, dy = 0;
                plotAt(0, dx, dy);
                CombatMemberArt mask2 = rider(5);
                mask2.motion.reform = 2;
                const Fight f = play(melee(damageFor(5, 5 - lost), damageFor(5, 5 - dead)),
                                     unitAt(0, 1, mask2, kRiders, firstOf(5), 0, 0, kYaw30),
                                     unitAt(63, 2, mask2, lay, firstOf(5), dx, dy, yaw));
                const std::string what = "turn " + std::to_string(k) + ", " + std::to_string(dead) + " dead, attacker " + std::to_string(lost);
                ++fights;
                CHECK_EQ(f.on.defender.died, dead);
                CHECK_EQ(hitsOf(f.on), hitsOf(f.off));
                if (f.on.at_limit) c5r::test::fail(__FILE__, __LINE__, what + ": at the limit");
                const std::vector<uint16_t> v = alive(f.on, f.d);
                bool gap = false;
                for (uint16_t i : v) gap = gap || i >= v.size();
                gaps += gap;
                if (!(std::fabs(ownTurn(f.on, 63)) > 0.05)) c5r::test::fail(__FILE__, __LINE__, what + ": no turn");
                if (!standOn(f.on, f.d, turned(f.d, ownTurn(f.on, 63)), 1.0 + 1e-6))
                    c5r::test::fail(__FILE__, __LINE__, what + (gap ? " (a gap)" : "") + ": not on the first places of the re-laid layout");
                const double drift = driftAfterEnd(f, f.on, f.d);
                if (!(drift <= 1.0 + 1e-6)) c5r::test::fail(__FILE__, __LINE__, what + ": goes " + std::to_string(drift) + " after the end");
            }
    std::printf("5591 T3c: %zu fights, %zu with a survivor whose own place is none of 0 .. m-1\n", fights, gaps);
    CHECK(gaps >= 1);   // else it tests no more than T3
}

// T4 and T5. The target of a ranged attack turns to the shooter: in line by a whole facing, off the line by the exact bearing, with
// and without a death [L: 30 of 30]. Main leaves it on its start slots.
C5R_TEST(the_target_of_a_ranged_attack_turns_to_the_shooter) {
    for (int off_line = 0; off_line < 2; ++off_line)
        for (int k = 1; k <= 5; ++k)
            for (uint32_t dead : {0u, 3u}) {
                const std::string what = std::string(off_line ? "off the line" : "in line") + ", turn " + std::to_string(k) + ", " +
                                         std::to_string(dead) + " dead";
                // two plots away in line; else the plot beside that line, 30 degrees off it
                const double b = kYaw30 + k * kSixth + (off_line ? kSixth / 2 : 0), r = off_line ? 64 * std::sqrt(3.0) : 128;
                const CombatUnitFigures d = unitAt(63, 2, soldier("S", 12), kSpears, firstOf(12), 0, 0, kYaw30);
                const CombatUnitFigures a = unitAt(0, 1, shooter(12), kSpears, firstOf(12), r * std::sin(b), -r * std::cos(b),
                                                   b + kPi);   // it faces its target: no turn of its own
                const Fight f = play(ranged(dead ? damageFor(12, 12 - dead) : 1), a, d);
                CHECK_EQ(f.on.defender.died, dead);
                CHECK_EQ(hitsOf(f.on), hitsOf(f.off));
                const double turn = std::remainder(b - kYaw30, 2 * kPi);
                if (!standOn(f.on, f.d, turned(f.d, turn), 1.0 + 1e-6))
                    c5r::test::fail(__FILE__, __LINE__, what + ": not on the turned places");
                CHECK(!standOn(f.off, f.d, turned(f.d, turn), 1.0 + 1e-6));
                size_t mine = 0;
                for (auto& t : f.on.turns)
                    if (t.player == 63) {
                        ++mine;
                        CHECK_NEAR(std::remainder(t.turn - turn, 2 * kPi), 0.0, 1e-5);
                    }
                CHECK_EQ(mine, 1u);
                CHECK(driftAfterEnd(f, f.on, f.d) <= 1.0 + 1e-6);
            }
}

// T6. Machine guns that stood turned away in a melee and lost nobody stay as they stand [C 18.137; no record]; with a death they
// walk to the turned slots as on main. The same for a target of a ranged attack that can shoot.
C5R_TEST(a_side_that_can_shoot_and_lost_nobody_stays) {
    for (int k = 1; k <= 5; ++k) {
        double dx = 0, dy = 0;
        plotAt(k, dx, dy);
        const CombatUnitFigures gun = unitAt(63, 2, shooter(3), kTank, firstOf(3), 0, 0, kYaw30);
        const CombatUnitFigures foe = unitAt(0, 1, shooter(12), kSpears, firstOf(12), dx, dy, kYaw30 + k * kSixth + kPi);
        for (bool shotAt : {false, true}) {
            const CombatInput unhurt = shotAt ? ranged(4) : melee(damageFor(12, 10), 4);   // 4 of 100: none of three figures falls
            const Fight f = play(unhurt, foe, gun);
            CHECK_EQ(f.on.defender.died, 0u);
            CHECK_EQ(hitsOf(f.on), hitsOf(f.off));
            CHECK_EQ(walkers(f.on, 63), 0);
            CHECK(standOn(f.on, f.d, turned(f.d, 0), 1.0));
            for (auto& t : f.on.turns) CHECK(t.player != 63);
            CHECK(driftAfterEnd(f, f.on, f.d) <= 0.05);
            CHECK(f.on.end <= f.off.end + 1e-9);
            if (!shotAt) CHECK(walkers(f.off, 63) > 0);
        }
        const Fight f = play(melee(damageFor(12, 10), damageFor(3, 2)), foe, gun);
        CHECK_EQ(f.on.defender.died, 1u);
        CHECK(whole(f.on) == whole(f.off));
        // a gun hurt before: one of its three stands, and 59 -> 63 damage fells nobody
        const CombatUnitFigures last = unitAt(63, 2, shooter(3), kTank, firstOf(1), 0, 0, kYaw30);
        const Fight g = play(melee(damageFor(12, 10), 63), foe, last);
        CHECK_EQ(g.on.defender.died, 0u);
        CHECK_EQ(hitsOf(g.on), hitsOf(g.off));
        CHECK(walkers(g.on, 63) == 0 && walkers(g.off, 63) == 1);
        CHECK(driftAfterEnd(g, g.on, g.d) <= 0.05);
    }
}

// A unit that a ranged fight off the line left between two facings, now in a melee with a neighbour: it ends turned to its
// opponent, not by a whole facing beside it (not in the brief; the kept exact heading brings such starts).
C5R_TEST(a_melee_from_a_heading_between_two_facings_ends_face_to_face) {
    for (int k = 0; k <= 5; ++k) {
        double dx = 0, dy = 0;
        plotAt(k, dx, dy);
        for (double by : {kSixth / 2, -kSixth / 3}) {
            const double yaw = kYaw30 + by, want = std::remainder(k * kSixth - by, 2 * kPi);
            Points lay;
            for (auto& p : kSpears)
                lay.push_back(std::make_pair(std::cos(by) * p.first - std::sin(by) * p.second,
                                             std::sin(by) * p.first + std::cos(by) * p.second));
            const CombatUnitFigures d = unitAt(63, 2, soldier("S", 12), lay, firstOf(12), 0, 0, yaw);
            const CombatUnitFigures a = unitAt(0, 1, soldier("A", 12), kSpears, firstOf(12), dx, dy, kYaw30 + k * kSixth + kPi);
            const Fight f = play(melee(damageFor(12, 10), damageFor(12, 9)), a, d);
            CHECK_EQ(hitsOf(f.on), hitsOf(f.off));
            for (auto& t : f.on.turns)
                if (t.player == 63) CHECK_NEAR(std::remainder(t.turn - want, 2 * kPi), 0.0, 1e-5);
            CHECK(std::any_of(f.on.turns.begin(), f.on.turns.end(), [](const HomeTurn& t) { return t.player == 63; }));
        }
    }
}

// T7 (the target). A shooter less than 0.05 radians beside the target's own heading does not turn it; one a little more does, by
// that angle; one a little beside another facing turns it by the whole facing.
C5R_TEST(a_target_turns_by_a_whole_facing_when_the_shooter_is_that_near_to_it) {
    for (int k = 0; k <= 5; ++k)
        for (double by : {0.0, 0.04, -0.04, 0.06, -0.06}) {
            const double b = kYaw30 + k * kSixth + by;
            const CombatUnitFigures d = unitAt(63, 2, soldier("S", 12), kSpears, firstOf(12), 0, 0, kYaw30);
            const CombatUnitFigures a =
                unitAt(0, 1, shooter(12), kSpears, firstOf(12), 128 * std::sin(b), -128 * std::cos(b), b + kPi);
            const Fight f = play(ranged(damageFor(12, 9)), a, d);
            const double want = std::remainder(std::fabs(by) > 0.05 ? b - kYaw30 : k * kSixth, 2 * kPi);
            if (want == 0) {
                CHECK(whole(f.on) == whole(f.off));
                continue;
            }
            CHECK(f.on.turns.size() == 1);
            if (f.on.turns.size() == 1) CHECK_NEAR(std::remainder(f.on.turns[0].turn - want, 2 * kPi), 0.0, 1e-5);
        }
}

// T7 (the re-laid side). No difference by a byte: a side that faces its opponent already (a turn of 0.05 radians or less), a fight
// in which nobody re-lays, a city, a ship or an aircraft on either side. A turn a little above 0.05 is one.
C5R_TEST(a_relaid_side_that_faced_its_opponent_and_a_city_a_ship_an_aircraft_are_as_before) {
    // a one-figure opponent stands on its root, so the reform's angle is exact
    const Points one = {{0, 0}};
    auto at = [&](double turn) {
        const double b = kYaw30 + turn;
        return play(ranged(100), unitAt(0, 1, shooter(12, 1), kSpears, firstOf(12), 0, 0, kYaw30),
                    unitAt(63, 2, soldier("S", 1), one, firstOf(1), 64 * std::sin(b), -64 * std::cos(b), kYaw30));
    };
    for (double turn : {0.0, 0.04, -0.04}) {
        const Fight f = at(turn);
        CHECK(whole(f.on) == whole(f.off));
    }
    for (double turn : {0.06, -0.06}) {
        const Fight f = at(turn);
        CHECK(whole(f.on) != whole(f.off));
        CHECK_EQ(walkers(f.on, 0), 0);
    }
    double dx = 0, dy = 0;
    plotAt(2, dx, dy);
    const CombatUnitFigures archer = unitAt(0, 1, shooter(12, 1), kSpears, firstOf(12), 0, 0, kYaw30);
    const CombatUnitFigures foe = unitAt(63, 2, soldier("S", 12), kSpears, firstOf(12), dx, dy, kYaw30);
    auto domain = [](CombatUnitFigures u, const char* d) {
        for (auto& m : u.members) m.domain = d;
        return u;
    };
    for (const char* d : {"Sea", "Air"}) {
        const Fight f = play(ranged(30), domain(archer, d), foe), g = play(ranged(30), archer, domain(foe, d));
        CHECK(whole(f.on) == whole(f.off));
        CHECK(whole(g.on) == whole(g.off));
    }
    {
        CombatUnitFigures town;
        town.has_centre = true;
        town.centre_x = static_cast<float>(dx);
        town.centre_y = static_cast<float>(dy);
        CombatInput in = ranged(30);
        in.kind = kCombatKindCity;
        in.defender.unit = -1;
        in.defender.city = 7;
        const Fight f = play(in, archer, town);
        CHECK(whole(f.on) == whole(f.off));
    }
    const Fight none = play(ranged(30), unitAt(0, 1, shooter(12), kSpears, firstOf(12), 0, 0, kYaw30),
                            unitAt(63, 2, soldier("S", 12), kSpears, firstOf(12), dx, dy, kYaw30 + 5 * kSixth));   // face to face
    CHECK(whole(none.on) == whole(none.off));
}

C5R_TEST_MAIN
