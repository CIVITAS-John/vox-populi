// render/tests/unitanim/combat_shape_kit.h - ticket 5528: the units, layouts, clips and readers that test_combat_shape.cpp and
// test_combat_shape_units.cpp share (moved out of the first, unchanged). The recorded geometry: 5591's fights [L].
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "anim_testkit.h"
#include "c5r/unitanim/combat.h"
#include "c5r/unitanim/motion.h"
#include "c5r/units/placement.h"

namespace shape_test {

using namespace anim_test;

const double kPi = 3.14159265358979323846, kYaw30 = kPi / 6.0;
typedef std::vector<std::pair<double, double>> Points;

inline std::set<std::string> words(const std::string& s) {
    std::set<std::string> w;
    std::istringstream in(s);
    std::string x;
    while (in >> x) w.insert(x);
    return w;
}
// test_combat.cpp's soldier (count n) and rider (a VP knight's shape: RunCharge, no AttackCharge, RushAttackFormation)
inline CombatMemberArt soldier(const std::string& name, int n) {
    CombatMemberArt m;
    m.member = name;
    m.count = n;
    m.domain = "Land";
    m.enable = words("Idle Attack RunCharge AttackCity Bombard Death BombardDefend Run Fortify CombatReady Walk AttackCharge");
    m.victory = true;
    m.weapons.push_back(CombatWeapon());
    CombatWeapon torch;
    torch.projectile = true;
    torch.vs_city = true;
    torch.flight = 0.4f;
    m.weapons.push_back(torch);
    return m;
}
inline CombatMemberArt rider(int n) {
    CombatMemberArt m = soldier("K", n);
    m.enable.erase("AttackCharge");
    m.rush = true;
    m.motion.short_move_radius = 24.0f;
    return m;
}
// test_combat.cpp's clips; `stock`: StockClips' hit moments (member A the attacker, S the Spearman); `warrior`: 5609's 1140
class Clips : public CombatClips {
public:
    explicit Clips(bool stock = false, bool warrior = false) {
        auto put = [&](const char* m, int32_t code, float d, std::vector<float> hits, bool transfer = false) {
            ActionTiming a;
            a.found = true;
            a.duration = d;
            a.hits = hits;
            a.transfer = transfer;
            t[std::make_pair(std::string(m), code)] = a;
        };
        put("", 1100, 1.0f, {0.4889f});
        put("", 1140, 1.0f, {0.3630f});
        put("", 1160, 1.2f, {0.5759f}, true);
        put("", 1180, 1.5f, {0.5778f}, true);
        put("", 1200, 2.5f, {});
        for (int32_t c : {1000, 1120, 1280, 1400, 1600, 1800}) put("", c, 1.0f, {});
        if (stock) {
            put("A", 1100, 1.0f, {0.733f});
            put("A", 1140, 1.0f, {warrior ? 0.53f : 0.266f});
            put("S", 1100, 1.0f, {0.400f});
            put("S", 1140, 1.1f, {0.333f});
        }
    }
    std::map<std::pair<std::string, int32_t>, ActionTiming> t;
    ActionTiming timing(int32_t, int32_t, const CombatMemberArt& m, int32_t code) override {
        auto i = t.find(std::make_pair(m.member, code));
        if (i == t.end()) i = t.find(std::make_pair(std::string(), code));
        if (i != t.end()) return i->second;
        ActionTiming a;
        a.why = m.member + " code " + std::to_string(code) + ": clip file not in the install (test)";
        return a;
    }
};

// a unit of the whole layout `at` (about its root) whose figures `standing` stand, its root at (cx, cy)
inline CombatUnitFigures unitAt(int32_t player, int32_t id, CombatMemberArt m, const Points& at, const std::vector<int>& standing,
                         double cx, double cy, double yaw, bool layout = true) {
    m.count = static_cast<int>(at.size());
    CombatUnitFigures u;
    u.player = player;
    u.id = id;
    u.members = {m};
    for (int i : standing) {
        u.standing.push_back(static_cast<uint16_t>(i));
        u.x.push_back(static_cast<float>(cx + at[i].first));
        u.y.push_back(static_cast<float>(cy + at[i].second));
    }
    for (size_t i = 0; layout && i < at.size(); ++i) {
        u.layout_x.push_back(static_cast<float>(cx + at[i].first));
        u.layout_y.push_back(static_cast<float>(cy + at[i].second));
    }
    u.has_centre = true;
    u.centre_x = static_cast<float>(cx);
    u.centre_y = static_cast<float>(cy);
    u.has_facing = true;
    u.facing_yaw = static_cast<float>(yaw);
    return u;
}
inline std::vector<int> firstOf(int n) {
    std::vector<int> v;
    for (int i = 0; i < n; ++i) v.push_back(i);
    return v;
}
inline CombatInput melee(int32_t afinal, int32_t dfinal) {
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
// the least final damage (of 100) that leaves `living` of `total` figures (unit-formations.md 7)
inline int32_t damageFor(uint32_t total, uint32_t living) {
    for (int16_t d = 0; d <= 100; ++d) {
        uint32_t n = 0;
        if (c5r::units::livingFigures(total, d, 100, -1, n).ok() && n == living) return d;
    }
    c5r::test::fail(__FILE__, __LINE__, "no damage leaves " + std::to_string(living) + " of " + std::to_string(total));
    return 0;
}
// the entries: the layout turned from `yaw` to the bearing (dx, dy) and moved there (5517), the first n members
inline Points entriesOf(const Points& lay, double yaw, double dx, double dy, size_t n) {
    const double d = std::atan2(dx, -dy) - yaw, c = std::cos(d), s = std::sin(d);
    Points e;
    for (size_t i = 0; i < n; ++i)
        e.push_back(std::make_pair(dx + c * lay[i].first - s * lay[i].second, dy + s * lay[i].first + c * lay[i].second));
    return e;
}
inline double dist(double x0, double y0, double x1, double y1) { return std::sqrt((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0)); }
// where a figure stands at t: its moves, else its start
inline void standsAt(const CombatResult& r, const CombatUnitFigures& u, uint16_t fig, double t, double& x, double& y) {
    for (size_t i = 0; i < u.standing.size(); ++i)
        if (u.standing[i] == fig) {
            x = u.x[i];
            y = u.y[i];
        }
    double at = -1;
    for (auto& m : r.moves) {
        if (m.player != u.player || m.figure != fig || m.turn || m.t0 > t + 1e-9 || m.t0 < at) continue;
        const double a = m.t1 > m.t0 ? std::min(1.0, (t - m.t0) / (m.t1 - m.t0)) : 1.0;
        at = m.t0;
        x = m.x0 + (m.x1 - m.x0) * a;
        y = m.y0 + (m.y1 - m.y0) * a;
    }
}
inline std::string dump(const CombatResult& r) {
    std::ostringstream o;
    o.precision(9);
    o << r.end << "|";
    for (auto& s : r.steps)
        o << s.time << "," << s.player << "," << s.figure << "," << static_cast<int>(s.state) << "," << s.code << ","
          << s.target_figure << ";";
    for (auto& h : r.hits) o << h.time << "," << h.figure << "," << h.target_figure << "," << static_cast<int>(h.result) << ";";
    for (auto& m : r.moves) o << m.t0 << "," << m.t1 << "," << m.figure << "," << m.x1 << "," << m.y1 << ";";
    for (auto& h : r.homes) o << h.figure << ">" << h.place << ";";
    return o.str();
}

// 5591's Knights and Spearmen at yaw 30 degrees, about their plot centres [L, 0.01 units], and the plots' offset per turn
// from the attacker's facing to the attack (60 degrees each); stock's slot per rider at each turn [L, two fights each]
const Points kRiders = {{6.39, -11.77}, {-6.03, -13.90}, {15.87, -3.21}, {-11.23, 7.58}, {-0.30, 15.48}};
const Points kSpears = {{9.50, -7.45}, {1.76, -13.16}, {18.51, -0.71}, {-9.97, -17.13}, {4.59, 1.76}, {-4.90, -2.62},
                        {14.69, 8.89}, {-14.18, -7.76}, {-0.73, 10.75}, {-10.69, 6.08}, {8.19, 19.11}, {-19.68, 2.14}};
inline void plotAt(int k, double& dx, double& dy) {
    const double b = kYaw30 + k * kPi / 3.0;   // yaw a faces (sin a, -cos a)
    dx = 64.0 * std::sin(b);
    dy = -64.0 * std::cos(b);
}
const int kStock5591[6][5] = {{0, 1, 2, 3, 4}, {1, 3, 0, 4, 2}, {0, 3, 1, 4, 2}, {0, 4, 3, 2, 1}, {3, 2, 4, 0, 1}, {2, 0, 4, 1, 3}};
inline CombatParams product() {   // the server's: phase 2 of a type 2 fight on
    CombatParams p;
    p.seed = 1;
    p.type2_phase2 = true;
    return p;
}

}  // namespace shape_test
