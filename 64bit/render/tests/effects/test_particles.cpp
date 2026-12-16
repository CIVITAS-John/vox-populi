// render/tests/effects/test_particles.cpp - ticket 4789 (E4, epic 0042 route S stage B): the Fork particle simulation
// (c5r/effects/particles.h) against effects-server.md 5.11.2 and 5.11.6. Synthetic emitter blocks only: no value of
// 5265's fit table or of 4788's records is used here (MC #33852). The last test reads every .psb of the install at run
// time (C5R_GAME_DIR; without it the test is skipped, which fails the run) and decodes every emitter block.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "c5models/psb.h"
#include "c5r/effects/particles.h"
#include "c5r/gamefs/gamefiles.h"
#include "testkit.h"

using namespace c5r::effects;
using c5r::Err;

namespace {

// ---------------------------------------------------------------------------------------------- a synthetic block
struct Block {
    std::vector<uint8_t> b = std::vector<uint8_t>(1488, 0);
    Block() {
        u(0x100, 1488);
        u(0x104, 272);
        // a plain emitter: white, opaque, life 1 s, no motion, size 10, rate 0, cap 100, time scale 1
        for (int k = 0; k < 4; ++k)
            for (int c = 0; c < 4; ++c) f(psbf::kColourKeys + 16 * k + 4 * c, 1.0f);
        f(psbf::kColourT1, 0.3f);
        f(psbf::kColourT2, 0.6f);
        f(psbf::kLifeMin, 1.0f);
        f(psbf::kLifeMax, 1.0f);
        for (int a = 0; a < 3; ++a) {
            f(psbf::kSizeMin + 4 * a, 10.0f);
            f(psbf::kSizeMax + 4 * a, 10.0f);
            f(psbf::kSizeRow + 4 * a, 1.0f);
        }
        f(psbf::kSizeMidT, 0.5f);
        for (int c = 0; c < 4; ++c) f(psbf::kColour1 + 4 * c, 1.0f);
        f(psbf::kCap, 100.0f);
        f(psbf::kTimeScale, 1.0f);
        f(psbf::kRingMin, 1.0f);
        f(psbf::kRingMax, 1.0f);
        u(psbf::kFrameCount, 1);
    }
    Block& f(uint32_t off, float v) { std::memcpy(&b[off], &v, 4); return *this; }
    Block& u(uint32_t off, uint32_t v) { std::memcpy(&b[off], &v, 4); return *this; }
    EmitterParams decode() const {
        EmitterParams p;
        c5r::Status s = decodeEmitter(b.data(), b.size(), p);
        if (!s.ok()) std::printf("decode: %s\n", s.str().c_str());
        CHECK(s.ok());
        return p;
    }
};

Placement known() { return Placement(); }   // G = (0, 0, 1), world up, by default (5.11.8)

ParticleEmitter make(const Block& bl, const Placement& pl = known(), SimOptions o = SimOptions(), uint64_t seed = 1) {
    ParticleEmitter e;
    CHECK_OK(e.init(bl.decode(), pl, o, seed));
    e.start();
    return e;
}

bool near(float a, float b, float tol = 1e-4f) { return std::fabs(a - b) <= tol * (1.0f + std::fabs(b)); }

const float kDt = 1.0f / 30.0f;
// A check the rest of a test needs: fails and ends the test (5361).
#define REQUIRE_SHAPE(c) do { if (!(c)) { CHECK(c); return; } } while (0)

// ---------------------------------------------------------------------------------------------- shape runs (5285)
// One burst of n particles of the block's shape, motion off, identity placement, speed 1: each draw record's position
// is the shape's start point and its velocity the shape's direction (file frame). The draws of each birth are replayed
// from the same seed in the read's order (life, the shape's own draws, speed, spin, one size draw, the second pair:
// spin sign off by flag 0x400000, one size draw by +0x308 flag 1), so u[i] holds birth i's shape draws.
struct ShapeRun {
    std::vector<ParticleDraw> d;
    std::vector<std::vector<float>> u;
};
ShapeRun runShape(Block bl, uint32_t n, int shapeDraws, uint64_t seed = 7) {
    uint32_t fl;
    std::memcpy(&fl, &bl.b[psbf::kFlags], 4);
    bl.u(psbf::kBurst, n).f(psbf::kCap, static_cast<float>(n)).f(psbf::kLifeMin, 10.0f).f(psbf::kLifeMax, 10.0f);
    bl.f(psbf::kSpeedMin, 1.0f).f(psbf::kSpeedMax, 1.0f).u(psbf::kFlags, fl | kSpinPositive).u(psbf::kFlags2, kOneSizeDraw);
    SimOptions o;
    o.motion = false;
    ParticleEmitter e = make(bl, known(), o, seed);
    CHECK_OK(e.tick(kDt));
    ShapeRun r;
    r.d = e.draws();
    CHECK(r.d.size() == n);
    ParticleRng g(seed);
    for (uint32_t i = 0; i < n; ++i) {
        (void)g.unit();   // life
        std::vector<float> u;
        for (int k = 0; k < shapeDraws; ++k) u.push_back(g.unit());
        for (int k = 0; k < 4; ++k) (void)g.unit();   // speed, spin, size, the second pair
        r.u.push_back(u);
    }
    return r;
}
Block shapeBlock(uint32_t kind, float a, float b, float c, float d) {
    Block bl;
    bl.u(psbf::kShape, kind).f(psbf::kShapeA, a).f(psbf::kShapeB, b).f(psbf::kShapeC, c).f(psbf::kShapeD, d);
    return bl;
}
const float kTwoPi = 6.28318530718f;
const float kDeg = 3.14159265359f / 180.0f;
V3 norm3(V3 v) {
    const float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    return l > 0 ? V3{v.x / l, v.y / l, v.z / l} : V3{0, 0, 0};
}
// the cone direction of shapes 0, 2, 4, 6, 8 from its two draws: phi = 2 pi u, r = u' D; (r cos phi, 10, r sin phi)
V3 coneDir(float uPhi, float uR, float D) {
    const float phi = kTwoPi * uPhi, r = uR * D;
    return norm3(V3{r * std::cos(phi), 10.0f, r * std::sin(phi)});
}
bool nearV(const V3& a, const V3& b, float tol = 1e-4f) {
    return near(a.x, b.x, tol) && near(a.y, b.y, tol) && near(a.z, b.z, tol);
}
// checks every birth's point and direction against the expected ones
template <class F>
void checkShape(const ShapeRun& r, F expect) {
    for (size_t i = 0; i < r.d.size() && i < r.u.size(); ++i) {
        V3 p, d;
        expect(r.u[i], p, d);
        const bool ok = nearV(r.d[i].pos, p) && nearV(r.d[i].vel, d);
        if (!ok)
            std::printf("  birth %zu: pos (%g %g %g) want (%g %g %g), dir (%g %g %g) want (%g %g %g)\n", i, r.d[i].pos.x,
                        r.d[i].pos.y, r.d[i].pos.z, p.x, p.y, p.z, r.d[i].vel.x, r.d[i].vel.y, r.d[i].vel.z, d.x, d.y,
                        d.z);
        CHECK(ok);
        if (!ok) break;
    }
}

}  // namespace

// ---------------------------------------------------------------------------------------------- decode
C5R_TEST(decode_reads_every_field) {
    Block bl;
    bl.f(psbf::kColourKeys + 16 * 2 + 12, 0.25f).f(psbf::kColourT1, 0.2f).f(psbf::kColourT2, 0.7f);
    bl.f(psbf::kLifeMin, 0.5f).f(psbf::kLifeMax, 2.0f).f(psbf::kSpeedMin, 3.0f).f(psbf::kSpeedMax, 4.0f);
    bl.u(psbf::kFlags, kSpinPositive | kRing).u(psbf::kFlags2, kSpinOff);
    bl.f(psbf::kSizeMax + 8, 44.0f).f(psbf::kSizeMin + 4, 7.0f).f(psbf::kSizeMidT, 0.62f);
    bl.f(psbf::kSpinMin, 1.0f).f(psbf::kSpinMax, 2.0f).f(psbf::kDrag, -0.5f);
    bl.f(psbf::kSizeRow + 4, 0.6f).f(psbf::kAngleRow, 90.0f).f(psbf::kColour1 + 4, 0.5f);
    bl.f(psbf::kRate, 100.0f).f(psbf::kGravity, -250.0f).f(psbf::kCap, 250.0f).u(psbf::kShape, 0x108);
    bl.f(psbf::kShapeA, 1.5f).f(psbf::kShapeB, 2.5f).f(psbf::kShapeC, 3.5f).f(psbf::kShapeD, 4.5f);
    bl.f(psbf::kBox, -37.5f).f(psbf::kBox + 12, 37.5f).u(psbf::kBurst, 10).f(psbf::kFrameRate, 26.5f);
    bl.f(psbf::kTimeScale, 2.0f).u(psbf::kFrameCount, 4).u(psbf::kPathFlags, 1).f(psbf::kRingMin, 2.0f);
    bl.f(psbf::kRingMax, 50.0f).f(psbf::kBurstMin, 0.4f).f(psbf::kBurstMax, 0.7f).f(psbf::kPair2Max, 0.121f);
    EmitterParams p = bl.decode();
    CHECK(near(p.colour[2][3], 0.25f) && near(p.colourT1, 0.2f) && near(p.colourT2, 0.7f));
    CHECK(near(p.lifeMin, 0.5f) && near(p.lifeMax, 2.0f) && near(p.speedMin, 3.0f) && near(p.speedMax, 4.0f));
    CHECK(p.flags == (kSpinPositive | kRing) && p.flags2 == kSpinOff);
    CHECK(near(p.sizeMax[2], 44.0f) && near(p.sizeMin[1], 7.0f) && near(p.sizeMidT, 0.62f));
    CHECK(near(p.spinMin, 1.0f) && near(p.spinMax, 2.0f) && near(p.drag, -0.5f));
    CHECK(near(p.sizeRow[1], 0.6f) && near(p.angleRow[0], 90.0f) && near(p.colour1[1], 0.5f));
    CHECK(near(p.rate, 100.0f) && near(p.gravity, -250.0f) && near(p.cap, 250.0f));
    CHECK(p.shape == 8 && p.shapeWord == 0x108);
    CHECK(near(p.shapeA, 1.5f) && near(p.shapeB, 2.5f) && near(p.shapeC, 3.5f) && near(p.shapeD, 4.5f));
    CHECK(near(p.boxMin[0], -37.5f) && near(p.boxMax[0], 37.5f) && p.burst == 10 && near(p.frameRate, 26.5f));
    CHECK(near(p.timeScale, 2.0f) && p.frameCount == 4 && p.pathFlags == 1);
    CHECK(near(p.ringMin, 2.0f) && near(p.ringMax, 50.0f) && near(p.burstMin, 0.4f) && near(p.burstMax, 0.7f));
    CHECK(near(p.pair2Max, 0.121f) && p.blockSize == 1488 && p.forces.empty());
    // a range whose max is below its min is kept as written: Fork's draw min + u (max - min) is defined for it (the
    // install has burst intervals of 180 .. 123, 2026-12-06 survey)
    Block r;
    r.f(psbf::kBurstMin, 180.0f).f(psbf::kBurstMax, 123.0f).f(psbf::kSpinMin, 2.0f).f(psbf::kSpinMax, 1.0f);
    EmitterParams q = r.decode();
    CHECK(near(q.burstMin, 180.0f) && near(q.burstMax, 123.0f) && near(q.spinMin, 2.0f));
    ParticleRng g(3);
    for (int i = 0; i < 200; ++i) {
        float x = g.range(180.0f, 123.0f);
        CHECK(x <= 180.0f && x > 123.0f);
    }
}

C5R_TEST(decode_reads_force_objects) {
    Block bl;
    // the list's offset is counted from the parameter set's start (+0x110) [I]: 0x3A0 + 0x110 = 0x4B0
    bl.u(psbf::kForceCount, 2).u(psbf::kForceList, 0x3A0);
    bl.f(0x4B0, 1.0f).f(0x4B4, 2.0f).f(0x4B8, 3.0f).f(0x4BC, 9.0f).f(0x4C0, 50.0f).u(0x4C4, 1);
    bl.f(0x4D0 + 12, -4.0f).u(0x4D0 + 20, 2);
    EmitterParams p = bl.decode();
    CHECK(p.forces.size() == 2);
    if (p.forces.size() == 2) {
        CHECK(near(p.forces[0].point.y, 2.0f) && near(p.forces[0].strength, 9.0f) && near(p.forces[0].radius, 50.0f));
        CHECK(p.forces[0].kind == 1 && near(p.forces[1].strength, -4.0f) && p.forces[1].kind == 2);
    }
}

// Every refusal: the code, and the output reset (blockSize 0, no forces).
C5R_TEST(decode_refusals) {
    struct Case { const char* what; uint32_t off; float fv; bool isU; uint32_t uv; Err want; };
    const float nan = std::nanf("");
    const float inf = INFINITY;
    const Case cases[] = {
        {"life NaN", psbf::kLifeMin, nan, false, 0, Err::BadLayout},
        {"life inf", psbf::kLifeMax, inf, false, 0, Err::BadLayout},
        {"rate < 0", psbf::kRate, -1.0f, false, 0, Err::BadLayout},
        {"cap < 0", psbf::kCap, -1.0f, false, 0, Err::BadLayout},
        {"cap above the budget", psbf::kCap, 1e6f, false, 0, Err::BadLayout},
        {"time scale 0", psbf::kTimeScale, 0.0f, false, 0, Err::BadLayout},
        {"time scale < 0", psbf::kTimeScale, -1.0f, false, 0, Err::BadLayout},
        {"colour t2 > 1", psbf::kColourT2, 1.5f, false, 0, Err::BadLayout},
        {"colour t1 < 0", psbf::kColourT1, -0.1f, false, 0, Err::BadLayout},
        {"size mid time > 1", psbf::kSizeMidT, 1.5f, false, 0, Err::BadLayout},
        {"colour key NaN", psbf::kColourKeys + 20, nan, false, 0, Err::BadLayout},
        {"drag NaN", psbf::kDrag, nan, false, 0, Err::BadLayout},
        {"gravity inf", psbf::kGravity, -inf, false, 0, Err::BadLayout},
        {"box NaN", psbf::kBox + 8, nan, false, 0, Err::BadLayout},
        {"shape A inf", psbf::kShapeA, inf, false, 0, Err::BadLayout},
        {"shape D NaN", psbf::kShapeD, nan, false, 0, Err::BadLayout},
        {"frame rate NaN", psbf::kFrameRate, nan, false, 0, Err::BadLayout},
        {"too many forces", psbf::kForceCount, 0, true, kMaxForces + 1, Err::BadLayout},
        {"too many frames", psbf::kFrameCount, 0, true, kMaxFrames + 1, Err::BadLayout},
    };
    for (const Case& c : cases) {
        Block bl;
        if (c.isU) bl.u(c.off, c.uv); else bl.f(c.off, c.fv);
        EmitterParams p;
        p.blockSize = 77;
        p.forces.resize(3);
        c5r::Status s = decodeEmitter(bl.b.data(), bl.b.size(), p);
        if (s.code != c.want) std::printf("refusal '%s': got %s\n", c.what, s.str().c_str());
        CHECK(s.code == c.want);
        CHECK(!s.msg.empty());
        CHECK(p.blockSize == 0 && p.forces.empty());
    }
    // the force list outside the block (count 1, offset past the end; offset + count x 32 past the end)
    {
        Block bl;
        bl.u(psbf::kForceCount, 1).u(psbf::kForceList, 0x10000);
        EmitterParams p;
        CHECK_ERR(decodeEmitter(bl.b.data(), bl.b.size(), p), Err::BadLayout);
        bl.u(psbf::kForceList, 1488 - 0x110 - 16);
        CHECK_ERR(decodeEmitter(bl.b.data(), bl.b.size(), p), Err::BadLayout);
        bl.u(psbf::kForceList, 0xFFFFFFF0u);   // offset arithmetic must not wrap
        CHECK_ERR(decodeEmitter(bl.b.data(), bl.b.size(), p), Err::BadLayout);
        CHECK(p.blockSize == 0);
    }
    // truncated: null, and every length below the parameter set's end
    {
        Block bl;
        EmitterParams p;
        CHECK_ERR(decodeEmitter(nullptr, 1488, p), Err::Truncated);
        for (size_t n = 0; n < psbf::kParamEnd; n += 4) CHECK_ERR(decodeEmitter(bl.b.data(), n, p), Err::Truncated);
        CHECK_ERR(decodeEmitter(bl.b.data(), psbf::kParamEnd - 1, p), Err::Truncated);
        CHECK_OK(decodeEmitter(bl.b.data(), psbf::kParamEnd, p));
    }
}

// ---------------------------------------------------------------------------------------------- random numbers
C5R_TEST(rng_draws_are_discrete_in_100_steps_and_never_max) {
    ParticleRng r(42);
    std::set<int> seen;
    for (int i = 0; i < 20000; ++i) {
        float x = r.range(2.0f, 4.0f);
        float k = (x - 2.0f) / 0.02f;
        CHECK(x >= 2.0f && x < 4.0f);
        CHECK(std::fabs(k - std::round(k)) < 1e-3f);
        seen.insert(static_cast<int>(std::lround(k)));
    }
    CHECK(seen.size() == 100 && *seen.begin() == 0 && *seen.rbegin() == 99);
    ParticleRng a(7), b(7), c(8);
    bool differ = false;
    for (int i = 0; i < 64; ++i) {
        uint32_t x = a.next();
        CHECK(x == b.next());
        differ |= x != c.next();
    }
    CHECK(differ);
}

C5R_TEST(simulation_is_deterministic_for_a_seed) {
    Block bl;
    bl.f(psbf::kRate, 60.0f).f(psbf::kLifeMin, 0.5f).f(psbf::kLifeMax, 1.5f).f(psbf::kSpeedMin, 1.0f);
    bl.f(psbf::kSpeedMax, 30.0f).f(psbf::kSpinMin, -2.0f).f(psbf::kSpinMax, 3.0f).f(psbf::kGravity, -10.0f);
    bl.f(psbf::kBox, -5.0f).f(psbf::kBox + 12, 5.0f).f(psbf::kSizeMin, 5.0f).f(psbf::kDrag, -0.3f);
    auto run = [&](uint64_t seed) {
        ParticleEmitter e = make(bl, known(), SimOptions(), seed);
        std::vector<float> trace;
        for (int i = 0; i < 90; ++i) {
            CHECK_OK(e.tick(kDt));
            for (const ParticleDraw& d : e.draws()) {
                trace.insert(trace.end(), {d.pos.x, d.pos.y, d.pos.z, d.vel.z, d.size[0], d.angle, d.rgba[3], d.age,
                                           d.life, static_cast<float>(d.id)});
            }
        }
        return trace;
    };
    std::vector<float> a = run(5), b = run(5), c = run(6);
    CHECK(!a.empty() && a.size() == b.size());
    CHECK(a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0);
    CHECK(a.size() != c.size() || std::memcmp(a.data(), c.data(), a.size() * sizeof(float)) != 0);
}

// ---------------------------------------------------------------------------------------------- births
C5R_TEST(births_follow_the_rate_through_the_accumulator) {
    Block bl;
    bl.f(psbf::kRate, 10.0f).f(psbf::kLifeMin, 100.0f).f(psbf::kLifeMax, 100.0f).f(psbf::kCap, 1000.0f);
    ParticleEmitter e = make(bl);
    for (int i = 0; i < 30; ++i) CHECK_OK(e.tick(kDt));
    CHECK(e.counters().births == 10 && e.live() == 10);
    for (int i = 0; i < 300; ++i) CHECK_OK(e.tick(kDt));
    CHECK(e.counters().births == 110 && e.counters().capDropped == 0);
    // the time scale multiplies the rate seen in world time
    bl.f(psbf::kTimeScale, 2.0f);
    ParticleEmitter f = make(bl);
    for (int i = 0; i < 30; ++i) CHECK_OK(f.tick(kDt));
    CHECK(f.counters().births == 20);
    // the owner's rate multiplier
    Placement pl = known();
    pl.rateMult = 0.5f;
    bl.f(psbf::kTimeScale, 1.0f);
    ParticleEmitter g = make(bl, pl);
    for (int i = 0; i < 60; ++i) CHECK_OK(g.tick(kDt));
    CHECK(g.counters().births == 10);
    // dt 0 is a redraw: no birth
    ParticleEmitter h = make(bl);
    for (int i = 0; i < 10; ++i) CHECK_OK(h.tick(0.0f));
    CHECK(h.counters().births == 0 && h.counters().ticks == 10);
}

C5R_TEST(cap_and_one_birth_a_tick) {
    Block bl;
    bl.f(psbf::kRate, 1000.0f).f(psbf::kLifeMin, 100.0f).f(psbf::kLifeMax, 100.0f).f(psbf::kCap, 5.0f);
    ParticleEmitter e = make(bl);
    for (int i = 0; i < 30; ++i) {
        CHECK_OK(e.tick(kDt));
        CHECK(e.live() <= 5);
    }
    CHECK(e.live() == 5 && e.counters().capDropped > 0);
    // the owner's cap multiplier
    Placement pl = known();
    pl.capMult = 2.0f;
    ParticleEmitter f = make(bl, pl);
    for (int i = 0; i < 30; ++i) CHECK_OK(f.tick(kDt));
    CHECK(f.live() == 10);
    // flag 0x40000000: at most one a tick
    bl.f(psbf::kCap, 100.0f).u(psbf::kFlags, kOneBirthPerTick);
    ParticleEmitter g = make(bl);
    for (int i = 0; i < 20; ++i) CHECK_OK(g.tick(kDt));
    CHECK(g.counters().births == 20);
    // the per-tick budget
    bl.u(psbf::kFlags, 0);
    SimOptions o;
    o.maxPerTick = 3;
    ParticleEmitter h = make(bl, known(), o);
    CHECK_OK(h.tick(kDt));
    CHECK(h.live() == 3 && h.counters().perTickDropped > 0);
}

C5R_TEST(bursts_by_both_readings) {
    Block bl;
    bl.u(psbf::kBurst, 7).f(psbf::kCap, 20.0f).f(psbf::kLifeMin, 0.2f).f(psbf::kLifeMax, 0.2f);
    // as read: the interval 0, 0 passes every tick: the cap is topped up every tick (births come before the tick's
    // deaths, so the count dips on the ticks where a generation dies)
    CHECK(SimOptions{}.burst == BurstRule::TopUpToCount);   // the default, by the offline check (5.12.5)
    SimOptions cap;
    cap.burst = BurstRule::TopUpToCap;
    ParticleEmitter e = make(bl, known(), cap);
    int full = 0;
    for (int i = 0; i < 30; ++i) {
        CHECK_OK(e.tick(kDt));
        CHECK(e.live() <= 20);
        full += e.live() == 20;
    }
    CHECK(full >= 20 && e.counters().bursts == 30);
    // to +0x214, once at the start when the interval's max is 0
    SimOptions o;
    o.burst = BurstRule::TopUpToCount;
    ParticleEmitter f = make(bl, known(), o);
    CHECK_OK(f.tick(kDt));
    CHECK(f.live() == 7);
    for (int i = 0; i < 30; ++i) CHECK_OK(f.tick(kDt));
    CHECK(f.counters().births == 7 && f.live() == 0 && f.counters().bursts == 1);
    // to +0x214 every interval (0.5 s fixed): about 2 bursts a second
    bl.f(psbf::kBurstMin, 0.5f).f(psbf::kBurstMax, 0.5f);
    ParticleEmitter g = make(bl, known(), o);
    for (int i = 0; i < 60; ++i) CHECK_OK(g.tick(kDt));
    CHECK(g.counters().bursts >= 4 && g.counters().bursts <= 5);
    CHECK(g.counters().births == 7 * g.counters().bursts);
}

C5R_TEST(stop_ends_emission_and_kills_held_particles) {
    Block bl;
    bl.f(psbf::kRate, 30.0f).f(psbf::kLifeMin, 0.5f).f(psbf::kLifeMax, 0.5f);
    ParticleEmitter e = make(bl);
    for (int i = 0; i < 30; ++i) CHECK_OK(e.tick(kDt));
    uint64_t born = e.counters().births;
    e.stop();
    CHECK(!e.emitting());
    CHECK_OK(e.tick(kDt));
    CHECK(e.counters().births == born && e.live() > 0);
    for (int i = 0; i < 20; ++i) CHECK_OK(e.tick(kDt));
    CHECK(e.live() == 0);
    // held below the life: lives until the stop, dies with it
    bl.u(psbf::kFlags, kAgeHold).f(psbf::kRate, 0.0f).u(psbf::kBurst, 1).f(psbf::kCap, 1.0f);
    SimOptions o;
    o.burst = BurstRule::TopUpToCount;
    ParticleEmitter f = make(bl, known(), o);
    for (int i = 0; i < 300; ++i) CHECK_OK(f.tick(kDt));
    CHECK(f.live() == 1 && f.counters().deaths == 0);
    if (!f.draws().empty()) CHECK(f.draws()[0].age < f.draws()[0].life);
    f.stop();
    CHECK_OK(f.tick(kDt));
    CHECK(f.live() == 0 && f.counters().killedAtStop == 1);
}

// ---------------------------------------------------------------------------------------------- birth draws
C5R_TEST(life_is_drawn_on_the_grid_and_scaled_by_the_time_scale) {
    Block bl;
    bl.f(psbf::kRate, 300.0f).f(psbf::kLifeMin, 1.0f).f(psbf::kLifeMax, 2.0f).f(psbf::kCap, 1000.0f);
    ParticleEmitter e = make(bl);
    CHECK_OK(e.tick(kDt));
    CHECK_OK(e.tick(kDt));
    for (const ParticleDraw& d : e.draws()) {
        float k = (d.life - 1.0f) / 0.01f;
        CHECK(d.life >= 1.0f && d.life < 2.0f && std::fabs(k - std::round(k)) < 1e-2f);
    }
    // life 1 emitter second at time scale 2 is 0.5 s of world time: 15 frames drawn (ages 0 .. 14 steps, 5379), gone
    // in the 16th tick (the 17th when the float sum of the steps stays just below the life)
    Block b2;
    b2.u(psbf::kBurst, 1).f(psbf::kCap, 1.0f).f(psbf::kTimeScale, 2.0f);
    SimOptions o;
    o.burst = BurstRule::TopUpToCount;
    ParticleEmitter f = make(b2, known(), o);
    int ticks = 0;
    do {
        CHECK_OK(f.tick(kDt));
        ++ticks;
    } while (f.live() > 0 && ticks < 100);
    CHECK(ticks >= 16 && ticks <= 17);
}

C5R_TEST(spin_sign_flags_and_the_start_angle) {
    Block bl;
    bl.f(psbf::kRate, 6000.0f).f(psbf::kSpinMin, 1.0f).f(psbf::kSpinMax, 2.0f).f(psbf::kCap, 1000.0f);
    auto angles = [&](uint32_t flags, uint32_t flags2, std::vector<float>& a0, std::vector<float>& a1) {
        bl.u(psbf::kFlags, flags).u(psbf::kFlags2, flags2);
        ParticleEmitter e = make(bl);
        CHECK_OK(e.tick(kDt));
        std::map<uint32_t, float> first;
        for (const ParticleDraw& d : e.draws()) first[d.id] = d.angle;
        CHECK_OK(e.tick(kDt));
        a0.clear();
        a1.clear();
        for (const ParticleDraw& d : e.draws())
            if (first.count(d.id)) {
                a0.push_back(first[d.id]);
                a1.push_back(d.angle);
            }
    };
    std::vector<float> a0, a1;
    angles(kSpinPositive, 0, a0, a1);
    CHECK(!a0.empty());
    // the first draw shows the start angle s (5379: a newborn is drawn before its first update); the next adds s dt
    for (size_t i = 0; i < a0.size(); ++i)
        CHECK(a0[i] > 0 && a1[i] - a0[i] > 0 && near(a1[i] - a0[i], a0[i] * kDt, 2e-3f));
    angles(kSpinNegative, 0, a0, a1);
    for (size_t i = 0; i < a0.size(); ++i) CHECK(a0[i] < 0 && a1[i] < a0[i]);
    angles(0, 0, a0, a1);
    int pos = 0, neg = 0;
    for (float a : a0) (a > 0 ? pos : neg)++;
    CHECK(pos > 50 && neg > 50);
    angles(0, kSpinOff, a0, a1);   // spin 0, the angle keeps the draw
    for (size_t i = 0; i < a0.size(); ++i) CHECK(a0[i] == a1[i] && std::fabs(a0[i]) >= 1.0f && std::fabs(a0[i]) < 2.0f);
}

C5R_TEST(three_size_keys_and_the_one_draw_flag) {
    Block bl;
    bl.f(psbf::kSizeMin, 10.0f).f(psbf::kSizeMax, 20.0f).f(psbf::kSizeMin + 4, 30.0f).f(psbf::kSizeMax + 4, 40.0f);
    bl.f(psbf::kSizeMin + 8, 0.0f).f(psbf::kSizeMax + 8, 0.0f).f(psbf::kSizeMidT, 0.25f);
    bl.u(psbf::kBurst, 1).f(psbf::kCap, 1.0f).f(psbf::kLifeMin, 1.2f).f(psbf::kLifeMax, 1.2f);
    bl.f(psbf::kSizeRow, 0.5f).f(psbf::kSizeRow + 4, 2.0f);
    SimOptions o;
    o.burst = BurstRule::TopUpToCount;
    Placement pl = known();
    pl.systemScale = 2.0f;
    ParticleEmitter e = make(bl, pl, o);
    // follow the size along the life: the per-axis row scales the draw record only
    for (int i = 0; i < 40 && (i == 0 || e.live()); ++i) {
        CHECK_OK(e.tick(kDt));
        if (e.draws().empty()) break;
        const ParticleDraw& d = e.draws()[0];
        float u = d.age / d.life;
        float s = d.size[0] / 0.5f;   // undo the size row's x
        CHECK(near(d.size[1], s * 2.0f, 1e-4f));
        // on [0, 0.25] the size runs from key 0 (20..40 after the scale) to key 1 (60..80); on [0.25, 1] to 0
        if (u <= 0.25f) CHECK(s >= 20.0f - 1e-3f && s <= 80.0f + 1e-3f);
        else CHECK(s <= 80.0f + 1e-3f && s >= 0.0f);
    }
    // exact values: min == max per key
    Block b2;
    b2.f(psbf::kSizeMin, 10.0f).f(psbf::kSizeMax, 10.0f).f(psbf::kSizeMin + 4, 30.0f).f(psbf::kSizeMax + 4, 30.0f);
    b2.f(psbf::kSizeMin + 8, 0.0f).f(psbf::kSizeMax + 8, 0.0f).f(psbf::kSizeMidT, 0.25f);
    b2.u(psbf::kBurst, 1).f(psbf::kCap, 1.0f).f(psbf::kLifeMin, 1.2f).f(psbf::kLifeMax, 1.2f);
    ParticleEmitter f = make(b2, known(), o);
    int shown = 0;
    for (int i = 0; i < 40 && (i == 0 || f.live()); ++i) {
        CHECK_OK(f.tick(kDt));
        if (f.draws().empty()) break;
        const ParticleDraw& d = f.draws()[0];
        float u = d.age / d.life;
        float want = u <= 0.25f ? 10.0f + (30.0f - 10.0f) * (u / 0.25f) : 30.0f + (0.0f - 30.0f) * ((u - 0.25f) / 0.75f);
        CHECK(near(d.size[0], want, 1e-3f));
        ++shown;
    }
    CHECK(shown >= 35);   // life 1.2 s: 36 frames at 1/30 s
    // one draw for all three keys (+0x308 flag 1): a constant size
    b2.u(psbf::kFlags2, kOneSizeDraw);
    ParticleEmitter g = make(b2, known(), o);
    for (int i = 0; i < 30 && (i == 0 || g.live()); ++i) {
        CHECK_OK(g.tick(kDt));
        if (!g.draws().empty()) CHECK(near(g.draws()[0].size[0], 10.0f));
    }
}

C5R_TEST(four_colour_keys_at_their_times) {
    Block bl;
    const float keys[4][4] = {{1, 0, 0, 0.4f}, {0, 1, 0, 0.25f}, {0, 0, 1, 0.125f}, {1, 1, 1, 0}};
    for (int k = 0; k < 4; ++k)
        for (int c = 0; c < 4; ++c) bl.f(psbf::kColourKeys + 16 * k + 4 * c, keys[k][c]);
    bl.f(psbf::kColourT1, 0.3f).f(psbf::kColourT2, 0.6f).f(psbf::kColour1, 0.5f);
    bl.u(psbf::kBurst, 1).f(psbf::kCap, 1.0f).f(psbf::kLifeMin, 1.5f).f(psbf::kLifeMax, 1.5f);
    SimOptions o;
    o.burst = BurstRule::TopUpToCount;
    ParticleEmitter e = make(bl, known(), o);
    int seen = 0;
    for (int i = 0; i < 60 && (i == 0 || e.live()); ++i) {
        CHECK_OK(e.tick(kDt));
        if (e.draws().empty()) break;
        const ParticleDraw& d = e.draws()[0];
        float u = d.age / d.life;
        const float* a;
        const float* b;
        float t;
        if (u <= 0.3f) { a = keys[0]; b = keys[1]; t = u / 0.3f; }
        else if (u <= 0.6f) { a = keys[1]; b = keys[2]; t = (u - 0.3f) / 0.3f; }
        else { a = keys[2]; b = keys[3]; t = (u - 0.6f) / 0.4f; }
        for (int c = 0; c < 4; ++c) CHECK(near(d.rgba[c], a[c] + (b[c] - a[c]) * t, 1e-3f));
        CHECK(near(d.tint[0], 0.5f) && near(d.tint[3], 1.0f));
        ++seen;
    }
    CHECK(seen >= 44);
    // key time 1 after key time 2 (11 blocks of the install): decoded, the middle segment empty: key 0 -> key 1 up to
    // t1, then key 2 -> key 3 from t2 [I]
    bl.f(psbf::kColourT1, 0.5f).f(psbf::kColourT2, 0.4f);
    ParticleEmitter f = make(bl, known(), o);
    seen = 0;
    for (int i = 0; i < 60 && (i == 0 || f.live()); ++i) {
        CHECK_OK(f.tick(kDt));
        if (f.draws().empty()) break;
        const ParticleDraw& d = f.draws()[0];
        const float u = d.age / d.life;
        const float want = u <= 0.5f ? 0.4f + (0.25f - 0.4f) * (u / 0.5f) : 0.125f + (0.0f - 0.125f) * ((u - 0.4f) / 0.6f);
        CHECK(near(d.rgba[3], want, 1e-3f));
        ++seen;
    }
    CHECK(seen >= 44);
}

// ---------------------------------------------------------------------------------------------- the first frame (5379)
// The EXE draws a particle first at its birth age (effects-server.md 7.6 on task-4794-effect-checks, cause 1 [L]: a
// flash's alpha per frame 255, 180, 104, ... in stock against 178, 104, 86, ... while the newborns took their birth
// tick's update). A two-key colour ramp (key 0 -> key 1 over the whole life): the first draw record carries key 0, age 0,
// the birth point, the start velocity and the start angle; each later record is one step on; a life of 5.5 steps shows
// 6 frames (ages 0 .. 5 steps). A moved emitter's newborns keep their sub-tick ages (all below one step, the newest 0).
C5R_TEST(first_draw_is_at_the_birth_age) {
    Block bl;
    const float k0[4] = {1.0f, 0.5f, 0.25f, 1.0f};
    for (int c = 0; c < 4; ++c) {
        bl.f(psbf::kColourKeys + 4 * c, k0[c]);
        for (int k = 1; k < 4; ++k) bl.f(psbf::kColourKeys + 16 * k + 4 * c, 0.0f);
    }
    bl.f(psbf::kColourT1, 1.0f).f(psbf::kColourT2, 1.0f);
    const float dt = 1.0f / 60.0f, life = 5.5f * dt;
    bl.u(psbf::kBurst, 1).f(psbf::kCap, 1.0f).f(psbf::kLifeMin, life).f(psbf::kLifeMax, life);
    bl.f(psbf::kSpeedMin, 30.0f).f(psbf::kSpeedMax, 30.0f).f(psbf::kSpinMin, 2.0f).f(psbf::kSpinMax, 2.0f);
    bl.f(psbf::kGravity, -10.0f).u(psbf::kFlags, kSpinPositive);
    SimOptions o;
    o.burst = BurstRule::TopUpToCount;
    ParticleEmitter e = make(bl, known(), o);
    std::vector<float> alpha;
    for (int i = 0; i < 20 && (i == 0 || e.live()); ++i) {
        CHECK_OK(e.tick(dt));
        if (e.draws().empty()) break;
        const ParticleDraw& d = e.draws()[0];
        if (i == 0) {   // the birth state, drawn
            if (!(d.age == 0.0f && d.rgba[3] == 1.0f))
                std::printf("  first draw: age %g (want 0), rgba %g %g %g %g (want key 0: 1 0.5 0.25 1)\n", d.age, d.rgba[0],
                            d.rgba[1], d.rgba[2], d.rgba[3]);
            CHECK(d.age == 0.0f);
            for (int c = 0; c < 4; ++c) CHECK(d.rgba[c] == k0[c]);
            CHECK(d.pos.x == 0.0f && d.pos.y == 0.0f && d.pos.z == 0.0f);
            CHECK(near(d.vel.y, 30.0f) && d.vel.z == 0.0f);
            CHECK(near(d.angle, 2.0f));
        } else if (i == 1) {   // one step on: pos += v dt, then v += G g dt; angle += spin dt
            CHECK(near(d.age, dt));
            CHECK(near(d.pos.y, 30.0f * dt) && d.pos.z == 0.0f && near(d.vel.z, -10.0f * dt));
            CHECK(near(d.angle, 2.0f + 2.0f * dt));
        }
        alpha.push_back(d.rgba[3]);
    }
    std::printf("first_draw: %zu frames, alpha", alpha.size());
    for (float a : alpha) std::printf(" %.4f", a);
    std::printf("\n");
    CHECK(alpha.size() == 6);
    for (size_t i = 0; i < alpha.size(); ++i) CHECK(near(alpha[i], 1.0f - static_cast<float>(i) / 5.5f, 1e-3f));
    // a moved emitter: the tick's births along the path keep their sub-tick ages; the older particles take one step
    Block m;
    m.f(psbf::kRate, 240.0f).f(psbf::kCap, 1000.0f).f(psbf::kLifeMin, 10.0f).f(psbf::kLifeMax, 10.0f);
    ParticleEmitter f = make(m);
    CHECK_OK(f.tick(kDt));   // 8 births at the origin, age 0
    for (const ParticleDraw& d : f.draws()) CHECK(d.age == 0.0f);
    M4 w;
    w.m[12] = 80;
    f.move(w);
    CHECK_OK(f.tick(kDt));   // 8 births along x 0..80
    int newborn = 0, newest = 0;
    for (const ParticleDraw& d : f.draws()) {
        if (d.id < 8) {
            CHECK(near(d.age, kDt));
        } else {
            ++newborn;
            CHECK(d.age >= 0.0f && d.age < kDt);
            if (d.age == 0.0f) newest += near(d.pos.x, 80.0f, 1e-3f) ? 1 : 0;
        }
    }
    CHECK(newborn == 8 && newest == 1);
}

// 5422 (effects-server.md 5.30) [C, 4788's records]: stock draws size and colour at the age a particle had before its
// latest update, position and angle after it (SimOptions::curveBeforeStep); and a tick's burst births take that tick's
// update before their first draw (SimOptions::burstBirthUpdate). Both off by default (4789's reading, 5379's first
// draw); render_particles=1's scene turns them on. A linear alpha ramp 1 -> 0 and size 10 -> 20 over a life of 10.5
// steps, speed 30 along +y, no gravity.
namespace {
struct Rec {
    float age, alpha, size, y;
};
std::vector<Rec> firstParticle(bool burst, bool curveBeforeStep, bool burstBirthUpdate, int ticks = 14) {
    Block bl;
    for (int c = 0; c < 4; ++c)
        for (int k = 1; k < 4; ++k) bl.f(psbf::kColourKeys + 16 * k + 4 * c, c == 3 ? 0.0f : 1.0f);
    bl.f(psbf::kColourT1, 1.0f).f(psbf::kColourT2, 1.0f).f(psbf::kSizeMidT, 1.0f);
    for (int a = 0; a < 3; ++a) bl.f(psbf::kSizeMin + 4 * a, a == 0 ? 10.0f : 20.0f).f(psbf::kSizeMax + 4 * a, a == 0 ? 10.0f : 20.0f);
    const float life = 10.5f * kDt;
    bl.f(psbf::kLifeMin, life).f(psbf::kLifeMax, life).f(psbf::kSpeedMin, 30.0f).f(psbf::kSpeedMax, 30.0f);
    bl.f(psbf::kCap, 100.0f);
    if (burst)
        bl.u(psbf::kBurst, 1);
    else
        bl.f(psbf::kRate, 30.0f);   // one birth a tick of 1/30 s
    SimOptions o;
    o.burst = BurstRule::TopUpToCount;
    o.curveBeforeStep = curveBeforeStep;
    o.burstBirthUpdate = burstBirthUpdate;
    Placement pl = known();
    pl.gravity = V3{0, 0, 0};
    ParticleEmitter e = make(bl, pl, o);
    std::vector<Rec> out;
    for (int i = 0; i < ticks; ++i) {
        CHECK_OK(e.tick(kDt));
        for (const ParticleDraw& d : e.draws())
            if (d.id == 0) out.push_back(Rec{d.age, d.rgba[3], d.size[0], d.pos.y});
    }
    return out;
}
void printRecs(const char* what, const std::vector<Rec>& r) {
    std::printf("  %s: %zu frames, age/alpha/size/y", what, r.size());
    for (const Rec& x : r) std::printf(" %.4f/%.4f/%.3f/%.3f", x.age / kDt, x.alpha, x.size, x.y);
    std::printf("\n");
}
}  // namespace

C5R_TEST(curves_lag_the_age_step_and_bursts_take_their_first_update) {
    const float n = 10.5f;
    // off (the default): steady and burst alike, frame k at age k steps, curve at age k (5379's first draw)
    std::vector<Rec> r = firstParticle(false, false, false);
    printRecs("steady, off", r);
    CHECK(r.size() == 11);
    for (size_t k = 0; k < r.size(); ++k)
        CHECK(near(r[k].alpha, 1.0f - static_cast<float>(k) / n, 1e-3f) && near(r[k].y, 30.0f * kDt * k, 1e-3f));
    // steady, curveBeforeStep: frame 0 at the birth state; frame k >= 1 has moved k steps and shows the curve of age
    // k - 1 (alpha 1, 1, 1 - 1/n, ...; size 10, 10, 10 + 10/n, ...); its age (the draw record's) is still k steps
    r = firstParticle(false, true, false);
    printRecs("steady, curve before the step", r);
    CHECK(r.size() == 11);
    for (size_t k = 0; k < r.size(); ++k) {
        const float ca = k == 0 ? 0.0f : static_cast<float>(k - 1);
        CHECK(near(r[k].alpha, 1.0f - ca / n, 1e-3f));
        CHECK(near(r[k].size, 10.0f + 10.0f * ca / n, 1e-3f));
        CHECK(near(r[k].y, 30.0f * kDt * k, 1e-3f) && near(r[k].age, kDt * k, 1e-3f));
    }
    // burst, both on: the birth tick's update comes before the first draw: frame k has moved k + 1 steps, age k + 1,
    // and shows the curve of age k (the flash's key 0 first, 5.18); it dies a frame earlier (10 frames, not 11)
    r = firstParticle(true, true, true);
    printRecs("burst, both on", r);
    CHECK(r.size() == 10);
    for (size_t k = 0; k < r.size(); ++k) {
        CHECK(near(r[k].alpha, 1.0f - static_cast<float>(k) / n, 1e-3f));
        CHECK(near(r[k].size, 10.0f + 10.0f * static_cast<float>(k) / n, 1e-3f));
        CHECK(near(r[k].y, 30.0f * kDt * (k + 1), 1e-3f) && near(r[k].age, kDt * (k + 1), 1e-3f));
    }
    // steady births are not burst births: burstBirthUpdate leaves them as curveBeforeStep alone has them
    std::vector<Rec> s = firstParticle(false, true, true);
    CHECK(s.size() == 11);
    for (size_t k = 0; k < s.size() && k < 11; ++k)
        CHECK(near(s[k].alpha, k == 0 ? 1.0f : 1.0f - static_cast<float>(k - 1) / n, 1e-3f) &&
              near(s[k].y, 30.0f * kDt * k, 1e-3f));
}

// ---------------------------------------------------------------------------------------------- motion
// v += (F + k v) dt; pos += v dt; v += G g dt (semi-implicit, gravity enters the position one step late) [C]
C5R_TEST(motion_drag_and_gravity_order) {
    Block bl;
    bl.u(psbf::kBurst, 1).f(psbf::kCap, 1.0f).f(psbf::kLifeMin, 10.0f).f(psbf::kLifeMax, 10.0f);
    bl.f(psbf::kSpeedMin, 30.0f).f(psbf::kSpeedMax, 30.0f).f(psbf::kGravity, -10.0f).f(psbf::kDrag, -0.5f);
    SimOptions o;
    o.burst = BurstRule::TopUpToCount;
    Placement pl = known();
    pl.gravity = V3{0, 0, 3};
    pl.systemScale = 2.0f;   // G x systemScale
    ParticleEmitter e = make(bl, pl, o);
    // the direction of a shape that is not read is +up of the file frame (y); identity placement: world y
    double vy = 30, vz = 0, py = 0, pz = 0;
    const double k = -0.5, g = 3.0 * 2.0 * -10.0;
    for (int i = 0; i < 60; ++i) {
        CHECK_OK(e.tick(kDt));
        if (i > 0) {   // 5379: the birth tick draws the birth state; the steps start on the next tick
            vy += k * vy * kDt;
            vz += k * vz * kDt;
            py += vy * kDt;
            pz += vz * kDt;
            vz += g * kDt;
        }
        CHECK(e.draws().size() == 1);
        if (e.draws().size() != 1) break;
        const ParticleDraw& d = e.draws()[0];
        CHECK(near(d.pos.y, static_cast<float>(py), 1e-3f) && near(d.pos.z, static_cast<float>(pz), 1e-3f));
        CHECK(near(d.vel.z, static_cast<float>(vz), 1e-3f) && std::fabs(d.pos.x) < 1e-4f);
    }
    CHECK(e.counters().shapeFallback == 0);   // the plain block is shape 0 with A-D = 0: point 0, direction +y
    // motion off: the particle stays at its birth point
    o.motion = false;
    ParticleEmitter f = make(bl, pl, o);
    for (int i = 0; i < 10; ++i) CHECK_OK(f.tick(kDt));
    CHECK(f.draws().size() == 1 && f.draws()[0].pos.y == 0.0f && f.draws()[0].pos.z == 0.0f);
    // the motion delay: still for N updates after the birth tick's draw (5379), then the same steps
    o.motion = true;
    o.motionDelayTicks = 2;
    ParticleEmitter h = make(bl, pl, o);
    CHECK_OK(h.tick(kDt));
    CHECK_OK(h.tick(kDt));
    CHECK_OK(h.tick(kDt));
    CHECK(h.draws().size() == 1 && h.draws()[0].pos.y == 0.0f);
    CHECK_OK(h.tick(kDt));
    CHECK(h.draws().size() == 1 && h.draws()[0].pos.y > 0.0f);
}

// ---------------------------------------------------------------------------------------------- long frames (5383)
// Explicit drag on a long frame: one tick multiplies v by 1 + drag x dt x +0x220. Stock does the same: the game's frame
// time (a millisecond tick difference, no bound) reaches Fork unchanged, and Fork makes one explicit step per particle
// per tick with no clamp and no sub-step (effects-server.md 5.19, the read of 2026-12-08) [C], so with
// drag x +0x220 x dt <= -1 the velocity stops or reverses, as in stock. A pin of that behaviour (not a failing-first
// case: main already does it). The emitter is AIRSHIP_MUZBLAST_1's SmokeBarrel in kind (time scale 9, drag -7/3;
// freeze at 1 / 21 s = 47.6 ms), synthetic: no game data.
C5R_TEST(drag_on_a_long_frame_is_one_explicit_step) {
    Block bl;
    bl.u(psbf::kBurst, 1).f(psbf::kCap, 1.0f).f(psbf::kLifeMin, 10.0f).f(psbf::kLifeMax, 10.0f);
    bl.f(psbf::kSpeedMin, 50.0f).f(psbf::kSpeedMax, 50.0f).f(psbf::kDrag, -7.0f / 3.0f).f(psbf::kTimeScale, 9.0f);
    Placement pl = known();
    pl.gravity = V3{0, 0, 0};
    // each emitter first takes a birth tick: since 5379 (5.18) a newborn's first record is at its birth age (no update)
    // one frame of 0.1 s: dt_e 0.9, v = 50 (1 - 2.1) = -55 (reversed), pos = -55 x 0.9 = -49.5
    ParticleEmitter e = make(bl, pl);
    CHECK_OK(e.tick(kDt));
    CHECK_OK(e.tick(0.1f));
    REQUIRE_SHAPE(e.draws().size() == 1);
    CHECK(near(e.draws()[0].vel.y, -55.0f, 1e-3f) && near(e.draws()[0].pos.y, -49.5f, 1e-3f));
    // the freeze: a frame of exactly 1 / 21 s stops the particle (v = 0, pos unchanged)
    ParticleEmitter f = make(bl, pl);
    CHECK_OK(f.tick(kDt));
    CHECK_OK(f.tick(1.0f / 21.0f));
    REQUIRE_SHAPE(f.draws().size() == 1);
    CHECK(std::fabs(f.draws()[0].vel.y) < 1e-3f && std::fabs(f.draws()[0].pos.y) < 1e-3f);
    // the same 0.1 s as two frames of 0.05 s: v = 50 (1 - 1.05)^2 = 0.125 (the step depends on the frame split)
    ParticleEmitter g = make(bl, pl);
    CHECK_OK(g.tick(kDt));
    CHECK_OK(g.tick(0.05f));
    CHECK_OK(g.tick(0.05f));
    REQUIRE_SHAPE(g.draws().size() == 1);
    CHECK(near(g.draws()[0].vel.y, 0.125f, 1e-2f));
    // a 30 fps frame: v = 50 (1 - 0.7) = 15, forward
    ParticleEmitter h = make(bl, pl);
    CHECK_OK(h.tick(kDt));
    CHECK_OK(h.tick(1.0f / 30.0f));
    REQUIRE_SHAPE(h.draws().size() == 1);
    CHECK(near(h.draws()[0].vel.y, 15.0f, 1e-3f));
}

// ---------------------------------------------------------------------------------------------- gravity (5285)
// G = (0, 0, 1), world up, by default; times the system scale (+0x330) and +0x1E0; not turned by the placement
// (effects-server.md 5.11.8) [C]. The caller may override it.
C5R_TEST(gravity_is_world_up_by_default) {
    Block bl;
    bl.u(psbf::kBurst, 1).f(psbf::kCap, 1.0f).f(psbf::kLifeMin, 10.0f).f(psbf::kLifeMax, 10.0f).f(psbf::kGravity, -10.0f);
    Placement pl;   // nothing named
    ParticleEmitter e = make(bl, pl);
    CHECK_OK(e.tick(kDt));   // 5379: the birth tick draws the birth state (no step yet)
    CHECK(e.draws().size() == 1);
    if (e.draws().size() == 1) CHECK(e.draws()[0].vel.z == 0.0f && e.draws()[0].pos.z == 0.0f);
    CHECK_OK(e.tick(kDt));
    CHECK(e.draws().size() == 1);
    if (e.draws().size() == 1) {
        const ParticleDraw& d = e.draws()[0];
        CHECK(near(d.vel.z, -10.0f * kDt) && d.vel.x == 0.0f && d.vel.y == 0.0f);
        CHECK(d.pos.z == 0.0f);   // gravity enters the position one step late
    }
    CHECK_OK(e.tick(kDt));
    if (e.draws().size() == 1) CHECK(near(e.draws()[0].pos.z, -10.0f * kDt * kDt) && near(e.draws()[0].vel.z, -20.0f * kDt));
    for (const std::string& s : e.log()) CHECK(s.find("gravity") == std::string::npos);
    // times the system scale; a turned placement (file y -> world z, scale 3) does not turn G
    Placement t;
    t.systemScale = 2.0f;
    t.world.m[0] = 3;
    t.world.m[5] = 0; t.world.m[6] = 3;
    t.world.m[9] = -3; t.world.m[10] = 0;
    ParticleEmitter f = make(bl, t);
    CHECK_OK(f.tick(kDt));
    CHECK_OK(f.tick(kDt));
    if (f.draws().size() == 1) {
        const ParticleDraw& d = f.draws()[0];
        CHECK(near(d.vel.z, -20.0f * kDt) && d.vel.x == 0.0f && d.vel.y == 0.0f);
    }
    // the caller's override
    Placement o;
    o.gravity = V3{0, 0, 0};
    ParticleEmitter g = make(bl, o);
    CHECK_OK(g.tick(kDt));
    CHECK_OK(g.tick(kDt));
    if (g.draws().size() == 1) CHECK(g.draws()[0].vel.z == 0.0f);
    // Strict no longer refuses for gravity
    SimOptions so;
    so.strict = true;
    ParticleEmitter h;
    CHECK_OK(h.init(bl.decode(), Placement(), so, 1));
}

// ---------------------------------------------------------------------------------------------- shapes (5285)
// The table of effects-server.md 5.11.8 [C]: x, y, z in the file frame (y up); u1, u2, ... the shape's draws in order;
// the cone direction's two draws after the point's [I].
C5R_TEST(shape_box_kinds_0_4_9_and_the_cone_direction) {
    const float A = 20, B = 10, C = 4, D = 5;
    ShapeRun r = runShape(shapeBlock(0, A, B, C, D), 60, 5);
    checkShape(r, [&](const std::vector<float>& u, V3& p, V3& d) {
        p = V3{(u[0] - 0.5f) * A, (u[2] - 0.5f) * C, (u[1] - 0.5f) * B};   // A wide in x, B in z, C high
        d = coneDir(u[3], u[4], D);
    });
    const float edge = std::atan(D / 10.0f);
    for (const ParticleDraw& q : r.d) {
        CHECK(std::acos(std::min(1.0f, q.vel.y)) <= edge + 1e-4f);
        CHECK(std::fabs(q.pos.x) <= A / 2 && std::fabs(q.pos.z) <= B / 2 && std::fabs(q.pos.y) <= C / 2);
    }
    // kinds 4 (the same function) and 9 (the emitter's slot, default the box) give the same births
    for (uint32_t kind : {4u, 9u}) {
        ShapeRun s = runShape(shapeBlock(kind, A, B, C, D), 60, 5);
        CHECK(s.d.size() == r.d.size());
        for (size_t i = 0; i < s.d.size() && i < r.d.size(); ++i)
            CHECK(nearV(s.d[i].pos, r.d[i].pos, 0) && nearV(s.d[i].vel, r.d[i].vel, 0));
    }
    // D = 0: straight up
    ShapeRun z = runShape(shapeBlock(0, A, B, C, 0), 20, 5);
    for (const ParticleDraw& q : z.d) CHECK(q.vel.x == 0.0f && q.vel.z == 0.0f && near(q.vel.y, 1.0f));
}

C5R_TEST(shape_ellipsoid_surface_1_and_fill_5) {
    const float A = 6, B = 4, C = 3;
    ShapeRun r = runShape(shapeBlock(1, A, B, C, 9), 60, 2);
    checkShape(r, [&](const std::vector<float>& u, V3& p, V3& d) {
        const float t = 3.14159265359f * u[0], s = kTwoPi * u[1];
        p = V3{A * std::sin(s) * std::cos(t), C * std::cos(s), B * std::sin(s) * std::sin(t)};
        d = norm3(p);   // radial
    });
    for (const ParticleDraw& q : r.d) {
        const float e = q.pos.x * q.pos.x / (A * A) + q.pos.z * q.pos.z / (B * B) + q.pos.y * q.pos.y / (C * C);
        CHECK(near(e, 1.0f, 1e-3f));   // on the surface
    }
    ShapeRun f = runShape(shapeBlock(5, A, B, C, 9), 60, 5);
    checkShape(f, [&](const std::vector<float>& u, V3& p, V3& d) {
        const float t = 3.14159265359f * u[3], s = kTwoPi * u[4];
        p = V3{u[0] * A * std::sin(s) * std::cos(t), u[2] * C * std::cos(s), u[1] * B * std::sin(s) * std::sin(t)};
        d = norm3(p);
    });
    for (const ParticleDraw& q : f.d) {
        const float e = q.pos.x * q.pos.x / (A * A) + q.pos.z * q.pos.z / (B * B) + q.pos.y * q.pos.y / (C * C);
        CHECK(e <= 1.0f + 1e-3f);   // inside
    }
}

C5R_TEST(shape_cone_surface_2_and_solid_cone_6) {
    const float A = 8, B = 12, C = 5, D = 3;
    ShapeRun r = runShape(shapeBlock(2, A, B, C, D), 60, 4);
    checkShape(r, [&](const std::vector<float>& u, V3& p, V3& d) {
        const float h = u[0] * B, phi = kTwoPi * u[1], w = 1.0f - h / B;
        p = V3{A * w * std::cos(phi), h, C * w * std::sin(phi)};
        d = coneDir(u[2], u[3], D);
    });
    for (const ParticleDraw& q : r.d) {   // on the cone surface: base ellipse A x C at y = 0, apex at y = B
        const float w = 1.0f - q.pos.y / B;
        CHECK(q.pos.y >= 0 && q.pos.y < B);
        CHECK(near(q.pos.x * q.pos.x / (A * A) + q.pos.z * q.pos.z / (C * C), w * w, 1e-3f));
    }
    // B about 0 (|B| <= 1e-4): the point is (0, h, 0)
    ShapeRun flat = runShape(shapeBlock(2, A, 0.00005f, C, D), 20, 4);
    for (const ParticleDraw& q : flat.d) CHECK(q.pos.x == 0.0f && q.pos.z == 0.0f && q.pos.y >= 0.0f && q.pos.y < 0.0001f);
    ShapeRun s = runShape(shapeBlock(6, A, B, C, D), 60, 7);
    checkShape(s, [&](const std::vector<float>& u, V3& p, V3& d) {
        const float rx = u[0] * A, rz = u[1] * C, H = u[2] * B + 1e-5f, h = u[3] * H, phi = kTwoPi * u[4];
        const float w = 1.0f - h / H;
        p = V3{rx * w * std::cos(phi), h, rz * w * std::sin(phi)};
        d = coneDir(u[5], u[6], D);
    });
}

C5R_TEST(shape_cylinder_surface_3_and_disc_7) {
    const float A = 7, B = 9, C = 2;
    ShapeRun r = runShape(shapeBlock(3, A, B, C, 4), 60, 2);
    checkShape(r, [&](const std::vector<float>& u, V3& p, V3& d) {
        const float phi = kTwoPi * u[1];
        p = V3{A * std::cos(phi), u[0] * B, C * std::sin(phi)};
        d = norm3(p);
    });
    for (const ParticleDraw& q : r.d)
        CHECK(near(q.pos.x * q.pos.x / (A * A) + q.pos.z * q.pos.z / (C * C), 1.0f, 1e-3f) && q.pos.y >= 0 && q.pos.y < B);
    ShapeRun s = runShape(shapeBlock(7, A, B, C, 4), 60, 5);
    checkShape(s, [&](const std::vector<float>& u, V3& p, V3& d) {
        const float phi = kTwoPi * u[4];
        p = V3{u[0] * A * std::cos(phi), u[3] * u[2] * B, u[1] * C * std::sin(phi)};
        d = norm3(p);
    });
}

C5R_TEST(shape_point_8_and_spherical_caps_10_11) {
    ShapeRun r = runShape(shapeBlock(8, 5, 5, 5, 6), 40, 2);
    checkShape(r, [&](const std::vector<float>& u, V3& p, V3& d) {
        p = V3{0, 0, 0};
        d = coneDir(u[0], u[1], 6);
    });
    // 10: radius A, the azimuth's range B degrees, the cap's half angle C degrees from +y
    const float A = 4, B = 360, C = 30;
    ShapeRun c = runShape(shapeBlock(10, A, B, C, 0), 60, 2);
    checkShape(c, [&](const std::vector<float>& u, V3& p, V3& d) {
        const float a = u[0] * B * kDeg, b = u[1] * C * kDeg;
        p = V3{A * std::sin(b) * std::cos(a), A * std::cos(b), A * std::sin(b) * std::sin(a)};
        d = norm3(p);
    });
    for (const ParticleDraw& q : c.d) {
        CHECK(near(std::sqrt(q.pos.x * q.pos.x + q.pos.y * q.pos.y + q.pos.z * q.pos.z), A, 1e-3f));
        CHECK(q.pos.y >= A * std::cos(C * kDeg) - 1e-3f);   // within the cap
    }
    ShapeRun f = runShape(shapeBlock(11, A, B, C, 0), 60, 5);
    checkShape(f, [&](const std::vector<float>& u, V3& p, V3& d) {
        const float a = u[3] * B * kDeg, b = u[4] * C * kDeg;
        p = V3{u[0] * A * std::sin(b) * std::cos(a), u[2] * A * std::cos(b), u[1] * A * std::sin(b) * std::sin(a)};
        d = norm3(p);
    });
}

C5R_TEST(shape_kinds_above_11_fall_back_counted_and_strict_refuses) {
    for (uint32_t k = 0; k < kShapesRead; ++k) CHECK(shapeIsRead(k));
    CHECK(!shapeIsRead(12) && !shapeIsRead(255));
    CHECK(std::string(shapeName(0)) == "box" && std::string(shapeName(12)) == "shape12");
    Block bl = shapeBlock(12, 5, 5, 5, 5);
    ShapeRun r = runShape(bl, 10, 0);
    for (const ParticleDraw& q : r.d) CHECK(nearV(q.pos, V3{0, 0, 0}, 0) && nearV(q.vel, V3{0, 1, 0}, 0));
    bl.u(psbf::kBurst, 10).f(psbf::kCap, 10.0f);
    ParticleEmitter e = make(bl);
    CHECK_OK(e.tick(kDt));
    CHECK(e.counters().shapeFallback == 10);
    bool logged = false;
    for (const std::string& s : e.log()) logged |= s.find("shape12") != std::string::npos;
    CHECK(logged);
    SimOptions o;
    o.strict = true;
    ParticleEmitter f;
    CHECK_ERR(f.init(bl.decode(), known(), o, 1), Err::Unsupported);
    for (uint32_t k = 0; k < kShapesRead; ++k) {   // every read kind runs under Strict, nothing counted
        Block ok = shapeBlock(k, 5, 5, 5, 5);
        ok.u(psbf::kBurst, 5).f(psbf::kCap, 5.0f);
        ParticleEmitter g;
        CHECK_OK(g.init(ok.decode(), known(), o, 1));
        g.start();
        CHECK_OK(g.tick(kDt));
        CHECK(g.live() == 5 && g.counters().shapeFallback == 0);
    }
}

// Flag 0x8000 of +0x178: the path shape replaces +0x1F8's [C]. +0x280 = 0: p = 0, d = 0; values 1-2 need the point
// list (+0x28C, layout not read): counted, p = 0, d = (0, 0.1 +0x170 + u (+0x174 - +0x170), 0) as read; other values
// write nothing (p = d = 0).
C5R_TEST(path_shape_of_flag_8000) {
    Block bl = shapeBlock(3, 5, 5, 5, 5);
    bl.u(psbf::kFlags, kPathShape);
    ShapeRun r = runShape(bl, 10, 0);
    for (const ParticleDraw& q : r.d) CHECK(nearV(q.pos, V3{0, 0, 0}, 0) && nearV(q.vel, V3{0, 0, 0}, 0));
    bl.u(psbf::kPathFlags, 4);
    ShapeRun o4 = runShape(bl, 10, 0);
    for (const ParticleDraw& q : o4.d) CHECK(nearV(q.pos, V3{0, 0, 0}, 0) && nearV(q.vel, V3{0, 0, 0}, 0));
    bl.u(psbf::kPathFlags, 2);
    ShapeRun s = runShape(bl, 10, 1);   // speed 1 .. 1: d.y = 0.1, then x the speed draw 1
    for (const ParticleDraw& q : s.d) CHECK(nearV(q.pos, V3{0, 0, 0}, 0) && nearV(q.vel, V3{0, 0.1f, 0}));
    Block c = bl;
    c.u(psbf::kBurst, 10).f(psbf::kCap, 10.0f);
    ParticleEmitter e = make(c);
    CHECK_OK(e.tick(kDt));
    CHECK(e.counters().pathShapeNotApplied == 10 && e.counters().shapeFallback == 0);
    SimOptions so;
    so.strict = true;
    ParticleEmitter f;
    CHECK_ERR(f.init(c.decode(), known(), so, 1), Err::Unsupported);
    c.u(psbf::kPathFlags, 0);
    ParticleEmitter g;
    CHECK_OK(g.init(c.decode(), known(), so, 1));
}

C5R_TEST(box_ring_and_placement) {
    // shape 0's box (A 20 wide in x, B 10 in z, C 2 high), the file frame (y up) turned to the world's z up (x 90
    // degrees: file y -> world z, file z -> world -y), scaled by 3, placed at (100, 0, 0)
    Block bl = shapeBlock(0, 20, 10, 2, 0);
    bl.f(psbf::kRate, 300.0f).f(psbf::kCap, 1000.0f).f(psbf::kLifeMin, 10.0f).f(psbf::kLifeMax, 10.0f);
    Placement pl = known();
    pl.world.m[0] = 3;
    pl.world.m[5] = 0; pl.world.m[6] = 3;
    pl.world.m[9] = -3; pl.world.m[10] = 0;
    pl.world.m[12] = 100;
    SimOptions mo;
    mo.motion = false;
    ParticleEmitter e = make(bl, pl, mo);
    CHECK_OK(e.tick(kDt));
    CHECK(e.live() == 10);
    for (const ParticleDraw& d : e.draws()) {
        CHECK(d.pos.x >= 100 - 30 - 1e-3f && d.pos.x < 100 + 30);
        CHECK(d.pos.z >= -3 - 1e-3f && d.pos.z < 3);           // file y -1..1 -> world z
        CHECK(d.pos.y > -15 && d.pos.y <= 15 + 1e-3f);          // file z -5..5 -> world -y
    }
    // the files' empty box at +0x1FC (min above max, 100000 .. -100000) is read by no shape (5.11.8): births at the
    // shape's point, not 1e5 units away
    for (uint32_t kind : {0u, 8u}) {
        Block eb = shapeBlock(kind, 0, 0, 0, 0);
        eb.f(psbf::kRate, 300.0f).f(psbf::kCap, 1000.0f).f(psbf::kLifeMin, 10.0f).f(psbf::kLifeMax, 10.0f);
        eb.f(psbf::kBox, 100000.0f).f(psbf::kBox + 4, 100000.0f).f(psbf::kBox + 8, 100000.0f);
        eb.f(psbf::kBox + 12, -100000.0f).f(psbf::kBox + 16, -100000.0f).f(psbf::kBox + 20, -100000.0f);
        ParticleEmitter ee = make(eb, known(), mo);
        CHECK_OK(ee.tick(kDt));
        CHECK(ee.live() == 10 && ee.counters().shapeFallback == 0);
        for (const ParticleDraw& d : ee.draws()) CHECK(d.pos.x == 0.0f && d.pos.y == 0.0f && d.pos.z == 0.0f);
    }
    // the ring: radius 5 on the file's horizontal plane (x, z), shape 0 with A-C = 0 at the point 0
    Block r;
    r.f(psbf::kRate, 300.0f).f(psbf::kCap, 1000.0f).f(psbf::kLifeMin, 10.0f).f(psbf::kLifeMax, 10.0f);
    r.u(psbf::kFlags, kRing).f(psbf::kRingMin, 5.0f).f(psbf::kRingMax, 5.0f);
    ParticleEmitter f = make(r);
    CHECK_OK(f.tick(kDt));
    for (const ParticleDraw& d : f.draws()) {
        CHECK(near(std::sqrt(d.pos.x * d.pos.x + d.pos.z * d.pos.z), 5.0f, 1e-3f));
        CHECK(std::fabs(d.pos.y) < 1e-4f);
    }
    // the ring along a path object (flags 1-2 of +0x280): not applied, counted
    r.u(psbf::kPathFlags, 1);
    ParticleEmitter g = make(r);
    CHECK_OK(g.tick(kDt));
    CHECK(g.counters().pathNotApplied == g.counters().births && g.counters().births == 10);
}

C5R_TEST(moving_emitter_spreads_births_along_its_path) {
    Block bl;
    bl.f(psbf::kRate, 240.0f).f(psbf::kCap, 1000.0f).f(psbf::kLifeMin, 10.0f).f(psbf::kLifeMax, 10.0f);
    ParticleEmitter e = make(bl);
    CHECK_OK(e.tick(kDt));                 // 8 births at the origin
    M4 w;
    w.m[12] = 80;
    e.move(w);
    CHECK_OK(e.tick(kDt));                 // 8 births along x 0..80
    std::set<int> xs;
    std::set<int> ages;
    for (const ParticleDraw& d : e.draws())
        if (d.id >= 8) {
            CHECK(d.pos.x > 0 - 1e-3f && d.pos.x <= 80 + 1e-3f);
            xs.insert(static_cast<int>(std::lround(d.pos.x)));
            ages.insert(static_cast<int>(std::lround(d.age * 1e5)));
        }
    CHECK(xs.size() == 8 && ages.size() == 8);
    // emitter-local particles move with the emitter
    bl.u(psbf::kFlags, kEmitterLocal);
    ParticleEmitter f = make(bl);
    CHECK_OK(f.tick(kDt));
    std::vector<float> x0;
    for (const ParticleDraw& d : f.draws()) x0.push_back(d.pos.x);
    w.m[12] = 5;
    f.move(w);
    bl.f(psbf::kRate, 0.0f);
    CHECK_OK(f.tick(0.0f));
    for (size_t i = 0; i < x0.size() && i < f.draws().size(); ++i) CHECK(near(f.draws()[i].pos.x, x0[i] + 5.0f, 1e-3f));
}

C5R_TEST(age_flags_freeze_and_loop) {
    Block bl;
    bl.u(psbf::kBurst, 1).f(psbf::kCap, 1.0f).f(psbf::kLifeMin, 0.5f).f(psbf::kLifeMax, 0.5f);
    SimOptions o;
    o.burst = BurstRule::TopUpToCount;
    bl.u(psbf::kFlags, kAgeFreeze);
    ParticleEmitter e = make(bl, known(), o);
    for (int i = 0; i < 60; ++i) CHECK_OK(e.tick(kDt));
    CHECK(e.live() == 1 && e.draws().size() == 1 && e.draws()[0].age == 0.0f);
    bl.u(psbf::kFlags, kAgeLoop);
    ParticleEmitter f = make(bl, known(), o);
    bool wrapped = false;
    float last = 0;
    for (int i = 0; i < 60; ++i) {
        CHECK_OK(f.tick(kDt));
        CHECK(f.live() == 1);
        if (f.draws().size() == 1) {
            wrapped |= f.draws()[0].age < last;
            last = f.draws()[0].age;
        }
    }
    CHECK(wrapped && f.counters().deaths == 0);
}

C5R_TEST(texture_frames) {
    Block bl;
    bl.u(psbf::kBurst, 1).f(psbf::kCap, 1.0f).f(psbf::kLifeMin, 3.0f).f(psbf::kLifeMax, 3.0f);
    bl.u(psbf::kFrameCount, 4).f(psbf::kFrameRate, 2.0f).u(psbf::kFlags, kFrameAnimated);
    SimOptions o;
    o.burst = BurstRule::TopUpToCount;
    ParticleEmitter e = make(bl, known(), o);
    for (int i = 0; i < 80 && (i == 0 || e.live()); ++i) {
        CHECK_OK(e.tick(kDt));
        if (e.draws().empty()) break;
        const ParticleDraw& d = e.draws()[0];
        CHECK(d.frame == static_cast<uint32_t>(std::lround(2.0f * d.age)) % 4);
    }
    bl.u(psbf::kFlags, kFrameAnimated | kFrameHold);
    ParticleEmitter f = make(bl, known(), o);
    for (int i = 0; i < 80 && (i == 0 || f.live()); ++i) {
        CHECK_OK(f.tick(kDt));
        if (f.draws().empty()) break;
        const ParticleDraw& d = f.draws()[0];
        uint32_t want = static_cast<uint32_t>(std::lround(2.0f * d.age));
        CHECK(d.frame == (want > 3 ? 3u : want));
    }
    // a random frame per particle (flag 1), all inside the count
    Block r;
    r.f(psbf::kRate, 3000.0f).f(psbf::kCap, 1000.0f).u(psbf::kFrameCount, 4).u(psbf::kFlags, kFrameRandom);
    ParticleEmitter g = make(r);
    CHECK_OK(g.tick(kDt));
    std::set<uint32_t> fr;
    for (const ParticleDraw& d : g.draws()) {
        CHECK(d.frame < 4);
        fr.insert(d.frame);
    }
    CHECK(fr.size() == 4);
}

C5R_TEST(draw_record_rows) {
    Block bl;
    bl.u(psbf::kBurst, 1).f(psbf::kCap, 1.0f).f(psbf::kAngleRow, 90.0f).f(psbf::kAngleRow + 8, 180.0f);
    bl.f(psbf::kColour1, 0.2f).f(psbf::kColour1 + 4, 0.4f).f(psbf::kColour1 + 8, 0.6f).f(psbf::kSizeRow + 8, 3.0f);
    SimOptions o;
    o.burst = BurstRule::TopUpToCount;
    ParticleEmitter e = make(bl, known(), o);
    CHECK_OK(e.tick(kDt));
    CHECK(e.draws().size() == 1);
    if (e.draws().size() == 1) {
        const ParticleDraw& d = e.draws()[0];
        const float pi = 3.14159265f;
        // the angle is the particle's own (spin 0 here: 0); the row goes to TANGENT.y, not into the angle (ticket 4790,
        // effects-server.md 5.13: TANGENT.y = the row in 223 of 223 emitters, TANGENT.z's start without it in 22 of 22 rows)
        CHECK(near(d.angleRow[0], pi / 2) && near(d.angleRow[2], pi) && near(d.angle, 0.0f));
        CHECK(near(d.tint[0], 0.2f) && near(d.tint[1], 0.4f) && near(d.tint[2], 0.6f) && near(d.tint[3], 1.0f));
        CHECK(near(d.size[0], 10.0f) && near(d.size[2], 30.0f) && d.id == 0 && d.frame == 0);
    }
}

C5R_TEST(force_objects_are_counted_not_applied) {
    Block bl;
    bl.f(psbf::kRate, 30.0f).u(psbf::kForceCount, 1).u(psbf::kForceList, 0x3A0).f(0x4BC, 100.0f).f(0x4C0, 50.0f);
    ParticleEmitter e = make(bl);
    for (int i = 0; i < 5; ++i) CHECK_OK(e.tick(kDt));
    CHECK(e.counters().forcesNotApplied == 5);
    bool logged = false;
    for (const std::string& s : e.log()) logged |= s.find("force") != std::string::npos;
    CHECK(logged);
}

// ---------------------------------------------------------------------------------------------- refusals of the emitter
C5R_TEST(emitter_refusals) {
    Block bl;
    bl.f(psbf::kRate, 30.0f);
    EmitterParams p = bl.decode();
    ParticleEmitter none;
    CHECK_ERR(none.tick(kDt), Err::BadLayout);   // not initialised
    CHECK(none.draws().empty());
    const float nan = std::nanf("");
    struct PCase { const char* what; Placement pl; SimOptions o; };
    std::vector<PCase> cases;
    {
        PCase c{"scale 0", known(), SimOptions()};
        c.pl.systemScale = 0;
        cases.push_back(c);
    }
    {
        PCase c{"scale NaN", known(), SimOptions()};
        c.pl.systemScale = nan;
        cases.push_back(c);
    }
    {
        PCase c{"matrix NaN", known(), SimOptions()};
        c.pl.world.m[5] = nan;
        cases.push_back(c);
    }
    {
        PCase c{"gravity inf", known(), SimOptions()};
        c.pl.gravity.z = INFINITY;
        cases.push_back(c);
    }
    {
        PCase c{"rate multiplier < 0", known(), SimOptions()};
        c.pl.rateMult = -1;
        cases.push_back(c);
    }
    {
        PCase c{"cap multiplier NaN", known(), SimOptions()};
        c.pl.capMult = nan;
        cases.push_back(c);
    }
    {
        PCase c{"maxPerTick 0", known(), SimOptions()};
        c.o.maxPerTick = 0;
        cases.push_back(c);
    }
    {
        PCase c{"distance factor < 0", known(), SimOptions()};
        c.o.distanceFactor = -1;
        cases.push_back(c);
    }
    for (const PCase& c : cases) {
        ParticleEmitter e;
        c5r::Status s = e.init(p, c.pl, c.o, 1);
        if (s.code != Err::BadLayout) std::printf("init refusal '%s': got %s\n", c.what, s.str().c_str());
        CHECK(s.code == Err::BadLayout && !s.msg.empty());
        e.start();
        CHECK_ERR(e.tick(kDt), Err::BadLayout);   // a refused init leaves an emitter that does not run
        CHECK(e.live() == 0 && e.draws().empty());
    }
    // a bad tick changes nothing
    ParticleEmitter e = make(bl);
    for (int i = 0; i < 10; ++i) CHECK_OK(e.tick(kDt));
    size_t live = e.live();
    uint64_t ticks = e.counters().ticks;
    std::vector<ParticleDraw> before = e.draws();
    CHECK_ERR(e.tick(nan), Err::BadLayout);
    CHECK_ERR(e.tick(-kDt), Err::BadLayout);
    CHECK_ERR(e.tick(INFINITY), Err::BadLayout);
    CHECK(e.live() == live && e.counters().ticks == ticks && e.draws().size() == before.size());
    // not started: no births
    ParticleEmitter f;
    CHECK_OK(f.init(p, known(), SimOptions(), 1));
    for (int i = 0; i < 10; ++i) CHECK_OK(f.tick(kDt));
    CHECK(f.counters().births == 0);
}

// ---------------------------------------------------------------------------------------------- the emitter's matrix
// Ticket 5361 [C, effects-server.md 5.13.1 "Ticket 5361"]: the block's own matrix (+0x2B8) places the emitter before the
// placement. A point-shape emitter (direction file +y) whose matrix turns file y to +x and moves it by (2, 0, 0): at an
// identity placement every birth starts at (2, 0, 0) and flies along +x; under a placement that turns x to -y (the
// VisEffect Rotation z = -90 of a cannon's smoke) along -y. 16 zeros mean the identity; a non-finite entry is refused.
C5R_TEST(emitter_matrix_places_the_emitter) {
    Block bl;
    bl.u(psbf::kShape, 8).f(psbf::kShapeD, 0.0f);
    const float m[16] = {0, -1, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 2, 0, 0, 1};   // x -> -y, y -> +x, then + (2, 0, 0)
    for (int i = 0; i < 16; ++i) bl.f(psbf::kEmitterMatrix + 4 * i, m[i]);
    const EmitterParams p = bl.decode();
    CHECK(near(p.matrix[4], 1) && near(p.matrix[1], -1) && near(p.matrix[12], 2) && near(p.matrix[15], 1));
    ShapeRun r = runShape(bl, 5, 0);
    REQUIRE_SHAPE(r.d.size() == 5);
    for (const ParticleDraw& d : r.d) {
        if (!(nearV(d.pos, V3{2, 0, 0}) && nearV(d.vel, V3{1, 0, 0})))
            std::printf("  identity placement: pos (%g %g %g) vel (%g %g %g), want (2 0 0) and (1 0 0)\n", d.pos.x,
                        d.pos.y, d.pos.z, d.vel.x, d.vel.y, d.vel.z);
        CHECK(nearV(d.pos, V3{2, 0, 0}) && nearV(d.vel, V3{1, 0, 0}));
    }
    // emitterWorld: the emitter's matrix first, then the placement
    M4 place;   // x -> -y, y -> +x, then + (100, 0, 0)
    place.m[0] = 0;
    place.m[1] = -1;
    place.m[4] = 1;
    place.m[5] = 0;
    place.m[12] = 100;
    const M4 w = emitterWorld(p, place);
    CHECK(nearV(transformNormal(V3{0, 1, 0}, w), V3{0, -1, 0}));   // file +y -> +x -> -y
    CHECK(nearV(transformPoint(V3{0, 0, 0}, w), V3{100, -2, 0}));
    Placement pl;
    pl.world = place;
    bl.u(psbf::kBurst, 3).f(psbf::kCap, 3.0f).f(psbf::kSpeedMin, 1.0f).f(psbf::kSpeedMax, 1.0f);
    SimOptions o;
    o.motion = false;
    ParticleEmitter e = make(bl, pl, o);
    CHECK_OK(e.tick(kDt));
    REQUIRE_SHAPE(e.draws().size() == 3);
    for (const ParticleDraw& d : e.draws()) CHECK(nearV(d.pos, V3{100, -2, 0}) && nearV(d.vel, V3{0, -1, 0}));
    // 16 zeros: the identity (the synthetic blocks of these tests)
    Block z;
    const EmitterParams pz = z.decode();
    CHECK(near(pz.matrix[0], 1) && near(pz.matrix[5], 1) && near(pz.matrix[10], 1) && near(pz.matrix[15], 1));
    // a non-finite entry is refused, the field named
    Block bad;
    bad.f(psbf::kEmitterMatrix + 4 * 5, std::nanf(""));
    EmitterParams pb;
    const c5r::Status s = decodeEmitter(bad.b.data(), bad.b.size(), pb);
    CHECK(!s.ok() && s.code == Err::BadLayout && s.msg.find("emitter matrix") == 0);
    // flag 0x200 (the matrix also times the previous world) is counted, not applied
    Block ch;
    ch.u(psbf::kFlags, kMatrixChained);
    ParticleEmitter ec = make(ch);
    CHECK(ec.counters().matrixChained == 1);
}

// 5374 (effects-server.md, the 5374 section) [C, the read of 2026-12-08]: an emitter is created at its own matrix A;
// each placement S (the effect's start and every move) makes its world A x S, and with flag 0x200 of +0x178 its stored
// world x A x S instead, so a chained emitter's world compounds per placement and its first world is A x A x S1. Its
// previous world (the start of the births' spread) is set at the start and then kept.
C5R_TEST(chained_matrix_compounds_per_placement) {
    // A: rows x -> +y, y -> -x (a quarter turn about z), then + (0, 0, 5); file +y turns to -x, -y, +x, +y ...
    const float a[16] = {0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 5, 1};
    auto block = [&](bool chained) {
        Block bl;
        for (int i = 0; i < 16; ++i) bl.f(psbf::kEmitterMatrix + 4 * i, a[i]);
        bl.f(psbf::kRate, 300.0f).f(psbf::kCap, 1000.0f).f(psbf::kLifeMin, 10.0f).f(psbf::kLifeMax, 10.0f);
        bl.f(psbf::kSpeedMin, 1.0f).f(psbf::kSpeedMax, 1.0f);   // shape 0 with A-D = 0: point 0, direction file +y
        if (chained) bl.u(psbf::kFlags, kMatrixChained);
        return bl;
    };
    auto at = [](float x) {
        M4 m;
        m.m[12] = x;
        return m;
    };
    // the newest birth of a tick sits at the world's origin (the spread's last step); every birth of the tick has the
    // world's turn of file +y as its direction
    auto check = [](const ParticleEmitter& e, uint32_t firstId, const V3& origin, const V3& dir, const char* what) {
        const ParticleDraw* last = nullptr;
        bool dirs = true;
        for (const ParticleDraw& d : e.draws())
            if (d.id >= firstId) {
                if (!last || d.id > last->id) last = &d;
                dirs = dirs && nearV(d.vel, dir);
            }
        REQUIRE_SHAPE(last != nullptr);
        if (!(nearV(last->pos, origin) && dirs))
            std::printf("  %s: newest birth at (%g %g %g) want (%g %g %g), direction (%g %g %g) want (%g %g %g)\n", what,
                        last->pos.x, last->pos.y, last->pos.z, origin.x, origin.y, origin.z, last->vel.x, last->vel.y,
                        last->vel.z, dir.x, dir.y, dir.z);
        CHECK(nearV(last->pos, origin, 1e-3f));
        CHECK(dirs);
    };
    SimOptions o;
    o.motion = false;
    for (bool chained : {false, true}) {
        Placement pl = known();
        pl.world = at(100);
        ParticleEmitter e = make(block(chained), pl, o);
        CHECK_OK(e.tick(kDt));
        // placement 1 (the start): plain A x S1, origin (100, 0, 5), file +y -> -x; chained A x A x S1: (0, 0, 10) +
        // (100, 0, 0), file +y turned twice -> -y
        if (chained)
            check(e, 0, V3{100, 0, 10}, V3{0, -1, 0}, "chained, placement 1");
        else
            check(e, 0, V3{100, 0, 5}, V3{-1, 0, 0}, "plain, placement 1");
        uint32_t next = static_cast<uint32_t>(e.counters().births);
        e.move(at(200));
        CHECK_OK(e.tick(kDt));
        // placement 2: plain A x S2 = (200, 0, 5), -x; chained W1 x A x S2: (100, 0, 10) x A = (0, 100, 15), then
        // + (200, 0, 0); file +y turned three times -> +x
        if (chained)
            check(e, next, V3{200, 100, 15}, V3{1, 0, 0}, "chained, placement 2");
        else
            check(e, next, V3{200, 0, 5}, V3{-1, 0, 0}, "plain, placement 2");
        // a tick without a move: the plain emitter's births stand at its world; the chained emitter's previous world is
        // still its start world, so its births spread from (100, 0, 10) to (200, 100, 15) again
        next = static_cast<uint32_t>(e.counters().births);
        CHECK_OK(e.tick(kDt));
        std::set<int> xs;
        for (const ParticleDraw& d : e.draws())
            if (d.id >= next) xs.insert(static_cast<int>(std::lround(d.pos.x)));
        if (xs.size() != (chained ? 8u : 1u))
            std::printf("  %s: a tick without a move put its births at %zu x positions, want %u\n",
                        chained ? "chained" : "plain", xs.size(), chained ? 8u : 1u);
        CHECK(xs.size() == (chained ? 8u : 1u));
        next = static_cast<uint32_t>(e.counters().births);
        e.move(at(200));   // the same placement again: the chained world turns once more, the plain one stays
        CHECK_OK(e.tick(kDt));
        if (chained)
            check(e, next, V3{100, 200, 20}, V3{0, 1, 0}, "chained, placement 3");
        else
            check(e, next, V3{200, 0, 5}, V3{-1, 0, 0}, "plain, placement 3");
        if (e.counters().matrixChained != (chained ? 3u : 0u))
            std::printf("  matrixChained %llu, want %u\n", static_cast<unsigned long long>(e.counters().matrixChained),
                        chained ? 3u : 0u);
        CHECK(e.counters().matrixChained == (chained ? 3u : 0u));   // one per chained placement
    }
    // flag 0x200 keeps Fork's path shape off (the emitter's shape slot stays the box): with 0x8000 a chained emitter
    // births from the box of A-C (shape 0), and nothing of the path shape is counted
    Block pb = shapeBlock(0, 20, 10, 2, 0);
    pb.u(psbf::kFlags, kPathShape | kMatrixChained).u(psbf::kPathFlags, 1);
    ShapeRun r = runShape(pb, 5, 5);
    REQUIRE_SHAPE(r.d.size() == 5);
    checkShape(r, [](const std::vector<float>& u, V3& p, V3& d) {
        p = V3{(u[0] - 0.5f) * 20, (u[2] - 0.5f) * 2, (u[1] - 0.5f) * 10};
        d = coneDir(u[3], u[4], 0);   // D = 0: file +y
    });
    Block pc = pb;
    pc.u(psbf::kBurst, 5).f(psbf::kCap, 5.0f).f(psbf::kLifeMin, 10.0f).f(psbf::kLifeMax, 10.0f);
    ParticleEmitter pe = make(pc);
    CHECK_OK(pe.tick(kDt));
    CHECK(pe.counters().births == 5 && pe.counters().pathShapeNotApplied == 0);
    // the emitter's own motion along its path object (flag 0x200 with +0x280 & 3) is not read: Strict refuses it
    SimOptions so;
    so.strict = true;
    ParticleEmitter ps;
    CHECK_ERR(ps.init(pb.decode(), known(), so, 1), Err::Unsupported);
}

// ---------------------------------------------------------------------------------------------- install
// Every emitter block of every .psb in the install decodes (read at run time; counts and names only are printed).
C5R_TEST(install_every_block_decodes) {
    const std::string dir = c5r::test::gameDir();
    c5r::gamefs::GameFiles gf;
    CHECK_OK(gf.open(c5r::gamefs::fromUtf8(dir)));
    size_t files = 0, blocks = 0, refused = 0, runs = 0, notIdentity = 0, chained = 0;
    std::map<std::string, size_t> why;
    std::map<uint32_t, size_t> shapes;
    for (const std::string& n : gf.names()) {
        if (n.size() < 4 || n.compare(n.size() - 4, 4, ".psb") != 0) continue;
        std::vector<uint8_t> bytes;
        if (!gf.read(n, bytes).ok()) continue;
        c5m::PsbFile pf;
        if (!c5m::parse_psb(bytes, pf, nullptr)) continue;
        ++files;
        for (const c5m::PsbEmitter& em : pf.emitters) {
            ++blocks;
            EmitterParams p;
            c5r::Status s = decodeEmitter(em.raw.data(), em.raw.size(), p);
            if (!s.ok()) {
                ++refused;
                ++why[s.msg.substr(0, s.msg.find(':'))];
                continue;
            }
            ++shapes[p.shape];
            bool ident = true;   // 5361: how many blocks carry their own turn or offset, and flag 0x200
            for (int i = 0; i < 16; ++i)
                ident = ident && std::fabs(p.matrix[i] - ((i % 5) == 0 ? 1.0f : 0.0f)) < 1e-3f;
            notIdentity += !ident;
            chained += (p.flags & kMatrixChained) != 0;
            // and one second of simulation runs without a refusal
            Placement pl = known();
            ParticleEmitter e;
            if (!e.init(p, pl, SimOptions(), 1).ok()) continue;
            e.start();
            bool ok = true;
            for (int i = 0; i < 30 && ok; ++i) ok = e.tick(kDt).ok();
            CHECK(ok);
            runs += ok;
        }
    }
    std::printf("install: %zu .psb, %zu blocks, %zu refused, %zu ran 1 s\n", files, blocks, refused, runs);
    for (auto& w : why) std::printf("  refused: %s x %zu\n", w.first.c_str(), w.second);
    for (auto& s : shapes) std::printf("  shape %u x %zu\n", s.first, s.second);
    std::printf("install: %zu blocks with an emitter matrix other than the identity, %zu with flag 0x200 (5361)\n",
                notIdentity, chained);
    CHECK(notIdentity > 0);   // the gun smokes' turns (5361): the matrix is read
    CHECK(files >= 360 && blocks >= 1162);
    CHECK(refused == 0);
    CHECK(runs == blocks);
}

C5R_TEST_MAIN
