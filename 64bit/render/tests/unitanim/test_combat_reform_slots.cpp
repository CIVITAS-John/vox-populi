// render/tests/unitanim/test_combat_reform_slots.cpp - ticket 5971 (unit-combat-server.md 18.151): a side that re-lays itself before
// the fight turns from its plot to the opponent's plot, and its figures take the new slots by stock's pairing.
// Failing first: a line that ends in "5971-knob" names the switch or the tolerance; without those lines the file builds against main
// and fails.
#include "combat_shape_kit.h"

using namespace shape_test;

namespace {

const double kSixth = kPi / 3.0;
// Recorded reforms [L]: the figures' starts about their plot's centre, the unit's facing (yaw 30 + 60 facing), the turn of the
// re-lay in degrees, and the slot of the start layout each figure ran to (render/evidence/0042/5971/stock5971.py).
struct Recorded {
    const char* name;
    int facing, turn;
    Points at;
    std::vector<int> slot;
};
const std::vector<Recorded>& recorded() {
    static const std::vector<Recorded> v = {
        {"5591 sim 12", 0, 120,
         {{6.64, -6.10}, {-2.29, -7.97}, {14.28, 0.50}, {-8.99, -13.45}, {22.77, 8.83}, {-18.19, -16.84}, {1.72, 4.48}, {-6.69, -0.29},
          {6.89, 11.80}, {-13.57, -2.15}, {16.10, 19.45}, {-23.78, -6.70}},
         {11, 9, 5, 6, 3, 8, 2, 7, 1, 4, 0, 10}},
        {"5591 sim 16", 0, -120,
         {{6.54, -5.51}, {1.10, -7.54}, {15.20, 2.72}, {-8.35, -13.13}, {22.20, 4.86}, {-17.98, -13.24}, {2.22, 4.12}, {-6.27, -0.49},
          {10.61, 11.01}, {-13.97, -4.04}, {15.19, 18.00}, {-22.53, -3.50}},
         {8, 10, 6, 2, 7, 4, 3, 9, 5, 1, 11, 0}},
        {"w210 sim 4", 0, 120,
         {{9.94, -7.52}, {2.29, -13.08}, {19.55, -0.56}, {-8.77, -16.01}, {5.34, 2.14}, {-4.88, -3.85}, {12.98, 9.26}, {-13.62, -7.75},
          {0.02, 12.39}, {-10.31, 5.82}, {8.40, 18.06}, {-20.66, 2.56}},
         {7, 11, 3, 9, 5, 4, 1, 8, 2, 6, 0, 10}},
        // hurt units: 10, 7, 10, 10 and 8 of 12 figures stand and share the slots 0 .. m-1
        {"5994 sim 2", 1, 60,
         {{12.23, 4.76}, {11.19, -6.08}, {10.20, 16.20}, {10.37, -16.86}, {0.49, 6.43}, {1.14, -6.18}, {-0.36, 16.26}, {-0.39, -17.07},
          {-10.61, 4.84}, {-9.93, -5.04}},
         {5, 3, 0, 7, 4, 8, 1, 9, 2, 6}},
        {"5994 sim 3", 4, -120,
         {{-12.35, -4.62}, {-11.31, 6.22}, {-10.32, -16.06}, {-10.49, 17.00}, {-0.61, -6.29}, {-1.26, 6.32}, {0.24, -16.12}},
         {6, 0, 4, 2, 3, 1, 5}},
        {"5994 sim 4", 2, -60,
         {{2.02, 13.06}, {10.89, 6.74}, {-8.90, 17.03}, {19.81, 0.64}, {-5.30, 3.74}, {5.95, -2.01}, {-14.23, 7.91}, {14.61, -8.78},
          {-9.47, -6.67}, {-0.58, -11.02}},
         {2, 6, 8, 1, 4, 0, 9, 3, 5, 7}},
        {"5994 sim 6", 5, -120,
         {{-2.15, -12.92}, {-11.02, -6.60}, {8.78, -16.89}, {-19.94, -0.50}, {5.17, -3.59}, {-6.08, 2.16}, {14.11, -7.76}, {-14.74, 8.92},
          {9.34, 6.82}, {0.45, 11.17}},
         {8, 6, 9, 2, 5, 4, 7, 0, 3, 1}},
        {"5994 sim 9", 4, -60,
         {{-12.36, -4.62}, {-11.32, 6.22}, {-10.33, -16.06}, {-10.49, 17.00}, {-0.62, -6.29}, {-1.26, 6.32}, {0.23, -16.12}, {0.26, 17.21}},
         {2, 0, 6, 1, 5, 7, 4, 3}}};
    return v;
}
CombatMemberArt spear(int n, int reform) {
    CombatMemberArt m = soldier("S", n);
    m.motion.reform = reform;   // ReformBeforeCombat: 1 attacking, 2 defending
    return m;
}
CombatParams off() {   // main's rule
    CombatParams p;
    p.reform_stock_slots = false;   // 5971-knob
    return p;
}
CombatResult play(const CombatUnitFigures& a, const CombatUnitFigures& d, const CombatParams& p, const CombatInput& in = melee(1, 1)) {
    Clips c;
    const CombatResult r = choreograph(in, a, d, c, p);
    if (!r.status.ok()) c5r::test::fail(__FILE__, __LINE__, "choreograph: " + r.status.text);
    return r;
}
std::string whole(const CombatResult& r) {
    std::ostringstream o;
    o.precision(9);
    o << dump(r);
    for (auto& t : r.turns) o << "|" << t.player << "," << t.yaw0 << "," << t.turn;
    for (auto& e : r.events) o << "|" << e.time;
    return o.str();
}
// where the reform puts each standing figure: the first move from its Reform step on (on a city it starts a little later), else its start
Points relaid(const CombatResult& r, const CombatUnitFigures& u, int* runs = nullptr) {
    Points p;
    for (size_t i = 0; i < u.standing.size(); ++i) {
        p.push_back(std::make_pair(u.x[i], u.y[i]));
        for (auto& s : r.steps)
            if (s.player == u.player && s.figure == u.standing[i] && s.state == FigState::Reform)
                for (auto& m : r.moves)
                    if (!m.turn && m.player == u.player && m.figure == s.figure && m.t0 >= s.time) {
                        p.back() = std::make_pair(m.x1, m.y1);
                        if (runs) ++*runs;
                        break;
                    }
    }
    return p;
}
Points turnedAbout(const Points& at, double cx, double cy, double turn) {
    Points p;
    const double c = std::cos(turn), s = std::sin(turn);
    for (auto& q : at) p.push_back(std::make_pair(cx + c * q.first - s * q.second, cy + s * q.first + c * q.second));
    return p;
}
// each figure on the slot named for it, within `limit`; one that had 1 unit or less to go (reform_min_move) may stand
size_t onSlots(const Points& at, const Points& start, const Points& slots, const std::vector<int>& want, double limit) {
    size_t n = 0;
    for (size_t i = 0; i < at.size(); ++i) {
        const std::pair<double, double>& w = slots[want[i]];
        const bool stays = at[i] == start[i] && dist(start[i].first, start[i].second, w.first, w.second) <= 1.0 + limit;
        n += stays || dist(at[i].first, at[i].second, w.first, w.second) <= limit;
    }
    return n;
}
// the slots by number: the nearest slot of the exact layout to each figure's place
std::vector<int> pairing(const Points& at, const Points& slots) {
    std::vector<int> v;
    for (auto& p : at) {
        int best = 0;
        for (size_t j = 1; j < slots.size(); ++j)
            if (dist(p.first, p.second, slots[j].first, slots[j].second) < dist(p.first, p.second, slots[best].first, slots[best].second))
                best = static_cast<int>(j);
        v.push_back(best);
    }
    return v;
}
Points started(const CombatUnitFigures& u) {
    Points p;
    for (size_t i = 0; i < u.x.size(); ++i) p.push_back(std::make_pair(u.x[i], u.y[i]));
    return p;
}

// 5528's pairByShape as it was before 5971: the walk home reads it with tie 0, which must stay it bit for bit
std::vector<int> before5971(const Points& figures, const Points& slots) {
    const size_t n = figures.size();
    if (n == 0 || slots.size() != n) return std::vector<int>();
    Points set[2] = {figures, slots};
    for (Points& s : set) {
        double lx = s[0].first, hx = lx, ly = s[0].second, hy = ly;
        for (auto& p : s) {
            lx = std::min(lx, p.first);
            hx = std::max(hx, p.first);
            ly = std::min(ly, p.second);
            hy = std::max(hy, p.second);
        }
        for (auto& p : s) {
            p.first -= (lx + hx) / 2;
            p.second -= (ly + hy) / 2;
        }
    }
    struct Point {
        double d;
        int side, i;
    };
    std::vector<Point> all;
    for (int side = 0; side < 2; ++side)
        for (size_t i = 0; i < n; ++i)
            all.push_back({set[side][i].first * set[side][i].first + set[side][i].second * set[side][i].second, side, static_cast<int>(i)});
    std::stable_sort(all.begin(), all.end(), [](const Point& a, const Point& b) { return a.d > b.d; });
    std::vector<int> mate[2] = {std::vector<int>(n, -1), std::vector<int>(n, -1)};
    for (const Point& a : all) {
        if (mate[a.side][a.i] >= 0) continue;
        int best = -1;
        double bd = 0;
        for (size_t j = 0; j < n; ++j) {
            if (mate[1 - a.side][j] >= 0) continue;
            const double dx = set[1 - a.side][j].first - set[a.side][a.i].first, dy = set[1 - a.side][j].second - set[a.side][a.i].second;
            const double d = dx * dx + dy * dy;
            if (best < 0 || d < bd) {
                best = static_cast<int>(j);
                bd = d;
            }
        }
        mate[a.side][a.i] = best;
        mate[1 - a.side][best] = a.i;
    }
    return mate[0];
}

}  // namespace

// T1. Eight recorded reforms: every figure on the slot stock gave it, on the layout turned from plot to plot. The opponent's
// figures lie beside their plot's centre, as a real formation's do.
C5R_TEST(a_reform_runs_every_figure_to_stock_s_slot) {
    size_t right = 0, before = 0, all = 0;
    for (const Recorded& k : recorded()) {
        const int n = static_cast<int>(k.at.size());
        const double yaw = kYaw30 + k.facing * kSixth, b = yaw + k.turn * kPi / 180.0;
        const CombatUnitFigures a = unitAt(0, 1, spear(n, 1), k.at, firstOf(n), 0, 0, yaw);
        const CombatUnitFigures d = unitAt(63, 2, spear(12, 0), kSpears, firstOf(12), 64 * std::sin(b), -64 * std::cos(b), kYaw30);
        const Points slots = turnedAbout(k.at, 0, 0, k.turn * kPi / 180.0);
        const CombatResult on = play(a, d, CombatParams()), was = play(a, d, off());
        const size_t good = onSlots(relaid(on, a), started(a), slots, k.slot, 0.01);
        all += k.at.size();
        right += good;
        before += onSlots(relaid(was, a), started(a), slots, k.slot, 2.0);
        if (good != k.at.size()) c5r::test::fail(__FILE__, __LINE__, std::string(k.name) + ": " + std::to_string(good) + " figures on stock's slots");
    }
    std::printf("5971 T1: %zu of %zu figures on stock's slot (off, within 2 units: %zu)\n", right, all, before);
    CHECK(before < all);
}

// T2. Riders that re-lay as defenders (ReformBeforeCombat 2), every turn: 5591's recorded slots of the same shape and turn. At 240
// degrees two points lie 0.010 units apart in their distance and stock tells them apart: a tolerance of 0.01 fails here.
C5R_TEST(defending_riders_take_the_slots_of_their_shape) {
    for (int k = 1; k <= 5; ++k) {
        double dx = 0, dy = 0;
        plotAt(k, dx, dy);
        CombatMemberArt m = rider(5);
        m.motion.reform = 2;
        const CombatUnitFigures d = unitAt(63, 2, m, kRiders, firstOf(5), 0, 0, kYaw30);
        const CombatUnitFigures a = unitAt(0, 1, spear(12, 0), kSpears, firstOf(12), dx, dy, kYaw30 + k * kSixth + kPi);
        const std::vector<int> want(kStock5591[k], kStock5591[k] + 5);
        const size_t good = onSlots(relaid(play(a, d, CombatParams()), d), started(d), turnedAbout(kRiders, 0, 0, k * kSixth), want, 0.01);
        if (good != 5) c5r::test::fail(__FILE__, __LINE__, "turn " + std::to_string(k) + ": " + std::to_string(good) + " of 5");
    }
}

// T3. The aim: the opponent's root. An opponent without a root: the centre of its figures, as before. A city: its centre, as before.
C5R_TEST(a_reform_turns_from_plot_to_plot) {
    double before = 0;
    for (int k = 1; k <= 5; ++k) {
        double dx = 0, dy = 0;
        plotAt(k, dx, dy);
        const CombatUnitFigures a = unitAt(0, 1, spear(12, 1), kSpears, firstOf(12), 0, 0, kYaw30);
        CombatUnitFigures d = unitAt(63, 2, spear(12, 0), kSpears, firstOf(12), dx, dy, kYaw30);
        auto off_by = [&](const CombatResult& r, double turn) {   // the farthest figure from its nearest place of the layout turned so
            int runs = 0;
            const Points slots = turnedAbout(kSpears, 0, 0, turn), at = relaid(r, a, &runs);
            CHECK(runs >= 6);
            const std::vector<int> p = pairing(at, slots);
            double w = 0;
            for (size_t i = 0; i < at.size(); ++i)
                if (at[i] != started(a)[i]) w = std::max(w, dist(at[i].first, at[i].second, slots[p[i]].first, slots[p[i]].second));
            return w;
        };
        CHECK(off_by(play(a, d, CombatParams()), k * kSixth) <= 0.01);
        before = std::max(before, off_by(play(a, d, off()), k * kSixth));
        double mx = 0, my = 0;
        for (size_t i = 0; i < 12; ++i) {
            mx += d.x[i] / 12.0;
            my += d.y[i] / 12.0;
        }
        d.has_centre = false;
        CHECK(off_by(play(a, d, CombatParams()), std::atan2(mx, -my) - kYaw30) <= 0.01);
        CombatUnitFigures town;
        town.has_centre = true;
        town.centre_x = static_cast<float>(dx);
        town.centre_y = static_cast<float>(dy);
        CombatInput in = melee(1, 1);
        in.kind = kCombatKindCity;
        in.defender.unit = -1;
        in.defender.city = 7;
        CHECK(off_by(play(a, town, CombatParams(), in), k * kSixth) <= 0.01);
        CHECK(off_by(play(a, town, off(), in), k * kSixth) <= 0.01);
    }
    CHECK(before > 0.05);
}

// T4. Points equally far out: the same fight pairs the same wherever it stands on the map, over the seam too. A ranged attack off the
// line turns by an odd multiple of 30 degrees; at 90 degrees these two recorded layouts have points that only the rounding of the
// world places tells apart. Roots: both edge columns of a Tiny map, the plot beyond its seam, the map's centre, a Huge map's.
C5R_TEST(a_tie_is_not_left_to_the_rounding_of_the_place) {
    const double roots[][2] = {{1760, 208.48}, {-1760, 208.48}, {1824, 208.48}, {0, 0}, {4064, -1500}, {-32, 55.42}};
    int layouts = 0, split = 0;
    for (const Recorded& k : recorded()) {
        const int n = static_cast<int>(k.at.size());
        for (int half = -5; half <= 6; ++half) {
            const double yaw = kYaw30 + k.facing * kSixth, turn = half * kSixth / 2, b = yaw + turn;
            std::set<std::vector<int>> on, exact;
            for (auto& o : roots) {
                const CombatUnitFigures a = unitAt(0, 1, spear(n, 1), k.at, firstOf(n), o[0], o[1], yaw);
                const CombatUnitFigures d = unitAt(63, 2, spear(12, 0), kSpears, firstOf(12), o[0] + 111 * std::sin(b), o[1] - 111 * std::cos(b), kYaw30);
                const Points slots = turnedAbout(k.at, a.centre_x, a.centre_y, turn);
                on.insert(pairing(relaid(play(a, d, CombatParams()), a), slots));
                Points to;   // as the core has them: floats
                for (auto& p : slots) to.push_back(std::make_pair(static_cast<float>(p.first), static_cast<float>(p.second)));
                exact.insert(pairByShape(started(a), to));   // 5528's order, no tolerance
            }
            ++layouts;
            split += exact.size() > 1;
            if (on.size() != 1) c5r::test::fail(__FILE__, __LINE__, std::string(k.name) + ", turn " + std::to_string(30 * half) + ": " + std::to_string(on.size()) + " pairings");
        }
    }
    std::printf("5971 T4: %d layouts and turns, %d pair differently by place without the tolerance\n", layouts, split);
    CHECK(split >= 1);   // else it tests nothing
    // the order in a tie: a point of the figures before one of the slots, then the lower index; a square turned by 45 degrees
    const Points square = {{5, 0}, {0, 5}, {-5, 0}, {0, -5}};
    const Points to = turnedAbout(square, 1000, 2000, kPi / 4);
    const std::vector<int> first = {0, 1, 2, 3};
    CHECK(pairByShape(square, to, kPairTie) == first);   // 5971-knob
    Points shaken = to;
    for (size_t i = 0; i < 4; ++i) shaken[i].first += (i % 2 ? 1 : -1) * 0.0003;
    CHECK(pairByShape(square, shaken, kPairTie) == first);   // 5971-knob
}

// T5. The walk home's pairing (5528) is the old one bit for bit: random layouts, lattices full of ties, turned lattices.
C5R_TEST(the_walk_home_s_pairing_is_unchanged) {
    uint32_t s = 5971;
    auto next = [&](int n) {
        s = s * 1664525u + 1013904223u;
        return static_cast<int>((s >> 8) % static_cast<uint32_t>(n));
    };
    size_t bad = 0;
    for (int c = 0; c < 20000; ++c) {
        const int n = 1 + next(14), kind = c % 3;
        Points a, b;
        for (int i = 0; i < n; ++i) {
            a.push_back(kind ? std::make_pair(8.0 * next(5), 8.0 * next(5)) : std::make_pair(next(6000) / 100.0, next(6000) / 100.0));
            b.push_back(kind ? std::make_pair(8.0 * next(5), 8.0 * next(5)) : std::make_pair(next(6000) / 100.0, next(6000) / 100.0));
        }
        if (kind == 2) b = turnedAbout(a, 1760, 208.48, (next(12) - 5) * kSixth / 2);
        bad += pairByShape(a, b) != before5971(a, b);
    }
    CHECK_EQ(bad, 0u);
}

// T6. A fight in which nobody re-lays, and a re-lay by nothing (the side faces its opponent, whose figures stand about their root).
C5R_TEST(a_fight_without_a_reform_is_as_before) {
    for (int k = 0; k <= 5; ++k) {
        double dx = 0, dy = 0;
        plotAt(k, dx, dy);
        const CombatUnitFigures d = unitAt(63, 2, spear(12, 1), kSpears, firstOf(12), dx, dy, kYaw30);   // 1: attacking only
        const CombatUnitFigures a = unitAt(0, 1, spear(12, 2), kSpears, firstOf(12), 0, 0, kYaw30);
        for (int dead : {1, 6, 12}) {
            const CombatInput in = melee(damageFor(12, 11), damageFor(12, 12 - dead));
            CHECK(whole(play(a, d, CombatParams(), in)) == whole(play(a, d, off(), in)));
        }
    }
    const Points one = {{0, 0}};
    const CombatUnitFigures a = unitAt(0, 1, spear(12, 1), kSpears, firstOf(12), 0, 0, kYaw30);
    const CombatUnitFigures d = unitAt(63, 2, spear(1, 0), one, firstOf(1), 32, -64 * std::cos(kYaw30), kYaw30);
    CHECK(whole(play(a, d, CombatParams())) == whole(play(a, d, off())));
}

C5R_TEST_MAIN
