// particle_draw.cpp - ticket 4790 (E5 of epic 0042, route S stage B): the Fork particles drawn with the EXE's own Fork
// programs (particle_draw.h). Own code, GPL-3.0-or-later, written from effects-server.md 5.1, 5.9, 5.11.1, 5.13 and
// 5.14 (stage 3: the builders, the axes, the blend table and set 49's t1, in our words; no EXE code), and 5.15 (ticket
// 5359: the strip, face the emitter and the newest-first list, from 4788's tap records of stock's draws). Ticket 5385
// adds two TEST ONLY environment switches for the strips (a dump of what is uploaded, a depth-off look; see stripTest).
// Nothing here comes from the EXE or the game's files (D83): programs by digest, textures and blocks at run time.
#include "c5r/effects/particle_draw.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <numeric>

#include "../../../shell/common/fork_programs.h"
#include "c5r/shaders/shadersection.h"
#include "c5r/units/draw.h"

namespace c5r { namespace effects {

namespace {
template <class T> void rel(T*& p) {
    if (p) p->Release();
    p = nullptr;
}
uint32_t rdU32(const c5m::Bytes& b, uint32_t off) {
    uint32_t v = 0;
    std::memcpy(&v, b.data() + off, 4);
    return v;
}
float rdF32(const c5m::Bytes& b, uint32_t off) {
    float v = 0;
    std::memcpy(&v, b.data() + off, 4);
    return v;
}
std::string lower(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
float dot(const V3& a, const V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 add(const V3& a, const V3& b) { return V3{a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 sub(const V3& a, const V3& b) { return V3{a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 scale(const V3& a, float s) { return V3{a.x * s, a.y * s, a.z * s}; }
V3 cross(const V3& a, const V3& b) { return V3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
V3 normalized(const V3& a, const V3& fallback) {
    const float l = std::sqrt(dot(a, a));
    if (!(l > 1e-12f) || !std::isfinite(l)) return fallback;
    return scale(a, 1.0f / l);
}
uint8_t toByte(float v) {
    if (!(v > 0)) return 0;   // also NaN
    if (v >= 1) return 255;
    return static_cast<uint8_t>(v * 255.0f + 0.5f);
}
void put3(float* at, const V3& v) {
    at[0] = v.x;
    at[1] = v.y;
    at[2] = v.z;
}
const float kDegToRad = 3.14159265358979323846f / 180.0f;
const float kInvSqrt2 = 0.70710678118654752f;

// ---------------------------------------------------------------------------------------------- 5385, TEST ONLY
// Ticket 5385 (effects-server.md 5.21 / 5.26): two TEST ONLY switches for the strips (builder 2), read from the
// environment at each ParticleRenderer::create (once per device); unset, nothing below runs after that read. The
// renderer exists only with server.cfg render_particles = 1 (TEST ONLY itself, default 0).
//   VP64_TEST_STRIP_DUMP=1 with VP64_TEST_PARTICLE_STATS=<path>: every strip command of every draw call is appended to
//     <path>.strips as uploaded (format below; at most kStripDumpCap bytes, then one end record).
//   VP64_TEST_STRIP_DEPTH_OFF=1: every strip is drawn without the depth view (no depth test); =alt: only in the draw
//     calls whose QPC time falls in an odd whole second (depth-on and depth-off strips in one run). Quads unchanged.
// The file: the 8-byte magic "C5SD5385", then records {u32 kind, u32 bytes, payload}: kind 1 a JSON line (the
// switches, then the target and depth descriptions whenever they change); kind 2 one strip command (StripRecord, then
// segments x 4 ForkVertex of 68 bytes); kind 3 the end (the cap was reached). Read by
// render/evidence/0042/5385/dumpstrips.py.
constexpr uint64_t kStripDumpCap = 64ull << 20;
struct StripRecord {
    int64_t qpc;         // QueryPerformanceCounter at the draw call
    int64_t qpcFreq;
    uint64_t call;       // the draw call's number (per process, counted while either switch is on)
    uint32_t depthOff;   // 1: drawn without the depth view
    uint32_t set, blend, segments;
    uint32_t reserved;   // 0 (keeps the record a multiple of 8 bytes)
    float offset[3];     // the wrap copy's offset
    float viewport[6];   // TopLeftX, TopLeftY, Width, Height, MinDepth, MaxDepth
    float cb[32];        // cb1 as uploaded: view rows 0-3, projection rows 4-7
    char texture[64];    // t0's bare name (truncated)
};
static_assert(sizeof(StripRecord) == 272, "StripRecord: 8 + 8 + 8 + 20 + 12 + 24 + 128 + 64 bytes, no padding");
struct StripTestState {
    bool dump = false;
    int depthOff = 0;   // 0 off, 1 every strip, 2 alt
    FILE* f = nullptr;
    std::wstring path;
    uint64_t bytes = 0, call = 0;
    bool capped = false;
    std::string lastTarget;
};
StripTestState& stripTest() {
    static StripTestState s;
    return s;
}
std::wstring envW(const wchar_t* name) {
    wchar_t buf[1024];
    const DWORD n = GetEnvironmentVariableW(name, buf, 1024);
    return (n > 0 && n < 1024) ? std::wstring(buf, n) : std::wstring();
}
bool stripWrite(StripTestState& s, uint32_t kind, const void* a, uint32_t na, const void* b = nullptr, uint32_t nb = 0) {
    if (!s.f || s.capped) return false;
    const uint32_t total = na + nb;
    if (s.bytes + 8 + total + 8 > kStripDumpCap) {
        const uint32_t end[2] = {3u, 0u};
        std::fwrite(end, 4, 2, s.f);
        std::fflush(s.f);
        s.capped = true;
        return false;
    }
    const uint32_t h[2] = {kind, total};
    std::fwrite(h, 4, 2, s.f);
    if (na) std::fwrite(a, 1, na, s.f);
    if (nb) std::fwrite(b, 1, nb, s.f);
    s.bytes += 8 + total;
    return true;
}
void stripTestRead() {   // at create: the switches; the dump file opened once per path (kept across devices)
    StripTestState& s = stripTest();
    const std::wstring d = envW(L"VP64_TEST_STRIP_DUMP"), o = envW(L"VP64_TEST_STRIP_DEPTH_OFF");
    const std::wstring stats = envW(L"VP64_TEST_PARTICLE_STATS");
    s.dump = d == L"1" && !stats.empty();
    s.depthOff = o == L"1" ? 1 : (o == L"alt" ? 2 : 0);
    const std::wstring want = s.dump ? stats + L".strips" : std::wstring();
    if (s.f && want != s.path) {
        std::fclose(s.f);
        s.f = nullptr;
        s.path.clear();
    }
    if (s.dump && !s.f) {
        s.f = _wfopen(want.c_str(), L"wb");
        s.path = want;
        s.bytes = 0;
        s.capped = false;
        s.lastTarget.clear();
        if (s.f) {
            std::fwrite("C5SD5385", 1, 8, s.f);
            s.bytes = 8;
            const std::string j = std::string("{\"ticket\": \"5385\", \"version\": 1, \"depth_off\": ") +
                                  std::to_string(s.depthOff) + "}";
            stripWrite(s, 1, j.data(), static_cast<uint32_t>(j.size()));
            std::fflush(s.f);
        }
    }
}
std::string texDesc(ID3D11View* v) {   // "format w h samples" of a view's Texture2D, or "-"
    if (!v) return "-";
    ID3D11Resource* r = nullptr;
    v->GetResource(&r);
    if (!r) return "-";
    ID3D11Texture2D* t = nullptr;
    std::string out = "?";
    if (SUCCEEDED(r->QueryInterface(__uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&t))) && t) {
        D3D11_TEXTURE2D_DESC d;
        t->GetDesc(&d);
        out = std::to_string(static_cast<int>(d.Format)) + " " + std::to_string(d.Width) + " " + std::to_string(d.Height) +
              " " + std::to_string(d.SampleDesc.Count);
        t->Release();
    }
    r->Release();
    return out;
}
}  // namespace

// ---------------------------------------------------------------------------------------------- names
const char* forkBlendName(ForkBlend b) {
    switch (b) {
    case ForkBlend::AlphaInvAlpha: return "SRC_ALPHA/INV_SRC_ALPHA";
    case ForkBlend::OneOne: return "ONE/ONE";
    case ForkBlend::RevSubAlphaOne: return "SRC_ALPHA/ONE REV_SUBTRACT";
    case ForkBlend::ZeroSrcAlpha: return "ZERO/SRC_ALPHA";
    case ForkBlend::ZeroSrcColor: return "ZERO/SRC_COLOR";
    case ForkBlend::OneInvSrcColor: return "ONE/INV_SRC_COLOR";
    case ForkBlend::AlphaOne: return "SRC_ALPHA/ONE";
    case ForkBlend::OneInvSrcAlpha: return "ONE/INV_SRC_ALPHA";
    }
    return "?";
}
const char* forkFacingName(ForkFacing f) {
    switch (f) {
    case ForkFacing::Camera: return "camera";
    case ForkFacing::Upright: return "upright";
    case ForkFacing::Ground: return "ground";
    case ForkFacing::Emitter: return "emitter";
    case ForkFacing::Side: return "side";
    case ForkFacing::LockX: return "lock-x";
    case ForkFacing::LockY: return "lock-y";
    case ForkFacing::LockZ: return "lock-z";
    }
    return "?";
}
const char* forkBuilderName(ForkBuilder b) {
    switch (b) {
    case ForkBuilder::Axis: return "axis";
    case ForkBuilder::Corner: return "corner";
    case ForkBuilder::Strip: return "strip";
    case ForkBuilder::Triangle: return "triangle";
    case ForkBuilder::None: return "none";
    }
    return "?";
}

// ---------------------------------------------------------------------------------------------- the style
Status decodeStyle(const c5m::PsbEmitter& e, EmitterStyle& out) {
    out = EmitterStyle();
    if (e.raw.size() < forkf::kStyleEnd)
        return Status::fail(Err::Truncated, "style: block of " + std::to_string(e.raw.size()) + " bytes (needs 0x294)");
    const float row = rdF32(e.raw, psbf::kAngleRow);
    if (!std::isfinite(row)) return Status::fail(Err::BadLayout, "angle row: not finite");
    EmitterStyle s;
    s.blendField = rdU32(e.raw, forkf::kBlend);
    if (s.blendField < static_cast<uint32_t>(kForkBlends)) {   // 5.14.1's table: the value is the state
        s.blend = static_cast<ForkBlend>(s.blendField);
    } else {   // above 7: stock keeps the previous state bound (the renderer does, counted)
        s.blend = ForkBlend::AlphaInvAlpha;
        s.blendKnown = false;
    }
    s.flags = rdU32(e.raw, psbf::kFlags);
    s.facingBits = s.flags & forkf::kFacingMask;
    // the emitter's axes: first match in 5.14.1's order
    if (s.flags & forkf::kFacingSide) s.facing = ForkFacing::Side;
    else if (s.flags & forkf::kFacingUpright) s.facing = ForkFacing::Upright;
    else if (s.flags & forkf::kFacingGround) s.facing = ForkFacing::Ground;
    else if (s.flags & forkf::kFacingEmitter) s.facing = ForkFacing::Emitter;
    else if (s.flags & forkf::kLockX) s.facing = ForkFacing::LockX;
    else if (s.flags & forkf::kLockY) s.facing = ForkFacing::LockY;
    else if (s.flags & forkf::kLockZ) s.facing = ForkFacing::LockZ;
    s.facesEmitter = (s.flags & forkf::kFaceEmitter) != 0;
    s.velocityStreak = !s.facesEmitter && (s.flags & forkf::kVelocityStreak) != 0;
    // the builder: the forcing bits, then the byte (0 and any value above 4: the axis quad)
    s.builderField = e.raw[forkf::kBuilder];
    if (s.flags & forkf::kForceCorner) s.builder = ForkBuilder::Corner;
    else if (s.flags & forkf::kForceStrip) s.builder = ForkBuilder::Strip;
    else if (s.builderField >= 1 && s.builderField <= 4) s.builder = static_cast<ForkBuilder>(s.builderField);
    else s.builder = ForkBuilder::Axis;
    s.tangentY = row * kDegToRad;
    s.volumeField = rdU32(e.raw, forkf::kVolume);
    std::string txt;
    int texIndex = 0;
    for (const c5m::PsbSlot& sl : e.slots) {
        if (sl.kind == c5m::PsbSlotKind::Texture && !sl.bare.empty()) {
            const std::string n = lower(sl.bare);
            // set 49's t1: the block's fx_gradient_*.dds when +0x290 = 1 [C 5.14.2 item 3; I: by its name, the first
            // texture slot in 338 of 338 blocks; the +0x294 list's structure is not read]
            if (s.volumeField == 1 && s.aux.empty() && n.rfind("fx_gradient", 0) == 0) {
                s.aux = n;
                s.auxSlot = texIndex;
            } else {
                s.textures.push_back(n);
            }
            ++texIndex;
        }
        if (sl.kind == c5m::PsbSlotKind::Shader && txt.empty()) txt = lower(sl.bare.empty() ? sl.text : sl.bare);
    }
    s.volumeAgrees = (s.volumeField == 1) == !txt.empty();
    if (s.volumeField == 1) {
        s.set = ForkSet::FakeVolume;
        if (txt == "brightness.txt") s.set = ForkSet::Brightness;
        if (txt == "mask.txt") s.set = ForkSet::Mask;
    }
    s.setCaptured = s.set == ForkSet::Default || s.set == ForkSet::FakeVolume;
    out = s;
    return Status::Ok();
}

// ---------------------------------------------------------------------------------------------- states
void forkBlendDesc(ForkBlend b, D3D11_BLEND_DESC& out) {
    out = D3D11_BLEND_DESC();
    D3D11_RENDER_TARGET_BLEND_DESC& r = out.RenderTarget[0];
    r.BlendEnable = TRUE;
    r.BlendOp = D3D11_BLEND_OP_ADD;
    switch (b) {   // 5.14.1's table [C 5.14]
    case ForkBlend::AlphaInvAlpha: r.SrcBlend = D3D11_BLEND_SRC_ALPHA; r.DestBlend = D3D11_BLEND_INV_SRC_ALPHA; break;
    case ForkBlend::OneOne: r.SrcBlend = D3D11_BLEND_ONE; r.DestBlend = D3D11_BLEND_ONE; break;
    case ForkBlend::RevSubAlphaOne:
        r.SrcBlend = D3D11_BLEND_SRC_ALPHA;
        r.DestBlend = D3D11_BLEND_ONE;
        r.BlendOp = D3D11_BLEND_OP_REV_SUBTRACT;
        break;
    case ForkBlend::ZeroSrcAlpha: r.SrcBlend = D3D11_BLEND_ZERO; r.DestBlend = D3D11_BLEND_SRC_ALPHA; break;
    case ForkBlend::ZeroSrcColor: r.SrcBlend = D3D11_BLEND_ZERO; r.DestBlend = D3D11_BLEND_SRC_COLOR; break;
    case ForkBlend::OneInvSrcColor: r.SrcBlend = D3D11_BLEND_ONE; r.DestBlend = D3D11_BLEND_INV_SRC_COLOR; break;
    case ForkBlend::AlphaOne: r.SrcBlend = D3D11_BLEND_SRC_ALPHA; r.DestBlend = D3D11_BLEND_ONE; break;
    case ForkBlend::OneInvSrcAlpha: r.SrcBlend = D3D11_BLEND_ONE; r.DestBlend = D3D11_BLEND_INV_SRC_ALPHA; break;
    }
    r.SrcBlendAlpha = D3D11_BLEND_ONE;
    r.DestBlendAlpha = D3D11_BLEND_ZERO;
    r.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    r.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    for (int i = 1; i < 8; ++i) out.RenderTarget[i] = r;
}
void forkDepthDesc(D3D11_DEPTH_STENCIL_DESC& out) {
    out = D3D11_DEPTH_STENCIL_DESC();
    out.DepthEnable = TRUE;
    out.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    out.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    out.StencilEnable = FALSE;
    out.StencilReadMask = D3D11_DEFAULT_STENCIL_READ_MASK;
    out.StencilWriteMask = D3D11_DEFAULT_STENCIL_WRITE_MASK;
    const D3D11_DEPTH_STENCILOP_DESC keep = {D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP,
                                             D3D11_COMPARISON_ALWAYS};
    out.FrontFace = keep;
    out.BackFace = keep;
}
void forkRasterDesc(D3D11_RASTERIZER_DESC& out) {
    out = D3D11_RASTERIZER_DESC();
    out.FillMode = D3D11_FILL_SOLID;
    out.CullMode = D3D11_CULL_NONE;
    out.DepthClipEnable = TRUE;
}
void forkSamplerDesc(D3D11_SAMPLER_DESC& out) {
    out = D3D11_SAMPLER_DESC();
    out.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    out.AddressU = out.AddressV = out.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    out.MaxAnisotropy = 1;
    out.ComparisonFunc = D3D11_COMPARISON_NEVER;
    out.MinLOD = 0;
    out.MaxLOD = D3D11_FLOAT32_MAX;
}

// ---------------------------------------------------------------------------------------------- camera
ForkView forkView(const float view[16], const float proj[16]) {
    ForkView v;
    std::memcpy(v.view.m, view, sizeof(v.view.m));
    std::memcpy(v.proj.m, proj, sizeof(v.proj.m));
    const V3 r{view[0], view[4], view[8]}, u{view[1], view[5], view[9]}, f{view[2], view[6], view[10]};
    v.right = normalized(r, V3{1, 0, 0});
    v.up = normalized(u, V3{0, 0, 1});
    v.back = scale(normalized(f, V3{0, 1, 0}), -1.0f);
    // eye = -T R^T (R orthonormal): eye_i = -sum_j T_j R_ij
    const float T[3] = {view[12], view[13], view[14]};
    float e[3];
    for (int i = 0; i < 3; ++i) e[i] = -(T[0] * view[i * 4 + 0] + T[1] * view[i * 4 + 1] + T[2] * view[i * 4 + 2]);
    v.eye = V3{e[0], e[1], e[2]};
    return v;
}
float forkDepth(const ForkView& v, const V3& p) { return -dot(sub(p, v.eye), v.back); }

// ---------------------------------------------------------------------------------------------- the quad
FrameCell frameCell(size_t textureSlots, uint32_t frameCount, uint32_t frame) {
    FrameCell c;
    if (textureSlots == 0) return c;
    const uint32_t fc = std::max<uint32_t>(frameCount, 1);
    if (textureSlots >= fc) {
        c.texture = static_cast<int>(frame % fc);
        return c;
    }
    if (textureSlots > 1) {   // fewer slots than frames, more than one: the slots in turn, whole [I]
        c.texture = static_cast<int>(frame % textureSlots);
        return c;
    }
    const uint32_t n = static_cast<uint32_t>(std::ceil(std::sqrt(static_cast<double>(fc)) - 1e-9));
    const uint32_t f = frame % fc, col = f % n, row = f / n;
    c.texture = 0;
    c.uv[0] = static_cast<float>(col) / n;
    c.uv[1] = static_cast<float>(row) / n;
    c.uv[2] = static_cast<float>(col + 1) / n;
    c.uv[3] = static_cast<float>(row + 1) / n;
    return c;
}

void facingAxes(ForkFacing f, const ForkView& v, const EmitterAxes& em, V3& normal, V3& right, V3& up) {
    auto lock = [&](const V3& axis) {   // A = the emitter's axis (normalised), N = the camera's back, R = A x N
        up = normalized(axis, V3{0, 0, 1});
        normal = v.back;
        right = cross(up, normal);
    };
    switch (f) {
    case ForkFacing::Camera:
        normal = v.back;
        right = v.right;
        up = v.up;
        return;
    case ForkFacing::Side:
        normal = V3{1, 0, 0};
        right = V3{0, 1, 0};
        up = V3{0, 0, 1};
        return;
    case ForkFacing::Upright:
        normal = V3{0, 1, 0};
        right = V3{1, 0, 0};
        up = V3{0, 0, 1};
        return;
    case ForkFacing::Ground:
        normal = V3{0, 0, 1};
        right = V3{1, 0, 0};
        up = V3{0, 1, 0};
        return;
    case ForkFacing::Emitter:   // A = its x, R = its z, N = its y (rows 0, 2, 1), each normalised
        up = normalized(em.x, V3{1, 0, 0});
        right = normalized(em.z, V3{0, 0, 1});
        normal = normalized(em.y, V3{0, 1, 0});
        return;
    case ForkFacing::LockX: lock(em.x); return;
    case ForkFacing::LockY: lock(em.y); return;
    case ForkFacing::LockZ: lock(em.z); return;
    }
}

bool particleAxes(const ParticleDraw& d, const EmitterStyle& s, const ForkView& v, const EmitterAxes& em, V3& n, V3& r,
                  V3& a) {
    if (s.velocityStreak) {   // per particle: A = the velocity (normalised), N = the camera's back, R = A x N
        const float l = std::sqrt(dot(d.vel, d.vel));
        n = v.back;
        if (!(l > 1e-12f) || !std::isfinite(l)) {   // at rest: no direction
            a = r = V3{0, 0, 0};
            return false;
        }
        a = scale(d.vel, 1.0f / l);
        r = cross(a, n);
        return true;
    }
    if (s.facesEmitter) {   // 5359 [C records]: the look-at from the emitter's origin, world x the up hint
        const V3 zero{0, 0, 0};
        n = normalized(sub(d.pos, em.origin), zero);   // at the origin: 0 (stock's records: a quad of no area)
        r = normalized(cross(V3{1, 0, 0}, n), zero);    // along world x: 0
        a = cross(n, r);
        return true;
    }
    facingAxes(s.facing, v, em, n, r, a);
    return true;
}

size_t buildStrip(const std::vector<ParticleDraw>& draws, const std::vector<uint32_t>& order, const EmitterStyle& s,
                  const ForkView& v, const EmitterAxes& em, const V3& offset, const FrameCell& cell, const DrawOptions& o,
                  std::vector<ForkVertex>& out) {
    if (order.size() < 2) return 0;
    // one pair per particle (its -R and +R), then a segment per neighbouring pair, newer first [C records, 5359]
    auto pair = [&](const ParticleDraw& d, float vRow, ForkVertex q[2]) {
        V3 n, r, a;
        particleAxes(d, s, v, em, n, r, a);   // a streak at rest: R = 0, kept (stock's strips write 0 there)
        const V3 p = add(d.pos, offset);
        uint8_t c0[4], c1[4];
        for (int k = 0; k < 4; ++k) {
            c0[k] = toByte(o.colour0TimesTint ? d.rgba[k] * d.tint[k] : d.rgba[k]);
            c1[k] = toByte(d.tint[k]);
        }
        for (int k = 0; k < 2; ++k) {
            ForkVertex& x = q[k];
            put3(x.pos, p);
            std::memcpy(x.c0, c0, 4);
            std::memcpy(x.c1, c1, 4);
            x.uv[0] = k == 0 ? cell.uv[0] : cell.uv[2];
            x.uv[1] = vRow;
            x.tangent[0] = 0.5f * d.size[0];
            x.tangent[1] = s.tangentY;
            x.tangent[2] = d.angle;
            x.tangent[3] = 1.0f;
            put3(x.binormal, k == 0 ? scale(r, -1.0f) : r);
            put3(x.normal, n);
        }
    };
    size_t segments = 0;
    ForkVertex prev[2];
    pair(draws[order[0]], cell.uv[3], prev);
    for (size_t i = 1; i < order.size(); ++i) {
        ForkVertex cur[2];
        pair(draws[order[i]], cell.uv[1], cur);   // the older pair at v0
        out.push_back(prev[0]);
        out.push_back(prev[1]);
        out.push_back(cur[0]);
        out.push_back(cur[1]);
        ++segments;
        prev[0] = cur[0];   // the next segment's newer pair: this particle at v1
        prev[1] = cur[1];
        prev[0].uv[1] = prev[1].uv[1] = cell.uv[3];
    }
    return segments;
}

bool buildQuad(const ParticleDraw& d, const EmitterStyle& s, const ForkView& v, const EmitterAxes& em, const V3& offset,
               const FrameCell& cell, const DrawOptions& o, ForkVertex out[4]) {
    if (s.builder != ForkBuilder::Axis && s.builder != ForkBuilder::Corner) return false;   // strip, triangle, 4
    V3 n, r, a;
    if (!particleAxes(d, s, v, em, n, r, a)) return false;   // a streak at rest: stock's NaN quad, which the GPU drops
    const float w = 0.5f * d.size[0], h = 0.5f * d.size[1];
    V3 bin[4];
    float tx[4] = {0, 0, 0, 0};
    if (s.builder == ForkBuilder::Axis) {   // v0 +A h, v1 -R w, v2 +R w, v3 -A h; A and R as they come
        bin[0] = a;
        bin[1] = scale(r, -1.0f);
        bin[2] = r;
        bin[3] = scale(a, -1.0f);
        tx[0] = tx[3] = h;
        tx[1] = tx[2] = w;
    } else {   // the corner quad: the unit directions of the A h / R w sums, TANGENT.x = (w + h) x 0.7071
        const V3 ah = scale(a, h), rw = scale(r, w);
        bin[0] = normalized(sub(ah, rw), a);
        bin[1] = normalized(scale(add(ah, rw), -1.0f), scale(a, -1.0f));
        bin[2] = normalized(add(ah, rw), a);
        bin[3] = normalized(sub(rw, ah), scale(a, -1.0f));
        tx[0] = tx[1] = tx[2] = tx[3] = (w + h) * kInvSqrt2;
    }
    const V3 pos = add(d.pos, offset);
    uint8_t c0[4], c1[4];
    for (int k = 0; k < 4; ++k) {
        c0[k] = toByte(o.colour0TimesTint ? d.rgba[k] * d.tint[k] : d.rgba[k]);
        c1[k] = toByte(d.tint[k]);
    }
    for (int k = 0; k < 4; ++k) {
        ForkVertex& q = out[k];
        put3(q.pos, pos);
        std::memcpy(q.c0, c0, 4);
        std::memcpy(q.c1, c1, 4);
        q.uv[0] = cell.uv[0] + kForkCorners[k][0] * (cell.uv[2] - cell.uv[0]);
        q.uv[1] = cell.uv[1] + kForkCorners[k][1] * (cell.uv[3] - cell.uv[1]);
        const int b = o.binormalPerQuad ? 0 : k;
        q.tangent[0] = tx[b];
        q.tangent[1] = s.tangentY;
        q.tangent[2] = d.angle;
        q.tangent[3] = 1.0f;
        put3(q.binormal, bin[b]);
        put3(q.normal, n);
    }
    return true;
}

// ---------------------------------------------------------------------------------------------- fog
bool fowShows(int fowMask, PlotSight s, bool fogOn) {
    if (!fogOn) return true;
    const int bits = s == PlotSight::Visible ? 2 : (s == PlotSight::Seen ? 1 : 0);
    return (fowMask & bits) != 0;
}

// ---------------------------------------------------------------------------------------------- order
void sortBackToFront(std::vector<DrawItem>& items, const ForkView& v) {
    for (DrawItem& it : items) {
        it.depth = 0;
        if (!it.draws || it.draws->empty()) continue;
        double x = 0, y = 0, z = 0;
        for (const ParticleDraw& d : *it.draws) {
            x += d.pos.x;
            y += d.pos.y;
            z += d.pos.z;
        }
        const double n = static_cast<double>(it.draws->size());
        it.depth = forkDepth(v, add(V3{static_cast<float>(x / n), static_cast<float>(y / n), static_cast<float>(z / n)},
                                    it.offset));
    }
    std::stable_sort(items.begin(), items.end(), [](const DrawItem& a, const DrawItem& b) {
        if (a.depth != b.depth) return a.depth > b.depth;
        return a.serial < b.serial;
    });
}

void particleOrder(const std::vector<ParticleDraw>& draws, const ForkView& v, const V3& offset, bool sortInside,
                   std::vector<uint32_t>& out) {
    out.resize(draws.size());   // stock's live list: newest first, draws() (oldest first) backwards [C records, 5359]
    for (size_t i = 0; i < draws.size(); ++i) out[i] = static_cast<uint32_t>(draws.size() - 1 - i);
    if (!sortInside) return;
    std::vector<float> depth(draws.size());
    for (size_t i = 0; i < draws.size(); ++i) depth[i] = forkDepth(v, add(draws[i].pos, offset));
    std::stable_sort(out.begin(), out.end(), [&](uint32_t a, uint32_t b) { return depth[a] > depth[b]; });
}

// ---------------------------------------------------------------------------------------------- the programs
bool forkPassZeroPrograms(ForkSet set, int& vs, int& ps) {
    for (const VPForkPair& p : kVPForkPairs)
        if (p.material == static_cast<uint8_t>(set) && p.pass == 0) {
            vs = p.vs;
            ps = p.ps;
            return true;
        }
    return false;
}
std::string forkProgramDigest(int i) {
    if (i < 0 || i >= kForkPrograms) return std::string();
    static const char* hex = "0123456789abcdef";
    std::string s;
    for (uint8_t b : kVPForkPrograms[i].sha256) {
        s += hex[b >> 4];
        s += hex[b & 15];
    }
    return s;
}
static_assert(VPFORK_PROGRAMS == kForkPrograms, "fork_programs.h holds twelve programs");

// ---------------------------------------------------------------------------------------------- the renderer
ParticleRenderer::ParticleRenderer(c5m::FileProvider& files) : files_(files), cache_(new units::ModelCache(files)) {}

ParticleRenderer::~ParticleRenderer() {
    release();
    delete cache_;
}

void ParticleRenderer::setAuxDefault(const uint8_t rgba[4]) {
    std::memcpy(auxRgba_, rgba, 4);
    rel(aux_);
    rel(auxTex_);
}

Status ParticleRenderer::openFromBlobs(const std::vector<std::vector<uint8_t>>& blobs) {
    for (auto& b : blob_) b.clear();
    std::string want[kForkPrograms];
    for (int i = 0; i < kForkPrograms; ++i) want[i] = forkProgramDigest(i);
    for (const auto& b : blobs) {
        const std::string h = units::sha256Hex(b.data(), b.size());
        for (int i = 0; i < kForkPrograms; ++i)
            if (h == want[i] && blob_[i].empty()) blob_[i] = b;
    }
    for (int i = 0; i < kForkPrograms; ++i)
        if (blob_[i].empty()) {
            for (auto& b : blob_) b.clear();
            return Status::fail(Err::NotFound, "Fork program " + want[i] + " is not in the EXE");
        }
    return Status::Ok();
}

Status ParticleRenderer::openPrograms(const shaders::ShaderSection& sec) {
    std::vector<std::vector<uint8_t>> blobs;
    for (const shaders::ShaderBlob& b : sec.blobs())
        if (b.bytes && b.size) blobs.emplace_back(b.bytes, b.bytes + b.size);
    return openFromBlobs(blobs);
}

bool ParticleRenderer::programsOpen() const {
    for (const auto& b : blob_)
        if (b.empty()) return false;
    return true;
}

Status ParticleRenderer::create(ID3D11Device* dev) {
    if (!dev) return Status::fail(Err::Device, "no device");
    if (!programsOpen()) return Status::fail(Err::NotFound, "the Fork programs are not open");
    if (dev_ && dev_ != dev) release();
    dev_ = dev;
    stripTestRead();   // 5385 TEST ONLY: the strip switches (environment; unset: nothing else runs)
    const D3D11_INPUT_ELEMENT_DESC layout[] = {   // the 68-byte vertex [C, 5.1]
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 1, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 16, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 20, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TANGENT", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 28, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"BINORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 44, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 56, D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    for (int i = 0; i < kForkPrograms; ++i) {
        const std::vector<uint8_t>& b = blob_[i];
        if (kVPForkPrograms[i].stage == VPFORK_STAGE_VS) {
            if (vs_[i]) continue;
            if (FAILED(dev->CreateVertexShader(b.data(), b.size(), nullptr, &vs_[i])))
                return Status::fail(Err::Device, "Fork vertex program " + forkProgramDigest(i) + " does not create");
            if (FAILED(dev->CreateInputLayout(layout, 7, b.data(), b.size(), &layout_[i])))
                return Status::fail(Err::Device, "the 68-byte layout does not match " + forkProgramDigest(i));
        } else {
            if (ps_[i]) continue;
            if (FAILED(dev->CreatePixelShader(b.data(), b.size(), nullptr, &ps_[i])))
                return Status::fail(Err::Device, "Fork pixel program " + forkProgramDigest(i) + " does not create");
        }
    }
    if (!cb_) {
        D3D11_BUFFER_DESC d = {};
        d.ByteWidth = 128;
        d.Usage = D3D11_USAGE_DYNAMIC;
        d.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        d.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(dev->CreateBuffer(&d, nullptr, &cb_))) return Status::fail(Err::Device, "the Fork constant buffer");
    }
    for (int kind = 0; kind < 2; ++kind) {   // the quads' indices, and the strip segments' (5359)
        ID3D11Buffer*& ib = kind == 0 ? ib_ : ibStrip_;
        if (ib) continue;
        const uint16_t* pattern = kind == 0 ? kForkQuadIndices : kForkStripIndices;
        std::vector<uint16_t> idx(static_cast<size_t>(kForkMaxQuadsPerDraw) * 6);
        for (uint32_t q = 0; q < kForkMaxQuadsPerDraw; ++q)
            for (int k = 0; k < 6; ++k) idx[q * 6 + k] = static_cast<uint16_t>(q * 4 + pattern[k]);
        D3D11_BUFFER_DESC d = {};
        d.ByteWidth = static_cast<UINT>(idx.size() * sizeof(uint16_t));
        d.Usage = D3D11_USAGE_IMMUTABLE;
        d.BindFlags = D3D11_BIND_INDEX_BUFFER;
        D3D11_SUBRESOURCE_DATA init = {idx.data(), 0, 0};
        if (FAILED(dev->CreateBuffer(&d, &init, &ib))) return Status::fail(Err::Device, "the Fork index buffer");
    }
    for (int b = 0; b < kForkBlends; ++b) {
        if (blend_[b]) continue;
        D3D11_BLEND_DESC bd;
        forkBlendDesc(static_cast<ForkBlend>(b), bd);
        if (FAILED(dev->CreateBlendState(&bd, &blend_[b]))) return Status::fail(Err::Device, "a Fork blend state");
    }
    if (!depth_ || !raster_ || !sampler_) {
        D3D11_DEPTH_STENCIL_DESC dd;
        forkDepthDesc(dd);
        D3D11_RASTERIZER_DESC rd;
        forkRasterDesc(rd);
        D3D11_SAMPLER_DESC sd;
        forkSamplerDesc(sd);
        if ((!depth_ && FAILED(dev->CreateDepthStencilState(&dd, &depth_))) ||
            (!raster_ && FAILED(dev->CreateRasterizerState(&rd, &raster_))) ||
            (!sampler_ && FAILED(dev->CreateSamplerState(&sd, &sampler_))))
            return Status::fail(Err::Device, "the Fork depth, rasterizer or sampler state");
    }
    if (!aux_) {   // t1 AuxSampler0: 8 x 8 RGBA [I, open item 3]
        uint8_t px[8 * 8 * 4];
        for (int i = 0; i < 64; ++i) std::memcpy(px + 4 * i, auxRgba_, 4);
        D3D11_TEXTURE2D_DESC td = {};
        td.Width = td.Height = 8;
        td.MipLevels = td.ArraySize = 1;
        td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_IMMUTABLE;
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA init = {px, 8 * 4, 0};
        if (FAILED(dev->CreateTexture2D(&td, &init, &auxTex_)) ||
            FAILED(dev->CreateShaderResourceView(auxTex_, nullptr, &aux_)))
            return Status::fail(Err::Device, "the AuxSampler0 default");
    }
    return Status::Ok();
}

bool ParticleRenderer::texture(const std::string& name, ID3D11ShaderResourceView** out) {
    if (out) *out = nullptr;
    if (name.empty() || failedTextures_.count(name)) return false;
    const units::UnitTexture* t = nullptr;
    if (!cache_->texture(name, t).ok() || !t) {
        failedTextures_[name] = true;
        return false;
    }
    if (dev_ && !t->srv && !cache_->upload(dev_).ok()) {
        failedTextures_[name] = true;
        return false;
    }
    if (out) *out = t->srv;
    return !dev_ || t->srv != nullptr;
}

std::string ParticleRenderer::describeTexture(const std::string& name) {
    const units::UnitTexture* t = nullptr;
    if (name.empty()) return "(no name)";
    if (!cache_->texture(name, t).ok() || !t) return name + ": does not load";
    const char* fmt = "?";
    switch (t->format) {
    case DXGI_FORMAT_BC1_UNORM: fmt = "BC1 (1-bit alpha)"; break;
    case DXGI_FORMAT_BC2_UNORM: fmt = "BC2 (explicit alpha)"; break;
    case DXGI_FORMAT_BC3_UNORM: fmt = "BC3 (interpolated alpha)"; break;
    case DXGI_FORMAT_R8G8B8A8_UNORM: fmt = "R8G8B8A8"; break;
    case DXGI_FORMAT_B8G8R8A8_UNORM: fmt = "B8G8R8A8"; break;
    case DXGI_FORMAT_B8G8R8X8_UNORM: fmt = "B8G8R8X8 (no alpha)"; break;
    case DXGI_FORMAT_A8_UNORM: fmt = "A8"; break;
    case DXGI_FORMAT_R8_UNORM: fmt = "R8 (no alpha)"; break;
    default: break;
    }
    char buf[160];
    std::snprintf(buf, sizeof(buf), " %u x %u, %u mips, DXGI %d %s", static_cast<unsigned>(t->width),
                  static_cast<unsigned>(t->height), static_cast<unsigned>(t->mips), static_cast<int>(t->format), fmt);
    return t->name + buf;
}

Status ParticleRenderer::ensureVertexBuffer(ID3D11Device* dev, size_t quads) {
    if (vb_ && vbQuads_ >= quads) return Status::Ok();
    rel(vb_);
    size_t cap = 1024;
    while (cap < quads) cap *= 2;
    D3D11_BUFFER_DESC d = {};
    d.ByteWidth = static_cast<UINT>(cap * 4 * kForkStride);
    d.Usage = D3D11_USAGE_DYNAMIC;
    d.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    d.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(dev->CreateBuffer(&d, nullptr, &vb_))) {
        vbQuads_ = 0;
        return Status::fail(Err::Device, "the Fork vertex buffer (" + std::to_string(cap) + " quads)");
    }
    vbQuads_ = cap;
    return Status::Ok();
}

Status ParticleRenderer::draw(ID3D11DeviceContext* ctx, const std::vector<DrawItem>& items, const ForkPass& pass,
                              const DrawOptions& o, ForkDrawStats* stats) {
    ForkDrawStats local;
    ForkDrawStats& st = stats ? *stats : local;
    size_t total = 0;
    for (const DrawItem& it : items) total += (it.draws && it.style) ? it.draws->size() : 0;
    if (total == 0) {
        st.emptyItems += items.size();
        return Status::Ok();
    }
    if (!ctx || !dev_ || !cb_) return Status::fail(Err::Device, "the Fork renderer is not created");

    struct Cmd {
        int vs, ps;
        int blend;   // ForkBlend, or -1: keep the state bound before (a +0x21C above 7)
        ID3D11ShaderResourceView* srv;
        ID3D11ShaderResourceView* aux;
        size_t first, quads;   // quads: 4 vertices each (a strip's segments too)
        bool strip;            // the strip's index pattern (kForkStripIndices)
        const DrawItem* item;  // 5385 TEST ONLY: the strip dump's record (offset, set, blend, texture)
        const std::string* tex;
    };
    std::vector<Cmd> cmds;
    scratch_.clear();
    std::vector<uint32_t> order;
    for (const DrawItem& it : items) {
        if (!it.draws || !it.style || it.draws->empty()) {
            ++st.emptyItems;
            continue;
        }
        const EmitterStyle& s = *it.style;
        const bool isStrip = s.builder == ForkBuilder::Strip;
        if (s.builder != ForkBuilder::Axis && s.builder != ForkBuilder::Corner && !isStrip) {   // triangle, 4
            ++st.builderNotDrawn;
            continue;
        }
        int vs = -1, ps = -1;
        if (!forkPassZeroPrograms(s.set, vs, ps) || !vs_[vs] || !ps_[ps] || !layout_[vs]) {
            ++st.noProgram;
            continue;
        }
        // t1: set 49's gradient [C 5.14.2 item 3], else the white default (45-48 do not sample it)
        ID3D11ShaderResourceView* auxSrv = aux_;
        bool auxMissing = false, auxOwn = false;
        if (s.set == ForkSet::FakeVolume && !s.aux.empty()) {
            ID3D11ShaderResourceView* g = nullptr;
            if (texture(s.aux, &g) && g) {
                auxSrv = g;
                auxOwn = true;
            } else {
                auxMissing = true;
            }
        }
        const int blend = s.blendKnown ? static_cast<int>(s.blend) : -1;
        particleOrder(*it.draws, pass.view, it.offset, isStrip ? false : o.sortInsideDraw, order);
        if (isStrip) {   // 5359: one draw of the whole live list, newest first, in the newest particle's cell
            const FrameCell cell = frameCell(s.textures.size(), it.frameCount, (*it.draws)[order[0]].frame);
            ID3D11ShaderResourceView* srv = nullptr;
            if (cell.texture < 0 || !texture(s.textures[static_cast<size_t>(cell.texture)], &srv) || !srv) {
                ++st.noTexture;
                continue;
            }
            const size_t first = scratch_.size() / 4;
            const size_t n = buildStrip(*it.draws, order, s, pass.view, it.emitter, it.offset, cell, o, scratch_);
            if (n == 0) {
                ++st.emptyItems;   // a lone particle: no segment
                continue;
            }
            cmds.push_back(Cmd{vs, ps, blend, srv, auxSrv, first, n, true, &it,
                               &s.textures[static_cast<size_t>(cell.texture)]});
            ++st.items;
            ++st.strips;
            st.segments += n;
            if (!s.blendKnown) ++st.blendUnknown;
            if (s.facesEmitter) ++st.facesEmitter;
            if (auxOwn) ++st.auxBound;
            if (auxMissing) ++st.auxMissing;
            continue;
        }
        // one command per run of particles on the same texture slot, in the item's order
        bool drewItem = false, missing = false, newItem = true;
        int curTex = -2;
        for (uint32_t pi : order) {
            const ParticleDraw& d = (*it.draws)[pi];
            const FrameCell cell = frameCell(s.textures.size(), it.frameCount, d.frame);
            ID3D11ShaderResourceView* srv = nullptr;
            if (cell.texture < 0 || !texture(s.textures[static_cast<size_t>(cell.texture)], &srv) || !srv) {
                missing = true;
                continue;
            }
            ForkVertex q[4];
            if (!buildQuad(d, s, pass.view, it.emitter, it.offset, cell, o, q)) {   // a streak particle at rest
                ++st.restDropped;
                continue;
            }
            if (newItem || cell.texture != curTex || cmds.empty() || cmds.back().srv != srv) {
                cmds.push_back(Cmd{vs, ps, blend, srv, auxSrv, scratch_.size() / 4, 0, false, &it, nullptr});
                curTex = cell.texture;
                newItem = false;
            }
            scratch_.insert(scratch_.end(), q, q + 4);
            ++cmds.back().quads;
            drewItem = true;
        }
        if (missing) ++st.noTexture;
        if (drewItem) {
            ++st.items;
            if (!s.blendKnown) ++st.blendUnknown;
            if (s.facesEmitter) ++st.facesEmitter;
            if (auxOwn) ++st.auxBound;
            if (auxMissing) ++st.auxMissing;
        }
    }
    if (cmds.empty()) return Status::Ok();
    const size_t quads = scratch_.size() / 4;
    C5R_TRY(ensureVertexBuffer(dev_, quads));
    D3D11_MAPPED_SUBRESOURCE ms = {};
    if (FAILED(ctx->Map(vb_, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms)))
        return Status::fail(Err::Device, "Map of the Fork vertex buffer failed");
    std::memcpy(ms.pData, scratch_.data(), scratch_.size() * sizeof(ForkVertex));
    ctx->Unmap(vb_, 0);
    float cb[32];   // cb1: view rows 0-3, projection rows 4-7 [C, 5.1]
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c) {
            cb[r * 4 + c] = o.cbTransposed ? pass.view.view.m[c * 4 + r] : pass.view.view.m[r * 4 + c];
            cb[16 + r * 4 + c] = o.cbTransposed ? pass.view.proj.m[c * 4 + r] : pass.view.proj.m[r * 4 + c];
        }
    if (FAILED(ctx->Map(cb_, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms)))
        return Status::fail(Err::Device, "Map of the Fork constant buffer failed");
    std::memcpy(ms.pData, cb, sizeof(cb));
    ctx->Unmap(cb_, 0);

    ctx->OMSetRenderTargets(1, &pass.rtv, pass.dsv);
    ctx->RSSetViewports(1, &pass.viewport);
    ctx->RSSetState(raster_);
    ctx->OMSetDepthStencilState(depth_, 0);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    int curIb = -1;   // 0 the quads' indices, 1 the strips' (bound per command)
    const UINT stride = kForkStride, offset = 0;
    ctx->IASetVertexBuffers(0, 1, &vb_, &stride, &offset);
    ctx->HSSetShader(nullptr, nullptr, 0);
    ctx->DSSetShader(nullptr, nullptr, 0);
    ctx->GSSetShader(nullptr, nullptr, 0);
    ctx->VSSetConstantBuffers(1, 1, &cb_);
    ctx->PSSetConstantBuffers(1, 1, &cb_);
    ID3D11SamplerState* samplers[2] = {sampler_, sampler_};
    ctx->PSSetSamplers(0, 2, samplers);
    int curVs = -1, curPs = -1, curBlend = -1;
    const float factor[4] = {0, 0, 0, 0};
    // 5385 TEST ONLY (stripTest, read at create): this call's strip switches; both off: nothing more below
    StripTestState& tst = stripTest();
    const bool tDump = tst.dump && tst.f && !tst.capped;
    bool tOff = false, dsvOff = false;
    LARGE_INTEGER tQpc = {}, tFreq = {};
    if (tDump || tst.depthOff) {
        QueryPerformanceCounter(&tQpc);
        QueryPerformanceFrequency(&tFreq);
        tOff = tst.depthOff == 1 || (tst.depthOff == 2 && tFreq.QuadPart > 0 && ((tQpc.QuadPart / tFreq.QuadPart) & 1) != 0);
        ++tst.call;
        if (tDump) {   // the target and depth descriptions, when they change
            const std::string t = "{\"rtv\": \"" + texDesc(pass.rtv) + "\", \"dsv\": \"" + texDesc(pass.dsv) + "\"}";
            if (t != tst.lastTarget) {
                tst.lastTarget = t;
                stripWrite(tst, 1, t.data(), static_cast<uint32_t>(t.size()));
            }
        }
    }
    for (const Cmd& c : cmds) {
        if (tOff && pass.dsv && c.strip != dsvOff) {   // 5385 TEST ONLY: strips without the depth view
            dsvOff = c.strip;
            ctx->OMSetRenderTargets(1, &pass.rtv, dsvOff ? nullptr : pass.dsv);
        }
        if (tDump && c.strip && c.item) {   // 5385 TEST ONLY: the strip as uploaded
            StripRecord rec = {};
            rec.qpc = tQpc.QuadPart;
            rec.qpcFreq = tFreq.QuadPart;
            rec.call = tst.call;
            rec.depthOff = (tOff && pass.dsv) ? 1u : 0u;
            rec.set = c.item->style ? static_cast<uint32_t>(c.item->style->set) : 0u;
            rec.blend = c.item->style ? c.item->style->blendField : 0u;
            rec.segments = static_cast<uint32_t>(c.quads);
            rec.offset[0] = c.item->offset.x;
            rec.offset[1] = c.item->offset.y;
            rec.offset[2] = c.item->offset.z;
            const D3D11_VIEWPORT& vp = pass.viewport;
            const float v6[6] = {vp.TopLeftX, vp.TopLeftY, vp.Width, vp.Height, vp.MinDepth, vp.MaxDepth};
            std::memcpy(rec.viewport, v6, sizeof(v6));
            std::memcpy(rec.cb, cb, sizeof(cb));
            if (c.tex) std::snprintf(rec.texture, sizeof(rec.texture), "%s", c.tex->c_str());
            stripWrite(tst, 2, &rec, static_cast<uint32_t>(sizeof(rec)), scratch_.data() + c.first * 4,
                       static_cast<uint32_t>(c.quads * 4 * sizeof(ForkVertex)));
        }
        if (c.vs != curVs) {
            ctx->IASetInputLayout(layout_[c.vs]);
            ctx->VSSetShader(vs_[c.vs], nullptr, 0);
            curVs = c.vs;
        }
        if (c.ps != curPs) {
            ctx->PSSetShader(ps_[c.ps], nullptr, 0);
            curPs = c.ps;
        }
        // a +0x21C above 7 keeps the state bound before it; the first command of the call binds AlphaInvAlpha
        const int want = c.blend >= 0 ? c.blend : (curBlend >= 0 ? curBlend : 0);
        if (want != curBlend) {
            ctx->OMSetBlendState(blend_[want], factor, 0xffffffffu);
            curBlend = want;
        }
        ID3D11ShaderResourceView* srv[2] = {c.srv, c.aux};
        ctx->PSSetShaderResources(0, 2, srv);
        if ((c.strip ? 1 : 0) != curIb) {
            curIb = c.strip ? 1 : 0;
            ctx->IASetIndexBuffer(c.strip ? ibStrip_ : ib_, DXGI_FORMAT_R16_UINT, 0);
        }
        for (size_t done = 0; done < c.quads;) {
            const size_t n = std::min<size_t>(c.quads - done, kForkMaxQuadsPerDraw);
            ctx->DrawIndexed(static_cast<UINT>(n * 6), 0, static_cast<INT>((c.first + done) * 4));
            ++st.draws;
            st.quads += n;
            done += n;
        }
    }
    if (dsvOff) ctx->OMSetRenderTargets(1, &pass.rtv, pass.dsv);   // 5385 TEST ONLY: the pass's views as bound before
    if (tDump) std::fflush(tst.f);
    return Status::Ok();
}

void ParticleRenderer::release() {
    for (int i = 0; i < kForkPrograms; ++i) {
        rel(vs_[i]);
        rel(ps_[i]);
        rel(layout_[i]);
    }
    for (auto& b : blend_) rel(b);
    rel(vb_);
    vbQuads_ = 0;
    rel(ib_);
    rel(ibStrip_);
    rel(cb_);
    rel(depth_);
    rel(raster_);
    rel(sampler_);
    rel(aux_);
    rel(auxTex_);
    if (cache_ && dev_) {   // the GPU copies of the textures belong to the old device: a new cache reads them again
        delete cache_;
        cache_ = new units::ModelCache(files_);
    }
    failedTextures_.clear();
    dev_ = nullptr;
}

}}  // namespace c5r::effects
