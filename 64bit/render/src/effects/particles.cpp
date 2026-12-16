// particles.cpp - ticket 4789 (E4 of epic 0042, route S stage B): the per-emitter Fork particle simulation. Own code,
// GPL-3.0-or-later, written from research/05-graphics-composition/effects-server.md 5.11.2, 5.11.6 and 5.11.8 (the
// description, D83; the shapes and gravity wired by ticket 5285); see c5r/effects/particles.h for the model, the marks
// and what is not read.
#include "c5r/effects/particles.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace c5r { namespace effects {

namespace {

const float kPi = 3.14159265358979f;
const float kDegToRad = kPi / 180.0f;   // the angle row holds degrees (90, 270, -45 on the install) [I]

float rdF(const uint8_t* b, uint32_t off) {
    float v;
    std::memcpy(&v, b + off, 4);
    return v;
}
uint32_t rdU(const uint8_t* b, uint32_t off) {
    uint32_t v;
    std::memcpy(&v, b + off, 4);
    return v;
}
bool finite(float v) { return std::isfinite(v); }
float lerp(float a, float b, float t) { return a + (b - a) * t; }
V3 add(const V3& a, const V3& b) { return V3{a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 sub(const V3& a, const V3& b) { return V3{a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 scale(const V3& a, float s) { return V3{a.x * s, a.y * s, a.z * s}; }

Status bad(const char* field, const std::string& why) {
    return Status::fail(Err::BadLayout, std::string(field) + ": " + why);
}

// One float field, checked finite.
struct Reader {
    const uint8_t* b;
    const char* badField = nullptr;
    float f(uint32_t off, const char* name) {
        float v = rdF(b, off);
        if (!finite(v) && !badField) badField = name;
        return v;
    }
};

uint64_t splitmix64(uint64_t& x) {
    uint64_t z = (x += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

}  // namespace

// ---------------------------------------------------------------------------------------------- decode
Status decodeEmitter(const uint8_t* block, size_t size, EmitterParams& out) {
    out = EmitterParams();
    out.blockSize = 0;
    if (!block) return Status::fail(Err::Truncated, "block: null");
    if (size < psbf::kParamEnd)
        return Status::fail(Err::Truncated, "block: " + std::to_string(size) + " bytes, the parameter set needs " +
                                                std::to_string(psbf::kParamEnd));
    EmitterParams p;
    Reader r{block};
    for (int k = 0; k < 4; ++k)
        for (int c = 0; c < 4; ++c) p.colour[k][c] = r.f(psbf::kColourKeys + 16 * k + 4 * c, "colour key");
    p.colourT1 = r.f(psbf::kColourT1, "colour key time 1");
    p.colourT2 = r.f(psbf::kColourT2, "colour key time 2");
    p.lifeMin = r.f(psbf::kLifeMin, "life min");
    p.lifeMax = r.f(psbf::kLifeMax, "life max");
    p.speedMin = r.f(psbf::kSpeedMin, "speed min");
    p.speedMax = r.f(psbf::kSpeedMax, "speed max");
    p.flags = rdU(block, psbf::kFlags);
    p.flags2 = rdU(block, psbf::kFlags2);
    for (int a = 0; a < 3; ++a) {
        p.sizeMin[a] = r.f(psbf::kSizeMin + 4 * a, "size key min");
        p.sizeMax[a] = r.f(psbf::kSizeMax + 4 * a, "size key max");
        p.sizeRow[a] = r.f(psbf::kSizeRow + 4 * a, "size row");
        p.angleRow[a] = r.f(psbf::kAngleRow + 4 * a, "angle row");
    }
    p.sizeMidT = r.f(psbf::kSizeMidT, "size key time");
    p.spinMin = r.f(psbf::kSpinMin, "spin min");
    p.spinMax = r.f(psbf::kSpinMax, "spin max");
    p.drag = r.f(psbf::kDrag, "drag");
    for (int c = 0; c < 4; ++c) p.colour1[c] = r.f(psbf::kColour1 + 4 * c, "colour1");
    p.rate = r.f(psbf::kRate, "rate");
    p.gravity = r.f(psbf::kGravity, "gravity");
    p.shapeA = r.f(psbf::kShapeA, "shape A");
    p.shapeB = r.f(psbf::kShapeB, "shape B");
    p.shapeC = r.f(psbf::kShapeC, "shape C");
    p.shapeD = r.f(psbf::kShapeD, "shape D");
    p.cap = r.f(psbf::kCap, "cap");
    p.shapeWord = rdU(block, psbf::kShape);
    p.shape = p.shapeWord & 0xFF;
    for (int a = 0; a < 3; ++a) {
        p.boxMin[a] = r.f(psbf::kBox + 4 * a, "box");
        p.boxMax[a] = r.f(psbf::kBox + 12 + 4 * a, "box");
    }
    p.burst = rdU(block, psbf::kBurst);
    p.frameRate = r.f(psbf::kFrameRate, "frame rate");
    p.timeScale = r.f(psbf::kTimeScale, "time scale");
    p.frameCount = rdU(block, psbf::kFrameCount);
    p.pathFlags = rdU(block, psbf::kPathFlags);
    p.ringMin = r.f(psbf::kRingMin, "ring min");
    p.ringMax = r.f(psbf::kRingMax, "ring max");
    p.burstMin = r.f(psbf::kBurstMin, "burst interval min");
    p.burstMax = r.f(psbf::kBurstMax, "burst interval max");
    p.pair2Min = r.f(psbf::kPair2Min, "second pair min");
    p.pair2Max = r.f(psbf::kPair2Max, "second pair max");
    bool zero = true;   // 5361: the emitter's own matrix; 16 zeros (no block of the install) read as the identity [I]
    for (int k = 0; k < 16; ++k) {
        p.matrix[k] = r.f(psbf::kEmitterMatrix + 4 * k, "emitter matrix");
        zero = zero && p.matrix[k] == 0.0f;
    }
    if (zero)
        for (int k = 0; k < 16; ++k) p.matrix[k] = (k % 5) == 0 ? 1.0f : 0.0f;
    if (r.badField) return bad(r.badField, "not finite");
    if (p.rate < 0) return bad("rate", "below 0");
    if (p.cap < 0) return bad("cap", "below 0");
    if (p.cap > kMaxCap) return bad("cap", "above " + std::to_string(static_cast<int>(kMaxCap)));
    if (!(p.timeScale > 0)) return bad("time scale", "0 or below");
    if (p.colourT1 < 0 || p.colourT1 > 1 || p.colourT2 < 0 || p.colourT2 > 1)
        return bad("colour key time", "outside [0, 1]");
    // key time 1 after key time 2 is kept (11 blocks of the install: 0.5 / 0.4 and 0.747 / 0.727): the middle segment
    // is then empty (colourAt) [I]
    if (p.sizeMidT < 0 || p.sizeMidT > 1) return bad("size key time", "outside [0, 1]");
    if (p.frameCount > kMaxFrames) return bad("frame count", "above " + std::to_string(kMaxFrames));
    const uint32_t nf = rdU(block, psbf::kForceCount);
    if (nf > kMaxForces) return bad("force count", "above " + std::to_string(kMaxForces));
    if (nf) {
        const uint64_t at = static_cast<uint64_t>(rdU(block, psbf::kForceList)) + psbf::kParamBase;
        if (at + static_cast<uint64_t>(nf) * psbf::kForceSize > size) return bad("force list", "outside the block");
        for (uint32_t i = 0; i < nf; ++i) {
            const uint32_t o = static_cast<uint32_t>(at) + i * psbf::kForceSize;
            ForceObject fo;
            fo.point = V3{r.f(o, "force"), r.f(o + 4, "force"), r.f(o + 8, "force")};
            fo.strength = r.f(o + 12, "force");
            fo.radius = r.f(o + 16, "force");
            fo.kind = rdU(block, o + 20);
            p.forces.push_back(fo);
        }
        if (r.badField) return bad(r.badField, "not finite");
    }
    p.blockSize = static_cast<uint32_t>(size);
    out = p;
    return Status::Ok();
}

M4 emitterWorld(const EmitterParams& p, const M4& placement) {
    M4 e;
    for (int k = 0; k < 16; ++k) e.m[k] = p.matrix[k];
    return mul(e, placement);
}

// ---------------------------------------------------------------------------------------------- random numbers
ParticleRng::ParticleRng(uint64_t seed) {
    uint64_t x = seed;
    s_ = splitmix64(x);
    if (!s_) s_ = 0x2545F4914F6CDD1Dull;
}
uint32_t ParticleRng::next() {
    s_ ^= s_ >> 12;
    s_ ^= s_ << 25;
    s_ ^= s_ >> 27;
    return static_cast<uint32_t>((s_ * 0x2545F4914F6CDD1Dull) >> 32);
}
float ParticleRng::unit() { return static_cast<float>(next() % 100u) * 0.01f; }
float ParticleRng::range(float lo, float hi) { return lo + unit() * (hi - lo); }

// ---------------------------------------------------------------------------------------------- the emitter
Status ParticleEmitter::init(const EmitterParams& p, const Placement& pl, const SimOptions& o, uint64_t seed) {
    init_ = false;
    emitting_ = moved_ = false;
    parts_.clear();
    draws_.clear();
    log_.clear();
    c_ = SimCounters();
    for (float v : pl.world.m)
        if (!finite(v)) return bad("placement", "matrix not finite");
    if (!finite(pl.systemScale) || !(pl.systemScale > 0)) return bad("placement", "system scale not above 0");
    if (!finite(pl.gravity.x) || !finite(pl.gravity.y) || !finite(pl.gravity.z)) return bad("placement", "gravity not finite");
    if (!finite(pl.rateMult) || pl.rateMult < 0) return bad("placement", "rate multiplier below 0 or not finite");
    if (!finite(pl.capMult) || pl.capMult < 0) return bad("placement", "cap multiplier below 0 or not finite");
    if (!finite(o.distanceFactor) || o.distanceFactor < 0) return bad("options", "distance factor below 0 or not finite");
    if (o.maxPerTick == 0) return bad("options", "maxPerTick 0");
    if (o.strict && !(p.flags & kPathShape) && !shapeIsRead(p.shape))
        return Status::fail(Err::Unsupported, std::string("shape: ") + shapeName(p.shape) + " is not one of Fork's 12");
    const bool chained = (p.flags & kMatrixChained) != 0;
    // 5374 [C]: flag 0x200 keeps the path shape off (Fork's shape slot stays the box), so only an unchained emitter
    // needs the path shape's point list
    if (o.strict && !chained && (p.flags & kPathShape) && (p.pathFlags & 3u))
        return Status::fail(Err::Unsupported, "shape: the path shape's point list (+0x28C) is not read");
    if (o.strict && chained && (p.pathFlags & 3u))
        return Status::fail(Err::Unsupported,
                            "flag 0x200: the emitter's motion along its path object (+0x28C) is not read");
    M4 ew = emitterWorld(p, pl.world);   // 5361 [C]: the emitter's own matrix, then the system's placement
    if (chained) {
        // 5374 [C]: Fork creates the emitter at its own matrix A and the start's placement chains it: A x A x S
        M4 a;
        for (int k = 0; k < 16; ++k) a.m[k] = p.matrix[k];
        ew = mul(a, ew);
    }
    for (float v : ew.m)
        if (!finite(v)) return bad("emitter matrix", "not finite");
    p_ = p;
    pl_ = pl;
    pl_.world = ew;
    if (chained) {
        ++c_.matrixChained;
        note("emitter flag 0x200: each placement multiplies the stored world by the emitter's matrix and the placement "
             "(5374)");
        if (p.pathFlags & 3u) note("flag 0x200 with +0x280 path flags: the emitter's motion along its path object and "
                                   "the births' path offset are not read (5374)");
        if (p.flags & kEmitterLocal) note("flag 0x200 with 0x20000: Fork carries the particles every tick from the "
                                          "start world; here once per move, by the translation (5374)");
    }
    o_ = o;
    rng_ = ParticleRng(seed);
    prevWorld_ = pl_.world;
    acc_ = 0;
    burstTimer_ = 0;
    burstDone_ = false;
    nextId_ = 0;
    loggedShape_ = loggedPathShape_ = loggedForces_ = loggedPath_ = false;
    init_ = true;
    return Status::Ok();
}

void ParticleEmitter::start() {
    if (!init_) return;
    emitting_ = true;
    burstTimer_ = 0;
    burstDone_ = false;
    // 5374 [C]: Fork's emitter start sets the previous world to the stored one; a chained emitter keeps it from then on
    // (an unchained one refreshes it every tick below, so the start's copy is left to that path here [I])
    if (p_.flags & kMatrixChained) prevWorld_ = pl_.world;
}

void ParticleEmitter::stop() {
    if (!init_) return;
    emitting_ = false;
    // particles held below their life live until the stop (effects-server.md 5.11.1 [C], 5.11.6 [C])
    if (p_.flags & kAgeHold) {
        c_.killedAtStop += parts_.size();
        parts_.clear();
        draws_.clear();
    }
}

void ParticleEmitter::move(const M4& world) {
    if (!init_) return;
    M4 w = emitterWorld(p_, world);   // 5361: `world` is the system's placement
    if (p_.flags & kMatrixChained) {
        // 5374 [C]: the stored world x the emitter's matrix x the placement; the previous world is not refreshed
        w = mul(pl_.world, w);
        bool ok = true;
        for (float v : w.m) ok = ok && finite(v);
        if (!ok) {   // a chain that overflowed (a scaling matrix, many moves): keep the last finite world, logged once
            static const char* const kOverflow =
                "flag 0x200: the chained world is no longer finite; the last one is kept";
            if (std::find(log_.begin(), log_.end(), kOverflow) == log_.end()) note(kOverflow);
            return;
        }
        ++c_.matrixChained;
    }
    const V3 from = pl_.world.translation(), to = w.translation();
    if (p_.flags & kEmitterLocal) {   // emitter-local particles move with the emitter [C]; by its translation [I]
        const V3 d = sub(to, from);
        for (Particle& q : parts_) q.pos = add(q.pos, d);
    }
    pl_.world = w;
    moved_ = true;
}

void ParticleEmitter::note(const std::string& line) { log_.push_back(line); }

// ---------------------------------------------------------------------------------------------- shapes
// effects-server.md 5.11.8 [C]: the twelve shapes of +0x1F8's low byte. Each draws (rng.unit(): Fork's rand() % 100 x
// 0.01) in the order the table gives and writes a start point p and a direction d in the file frame (y up). k (the
// emitter's per-axis scale, +0x338..+0x340) is 1 for the game's effects and left out [C for the default; I that
// nothing sets it].
namespace {

const char* const kShapeNames[kShapesRead] = {
    "box", "ellipsoid surface", "cone surface", "cylinder surface", "box (kind 4)", "ellipsoid fill",
    "solid cone", "disc x height", "point", "emitter slot (box)", "spherical cap surface", "spherical cap fill"};

V3 normalised(const V3& v) {   // p = 0 leaves d = 0 [C: the radial shapes]
    const float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    return l > 0 ? V3{v.x / l, v.y / l, v.z / l} : V3{0, 0, 0};
}
// The cone direction (shapes 0, 2, 4, 6, 8) [C]: phi = 2 pi u, then r = u D; (r cos phi, 10, r sin phi) normalised: a
// cone about file +y whose edge leans atan(D / 10). Drawn after the point's draws [I: the read gives no order between them].
V3 coneDirection(ParticleRng& g, float D) {
    const float phi = 2.0f * kPi * g.unit();
    const float r = g.unit() * D;
    return normalised(V3{r * std::cos(phi), 10.0f, r * std::sin(phi)});
}
V3 boxPoint(ParticleRng& g, const EmitterParams& p) {   // kinds 0, 4, 9: centred, A wide in x, B in z, C high
    const float u1 = g.unit(), u2 = g.unit(), u3 = g.unit();
    return V3{(u1 - 0.5f) * p.shapeA, (u3 - 0.5f) * p.shapeC, (u2 - 0.5f) * p.shapeB};
}

}  // namespace

bool shapeIsRead(uint32_t shape) { return shape < kShapesRead; }
const char* shapeName(uint32_t shape) {
    // built once (a function-local static is initialised thread-safely)
    static const std::vector<std::string> names = [] {
        std::vector<std::string> v;
        for (uint32_t i = 0; i < kShapeKinds; ++i) v.push_back("shape" + std::to_string(i));
        return v;
    }();
    if (shape < kShapesRead) return kShapeNames[shape];
    return names[shape & 0xFF].c_str();
}

void ParticleEmitter::shapeOf(V3& point, V3& dir) {
    point = V3{0, 0, 0};
    dir = V3{0, 0, 0};
    const float A = p_.shapeA, B = p_.shapeB, C = p_.shapeC, D = p_.shapeD;
    if ((p_.flags & kPathShape) && (p_.flags & kMatrixChained)) {
        // 5374 [C]: with flag 0x200 Fork never installs the path shape; flag 0x8000 sends the birth to the emitter's
        // shape slot, which holds its default, the box of kind 0
        point = boxPoint(rng_, p_);
        dir = coneDirection(rng_, D);
        return;
    }
    if (p_.flags & kPathShape) {
        // the path shape replaces +0x1F8's [C]: +0x280 = 0 -> p = 0, d = 0; 1 (a ring about a point of the path) and 2
        // (a point along a segment) need the point list at +0x28C, whose layout is not read: p = 0 and the read's
        // "direction" (0, 0.1 +0x170 + u (+0x174 - +0x170), 0), not normalised, counted; other values write nothing [C]
        if (p_.pathFlags & 3u) {
            dir = V3{0, 0.1f * p_.speedMin + rng_.unit() * (p_.speedMax - p_.speedMin), 0};
            ++c_.pathShapeNotApplied;
            if (!loggedPathShape_) {
                note("path shape (flag 0x8000, +0x280 = " + std::to_string(p_.pathFlags) +
                     "): the point list is not read, point 0");
                loggedPathShape_ = true;
            }
        }
        return;
    }
    switch (p_.shape) {
    case 0:
    case 4:
    case 9:   // 9: the emitter's own shape slot, default the box of kind 0 [C]
        point = boxPoint(rng_, p_);
        dir = coneDirection(rng_, D);
        return;
    case 1: {   // ellipsoid surface (not area-uniform)
        const float t = kPi * rng_.unit(), s = 2.0f * kPi * rng_.unit();
        point = V3{A * std::sin(s) * std::cos(t), C * std::cos(s), B * std::sin(s) * std::sin(t)};
        dir = normalised(point);
        return;
    }
    case 2: {   // cone surface: base ellipse A x C at y = 0, apex at y = B
        const float h = rng_.unit() * B, phi = 2.0f * kPi * rng_.unit();
        if (std::fabs(B) <= 1e-4f) {
            point = V3{0, h, 0};
        } else {
            const float w = 1.0f - h / B;
            point = V3{A * w * std::cos(phi), h, C * w * std::sin(phi)};
        }
        dir = coneDirection(rng_, D);
        return;
    }
    case 3: {   // cylinder surface
        const float y = rng_.unit() * B, phi = 2.0f * kPi * rng_.unit();
        point = V3{A * std::cos(phi), y, C * std::sin(phi)};
        dir = normalised(point);
        return;
    }
    case 5: {   // ellipsoid fill, one radius draw per axis
        const float u1 = rng_.unit(), u2 = rng_.unit(), u3 = rng_.unit();
        const float t = kPi * rng_.unit(), s = 2.0f * kPi * rng_.unit();
        point = V3{u1 * A * std::sin(s) * std::cos(t), u3 * C * std::cos(s), u2 * B * std::sin(s) * std::sin(t)};
        dir = normalised(point);
        return;
    }
    case 6: {   // solid cone
        const float rx = rng_.unit() * A, rz = rng_.unit() * C;
        const float H = rng_.unit() * B + 1e-5f;
        const float h = rng_.unit() * H, phi = 2.0f * kPi * rng_.unit();
        if (std::fabs(H) < 1e-6f) {   // "H near 0: x = z = 0" [C]; the bound is [I]
            point = V3{0, h, 0};
        } else {
            const float w = 1.0f - h / H;
            point = V3{rx * w * std::cos(phi), h, rz * w * std::sin(phi)};
        }
        dir = coneDirection(rng_, D);
        return;
    }
    case 7: {   // disc x height: y the product of two draws (crowded at the base)
        const float u1 = rng_.unit(), u2 = rng_.unit(), u3 = rng_.unit(), u4 = rng_.unit();
        const float phi = 2.0f * kPi * rng_.unit();
        point = V3{u1 * A * std::cos(phi), u4 * u3 * B, u2 * C * std::sin(phi)};
        dir = normalised(point);
        return;
    }
    case 8:   // point
        dir = coneDirection(rng_, D);
        return;
    case 10: {   // spherical cap surface: radius A, azimuth range B degrees, half angle C degrees from +y
        const float a = rng_.unit() * B * kDegToRad, b = rng_.unit() * C * kDegToRad;
        point = V3{A * std::sin(b) * std::cos(a), A * std::cos(b), A * std::sin(b) * std::sin(a)};
        dir = normalised(point);
        return;
    }
    case 11: {   // spherical cap fill: one radius draw per axis, all from A
        const float u1 = rng_.unit(), u2 = rng_.unit(), u3 = rng_.unit();
        const float a = rng_.unit() * B * kDegToRad, b = rng_.unit() * C * kDegToRad;
        point = V3{u1 * A * std::sin(b) * std::cos(a), u3 * A * std::cos(b), u2 * A * std::sin(b) * std::sin(a)};
        dir = normalised(point);
        return;
    }
    default:   // above 11: not in the files; Fork's table has 12 entries [C]: point 0, +y, counted [I]
        dir = V3{0, 1, 0};
        ++c_.shapeFallback;
        if (!loggedShape_) {
            note(std::string("shape ") + shapeName(p_.shape) + " is not one of Fork's 12: point 0, direction +up");
            loggedShape_ = true;
        }
        return;
    }
}

void ParticleEmitter::birth(const V3& origin, float age0) {
    Particle q;
    q.id = nextId_++;
    // the read's draws, one per quantity, in its order [C for the draws; I for the order of shape, ring and frames]
    q.life = rng_.range(p_.lifeMin, p_.lifeMax);
    if (q.life < 0) {   // a negative draw falls back to +0x16C times a constant [C]; the constant is 1 [I]
        q.life = p_.lifeMax;
        ++c_.lifeFallback;
    }
    // the start point and direction of the shape (5.11.8 [C]); the direction is then multiplied by the speed draw
    V3 point, dir;
    shapeOf(point, dir);
    const float speed = rng_.range(p_.speedMin, p_.speedMax);
    float spin = rng_.range(p_.spinMin, p_.spinMax);
    if (!(p_.flags & kSpinPositive)) {   // flag 0x400000: always positive [C]
        if (p_.flags & kSpinNegative)
            spin = -spin;                    // flag 0x200000: always negative [C]
        else if (rng_.unit() < 0.5f)         // a random sign, one more draw [C]; the split at one half [I]
            spin = -spin;
    }
    q.angle = spin;                                 // the start angle is the signed spin draw [C]
    q.spin = (p_.flags2 & kSpinOff) ? 0.0f : spin;  // +0x308 flag 2: spin 0, the angle kept [C]
    if (p_.flags2 & kOneSizeDraw) {
        const float s = rng_.range(p_.sizeMin[0], p_.sizeMax[0]) * pl_.systemScale;
        q.size[0] = q.size[1] = q.size[2] = s;
    } else {
        for (int k = 0; k < 3; ++k) q.size[k] = rng_.range(p_.sizeMin[k], p_.sizeMax[k]) * pl_.systemScale;
    }
    (void)rng_.range(p_.pair2Min, p_.pair2Max);     // drawn, its use not read [C]
    if (p_.flags & kRing) {   // angle U(0, 2 pi), radius U(+0x298, +0x29C) with a random sign, file x and z [C]
        const float a = rng_.unit() * 2.0f * kPi;
        float rad = rng_.range(p_.ringMin, p_.ringMax);
        if (rng_.unit() < 0.5f) rad = -rad;
        point.x += rad * std::cos(a);
        point.z += rad * std::sin(a);
        if (p_.pathFlags & 3u) {
            ++c_.pathNotApplied;
            if (!loggedPath_) {
                note("ring along a path object (+0x280): not applied");
                loggedPath_ = true;
            }
        }
    }
    if (p_.frameCount) {
        if (p_.flags & kFrameRandomStart)
            q.frameOffset += static_cast<uint32_t>(rng_.unit() * static_cast<float>(p_.frameCount));
        if (p_.flags & kFrameRandom)
            q.frameOffset += static_cast<uint32_t>(rng_.unit() * static_cast<float>(p_.frameCount));
    }
    // turned by the placed effect's 3 x 3, then offset by the effect's position (here: the point on its path) [C]
    q.pos = add(transformNormal(point, pl_.world), origin);
    q.vel = transformNormal(scale(dir, speed), pl_.world);
    q.age = age0;
    q.curveAge = age0;   // 5422: drawn at its birth age until its first update
    parts_.push_back(q);
    ++c_.births;
}

void ParticleEmitter::colourAt(float u, float out[4]) const {
    u = std::min(1.0f, std::max(0.0f, u));
    const float t1 = p_.colourT1, t2 = p_.colourT2;
    int k;
    float t;
    if (u <= t1) {
        k = 0;
        t = t1 > 0 ? u / t1 : 1.0f;
    } else if (u <= t2) {
        k = 1;
        t = t2 > t1 ? (u - t1) / (t2 - t1) : 1.0f;
    } else {
        k = 2;
        t = t2 < 1 ? (u - t2) / (1 - t2) : 1.0f;
    }
    for (int c = 0; c < 4; ++c) out[c] = lerp(p_.colour[k][c], p_.colour[k + 1][c], t);
}

void ParticleEmitter::sizeAt(const Particle& q, float u, float out[3]) const {
    u = std::min(1.0f, std::max(0.0f, u));
    const float m = p_.sizeMidT;
    const float s = u <= m ? lerp(q.size[0], q.size[1], m > 0 ? u / m : 1.0f)
                           : lerp(q.size[1], q.size[2], m < 1 ? (u - m) / (1 - m) : 1.0f);
    for (int a = 0; a < 3; ++a) out[a] = s * p_.sizeRow[a];
}

uint32_t ParticleEmitter::frameAt(const Particle& q) const {
    if (!p_.frameCount) return 0;
    uint64_t f = q.frameOffset;
    if (p_.flags & kFrameAnimated) {
        const long base = std::lround(p_.frameRate * q.age);
        if (base > 0) f += static_cast<uint64_t>(base);
    }
    if (p_.flags & kFrameHold) return static_cast<uint32_t>(std::min<uint64_t>(f, p_.frameCount - 1));
    return static_cast<uint32_t>(f % p_.frameCount);
}

void ParticleEmitter::update(Particle& q, float dte) {
    ++q.updates;
    // 5422 (effects-server.md 5.30) [C, 4788's records]: stock's size and colour are those of the age before this
    // update's age step; kept for the draw record, which reads it only under SimOptions::curveBeforeStep
    q.curveAge = q.age;
    const uint32_t fl = p_.flags;
    const bool freeze = (fl & kAgeFreeze) != 0, hold = (fl & kAgeHold) != 0, loop = (fl & kAgeLoop) != 0;
    // a particle whose step would pass its life only ages; the emitter update frees it [C]
    if (!freeze && !hold && !loop && q.age + dte >= q.life) {
        q.age += dte;
        return;
    }
    q.angle += q.spin * dte;
    if (o_.motion && q.updates > o_.motionDelayTicks) {
        // v += (F + k v) dt (F: force objects, not applied; owner forces: none [I]); pos += v dt; v += G g dt [C]
        q.vel = add(q.vel, scale(q.vel, p_.drag * dte));
        q.pos = add(q.pos, scale(q.vel, dte));
        q.vel = add(q.vel, scale(pl_.gravity, pl_.systemScale * p_.gravity * dte));
    }
    if (!freeze) {
        q.age += dte;
        if (hold && q.age >= q.life) q.age = std::nextafter(q.life, 0.0f);   // held just below the life [C]
        if (loop && q.age >= q.life) q.age = 0;                                // back to 0 [C]
    }
}

Status ParticleEmitter::tick(float dt) {
    if (!init_) return bad("emitter", "not initialised");
    if (!finite(dt) || dt < 0) return bad("tick", "dt not finite or below 0");
    ++c_.ticks;
    const float dte = dt * p_.timeScale;   // the emitter's step [C]
    if (!p_.forces.empty()) {
        ++c_.forcesNotApplied;
        if (!loggedForces_) {
            note(std::to_string(p_.forces.size()) + " force object(s): not applied (layout not read)");
            loggedForces_ = true;
        }
    }
    const V3 from = prevWorld_.translation(), to = pl_.world.translation();
    // 5374 [C]: a chained emitter's previous world stays its start world, so its births spread from there every tick
    const bool chained = (p_.flags & kMatrixChained) != 0;
    const bool moved = (moved_ || chained) && (from.x != to.x || from.y != to.y || from.z != to.z);
    if (dte > 0) {
        // the particles alive before this tick's births: only they take step 2 (5379, below)
        const size_t older = parts_.size();
        // 1. births [C]
        uint64_t n = 0;
        bool burstFired = false;   // 5422: a burst fired this tick (its births take this tick's update, burstBirthUpdate)
        if (emitting_) {
            acc_ += static_cast<double>(p_.rate) * dte * pl_.rateMult;
            if (moved && o_.distanceFactor > 0) {
                const V3 d = sub(to, from);
                acc_ += static_cast<double>(o_.distanceFactor) * std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z) *
                        p_.rate * p_.timeScale;
            }
            const double whole = std::floor(acc_ + 1e-6);   // a float sum of k / k ticks reaches 1 [I: tolerance]
            acc_ = std::max(0.0, acc_ - whole);
            n = static_cast<uint64_t>(whole);
            const uint64_t limit = static_cast<uint64_t>(std::floor(static_cast<double>(p_.cap) * pl_.capMult));
            const uint64_t live = parts_.size();
            if (p_.burst > 0) {
                bool fire = false;
                uint64_t target = 0;
                if (o_.burst == BurstRule::TopUpToCap) {
                    const float interval = rng_.range(p_.burstMin, p_.burstMax);   // drawn every tick [C]
                    burstTimer_ += dte;
                    fire = burstTimer_ >= interval;
                    target = limit;
                } else {
                    if (!burstDone_) {
                        fire = true;   // the first at the start [I]
                    } else if (std::max(p_.burstMin, p_.burstMax) > 0) {
                        const float interval = rng_.range(p_.burstMin, p_.burstMax);
                        burstTimer_ += dte;
                        fire = burstTimer_ >= interval;
                    }
                    target = p_.burst;
                }
                if (fire) {
                    burstTimer_ = 0;
                    burstDone_ = true;
                    burstFired = true;
                    ++c_.bursts;
                    if (target > live + n) n = target - live;
                }
            }
            const uint64_t room = limit > live ? limit - live : 0;
            if (n > room) {
                c_.capDropped += n - room;
                n = room;
            }
            if ((p_.flags & kOneBirthPerTick) && n > 1) {
                c_.perTickDropped += n - 1;
                n = 1;
            }
            if (n > o_.maxPerTick) {
                c_.perTickDropped += n - o_.maxPerTick;
                n = o_.maxPerTick;
            }
        }
        if (n) {
            // spread along the straight path in up to 8 equal steps, each with its own sub-tick age [C]; the birth at
            // the old position is the oldest [I]
            const uint64_t steps = moved ? std::min<uint64_t>(n, 8) : 1;
            parts_.reserve(parts_.size() + static_cast<size_t>(n));
            for (uint64_t i = 0; i < n; ++i) {
                if (moved) {
                    const uint64_t s = i * steps / n;
                    const float f = static_cast<float>(s + 1) / static_cast<float>(steps);
                    birth(V3{lerp(from.x, to.x, f), lerp(from.y, to.y, f), lerp(from.z, to.z, f)}, (1.0f - f) * dte);
                } else {
                    birth(to, 0.0f);
                }
            }
        }
        // 2. the per-particle update [C], over the particles born before this tick. 5379 (effects-server.md 7.6 on
        // 4794's branch, cause 1) [L]: the EXE draws a particle first at its birth age (a flash's brightest frame,
        // alpha 255, 180, 104 ... against 178, 104, 86 ... when the newborns were updated too), so this tick's births
        // keep their birth age (0, or the sub-tick age along a moved path), place, velocity and start angle for their
        // first draw record; births are appended, so they are the tail of the list.
        // 5422 (effects-server.md 5.30) [C, 4788's records]: stock's first-frame bursts are drawn one update out (moved
        // one step, curve at age 0 under curveBeforeStep); with SimOptions::burstBirthUpdate the births of a tick in
        // which the burst fired take this tick's update too [I: the steady births of such a tick with them].
        const size_t upd = (o_.burstBirthUpdate && burstFired) ? parts_.size() : older;
        for (size_t i = 0; i < upd; ++i) update(parts_[i], dte);
    }
    // 3. the emitter update: free the dead, one draw record per live particle [C]
    const size_t before = parts_.size();
    parts_.erase(std::remove_if(parts_.begin(), parts_.end(),
                                [&](const Particle& q) {
                                    return !(p_.flags & (kAgeHold | kAgeLoop | kAgeFreeze)) && q.age >= q.life;
                                }),
                 parts_.end());
    c_.deaths += before - parts_.size();
    draws_.clear();
    draws_.reserve(parts_.size());
    for (const Particle& q : parts_) {
        ParticleDraw d;
        d.pos = q.pos;
        d.vel = q.vel;
        // 5422: size and colour at the age before the latest update under SimOptions::curveBeforeStep (stock [C, 4788's
        // records]); the frame, the position and the record's age stay on the current age [I for the frame]
        const float u = q.life > 0 ? (o_.curveBeforeStep ? q.curveAge : q.age) / q.life : 1.0f;
        sizeAt(q, u, d.size);
        colourAt(u, d.rgba);
        for (int a = 0; a < 3; ++a) d.angleRow[a] = p_.angleRow[a] * kDegToRad;
        d.angle = q.angle;   // the row is TANGENT.y, not part of the angle (4790, effects-server.md 5.13)
        for (int c = 0; c < 4; ++c) d.tint[c] = p_.colour1[c];
        d.frame = frameAt(q);
        d.age = q.age;
        d.life = q.life;
        d.id = q.id;
        draws_.push_back(d);
    }
    if (!chained) prevWorld_ = pl_.world;   // Fork's frame end refreshes it only without flag 0x200 [C, 5374]
    moved_ = false;
    return Status::Ok();
}

}}  // namespace c5r::effects
