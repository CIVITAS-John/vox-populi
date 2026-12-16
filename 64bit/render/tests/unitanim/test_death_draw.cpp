// render/tests/unitanim/test_death_draw.cpp - ticket 5499: is the death-variant draw fair? The controller's death
// socket (unit-controller.md 6.2's death row: P4==1200 into state 13, R6 = an EventRandomPathOption on path 6 drawn
// 0 / 1, the death graph playing 1200 or 2200 by path 6) counted per draw over many scene seeds and unit ids, against
// 50 % in the two-sided 99.9 % binomial interval (test_random.cpp's DoD D); and the choreography core's self-timed draw
// (combat.cpp Sim::dieNow, death_rng_.below(2), seeded as combat.cpp seeds it). The counts are printed (the evidence in
// render/evidence/0042/5499/ is this test's output). Part (b) prints, never asserts, how the draws of one seed and unit
// repeat across fresh controllers, the calibration's set-up (one process per run, fixed seed and ids).
// No game data: anim_testkit's hand-built machine in the omni death shape.
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <tuple>

#include "anim_testkit.h"
#include "c5r/unitanim/random.h"

using namespace anim_test;

namespace {

const double kZ = 3.2905;   // two-sided 99.9 %
bool inInterval(long k, long n, double p) {
    const double m = n * p, sd = std::sqrt(n * p * (1 - p));
    return std::fabs(k - m) <= kZ * sd;
}
void line(const char* what, long k, long n) {
    const double sd = std::sqrt(n * 0.25);
    std::printf("5499 %s: B %ld of %ld = %.2f %% (99.9 %% interval around 50 %%: %.2f-%.2f %%; z %.2f)\n", what, k, n,
                100.0 * k / n, 100.0 * (n * 0.5 - kZ * sd) / n, 100.0 * (n * 0.5 + kZ * sd) / n,
                (k - n * 0.5) / sd);
}

// The omni shape of the death row: 2 chooser -> 1 idle (R0 0.6 / 0.4); 1 -> 6 on RR(0.0007) -> 3 fidget -> 1 on
// EC(1040); 1 -> 12 combat ready on P4==1600 (no roll in 12, as the omni machine's 8 / 12); 1 and 12 -> 13 death on
// P4==1200 with R6 (path 6 drawn 0..1); 13 -> 21 dead idle on EC(1200) or EC(2200); 21 has no exit.
c5m::StateMachine deathMachine() {
    c5m::StateMachine m;
    m.fsm = "FGrannyStateMachine";
    m.default_state = 2;
    m.states = {state(1, "idle.dge", 1000), state(2, ""),          state(3, "fidget.dge", 1000),
                state(6, ""),               state(12, "cr.dge", 1600), state(13, "death.dge", 1200),
                state(21, "dead.dge")};
    m.sockets = {
        socket(2, 1, {randomPath(0, 1, {{0, 0.6f}, {1, 0.4f}})}),
        socket(1, 13, {checkPath(4, 1200), randomPath(6, 1)}),
        socket(1, 12, {checkPath(4, 1600)}),
        socket(1, 6, {roll(0.0007f)}),
        socket(6, 3, {}),
        socket(3, 13, {checkPath(4, 1200), randomPath(6, 1)}),
        socket(3, 1, {ecComplete(1040)}),
        socket(12, 13, {checkPath(4, 1200), randomPath(6, 1)}),
        socket(13, 21, {ecComplete(1200)}),
        socket(13, 21, {ecComplete(2200)}),
    };
    return m;
}

struct DeathRig {
    MemFiles files;
    FakeArt art;
    FakeFactory graphs;
    Controller c;
    explicit DeathRig(uint64_t seed, int figures = 4) {
        c5r::units::UnitArt a;
        a.art_row = "ART_SP";
        a.members.push_back(memberArt("M", figures, "death.fsmxml",
                                      {{"sp_idlea.gr2", 1000}, {"sp_idleb.gr2", 2000}, {"sp_fidget.gr2", 1040},
                                       {"sp_ready.gr2", 1600}, {"sp_death_a.gr2", 1200}, {"sp_death_b.gr2", 2200}}));
        art.rows["SP"] = a;
        graphs.select = 6;   // death.dge plays Sources[path 6]; the one-source graphs and idle (path 6 = 0) are unchanged
        graphs.info[1000] = ClipInfo{6.0f, true};
        graphs.info[2000] = ClipInfo{6.0f, true};
        graphs.info[1040] = ClipInfo{5.0f, false};
        graphs.info[1600] = ClipInfo{1.0f, true};
        graphs.info[1200] = ClipInfo{0.733f, false};   // the Spearman's DeathA / DeathB lengths (unit-combat-server.md 18.111)
        graphs.info[2200] = ClipInfo{1.533f, false};
        ControllerOptions opt;
        opt.seed = seed;
        c.open(files, art, graphs, opt);
        CHECK_ANIM(c.logic()->putMachine("death.fsmxml", deathMachine()), AnimCode::Ok);
        c.logic()->putGraph("idle.dge", dag({1000, 2000}));
        c.logic()->putGraph("fidget.dge", dag({1040}));
        c.logic()->putGraph("cr.dge", dag({1600}));
        c.logic()->putGraph("death.dge", dag({1200, 2200}));
        c.logic()->putGraph("dead.dge", dag({1200}));
    }
};

TimelineEvent unitEv(EventKind k, int player, int id) {
    TimelineEvent e;
    e.kind = k;
    e.player = player;
    e.id = id;
    return e;
}
TimelineEvent createUnit(int player, int id) {
    TimelineEvent e = unitEv(EventKind::Create, player, id);
    e.unit = Rig::unit(player, id, "SP");
    return e;
}
TimelineEvent actionEv(int player, int id, ActionKind a) {
    TimelineEvent e = unitEv(EventKind::Action, player, id);
    e.action = a;
    e.figures.all = true;
    return e;
}

// Every entry into state 13 after a frame: one draw each, its variant read as the core reads it (playingVariant).
struct DrawCounter {
    std::map<std::tuple<int, int, uint32_t>, int> prev, entries;
    long draws = 0, b = 0, unread = 0;
    std::map<std::pair<int, int>, std::vector<int>> by_unit;   // per unit, the draws in entry order (1 = B)
    void scan(const Controller& c) {
        for (auto& p : c.programs()) {
            const auto key = std::make_tuple(p.player, p.id, p.figure);
            auto it = prev.find(key);
            const int was = it == prev.end() ? -1 : it->second;
            if (p.state == 13 && was != 13) {
                ++entries[key];
                ++draws;
                const int32_t v = c.playingVariant(p.player, p.id, static_cast<uint16_t>(p.figure), 1200);
                if (v == 2200) ++b;
                if (v != 1200 && v != 2200) ++unread;
                by_unit[std::make_pair(p.player, p.id)].push_back(v == 2200 ? 1 : 0);
            }
            prev[key] = p.state;
        }
    }
    long reentered() const {
        long n = 0;
        for (auto& kv : entries)
            if (kv.second > 1) ++n;
        return n;
    }
};

const int kPlayers[2] = {0, 63};
const int kIds[4] = {1, 2, 11, 12};

}  // namespace

// (a) The controller's draw: 200 seeds x 8 units (players 0 and 63, ids 1, 2, 11, 12) x 4 figures, each unit killed
// (Destroyed) after its own idle time, so the death falls at a different stream position per unit and seed.
C5R_TEST(controller_death_draw_is_fair_over_seeds_and_ids) {
    const int kSeeds = 200;
    long draws = 0, b = 0, unread = 0, reentered = 0, first = 0, first_b = 0;
    long by_id[2][4] = {{0}}, by_id_n[2][4] = {{0}};
    double chi = 0;
    std::printf("5499 (a) per seed, the first 25 (B of the seed's 32 draws):");
    for (int seed = 1; seed <= kSeeds; ++seed) {
        DeathRig r(static_cast<uint64_t>(seed));
        DrawCounter dc;
        TimelineFrame f0 = Rig::frame(1, 0.1);
        for (int p : kPlayers)
            for (int id : kIds) f0.events.push_back(createUnit(p, id));
        CHECK_ANIM(r.c.apply(f0), AnimCode::Ok);
        std::map<int, std::vector<std::pair<int, int>>> kills;   // frame -> units
        for (int pi = 0; pi < 2; ++pi)
            for (int ii = 0; ii < 4; ++ii)
                kills[2 + (seed * 7 + (pi * 4 + ii) * 5) % 24].push_back(std::make_pair(kPlayers[pi], kIds[ii]));
        for (uint64_t k = 2; k < 2 + 24 + 30; ++k) {   // 3 s after the last kill: past B's 1.533 s (no re-entry)
            TimelineFrame f = Rig::frame(k, 0.1);
            auto it = kills.find(static_cast<int>(k));
            if (it != kills.end())
                for (auto& u : it->second) f.events.push_back(unitEv(EventKind::Destroyed, u.first, u.second));
            CHECK_ANIM(r.c.apply(f), AnimCode::Ok);
            dc.scan(r.c);
        }
        CHECK_EQ(dc.draws, 32L);
        draws += dc.draws;
        b += dc.b;
        unread += dc.unread;
        reentered += dc.reentered();
        for (int pi = 0; pi < 2; ++pi)
            for (int ii = 0; ii < 4; ++ii) {
                const auto& v = dc.by_unit[std::make_pair(kPlayers[pi], kIds[ii])];
                if (v.empty()) continue;
                ++first;
                first_b += v[0];
                for (int x : v) by_id[pi][ii] += x;
                by_id_n[pi][ii] += static_cast<long>(v.size());
            }
        chi += (dc.b - 16.0) * (dc.b - 16.0) / 8.0;   // Binomial(32, 0.5): mean 16, variance 8
        if (seed <= 25) std::printf(" s%d %ld", seed, dc.b);
    }
    std::printf("\n");
    line("(a) controller, every draw", b, draws);
    line("(a) controller, the first draw of each unit", first_b, first);
    for (int pi = 0; pi < 2; ++pi)
        for (int ii = 0; ii < 4; ++ii)
            std::printf("5499 (a) unit %d:%d: B %ld of %ld\n", kPlayers[pi], kIds[ii], by_id[pi][ii], by_id_n[pi][ii]);
    std::printf("5499 (a) per-seed dispersion: chi-square %.1f on %d seeds (df %d; 99.9 %% upper about %.0f)\n", chi,
                kSeeds, kSeeds, kSeeds + 3.09 * std::sqrt(2.0 * kSeeds));
    std::printf("5499 (a) entries into the death state: %ld, figures entering it more than once: %ld, variant unread: %ld\n",
                draws, reentered, unread);
    CHECK_EQ(unread, 0L);
    CHECK_EQ(reentered, 0L);
    CHECK(inInterval(b, draws, 0.5));
    CHECK(inInterval(first_b, first, 0.5));
}

// (b) Printed only: the calibration's set-up. One seed and one unit (0:11, 4 figures), 24 fresh controllers ("runs")
// that idle the same time, enter combat ready (no roll there) and die after 0-23 frames more: every run draws at the
// same stream positions. Then the same with the idle time varied by 0-2 frames between runs (3 positions).
C5R_TEST(one_seed_and_unit_repeat_across_fresh_controllers_printed) {
    for (int mode = 0; mode < 2; ++mode) {
        long total_b = 0, total = 0;
        std::printf("5499 (b) %s: per seed B of 96 draws (24 runs x 4), distinct per-run patterns:",
                    mode == 0 ? "same idle time" : "idle time varied 0-2 frames");
        for (int seed = 1; seed <= 20; ++seed) {
            long sb = 0, sn = 0;
            std::set<std::vector<int>> patterns;
            for (int run = 0; run < 24; ++run) {
                DeathRig r(static_cast<uint64_t>(seed));
                DrawCounter dc;
                TimelineFrame f0 = Rig::frame(1, 0.1);
                f0.events.push_back(createUnit(0, 11));
                CHECK_ANIM(r.c.apply(f0), AnimCode::Ok);
                const int ready = 6 + (mode == 0 ? 0 : run % 3);
                const int death = ready + 1 + run;
                for (uint64_t k = 2; k <= static_cast<uint64_t>(death) + 2; ++k) {
                    TimelineFrame f = Rig::frame(k, 0.1);
                    if (static_cast<int>(k) == ready) f.events.push_back(actionEv(0, 11, ActionKind::CombatReady));
                    if (static_cast<int>(k) == death) f.events.push_back(unitEv(EventKind::Destroyed, 0, 11));
                    CHECK_ANIM(r.c.apply(f), AnimCode::Ok);
                    dc.scan(r.c);
                }
                const auto& v = dc.by_unit[std::make_pair(0, 11)];
                patterns.insert(v);
                for (int x : v) sb += x;
                sn += static_cast<long>(v.size());
            }
            std::printf(" s%d %ld/%zu", seed, sb, patterns.size());
            total_b += sb;
            total += sn;
        }
        std::printf("\n");
        line(mode == 0 ? "(b) same idle time, all runs" : "(b) idle varied, all runs", total_b, total);
    }
}

// (c) The core's self-timed draw (combat.cpp Sim::dieNow without feedback): death_rng_ seeded as combat.cpp seeds it,
// 200 seeds x 8 (attacker, defender) id pairs x fight sequence 1-4 x 6 deaths, below(2) == 1 is B.
C5R_TEST(core_self_timed_death_draw_is_fair) {
    long n = 0, b = 0;
    for (int seed = 1; seed <= 200; ++seed)
        for (int k = 0; k < 8; ++k)
            for (uint64_t seq = 1; seq <= 4; ++seq) {
                const int ap = 0, aid = 11 + k, dp = 63, did = 12 + 3 * k;
                Rng r(unitSeed(unitSeed(static_cast<uint64_t>(seed) ^ 0x5053u, ap, aid) ^ seq, dp, did));
                for (int d = 0; d < 6; ++d) {
                    b += r.below(2) == 1;
                    ++n;
                }
            }
    line("(c) core self-timed", b, n);
    CHECK(inInterval(b, n, 0.5));
}

C5R_TEST_MAIN
