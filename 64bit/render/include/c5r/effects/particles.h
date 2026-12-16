// c5r/effects/particles.h - ticket 4789 (E4 of epic 0042, route S stage B): the per-emitter Fork particle simulation.
// Own code, GPL-3.0-or-later. Written only from the knowledge base's description of Fork's behaviour
// (research/05-graphics-composition/effects-server.md 5.11.2, the final model, and 5.11.6, the reads; D83): no EXE
// code, no game data. Every parameter comes from the emitter's block of a .psb read at run time (c5models/psb.h); no
// value measured from the game's effects (5265's fit table, 4788's records) is held here (MC #33852, lead-0042 #33866).
//
// Marks in the comments: [C] the knowledge base read it (5.11.6), [I] a choice of this file where the read is silent.
//
// One emitter per ParticleEmitter. Per tick (world seconds dt):
//   dt_e = dt x +0x220 (the emitter's time scale; every clock below runs on dt_e) [C]
//   1. births [C]: +0x1DC x dt_e x the owner's rate multiplier through a fractional accumulator; bursts (BurstRule);
//      the cap +0x1F4 x the owner's cap multiplier; flag 0x40000000 of +0x178 = at most one birth a tick; when the
//      emitter moved since the last tick the births are spread along the straight path in up to 8 equal steps, each
//      with its own sub-tick age [C for the spread, I for which end is older: the old position's]
//   2. the per-particle update over the particles born before this tick [C for each step; L for its place (5379,
//      effects-server.md 5.18): a newborn's first draw record is at its birth age, as the EXE draws it]:
//      colour = linear in four rgba keys at u = 0, +0x160, +0x164, 1 (u = age / life); size = linear in the particle's
//      three keys at u = 0, +0x188, 1; angle += spin dt_e; motion: v += (F + (+0x194) v) dt_e, pos += v dt_e,
//      v += G (+0x1E0) dt_e; age += dt_e with the age flags (0x20000000 frozen, 0x10000000 held just below the life,
//      0x100000 looping); a particle whose step would pass its life only ages. 5422 (effects-server.md 5.30), both off by
//      default: SimOptions::curveBeforeStep draws size and colour at the age before the latest update, as stock does;
//      SimOptions::burstBirthUpdate lets a burst tick's births take this update before their first draw, as stock's
//      first-frame bursts are drawn [C for both, 4788's records]
//   3. the emitter update [C]: particles whose age has reached their life are freed; one draw record per live particle
//
// Read since 5280 and wired by 5285 (effects-server.md 5.11.8): the twelve emission shapes of +0x1F8's low byte with
// their inputs A-D = +0x1E4..+0x1F0, and gravity's fixed vector G = (0, 0, 1), world up, times the system scale
// (+0x330) times +0x1E0. Not read (open, each a named seam): shape kinds above 11 (not in the files: point 0, +up,
// counted, refused under Strict), the point list of the path shape (flag 0x8000 with +0x280 values 1-2: counted, refused
// under Strict), the owner's multipliers (1 [I]), the force objects' field layout (parsed and bounds-checked, not
// applied, counted), the path object of flag 0x100, distance emission's constant (off unless set), the layout of the
// effect-time keys per block (the first key only), +0x1D8, and with flag 0x200 the emitter's own motion along its path
// object (+0x280 & 3; logged, refused under Strict; 5374).
// Flag 0x200 of +0x178 (5374, effects-server.md "Ticket 5374") [C]: each placement (the start and every move) makes a
// chained emitter's world = its stored world x its own matrix x the placement (Fork creates it at its own matrix, so the
// first is A x A x S); its previous world (where the moved-births spread starts) is set at the start and then kept; Fork's
// path shape is never installed for it (flag 0x8000 then births from the default box of kind 0).
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "c5r/effects/projectile.h"   // V3, M4, transformPoint, transformNormal
#include "c5r/status.h"

namespace c5r { namespace effects {

// ---------------------------------------------------------------------------------------- the block's fields
// Block-relative offsets (effects-formats.md 4; the parameter set starts at +0x110, effects-server.md 5.11.6) [C].
namespace psbf {
constexpr uint32_t kColourKeys = 0x120;    // four rgba keys of 4 floats: +0x120, +0x130, +0x140, +0x150
constexpr uint32_t kColourT1 = 0x160;      // the two middle colour key times (fractions of the life)
constexpr uint32_t kColourT2 = 0x164;
constexpr uint32_t kLifeMin = 0x168;       // life min, max (emitter seconds)
constexpr uint32_t kLifeMax = 0x16C;
constexpr uint32_t kSpeedMin = 0x170;      // speed min, max along the shape's direction
constexpr uint32_t kSpeedMax = 0x174;
constexpr uint32_t kFlags = 0x178;         // u32 flags (FlagBits)
constexpr uint32_t kSizeMax = 0x17C;       // three floats: the maxima of the three size keys
constexpr uint32_t kSizeMidT = 0x188;      // the size curve's middle key time
constexpr uint32_t kSpinMin = 0x18C;       // spin min, max (rad per emitter second)
constexpr uint32_t kSpinMax = 0x190;
constexpr uint32_t kDrag = 0x194;          // linear drag coefficient (negative for drag)
constexpr uint32_t kSizeRow = 0x198;       // three floats: per-axis size factor of the draw record
constexpr uint32_t kAngleRow = 0x1A8;      // three floats: per-axis angle offset of the draw record (degrees [I])
constexpr uint32_t kColour1 = 0x1B8;       // COLOR1 rgba (the emitter's tint)
constexpr uint32_t kSizeMin = 0x1C8;       // three floats: the minima of the three size keys
constexpr uint32_t kRate = 0x1DC;          // births per emitter second
constexpr uint32_t kGravity = 0x1E0;       // gravity factor (times G)
constexpr uint32_t kShapeA = 0x1E4;        // the shapes' inputs A, B, C, D (effects-server.md 5.11.8) [C]
constexpr uint32_t kShapeB = 0x1E8;
constexpr uint32_t kShapeC = 0x1EC;
constexpr uint32_t kShapeD = 0x1F0;        // the cone direction's spread: edge atan(D / 10) from file +y
constexpr uint32_t kCap = 0x1F4;           // particle cap (a float)
constexpr uint32_t kShape = 0x1F8;         // u32: low byte = the emission shape
constexpr uint32_t kBox = 0x1FC;           // six floats: a box min x, y, z, max x, y, z (no shape reads it, 5.11.8)
constexpr uint32_t kBurst = 0x214;         // u32: burst count (bursts on when above 0)
constexpr uint32_t kFrameRate = 0x218;     // texture frames per emitter second
constexpr uint32_t kTimeScale = 0x220;     // the emitter's time scale
constexpr uint32_t kForceCount = 0x224;    // u32: force objects
constexpr uint32_t kForceList = 0x228;     // u32: the list's offset from the parameter set's start (+0x110) [I]
constexpr uint32_t kFrameCount = 0x234;    // u32: texture frames (the texture slots)
constexpr uint32_t kPathFlags = 0x280;     // u32: flags 1-2 = the ring follows a path object
constexpr uint32_t kRingMin = 0x298;       // ring radius min, max (flag 0x100)
constexpr uint32_t kRingMax = 0x29C;
// Ticket 5361 [C, the read of 2026-12-08, effects-server.md 5.13.1 "Ticket 5361"]: the emitter's own 4 x 4 matrix (row
// vectors, translation in row 3), the parameter set's +0x1A8. Fork places an emitter at this matrix times its system's
// (the effect's) matrix; a birth's start point and direction are turned by the product. The install's gun smokes turn
// file +y to a horizontal axis here (CANNON_SMOKE's to +x).
constexpr uint32_t kEmitterMatrix = 0x2B8;
constexpr uint32_t kBurstMin = 0x2F8;      // burst interval min, max (emitter seconds)
constexpr uint32_t kBurstMax = 0x2FC;
constexpr uint32_t kPair2Min = 0x300;      // a second pair drawn at birth (its use is not read)
constexpr uint32_t kPair2Max = 0x304;
constexpr uint32_t kFlags2 = 0x308;        // u32 second flags word
constexpr uint32_t kParamBase = 0x110;     // the parameter set's start in the block
constexpr uint32_t kParamEnd = 0x30C;      // a block must hold at least this many bytes
constexpr uint32_t kForceSize = 32;        // bytes per force object [C]
}  // namespace psbf

// Flags of +0x178 [C for the bits as 5.11.6 names them].
enum FlagBits : uint32_t {
    kFrameRandom = 0x1,            // a random frame offset per particle
    kFrameAnimated = 0x2,          // frame = round(+0x218 x age) (with +0x234 above 0)
    kFrameRandomStart = 0x4,       // a random frame offset drawn at birth ("at time 0 only")
    kRing = 0x100,                 // a ring offset at birth
    kMatrixChained = 0x200,        // 5374 [C]: each placement chains the stored world (stored x matrix x placement);
                                   // the previous world is kept from the start; no path shape (see the top)
    kPathShape = 0x8000,           // the path shape replaces +0x1F8's (driven by +0x280, 5.11.8)
    kEmitterLocal = 0x20000,       // live particles move with the emitter
    kFrameHold = 0x40000,          // frames held at the last instead of wrapping
    kAgeLoop = 0x100000,           // age back to 0 at the end of the life
    kSpinNegative = 0x200000,      // spin always negative
    kSpinPositive = 0x400000,      // spin always positive
    kAgeHold = 0x10000000,         // age held just below the life: the particle lives until the stop
    kAgeFreeze = 0x20000000,       // age does not advance
    kOneBirthPerTick = 0x40000000, // at most one birth a tick
};
// Flags of +0x308 [C].
enum Flags2Bits : uint32_t {
    kOneSizeDraw = 0x1,   // one size draw copied to all three keys (a constant size)
    kSpinOff = 0x2,       // the running spin is 0; the start angle keeps the draw
};

struct ForceObject {          // the 32 bytes of one force object; the field order is [I]
    V3 point;
    float strength = 0;
    float radius = 0;
    uint32_t kind = 0;
};

// The decoded first key of an emitter's parameter set, in the file's units and frame.
struct EmitterParams {
    float colour[4][4] = {};       // four rgba keys
    float colourT1 = 0, colourT2 = 0;
    float lifeMin = 0, lifeMax = 0;
    float speedMin = 0, speedMax = 0;
    uint32_t flags = 0, flags2 = 0;
    float sizeMin[3] = {}, sizeMax[3] = {};
    float sizeMidT = 0.5f;
    float spinMin = 0, spinMax = 0;
    float drag = 0;
    float sizeRow[3] = {1, 1, 1};
    float angleRow[3] = {};
    float colour1[4] = {1, 1, 1, 1};
    float rate = 0;
    float gravity = 0;
    float shapeA = 0, shapeB = 0, shapeC = 0, shapeD = 0;   // +0x1E4..+0x1F0
    float cap = 0;
    uint32_t shape = 0;            // the low byte of +0x1F8
    uint32_t shapeWord = 0;        // the whole word (bits 0x100 and 0x200: a draw-side mode, 5.11.8; not used here)
    float boxMin[3] = {}, boxMax[3] = {};   // +0x1FC..+0x210, decoded; no shape reads it (5.11.8)
    uint32_t burst = 0;
    float frameRate = 0;
    float timeScale = 1;
    uint32_t frameCount = 0;
    uint32_t pathFlags = 0;
    float ringMin = 0, ringMax = 0;
    float burstMin = 0, burstMax = 0;
    float pair2Min = 0, pair2Max = 0;
    std::vector<ForceObject> forces;
    // 5361: the emitter's own matrix (+0x2B8, row vectors); identity when the block holds 16 zeros [I: no block of the
    // install does]
    float matrix[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    uint32_t blockSize = 0;
};
// Limits against hostile input: refusals of decodeEmitter().
constexpr float kMaxCap = 65536.0f;        // particles per emitter
constexpr uint32_t kMaxForces = 64;
constexpr uint32_t kMaxFrames = 4096;
// Decodes one emitter block (the whole block, block-relative offsets as PsbEmitter::raw). Refusals (out reset):
// Err::Truncated (null, or shorter than psbf::kParamEnd), Err::BadLayout (a decoded float that is NaN or infinite; a
// negative rate or cap; a time scale of 0 or below; colour key times outside [0, 1] (key time 1 after key time 2 is
// kept: 11 blocks of the install); the size middle key time outside [0, 1]; a cap above kMaxCap; more than kMaxForces force objects or a force list outside the block;
// more than kMaxFrames frames). A range whose max is below its min is kept: Fork's draw min + u (max - min) is defined
// for it (the install holds burst intervals of 180 .. 123). The message starts with the field's name.
Status decodeEmitter(const uint8_t* block, size_t size, EmitterParams& out);
// 5361 [C]: an emitter's world = its own matrix (EmitterParams::matrix) x the system's placement (row vectors: the
// emitter's matrix first). ParticleEmitter places itself so (init, move; with flag 0x200 chained to its stored world,
// 5374); the draw's emitter axes read ParticleEmitter::world().
M4 emitterWorld(const EmitterParams& p, const M4& placement);

// ---------------------------------------------------------------------------------------- shapes
// The low byte of +0x1F8 selects one of Fork's twelve shapes (effects-server.md 5.11.8 [C]); each writes a start point p
// and a direction d in the file frame (y up) from A-D = +0x1E4..+0x1F0, the birth multiplies d by the speed draw and
// turns both by the placement. Values on the install (1,162 distinct blocks, 2026-12-06): 0 424, 8 389, 3 116, 2 96,
// 10 67, 1 38, 9 10, 4 10, 7 9, 5 1, 6 1, 11 1. Kind 9 is the emitter's own shape slot, whose default (the only value
// the game is known to give it) is the box of kind 0 [C for the default]. The per-axis scale k of the emitter is 1
// (5.11.8: nothing in the game sets it [I]) and is not an input here.
constexpr uint32_t kShapeKinds = 256;
constexpr uint32_t kShapesRead = 12;      // kinds 0..11 are read; above: not in the files, the counted fallback
// True for kinds 0..11. A kind that is not read births at point 0 with direction +y (file frame), counted
// (SimCounters::shapeFallback) and logged once; Strict refuses it.
bool shapeIsRead(uint32_t shape);
const char* shapeName(uint32_t shape);   // "box", "ellipsoid surface", ... for 0..11; "shape12".."shape255" above

// ---------------------------------------------------------------------------------------- placement and options
struct Placement {
    // The file frame (y up) to the world: the placed effect's 3 x 3 (the VisEffect's rotation and scale times the
    // placement) in rows 0-2, its position in row 3 [C: births are turned by the effect's matrix, then offset].
    M4 world;
    float systemScale = 1;          // the system's scale (+0x330): size keys and gravity [C]
    // Gravity's fixed vector G in the world, per unit of +0x1E0, before systemScale: (0, 0, 1), world up, set by every
    // particle system's init and not turned by the placement [C, 5.11.8]. A caller override for worlds that are not
    // z-up and for the offline check's arms.
    V3 gravity{0, 0, 1};
    float rateMult = 1;             // the owner's rate multiplier [I: 1 for the game's effects, not read]
    float capMult = 1;              // the owner's cap multiplier [I: 1]
};

// How a burst emitter's births are made (+0x214 above 0). The read [C] says: "an interval U(+0x2F8, +0x2FC) is drawn
// every tick, and when the emitter's burst timer passes it, the births are topped up to the cap". 718 of the 738 burst
// emitters of the install have the interval 0, 0, which read so holds the cap every tick. Both readings are kept; the
// default is TopUpToCount, chosen by the offline check against 4788's records (effects-server.md 5.12.5, 2026-12-06:
// the burst classes' peak counts match with it and are many times too high with TopUpToCap) [I].
enum class BurstRule {
    TopUpToCap,     // as read: timer passes the interval -> live count topped up to the cap, timer back to 0
    TopUpToCount,   // timer passes the interval -> live count topped up to +0x214; with interval max 0: once, at the start
};

struct SimOptions {
    bool strict = false;            // refuse what is not read (shape kinds above 11, the path shape's point list)
    BurstRule burst = BurstRule::TopUpToCount;
    bool motion = true;             // the emitter's motion flag [C: exists; I: its field is not read, on by default]
    // Updates a new particle stands still before it moves (0 = the read's order). 4788's records show particles
    // standing still in their first two frames (effects-server.md 5.11.1); the mechanism is not read, so the value is
    // the caller's [I].
    uint32_t motionDelayTicks = 0;
    float distanceFactor = 0;       // distance emission: births per world unit x rate x +0x220 [C: the term; I: the constant]
    uint32_t maxPerTick = 8192;     // births a tick at most (the free list's bound in the read is 8,192 deaths a tick)
    // 5422 (effects-server.md 5.30) [C, 4788's records]: stock draws size and colour at the age a particle had before
    // its latest update (position and angle after it): a steady birth shows its birth curve twice. Off: at the age after
    // the update (4789's reading). Off by default; render_particles=1's scene (srv_trigger_stream.cpp) turns it on, so
    // every other user stays as before.
    bool curveBeforeStep = false;
    // 5422 [C, 4788's records]: stock's first-frame bursts are first drawn one update out (moved one step; curve at age 0
    // with curveBeforeStep). On: the births of a tick in which the burst fired take that tick's update. Off (default):
    // every newborn is first drawn at its birth state (5379). Turned on with curveBeforeStep.
    bool burstBirthUpdate = false;
};

// One live particle as E5 (4790) draws it: one quad [C: 5.11.6 "the draw record"].
struct ParticleDraw {
    V3 pos;               // world
    V3 vel;               // world units per emitter second
    float size[3] = {};   // the current size x the size row (per axis); the quad's TANGENT.x is half of size[0] [C]
    float angle = 0;      // radians: the particle's own angle (TANGENT.z) [C, 5.13: the captured start angle holds no row]
    float angleRow[3] = {};   // the angle row in radians (per axis; x = TANGENT.y, degrees x pi / 180 [C, 5.13])
    float rgba[4] = {};   // the colour keys at u (0..1)
    float tint[4] = {};   // COLOR1 (0..1); the read multiplies rgba by it
    uint32_t frame = 0;   // the texture frame: an index into the block's texture slots
    float age = 0, life = 0;   // emitter seconds
    uint32_t id = 0;      // birth serial in this emitter (0, 1, ...)
};

struct SimCounters {
    uint64_t ticks = 0, births = 0, deaths = 0, killedAtStop = 0, capDropped = 0, perTickDropped = 0;
    uint64_t shapeFallback = 0;     // births whose shape kind is above 11 (point 0, +up direction)
    uint64_t pathShapeNotApplied = 0;   // births of the path shape (flag 0x8000) whose point list is needed (+0x280 1-2)
    uint64_t forcesNotApplied = 0;  // ticks with force objects present and not applied
    uint64_t pathNotApplied = 0;    // births whose ring follows a path object (not applied)
    uint64_t lifeFallback = 0;      // births whose life draw was below 0 (life = +0x16C) [C: "x a constant": 1 [I]]
    uint64_t bursts = 0;
    uint64_t matrixChained = 0;     // 5374: placements chained by flag 0x200 (the init and each move; applied)
};

// ---------------------------------------------------------------------------------------- the random numbers
// Our own deterministic stream (splitmix64-seeded xorshift64*): not the CRT's rand(). A draw over a range is Fork's
// discrete form [C]: (next % 100) x 0.01 of the range, so min + k (max - min) / 100 for k in 0..99; max is never drawn.
class ParticleRng {
public:
    explicit ParticleRng(uint64_t seed = 0);
    uint32_t next();
    float unit();                               // (next % 100) x 0.01
    float range(float lo, float hi);            // lo + unit() (hi - lo)
private:
    uint64_t s_;
};

// ---------------------------------------------------------------------------------------- the emitter
class ParticleEmitter {
public:
    // Refuses (Err::Unsupported) under Strict when the shape kind is above 11 or the path shape needs its point list
    // (flag 0x8000 with +0x280 & 3, without flag 0x200), or a chained emitter (flag 0x200) would move along its path
    // object (+0x280 & 3); Err::BadLayout on a
    // placement or option that is not finite or out of range (a scale <= 0, multipliers < 0, maxPerTick 0).
    Status init(const EmitterParams& p, const Placement& pl, const SimOptions& o, uint64_t seed);
    void start();                 // emission on (the first tick after it emits)
    void stop();                  // emission off; particles held below their life (kAgeHold) die now
    void move(const M4& world);   // the placed effect moved: births of the next tick are spread along the path
    // One tick of world seconds dt. Err::BadLayout (nothing changed) when dt is not finite or below 0; dt 0 is a
    // redraw (no birth, no motion; the draw records are written again).
    Status tick(float dt);
    const std::vector<ParticleDraw>& draws() const { return draws_; }
    size_t live() const { return parts_.size(); }
    bool emitting() const { return emitting_; }
    const SimCounters& counters() const { return c_; }
    const std::vector<std::string>& log() const { return log_; }
    const EmitterParams& params() const { return p_; }
    // The emitter's placed world (its own matrix x the placement; with flag 0x200 the chained product, 5374): births are
    // turned and offset by it, and the draw's emitter axes read it
    const M4& world() const { return pl_.world; }

private:
    struct Particle {
        V3 pos, vel;
        float age = 0, life = 0;
        float spin = 0, angle = 0;
        float size[3] = {};      // the three size keys (u = 0, +0x188, 1) x the system scale
        uint32_t frameOffset = 0;
        uint32_t id = 0;
        uint32_t updates = 0;   // per-particle updates since birth (motionDelayTicks)
        float curveAge = 0;     // 5422: the age before the latest update (the birth age before the first): curveBeforeStep
    };
    void birth(const V3& origin, float age0);
    void shapeOf(V3& point, V3& dir);   // the start point and direction of +0x1F8's shape (or the path shape)
    void update(Particle& q, float dte);
    void colourAt(float u, float out[4]) const;
    void sizeAt(const Particle& q, float u, float out[3]) const;
    uint32_t frameAt(const Particle& q) const;
    void note(const std::string& line);

    EmitterParams p_;
    Placement pl_;
    SimOptions o_;
    ParticleRng rng_;
    std::vector<Particle> parts_;
    std::vector<ParticleDraw> draws_;
    std::vector<std::string> log_;
    SimCounters c_;
    bool init_ = false, emitting_ = false, moved_ = false;
    M4 prevWorld_;
    double acc_ = 0;           // the fractional birth accumulator
    float burstTimer_ = 0;
    bool burstDone_ = false;
    uint32_t nextId_ = 0;
    bool loggedShape_ = false, loggedPathShape_ = false, loggedForces_ = false, loggedPath_ = false;
};

}}  // namespace c5r::effects
