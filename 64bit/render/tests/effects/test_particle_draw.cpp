// render/tests/effects/test_particle_draw.cpp - ticket 4790 (E5, epic 0042 route S stage B): the Fork particle draw
// (c5r/effects/particle_draw.h) against effects-server.md 5.1 and 5.13. Synthetic blocks and particles; no value of
// 5265's fit table or of 4788's records (MC #33852). The install part reads every .psb of C5R_GAME_DIR, the program part
// the twelve Fork programs of C5R_EXE by digest, and the GPU part draws one emitter on a D3D11 device (hardware, else
// WARP) with them; without the variables those tests are skipped, which fails the run.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "c5models/effect_xml.h"
#include "c5models/psb.h"
#include "c5r/effects/particle_draw.h"
#include "c5r/effects/particle_effects.h"
#include "c5r/effects/projectile_model.h"
#include "c5r/gamefs/gamefiles.h"
#include "c5r/shaders/shadersection.h"
#include "c5r/units/art.h"
#include "testkit.h"

using namespace c5r::effects;
using c5r::Err;

namespace {

bool approx(float a, float b, float eps = 1e-4f) { return std::fabs(a - b) <= eps; }
bool approxV(const V3& a, const V3& b, float eps = 1e-3f) {
    return approx(a.x, b.x, eps) && approx(a.y, b.y, eps) && approx(a.z, b.z, eps);
}
c5r::effects::V3 bin(const ForkVertex& q) { return c5r::effects::V3{q.binormal[0], q.binormal[1], q.binormal[2]}; }
const float kPi = 3.14159265f;
const float kR2 = 0.70710678f;

struct NoFiles : c5m::FileProvider {
    bool read(const std::string&, c5m::Bytes&, std::string*) override { return false; }
};

// A synthetic emitter block with the style fields and its slots as parse_psb would list them.
struct StyleBlock {
    c5m::PsbEmitter e;
    StyleBlock() {
        e.name = "test";
        e.raw.assign(0x400, 0);
        e.size = 0x400;
        tex("smoke.dds");
    }
    StyleBlock& u(uint32_t off, uint32_t v) { std::memcpy(&e.raw[off], &v, 4); return *this; }
    StyleBlock& b(uint32_t off, uint8_t v) { e.raw[off] = v; return *this; }
    StyleBlock& f(uint32_t off, float v) { std::memcpy(&e.raw[off], &v, 4); return *this; }
    StyleBlock& tex(const std::string& n) {
        c5m::PsbSlot s;
        s.flag = 1;
        s.kind = c5m::PsbSlotKind::Texture;
        s.text = n;
        s.bare = n;
        e.slots.push_back(s);
        return *this;
    }
    StyleBlock& shader(const std::string& n) {
        c5m::PsbSlot s;
        s.flag = 1;
        s.kind = c5m::PsbSlotKind::Shader;
        s.text = n;
        s.bare = n;
        e.slots.push_back(s);
        return *this;
    }
    EmitterStyle decode() const {
        EmitterStyle st;
        c5r::Status s = decodeStyle(e, st);
        if (!s.ok()) std::printf("decodeStyle: %s\n", s.str().c_str());
        CHECK(s.ok());
        return st;
    }
};

// A view (row vectors) from the camera's world axes and eye: columns of R = right, up, forward; row 3 = -eye R.
void makeView(const V3& eye, const V3& right, const V3& up, const V3& fwd, float out[16]) {
    const V3 ax[3] = {right, up, fwd};
    for (int i = 0; i < 16; ++i) out[i] = 0;
    for (int c = 0; c < 3; ++c) {
        out[0 * 4 + c] = ax[c].x;
        out[1 * 4 + c] = ax[c].y;
        out[2 * 4 + c] = ax[c].z;
        out[3 * 4 + c] = -(eye.x * ax[c].x + eye.y * ax[c].y + eye.z * ax[c].z);
    }
    out[15] = 1;
}
// A left-handed perspective (D3DXMatrixPerspectiveFovLH).
void makeProj(float fovY, float aspect, float zn, float zf, float out[16]) {
    for (int i = 0; i < 16; ++i) out[i] = 0;
    const float ys = 1.0f / std::tan(fovY / 2), xs = ys / aspect;
    out[0] = xs;
    out[5] = ys;
    out[10] = zf / (zf - zn);
    out[11] = 1;
    out[14] = -zn * zf / (zf - zn);
}
// The sweep's camera of 5.13: above and south of the origin, pitched 45 degrees: back = (0, -0.707, 0.707).
ForkView sweepView(float dist = 200) {
    float v[16], p[16];
    makeView(V3{0, -dist * kR2, dist * kR2}, V3{1, 0, 0}, V3{0, kR2, kR2}, V3{0, kR2, -kR2}, v);
    makeProj(kPi / 3, 1.0f, 1.0f, 1000.0f, p);
    return forkView(v, p);
}

ParticleDraw particle(float x = 0, float y = 0, float z = 0) {
    ParticleDraw d;
    d.pos = V3{x, y, z};
    d.size[0] = 20;
    d.size[1] = 20;
    d.size[2] = 20;
    d.angle = 0.25f;
    d.rgba[0] = 1;
    d.rgba[1] = 0.5f;
    d.rgba[2] = 0.25f;
    d.rgba[3] = 0.1f;
    d.tint[0] = 0.5f;
    d.tint[1] = 1;
    d.tint[2] = 1;
    d.tint[3] = 1;
    return d;
}

}  // namespace

// ---------------------------------------------------------------------------------------------- the vertex
C5R_TEST(vertex_layout_is_the_capture) {
    // compile-time (a constant CHECK is C4127 under the ASan build's /WX)
    static_assert(sizeof(ForkVertex) == 68 && kForkStride == 68, "68-byte vertex");
    static_assert(offsetof(ForkVertex, pos) == 0, "POSITION @0");
    static_assert(offsetof(ForkVertex, c0) == 12, "COLOR0 @12");
    static_assert(offsetof(ForkVertex, c1) == 16, "COLOR1 @16");
    static_assert(offsetof(ForkVertex, uv) == 20, "TEXCOORD0 @20");
    static_assert(offsetof(ForkVertex, tangent) == 28, "TANGENT @28");
    static_assert(offsetof(ForkVertex, binormal) == 44, "BINORMAL @44");
    static_assert(offsetof(ForkVertex, normal) == 56, "NORMAL @56");
    CHECK(kForkQuadIndices[0] == 0 && kForkQuadIndices[1] == 1 && kForkQuadIndices[2] == 2);
    CHECK(kForkQuadIndices[3] == 2 && kForkQuadIndices[4] == 1 && kForkQuadIndices[5] == 3);
    CHECK(kForkCorners[0][0] == 0 && kForkCorners[0][1] == 0 && kForkCorners[1][1] == 1 && kForkCorners[2][0] == 1);
}

// ---------------------------------------------------------------------------------------------- the style
C5R_TEST(style_blend_by_field) {
    // 5.14.1's table: the value is the state; above 7 not known (the state bound before stays, counted)
    const struct { uint32_t v; ForkBlend b; bool known; } cases[] = {
        {0, ForkBlend::AlphaInvAlpha, true},  {1, ForkBlend::OneOne, true},         {2, ForkBlend::RevSubAlphaOne, true},
        {3, ForkBlend::ZeroSrcAlpha, true},   {4, ForkBlend::ZeroSrcColor, true},   {5, ForkBlend::OneInvSrcColor, true},
        {6, ForkBlend::AlphaOne, true},       {7, ForkBlend::OneInvSrcAlpha, true}, {8, ForkBlend::AlphaInvAlpha, false},
        {0xFFFFFFFFu, ForkBlend::AlphaInvAlpha, false},
    };
    for (const auto& c : cases) {
        StyleBlock bl;
        bl.u(forkf::kBlend, c.v);
        EmitterStyle s = bl.decode();
        CHECK(s.blend == c.b);
        CHECK(s.blendKnown == c.known);
        CHECK(s.blendField == c.v);
    }
    CHECK(std::strcmp(forkBlendName(ForkBlend::OneOne), "ONE/ONE") == 0);
    CHECK(std::strcmp(forkBlendName(ForkBlend::OneInvSrcAlpha), "ONE/INV_SRC_ALPHA") == 0);
}

C5R_TEST(style_set_facing_binormal_tangent) {
    {   // a Default emitter: no .txt slot, +0x290 0
        StyleBlock bl;
        EmitterStyle s = bl.decode();
        CHECK(s.set == ForkSet::Default && s.setCaptured && s.volumeAgrees);
        CHECK(s.facing == ForkFacing::Camera && s.builder == ForkBuilder::Axis && approx(s.tangentY, 0));
        CHECK(s.textures.size() == 1 && s.textures[0] == "smoke.dds" && s.aux.empty() && s.auxSlot == -1);
        CHECK(!s.velocityStreak && !s.facesEmitter);
    }
    {   // FakeVolume: +0x290 1 and the fakevolume.txt slot
        StyleBlock bl;
        bl.shader("fakevolume.txt").u(forkf::kVolume, 1);
        EmitterStyle s = bl.decode();
        CHECK(s.set == ForkSet::FakeVolume && s.setCaptured && s.volumeAgrees);
        CHECK(s.textures.size() == 1);   // the shader slot is not a texture
    }
    {   // Brightness and Mask: the slot names them; never captured
        StyleBlock a, m;
        a.shader("brightness.txt").u(forkf::kVolume, 1);
        m.shader("mask.txt").u(forkf::kVolume, 1);
        EmitterStyle sa = a.decode(), sm = m.decode();
        CHECK(sa.set == ForkSet::Brightness && !sa.setCaptured);
        CHECK(sm.set == ForkSet::Mask && !sm.setCaptured);
    }
    {   // +0x290 1 without a .txt slot: 49, the disagreement counted
        StyleBlock bl;
        bl.u(forkf::kVolume, 1);
        EmitterStyle s = bl.decode();
        CHECK(s.set == ForkSet::FakeVolume && !s.volumeAgrees);
        StyleBlock b2;
        b2.shader("fakevolume.txt");
        EmitterStyle s2 = b2.decode();
        CHECK(s2.set == ForkSet::Default && !s2.volumeAgrees);
    }
    {   // set 49's gradient [C 5.14.2 item 3; I by name]: out of the frame list, into aux (t1); the frames keep their order
        StyleBlock bl;
        bl.e.slots.clear();
        bl.tex("fx_gradient_wt.dds").tex("smoke_a.dds").tex("smoke_b.dds").shader("fakevolume.txt").u(forkf::kVolume, 1);
        EmitterStyle s = bl.decode();
        CHECK(s.set == ForkSet::FakeVolume && s.aux == "fx_gradient_wt.dds" && s.auxSlot == 0);
        CHECK(s.textures.size() == 2 && s.textures[0] == "smoke_a.dds" && s.textures[1] == "smoke_b.dds");
        StyleBlock d;   // +0x290 = 0: a gradient name stays a frame texture
        d.e.slots.clear();
        d.tex("fx_gradient_wt.dds").tex("smoke_a.dds");
        EmitterStyle sd = d.decode();
        CHECK(sd.set == ForkSet::Default && sd.aux.empty() && sd.auxSlot == -1 && sd.textures.size() == 2);
        StyleBlock n;   // a 49 block without a gradient: white t1, every texture a frame
        n.shader("fakevolume.txt").u(forkf::kVolume, 1);
        EmitterStyle sn = n.decode();
        CHECK(sn.aux.empty() && sn.textures.size() == 1);
    }
    // the emitter's axes, first match in 5.14.1's order
    const struct { uint32_t bits; ForkFacing f; } facings[] = {
        {0, ForkFacing::Camera},       {0x20, ForkFacing::Ground},        {0x10, ForkFacing::Upright},
        {0x40, ForkFacing::Emitter},   {0x30, ForkFacing::Upright},       {0x60, ForkFacing::Ground},
        {0x20 | 0x2 | 0x100000, ForkFacing::Ground}, {0x08, ForkFacing::Side}, {0x18, ForkFacing::Side},
        {0x800000, ForkFacing::LockX}, {0x1000000, ForkFacing::LockY},    {0x2000000, ForkFacing::LockZ},
        {0x40 | 0x800000, ForkFacing::Emitter}, {0x1000000 | 0x2000000, ForkFacing::LockY},
        {0x4000000, ForkFacing::Camera}, {0x80000, ForkFacing::Camera},
    };
    for (const auto& c : facings) {
        StyleBlock bl;
        bl.u(c5r::effects::psbf::kFlags, c.bits);
        EmitterStyle s = bl.decode();
        CHECK(s.facing == c.f);
        CHECK(s.facingBits == (c.bits & forkf::kFacingMask) && s.flags == c.bits);
    }
    {   // per particle: the velocity streak, only without "face the emitter"
        StyleBlock a, b;
        a.u(c5r::effects::psbf::kFlags, forkf::kVelocityStreak | forkf::kFacingGround);
        b.u(c5r::effects::psbf::kFlags, forkf::kVelocityStreak | forkf::kFaceEmitter);
        EmitterStyle sa = a.decode(), sb = b.decode();
        CHECK(sa.velocityStreak && !sa.facesEmitter && sa.facing == ForkFacing::Ground);
        CHECK(!sb.velocityStreak && sb.facesEmitter);
    }
    // the builder by +0x1F9 and the two forcing bits
    const struct { uint8_t m; uint32_t flags; ForkBuilder b; } builders[] = {
        {0, 0, ForkBuilder::Axis},     {1, 0, ForkBuilder::Corner},   {2, 0, ForkBuilder::Strip},
        {3, 0, ForkBuilder::Triangle}, {4, 0, ForkBuilder::None},     {5, 0, ForkBuilder::Axis},
        {200, 0, ForkBuilder::Axis},   {0, forkf::kForceCorner, ForkBuilder::Corner},
        {0, forkf::kForceStrip, ForkBuilder::Strip}, {1, forkf::kForceStrip, ForkBuilder::Strip},
    };
    for (const auto& c : builders) {
        StyleBlock bl;
        bl.b(forkf::kBuilder, c.m).u(c5r::effects::psbf::kFlags, c.flags);
        EmitterStyle s = bl.decode();
        CHECK(s.builder == c.b);
        CHECK(s.builderField == c.m);
    }
    CHECK(std::strcmp(forkBuilderName(ForkBuilder::Strip), "strip") == 0);
    const struct { float deg, rad; } rows[] = {{90, kPi / 2}, {300, 5.235988f}, {-45, -kPi / 4}, {0, 0}};
    for (const auto& r : rows) {
        StyleBlock bl;
        bl.f(c5r::effects::psbf::kAngleRow, r.deg);
        CHECK(approx(bl.decode().tangentY, r.rad));
    }
}

C5R_TEST(style_refusals) {
    StyleBlock bl;
    bl.e.raw.resize(forkf::kStyleEnd - 1);
    EmitterStyle s;
    s.tangentY = 9;
    CHECK_ERR(decodeStyle(bl.e, s), Err::Truncated);
    CHECK(approx(s.tangentY, 0) && s.textures.empty());   // out reset
    StyleBlock nan;
    nan.f(c5r::effects::psbf::kAngleRow, std::nanf(""));
    CHECK_ERR(decodeStyle(nan.e, s), Err::BadLayout);
    StyleBlock inf;
    inf.f(c5r::effects::psbf::kAngleRow, INFINITY);
    CHECK_ERR(decodeStyle(inf.e, s), Err::BadLayout);
    StyleBlock none;   // no texture slot: decodes, the item is not drawn later
    none.e.slots.clear();
    CHECK_OK(decodeStyle(none.e, s));
    CHECK(s.textures.empty());
}

// ---------------------------------------------------------------------------------------------- states
C5R_TEST(states_are_the_capture) {
    // 5.14.1's eight states [C 5.14]
    const D3D11_BLEND_OP add = D3D11_BLEND_OP_ADD;
    const struct { ForkBlend b; D3D11_BLEND src, dst; D3D11_BLEND_OP op; } modes[] = {
        {ForkBlend::AlphaInvAlpha, D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_INV_SRC_ALPHA, add},
        {ForkBlend::OneOne, D3D11_BLEND_ONE, D3D11_BLEND_ONE, add},
        {ForkBlend::RevSubAlphaOne, D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_ONE, D3D11_BLEND_OP_REV_SUBTRACT},
        {ForkBlend::ZeroSrcAlpha, D3D11_BLEND_ZERO, D3D11_BLEND_SRC_ALPHA, add},
        {ForkBlend::ZeroSrcColor, D3D11_BLEND_ZERO, D3D11_BLEND_SRC_COLOR, add},
        {ForkBlend::OneInvSrcColor, D3D11_BLEND_ONE, D3D11_BLEND_INV_SRC_COLOR, add},
        {ForkBlend::AlphaOne, D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_ONE, add},
        {ForkBlend::OneInvSrcAlpha, D3D11_BLEND_ONE, D3D11_BLEND_INV_SRC_ALPHA, add},
    };
    for (const auto& m : modes) {
        D3D11_BLEND_DESC d;
        std::memset(&d, 0xCD, sizeof(d));
        forkBlendDesc(m.b, d);
        const D3D11_RENDER_TARGET_BLEND_DESC& r = d.RenderTarget[0];
        CHECK(!d.AlphaToCoverageEnable && !d.IndependentBlendEnable);
        CHECK(r.BlendEnable && r.SrcBlend == m.src && r.DestBlend == m.dst && r.BlendOp == m.op);
        CHECK(r.SrcBlendAlpha == D3D11_BLEND_ONE && r.DestBlendAlpha == D3D11_BLEND_ZERO);
        CHECK(r.BlendOpAlpha == D3D11_BLEND_OP_ADD && r.RenderTargetWriteMask == D3D11_COLOR_WRITE_ENABLE_ALL);
    }
    D3D11_DEPTH_STENCIL_DESC z;
    std::memset(&z, 0xCD, sizeof(z));
    forkDepthDesc(z);
    CHECK(z.DepthEnable && z.DepthFunc == D3D11_COMPARISON_LESS_EQUAL && z.DepthWriteMask == D3D11_DEPTH_WRITE_MASK_ZERO);
    CHECK(!z.StencilEnable);
    D3D11_RASTERIZER_DESC r;
    std::memset(&r, 0xCD, sizeof(r));
    forkRasterDesc(r);
    CHECK(r.CullMode == D3D11_CULL_NONE && r.FillMode == D3D11_FILL_SOLID && r.DepthClipEnable);
    CHECK(!r.ScissorEnable && !r.MultisampleEnable);
    D3D11_SAMPLER_DESC s;
    std::memset(&s, 0xCD, sizeof(s));
    forkSamplerDesc(s);
    CHECK(s.Filter == D3D11_FILTER_MIN_MAG_MIP_LINEAR && s.AddressU == D3D11_TEXTURE_ADDRESS_WRAP);
    CHECK(s.AddressV == D3D11_TEXTURE_ADDRESS_WRAP && s.AddressW == D3D11_TEXTURE_ADDRESS_WRAP);
    CHECK(s.MaxLOD > 1000.0f);
}

// ---------------------------------------------------------------------------------------------- camera and quad
C5R_TEST(view_axes_and_depth) {
    const ForkView v = sweepView(200);
    CHECK(approxV(v.eye, V3{0, -141.42136f, 141.42136f}, 1e-2f));
    CHECK(approxV(v.right, V3{1, 0, 0}) && approxV(v.up, V3{0, kR2, kR2}) && approxV(v.back, V3{0, -kR2, kR2}));
    CHECK(approx(forkDepth(v, V3{0, 0, 0}), 200.0f, 1e-2f));
    CHECK(forkDepth(v, V3{0, 50, 0}) > forkDepth(v, V3{0, 0, 0}));   // north is farther
    CHECK(approx(forkDepth(v, v.eye), 0, 1e-3f));
}

C5R_TEST(quad_fields_camera_facing) {
    const ForkView v = sweepView();
    StyleBlock bl;
    bl.b(forkf::kBuilder, 1).f(c5r::effects::psbf::kAngleRow, 90.0f);
    const EmitterStyle s = bl.decode();
    ForkVertex q[4];
    std::memset(q, 0xAB, sizeof(q));
    const ParticleDraw d = particle(10, 20, 30);
    FrameCell cell;
    cell.texture = 0;
    CHECK(buildQuad(d, s, v, EmitterAxes(), V3{}, cell, DrawOptions(), q));
    for (int k = 0; k < 4; ++k) {
        CHECK(approx(q[k].pos[0], 10) && approx(q[k].pos[1], 20) && approx(q[k].pos[2], 30));
        CHECK(q[k].c0[0] == 255 && q[k].c0[1] == 128 && q[k].c0[2] == 64 && q[k].c0[3] == 26);
        CHECK(q[k].c1[0] == 128 && q[k].c1[1] == 255 && q[k].c1[2] == 255 && q[k].c1[3] == 255);
        CHECK(approx(q[k].uv[0], kForkCorners[k][0]) && approx(q[k].uv[1], kForkCorners[k][1]));
        // the corner quad: TANGENT.x = (w + h) x 0.7071 with w = h = size / 2 = 10 [C 5.14.1]
        CHECK(approx(q[k].tangent[0], 20 * kR2, 1e-3f) && approx(q[k].tangent[1], kPi / 2) && approx(q[k].tangent[2], 0.25f));
        CHECK(approx(q[k].tangent[3], 1));
        CHECK(approx(q[k].normal[0], 0, 1e-3f) && approx(q[k].normal[1], -kR2, 1e-3f) && approx(q[k].normal[2], kR2, 1e-3f));
    }
    // BINORMAL per vertex: unit(A h - R w), -(A h + R w), A h + R w, -A h + R w with A = up, R = right, w = h
    CHECK(approxV(bin(q[0]), V3{-kR2, 0.5f, 0.5f}) && approxV(bin(q[1]), V3{-kR2, -0.5f, -0.5f}));
    CHECK(approxV(bin(q[2]), V3{kR2, 0.5f, 0.5f}) && approxV(bin(q[3]), V3{kR2, -0.5f, -0.5f}));
    // per quad: every vertex carries corner 0's
    DrawOptions o;
    o.binormalPerQuad = true;
    buildQuad(d, s, v, EmitterAxes(), V3{}, cell, o, q);
    for (int k = 0; k < 4; ++k) CHECK(approxV(bin(q[k]), V3{-kR2, 0.5f, 0.5f}));
    // COLOR0 x tint
    o.colour0TimesTint = true;
    buildQuad(d, s, v, EmitterAxes(), V3{}, cell, o, q);
    CHECK(q[0].c0[0] == 128 && q[0].c0[1] == 128 && q[0].c0[2] == 64 && q[0].c0[3] == 26);
    // the wrap offset moves the centre only
    buildQuad(d, s, v, EmitterAxes(), V3{1000, 0, 0}, cell, DrawOptions(), q);
    CHECK(approx(q[2].pos[0], 1010) && approx(q[2].pos[1], 20));
    // colours clamp
    ParticleDraw hot = d;
    hot.rgba[0] = 2.0f;
    hot.rgba[1] = -1.0f;
    buildQuad(hot, s, v, EmitterAxes(), V3{}, cell, DrawOptions(), q);
    CHECK(q[0].c0[0] == 255 && q[0].c0[1] == 0);
}

// The builders of +0x1F9 [C 5.14.1] with w != h (size row x and y in size[0] and size[1]).
C5R_TEST(quad_builders_axis_corner_and_not_drawn) {
    const ForkView v = sweepView();
    const V3 up{0, kR2, kR2}, right{1, 0, 0};
    ParticleDraw d = particle();
    d.size[0] = 20;   // w = 10
    d.size[1] = 40;   // h = 20
    FrameCell cell;
    cell.texture = 0;
    ForkVertex q[4];
    {   // the axis quad: v0 +A h, v1 -R w, v2 +R w, v3 -A h
        StyleBlock bl;
        CHECK(buildQuad(d, bl.decode(), v, EmitterAxes(), V3{}, cell, DrawOptions(), q));
        CHECK(approxV(bin(q[0]), up) && approx(q[0].tangent[0], 20));
        CHECK(approxV(bin(q[1]), V3{-1, 0, 0}) && approx(q[1].tangent[0], 10));
        CHECK(approxV(bin(q[2]), right) && approx(q[2].tangent[0], 10));
        CHECK(approxV(bin(q[3]), V3{0, -kR2, -kR2}) && approx(q[3].tangent[0], 20));
        CHECK(approx(q[0].uv[0], 0) && approx(q[0].uv[1], 0) && approx(q[1].uv[1], 1) && approx(q[2].uv[0], 1));
        StyleBlock big;   // any value above 4 lands on the axis quad
        big.b(forkf::kBuilder, 9);
        CHECK(buildQuad(d, big.decode(), v, EmitterAxes(), V3{}, cell, DrawOptions(), q));
        CHECK(approxV(bin(q[1]), V3{-1, 0, 0}));
    }
    {   // the corner quad: unit directions of the A h / R w sums, TANGENT.x = (w + h) x 0.7071
        StyleBlock bl;
        bl.b(forkf::kBuilder, 1);
        CHECK(buildQuad(d, bl.decode(), v, EmitterAxes(), V3{}, cell, DrawOptions(), q));
        const float l = std::sqrt(500.0f);   // |A 20 - R 10|
        CHECK(approxV(bin(q[0]), V3{-10 / l, 20 * kR2 / l, 20 * kR2 / l}));
        CHECK(approxV(bin(q[1]), V3{-10 / l, -20 * kR2 / l, -20 * kR2 / l}));
        CHECK(approxV(bin(q[2]), V3{10 / l, 20 * kR2 / l, 20 * kR2 / l}));
        CHECK(approxV(bin(q[3]), V3{10 / l, -20 * kR2 / l, -20 * kR2 / l}));
        for (int k = 0; k < 4; ++k) CHECK(approx(q[k].tangent[0], 30 * kR2, 1e-3f));
    }
    for (const uint8_t m : {uint8_t(2), uint8_t(3), uint8_t(4)}) {   // strip, triangle, 4: not built
        StyleBlock bl;
        bl.b(forkf::kBuilder, m);
        std::memset(q, 0xAB, sizeof(q));
        CHECK(!buildQuad(d, bl.decode(), v, EmitterAxes(), V3{}, cell, DrawOptions(), q));
        CHECK(q[0].c0[0] == 0xAB);   // out untouched
    }
    {   // the velocity streak: A = the velocity, N = the camera's back, R = A x N; at rest not drawn
        StyleBlock bl;
        bl.u(c5r::effects::psbf::kFlags, forkf::kVelocityStreak | forkf::kFacingGround);
        const EmitterStyle s = bl.decode();
        ParticleDraw m = d;
        m.vel = V3{0, 0, 5};
        CHECK(buildQuad(m, s, v, EmitterAxes(), V3{}, cell, DrawOptions(), q));
        CHECK(approxV(bin(q[0]), V3{0, 0, 1}) && approxV(bin(q[1]), V3{-kR2, 0, 0}));
        CHECK(approxV(V3{q[0].normal[0], q[0].normal[1], q[0].normal[2]}, V3{0, -kR2, kR2}));
        m.vel = V3{0, 0, 0};
        CHECK(!buildQuad(m, s, v, EmitterAxes(), V3{}, cell, DrawOptions(), q));
        m.vel = V3{std::nanf(""), 0, 0};
        CHECK(!buildQuad(m, s, v, EmitterAxes(), V3{}, cell, DrawOptions(), q));
        StyleBlock fe;   // 0x80000 with 0x4000000: no streak; the look-at from the emitter's origin (5359)
        fe.u(c5r::effects::psbf::kFlags, forkf::kVelocityStreak | forkf::kFaceEmitter);
        m.vel = V3{0, 0, 0};
        m.pos = V3{0, 0, 10};
        CHECK(buildQuad(m, fe.decode(), v, EmitterAxes(), V3{}, cell, DrawOptions(), q));
        CHECK(approxV(bin(q[0]), V3{1, 0, 0}) && approxV(bin(q[2]), V3{0, -1, 0}));
    }
}

// ---------------------------------------------------------------------------------------------- 5359
namespace {
V3 nrm(const ForkVertex& q) { return V3{q.normal[0], q.normal[1], q.normal[2]}; }
V3 pos(const ForkVertex& q) { return V3{q.pos[0], q.pos[1], q.pos[2]}; }
bool uvIs(const ForkVertex& q, float u, float v) { return approx(q.uv[0], u) && approx(q.uv[1], v); }
}  // namespace

// The strip of +0x1F9 = 2 [5359, effects-server.md 5.15; the rule from 4788's records, these values synthetic]: per
// particle after the first a segment of 4 vertices, the newer particle's -R / +R then this one's, newest first.
C5R_TEST(strip_segments_from_the_records) {
    const ForkView v = sweepView();
    const V3 R{1, 0, 0}, N{0, -kR2, kR2};   // the camera's right and back
    StyleBlock bl;
    bl.b(forkf::kBuilder, 2);
    const EmitterStyle s = bl.decode();
    CHECK(s.builder == ForkBuilder::Strip);
    std::vector<ParticleDraw> ps;   // 4789's order: oldest first
    for (int i = 0; i < 3; ++i) {
        ParticleDraw d = particle(10.0f * i, 0, 0);
        d.size[0] = d.size[1] = 10.0f * (i + 1);   // w 5, 10, 15
        d.rgba[0] = 0.2f * (i + 1);
        d.angle = 0.1f * i;
        ps.push_back(d);
    }
    std::vector<uint32_t> order;
    particleOrder(ps, v, V3{}, false, order);
    CHECK(order.size() == 3 && order[0] == 2 && order[1] == 1 && order[2] == 0);   // newest first
    FrameCell whole;
    whole.texture = 0;
    std::vector<ForkVertex> out;
    CHECK(buildStrip(ps, order, s, v, EmitterAxes(), V3{}, whole, DrawOptions(), out) == 2);
    CHECK(out.size() == 8);
    if (out.size() == 8) {
        const int newer[2] = {2, 1}, older[2] = {1, 0};
        for (int g = 0; g < 2; ++g) {
            const ForkVertex* q = &out[4 * g];
            const ParticleDraw& a = ps[static_cast<size_t>(newer[g])];
            const ParticleDraw& b = ps[static_cast<size_t>(older[g])];
            CHECK(approxV(pos(q[0]), a.pos) && approxV(pos(q[1]), a.pos));
            CHECK(approxV(pos(q[2]), b.pos) && approxV(pos(q[3]), b.pos));
            CHECK(approxV(bin(q[0]), V3{-1, 0, 0}) && approxV(bin(q[1]), R));
            CHECK(approxV(bin(q[2]), V3{-1, 0, 0}) && approxV(bin(q[3]), R));
            CHECK(uvIs(q[0], 0, 1) && uvIs(q[1], 1, 1) && uvIs(q[2], 0, 0) && uvIs(q[3], 1, 0));
            CHECK(approx(q[0].tangent[0], a.size[0] / 2) && approx(q[1].tangent[0], a.size[0] / 2));
            CHECK(approx(q[2].tangent[0], b.size[0] / 2) && approx(q[3].tangent[0], b.size[0] / 2));
            CHECK(approx(q[0].tangent[2], a.angle) && approx(q[2].tangent[2], b.angle) && approx(q[3].tangent[3], 1));
            CHECK(q[0].c0[0] == static_cast<uint8_t>(a.rgba[0] * 255 + 0.5f));
            CHECK(q[2].c0[0] == static_cast<uint8_t>(b.rgba[0] * 255 + 0.5f));
            CHECK(q[0].c1[0] == 128 && q[3].c1[1] == 255);
            for (int k = 0; k < 4; ++k) CHECK(approxV(nrm(q[k]), N));
        }
    }
    // fewer than two particles: no segment, nothing appended
    std::vector<ParticleDraw> one = {ps[0]};
    std::vector<uint32_t> o1;
    particleOrder(one, v, V3{}, false, o1);
    out.clear();
    CHECK(buildStrip(one, o1, s, v, EmitterAxes(), V3{}, whole, DrawOptions(), out) == 0 && out.empty());
    CHECK(buildStrip({}, {}, s, v, EmitterAxes(), V3{}, whole, DrawOptions(), out) == 0 && out.empty());
    // a wrap offset moves the positions; a cell's rectangle: u0 / u1 across, v1 the newer pair, v0 the older
    FrameCell cell;
    cell.texture = 0;
    cell.uv[0] = 0.25f;
    cell.uv[1] = 0.5f;
    cell.uv[2] = 0.5f;
    cell.uv[3] = 0.75f;
    out.clear();
    CHECK(buildStrip(ps, order, s, v, EmitterAxes(), V3{100, 0, 0}, cell, DrawOptions(), out) == 2);
    if (out.size() == 8) {
        CHECK(approxV(pos(out[0]), V3{120, 0, 0}) && approxV(pos(out[7]), V3{100, 0, 0}));
        CHECK(uvIs(out[0], 0.25f, 0.75f) && uvIs(out[1], 0.5f, 0.75f) && uvIs(out[2], 0.25f, 0.5f) && uvIs(out[3], 0.5f, 0.5f));
    }
    // appends after what is there
    out.assign(3, ForkVertex());
    CHECK(buildStrip(ps, order, s, v, EmitterAxes(), V3{}, whole, DrawOptions(), out) == 2 && out.size() == 11);
    {   // the velocity streak: R = A x N per particle; a particle at rest keeps BINORMAL 0 (a pinch, not dropped)
        StyleBlock sb;
        sb.b(forkf::kBuilder, 2).u(c5r::effects::psbf::kFlags, forkf::kVelocityStreak);
        const EmitterStyle st = sb.decode();
        std::vector<ParticleDraw> m = ps;
        m[0].vel = V3{0, 0, 3};
        m[1].vel = V3{0, 0, 0};
        m[2].vel = V3{-2, 0, 0};
        out.clear();
        CHECK(buildStrip(m, order, st, v, EmitterAxes(), V3{}, whole, DrawOptions(), out) == 2);
        if (out.size() == 8) {
            // particle 2: A (-1, 0, 0), R = A x N = (0, kR2, kR2)
            CHECK(approxV(bin(out[0]), V3{0, -kR2, -kR2}) && approxV(bin(out[1]), V3{0, kR2, kR2}));
            CHECK(approxV(bin(out[2]), V3{0, 0, 0}) && approxV(bin(out[3]), V3{0, 0, 0}));   // particle 1 at rest
            CHECK(approxV(bin(out[6]), V3{-kR2, 0, 0}) && approxV(bin(out[7]), V3{kR2, 0, 0}));   // particle 0: R (kR2, 0, 0)
            CHECK(std::isfinite(out[2].binormal[0]));
        }
    }
    {   // a lock: R = A x N as it comes (length 0.707 here), not normalised
        StyleBlock sb;
        sb.b(forkf::kBuilder, 2).u(c5r::effects::psbf::kFlags, forkf::kLockZ);
        EmitterAxes em;
        em.z = V3{0, 0, 2};
        out.clear();
        CHECK(buildStrip(ps, order, sb.decode(), v, em, V3{}, whole, DrawOptions(), out) == 2);
        if (out.size() == 8) CHECK(approxV(bin(out[1]), V3{kR2, 0, 0}));
    }
    {   // the forcing bit 0x40000000 makes a strip of a byte-0 block (the install's 22 trails)
        StyleBlock sb;
        sb.u(c5r::effects::psbf::kFlags, forkf::kForceStrip | 0x80000000u | forkf::kFacingEmitter);
        CHECK(sb.decode().builder == ForkBuilder::Strip);
    }
}

// 0x80000, face the emitter [5359, 5.15; the rule from 4788's records, these values synthetic]: per particle
// N = unit(p - origin), R = unit(world x x N), A = N x R; zero at the origin and along world x.
C5R_TEST(face_emitter_look_at) {
    const ForkView v = sweepView();
    StyleBlock bl;
    bl.u(c5r::effects::psbf::kFlags, forkf::kFaceEmitter);
    const EmitterStyle s = bl.decode();
    CHECK(s.facesEmitter && !s.velocityStreak && s.builder == ForkBuilder::Axis);
    EmitterAxes em;
    em.origin = V3{5, 5, 5};
    ParticleDraw d = particle(5, 5, 15);   // straight above the origin
    V3 n, r, a;
    CHECK(particleAxes(d, s, v, em, n, r, a));
    CHECK(approxV(n, V3{0, 0, 1}) && approxV(r, V3{0, -1, 0}) && approxV(a, V3{1, 0, 0}));
    FrameCell cell;
    cell.texture = 0;
    ForkVertex q[4];
    CHECK(buildQuad(d, s, v, em, V3{}, cell, DrawOptions(), q));
    CHECK(approxV(bin(q[0]), V3{1, 0, 0}) && approxV(bin(q[1]), V3{0, 1, 0}) && approxV(bin(q[2]), V3{0, -1, 0}));
    CHECK(approxV(bin(q[3]), V3{-1, 0, 0}) && approxV(nrm(q[0]), V3{0, 0, 1}) && approxV(nrm(q[3]), V3{0, 0, 1}));
    // a general direction: N unit, R perpendicular to world x and to N, A = N x R, a right-handed frame
    d.pos = V3{5 - 3, 5 + 4, 5 + 12};   // p - origin = (-3, 4, 12), length 13
    CHECK(particleAxes(d, s, v, em, n, r, a));
    CHECK(approxV(n, V3{-3.0f / 13, 4.0f / 13, 12.0f / 13}));
    const float rl = std::sqrt(144.0f + 16.0f);   // x x (-3, 4, 12) = (0, -12, 4)
    CHECK(approxV(r, V3{0, -12 / rl, 4 / rl}));
    CHECK(approx(r.x, 0) && approx(r.x * n.x + r.y * n.y + r.z * n.z, 0));
    CHECK(approxV(a, V3{n.y * r.z - n.z * r.y, n.z * r.x - n.x * r.z, n.x * r.y - n.y * r.x}));
    // the wrap offset moves the quad, not the look-at
    ForkVertex w[4];
    CHECK(buildQuad(d, s, v, em, V3{1000, 0, 0}, cell, DrawOptions(), w));
    CHECK(approxV(bin(w[0]), a) && approx(w[0].pos[0], d.pos.x + 1000));
    // at the origin: zero axes, a quad of no area (stock's records); along world x: R and A zero
    d.pos = em.origin;
    CHECK(particleAxes(d, s, v, em, n, r, a));
    CHECK(approxV(n, V3{}) && approxV(r, V3{}) && approxV(a, V3{}));
    CHECK(buildQuad(d, s, v, em, V3{}, cell, DrawOptions(), q));
    for (int k = 0; k < 4; ++k) CHECK(approxV(bin(q[k]), V3{}) && std::isfinite(q[k].binormal[0]));
    d.pos = V3{12, 5, 5};
    CHECK(particleAxes(d, s, v, em, n, r, a));
    CHECK(approxV(n, V3{1, 0, 0}) && approxV(r, V3{}) && approxV(a, V3{}));
    // the corner builder takes the same axes
    StyleBlock cb;
    cb.u(c5r::effects::psbf::kFlags, forkf::kFaceEmitter).b(forkf::kBuilder, 1);
    d = particle(5, 5, 15);
    CHECK(buildQuad(d, cb.decode(), v, em, V3{}, cell, DrawOptions(), q));
    CHECK(approxV(bin(q[2]), V3{kR2, -kR2, 0}));   // unit(A h + R w), w = h
    // a strip that faces the emitter: each pair its own particle's R
    StyleBlock sb;
    sb.u(c5r::effects::psbf::kFlags, forkf::kFaceEmitter).b(forkf::kBuilder, 2);
    std::vector<ParticleDraw> two = {particle(5, 5, 15), particle(5, 5, 5)};   // oldest above, newest at the origin
    std::vector<uint32_t> order;
    particleOrder(two, v, V3{}, false, order);
    std::vector<ForkVertex> out;
    CHECK(buildStrip(two, order, sb.decode(), v, em, V3{}, cell, DrawOptions(), out) == 1);
    if (out.size() == 4) {
        CHECK(approxV(bin(out[0]), V3{}) && approxV(nrm(out[0]), V3{}));   // the newest, at the origin
        CHECK(approxV(bin(out[2]), V3{0, 1, 0}) && approxV(bin(out[3]), V3{0, -1, 0}) && approxV(nrm(out[3]), V3{0, 0, 1}));
    }
}

// collect hands each draw item its emitter's placed origin: row 3 of the emitter's matrix x the placement (5359).
C5R_TEST(collect_carries_the_emitter_origin) {
    std::vector<uint8_t> b(1488, 0);
    auto f = [&](uint32_t off, float val) { std::memcpy(&b[off], &val, 4); };
    auto u = [&](uint32_t off, uint32_t val) { std::memcpy(&b[off], &val, 4); };
    u(0x100, 1488);
    u(0x104, 272);
    for (int k = 0; k < 4; ++k)
        for (int c = 0; c < 4; ++c) f(c5r::effects::psbf::kColourKeys + 16 * k + 4 * c, 1.0f);
    f(c5r::effects::psbf::kColourT1, 0.3f);
    f(c5r::effects::psbf::kColourT2, 0.6f);
    f(c5r::effects::psbf::kLifeMin, 1.0f);
    f(c5r::effects::psbf::kLifeMax, 1.0f);
    for (int k = 0; k < 3; ++k) {
        f(c5r::effects::psbf::kSizeMin + 4 * k, 10.0f);
        f(c5r::effects::psbf::kSizeMax + 4 * k, 10.0f);
        f(c5r::effects::psbf::kSizeRow + 4 * k, 1.0f);
    }
    f(c5r::effects::psbf::kSizeMidT, 0.5f);
    for (int c = 0; c < 4; ++c) f(c5r::effects::psbf::kColour1 + 4 * c, 1.0f);
    f(c5r::effects::psbf::kCap, 100.0f);
    f(c5r::effects::psbf::kTimeScale, 1.0f);
    f(c5r::effects::psbf::kRate, 30.0f);
    f(c5r::effects::psbf::kRingMin, 1.0f);
    f(c5r::effects::psbf::kRingMax, 1.0f);
    u(c5r::effects::psbf::kFrameCount, 1);
    u(c5r::effects::psbf::kShape, 8);
    ParticleEffectArt art;
    art.effect = "FACING";
    ParticleEmitterArt e;
    e.psb = "test.psb";
    e.name = "e0";
    CHECK_OK(decodeEmitter(b.data(), b.size(), e.params));
    e.params.matrix[13] = 2.0f;   // the emitter's own translation (0, 2, 0)
    e.params.matrix[14] = 3.0f;   // ... (0, 2, 3)
    e.style.textures = {"smoke.dds"};
    e.style.facesEmitter = true;
    art.emitters.push_back(e);
    ParticleEffectSet set;
    CHECK_OK(set.addArt(art));
    ParticleEffectStart st;
    st.handle = 7;
    st.effect = "FACING";
    st.world.m[12] = 100;
    st.world.m[13] = 200;
    st.lasting = true;
    CHECK(set.start(st) == ParticleEffectSet::Result::Started);
    set.tick(1.0f / 30.0f);
    set.tick(1.0f / 30.0f);
    std::vector<DrawItem> items;
    set.collect(items, {0.0f, 5000.0f});
    CHECK(items.size() == 2);
    for (const DrawItem& it : items) CHECK(approxV(it.emitter.origin, V3{100, 202, 3}));   // the wrap copy: offset apart
}

C5R_TEST(quad_fields_other_facings) {
    const ForkView v = sweepView();
    FrameCell cell;
    cell.texture = 0;
    {   // ground, corner: NORMAL (0, 0, 1), BINORMAL corner 0 (-0.707, 0.707, 0) [C, 5.13]
        StyleBlock bl;
        bl.u(c5r::effects::psbf::kFlags, forkf::kFacingGround).b(forkf::kBuilder, 1);
        ForkVertex q[4];
        buildQuad(particle(), bl.decode(), v, EmitterAxes(), V3{}, cell, DrawOptions(), q);
        CHECK(approxV(V3{q[0].normal[0], q[0].normal[1], q[0].normal[2]}, V3{0, 0, 1}));
        CHECK(approxV(bin(q[0]), V3{-kR2, kR2, 0}));
    }
    {   // ground, axis: v0 (0, 1, 0) as 5.13 saw, then -R, +R, -A
        StyleBlock bl;
        bl.u(c5r::effects::psbf::kFlags, forkf::kFacingGround);
        ForkVertex q[4];
        buildQuad(particle(), bl.decode(), v, EmitterAxes(), V3{}, cell, DrawOptions(), q);
        CHECK(approxV(bin(q[0]), V3{0, 1, 0}) && approxV(bin(q[1]), V3{-1, 0, 0}));
        CHECK(approxV(bin(q[2]), V3{1, 0, 0}) && approxV(bin(q[3]), V3{0, -1, 0}));
    }
    V3 n, r, u;
    EmitterAxes em;
    facingAxes(ForkFacing::Camera, v, em, n, r, u);
    CHECK(approxV(n, v.back) && approxV(r, v.right) && approxV(u, v.up));
    facingAxes(ForkFacing::Upright, v, em, n, r, u);
    CHECK(approxV(n, V3{0, 1, 0}) && approxV(r, V3{1, 0, 0}) && approxV(u, V3{0, 0, 1}));
    facingAxes(ForkFacing::Side, v, em, n, r, u);
    CHECK(approxV(n, V3{1, 0, 0}) && approxV(r, V3{0, 1, 0}) && approxV(u, V3{0, 0, 1}));
    facingAxes(ForkFacing::Ground, v, em, n, r, u);
    CHECK(approxV(n, V3{0, 0, 1}) && approxV(r, V3{1, 0, 0}) && approxV(u, V3{0, 1, 0}));
    // 0x40: A = the emitter's x, R = its z, N = its y, each normalised
    em.x = V3{0, 0, 3};
    em.y = V3{-1, 0, 0};
    em.z = V3{0, -2, 0};
    facingAxes(ForkFacing::Emitter, v, em, n, r, u);
    CHECK(approxV(u, V3{0, 0, 1}) && approxV(r, V3{0, -1, 0}) && approxV(n, V3{-1, 0, 0}));
    // the locks: A = the emitter's axis normalised, N = the camera's back, R = A x N (not normalised)
    em = EmitterAxes();
    em.z = V3{0, 0, 2};
    facingAxes(ForkFacing::LockZ, v, em, n, r, u);
    CHECK(approxV(u, V3{0, 0, 1}) && approxV(n, V3{0, -kR2, kR2}) && approxV(r, V3{kR2, 0, 0}));
    facingAxes(ForkFacing::LockX, v, em, n, r, u);
    CHECK(approxV(u, V3{1, 0, 0}) && approxV(r, V3{0, -kR2, -kR2}));
    facingAxes(ForkFacing::LockY, v, em, n, r, u);
    CHECK(approxV(u, V3{0, 1, 0}) && approxV(r, V3{kR2, 0, 0}));
    {   // through buildQuad: an emitter-facing axis quad takes the emitter's axes
        StyleBlock bl;
        bl.u(c5r::effects::psbf::kFlags, forkf::kFacingEmitter);
        EmitterAxes turned;
        turned.x = V3{0, 1, 0};
        turned.y = V3{0, 0, 1};
        turned.z = V3{-1, 0, 0};
        ForkVertex q[4];
        buildQuad(particle(), bl.decode(), v, turned, V3{}, cell, DrawOptions(), q);
        CHECK(approxV(bin(q[0]), V3{0, 1, 0}) && approxV(bin(q[2]), V3{-1, 0, 0}));
        CHECK(approxV(V3{q[0].normal[0], q[0].normal[1], q[0].normal[2]}, V3{0, 0, 1}));
    }
}

C5R_TEST(frame_cells) {
    FrameCell c = frameCell(3, 3, 4);   // a slot per frame: 4 % 3
    CHECK(c.texture == 1 && approx(c.uv[0], 0) && approx(c.uv[2], 1));
    c = frameCell(1, 16, 5);            // a 4 x 4 sheet: frame 5 = column 1, row 1
    CHECK(c.texture == 0 && approx(c.uv[0], 0.25f) && approx(c.uv[1], 0.25f) && approx(c.uv[2], 0.5f) && approx(c.uv[3], 0.5f));
    c = frameCell(1, 16, 21);           // wraps
    CHECK(approx(c.uv[0], 0.25f) && approx(c.uv[1], 0.25f));
    c = frameCell(1, 1, 0);
    CHECK(c.texture == 0 && approx(c.uv[0], 0) && approx(c.uv[3], 1));
    c = frameCell(1, 0, 3);             // frame count 0 counts as 1
    CHECK(c.texture == 0 && approx(c.uv[2], 1));
    c = frameCell(0, 4, 1);
    CHECK(c.texture == -1);
    c = frameCell(2, 5, 3);             // fewer slots than frames, more than one slot: slot 3 % 2, whole [I]
    CHECK(c.texture == 1 && approx(c.uv[2], 1));
    // the cell's rectangle goes into the corners
    const ForkView v = sweepView();
    StyleBlock bl;
    ForkVertex q[4];
    c = frameCell(1, 16, 5);
    buildQuad(particle(), bl.decode(), v, EmitterAxes(), V3{}, c, DrawOptions(), q);
    CHECK(approx(q[0].uv[0], 0.25f) && approx(q[0].uv[1], 0.25f) && approx(q[3].uv[0], 0.5f) && approx(q[3].uv[1], 0.5f));
    CHECK(approx(q[1].uv[0], 0.25f) && approx(q[1].uv[1], 0.5f));
}

// ---------------------------------------------------------------------------------------------- fog
C5R_TEST(fow_mask_rules) {
    const PlotSight sights[3] = {PlotSight::Unexplored, PlotSight::Seen, PlotSight::Visible};
    const bool want[4][3] = {
        {false, false, false},   // mask 0
        {false, true, false},    // 1: revealed only
        {false, false, true},    // 2: visible only (default)
        {false, true, true},     // 3: both
    };
    for (int m = 0; m < 4; ++m)
        for (int s = 0; s < 3; ++s) {
            CHECK(fowShows(m, sights[s], true) == want[m][s]);
            CHECK(fowShows(m, sights[s], false));   // fog off: always
        }
}

// ---------------------------------------------------------------------------------------------- order
C5R_TEST(items_back_to_front) {
    const ForkView v = sweepView();
    std::vector<ParticleDraw> nearP = {particle(0, -50, 0)}, midP = {particle(0, 0, 0), particle(0, 0, 0)},
                              farP = {particle(0, 50, 0)}, empty;
    EmitterStyle st;
    std::vector<DrawItem> items(5);
    items[0].draws = &nearP;
    items[1].draws = &farP;
    items[2].draws = &midP;
    items[3].draws = &midP;   // a tie with item 2: collection order kept
    items[4].draws = &nearP;
    items[4].offset = V3{0, 200, 0};   // a copy moved north: the farthest
    for (size_t i = 0; i < items.size(); ++i) {
        items[i].style = &st;
        items[i].serial = i;
    }
    sortBackToFront(items, v);
    CHECK(items[0].serial == 4 && items[1].serial == 1 && items[2].serial == 2 && items[3].serial == 3);
    CHECK(items[4].serial == 0);
    for (size_t i = 1; i < items.size(); ++i) CHECK(items[i - 1].depth >= items[i].depth);
    // an empty item sorts as the nearest (depth 0) and stays
    std::vector<DrawItem> two(2);
    two[0].draws = &empty;
    two[0].serial = 0;
    two[1].draws = &farP;
    two[1].serial = 1;
    sortBackToFront(two, v);
    CHECK(two[0].serial == 1 && two[1].serial == 0);
}

C5R_TEST(particles_in_list_or_depth_order) {
    const ForkView v = sweepView();
    std::vector<ParticleDraw> ps = {particle(0, -10, 0), particle(0, 30, 0), particle(0, 10, 0), particle(0, 30, 0)};
    std::vector<uint32_t> o;
    particleOrder(ps, v, V3{}, false, o);   // stock's live list: newest first, draws() backwards (5359 [C records])
    CHECK(o.size() == 4 && o[0] == 3 && o[1] == 2 && o[2] == 1 && o[3] == 0);
    particleOrder(ps, v, V3{}, true, o);   // far to near; the tie (1 and 3) in the list's order, newest first
    CHECK(o.size() == 4 && o[0] == 3 && o[1] == 1 && o[2] == 2 && o[3] == 0);
    particleOrder({}, v, V3{}, true, o);
    CHECK(o.empty());
}

// ---------------------------------------------------------------------------------------------- programs
C5R_TEST(pass_zero_programs) {
    const struct { ForkSet s; int vs, ps; } want[] = {
        {ForkSet::Default, 0, 2}, {ForkSet::Glow, 0, 4}, {ForkSet::Brightness, 0, 6},
        {ForkSet::Mask, 0, 8},    {ForkSet::FakeVolume, 1, 10},
    };
    for (const auto& w : want) {
        int vs = -9, ps = -9;
        CHECK(forkPassZeroPrograms(w.s, vs, ps));
        CHECK(vs == w.vs && ps == w.ps);
    }
    int vs = 0, ps = 0;
    CHECK(!forkPassZeroPrograms(static_cast<ForkSet>(44), vs, ps));
    CHECK(forkProgramDigest(0).substr(0, 8) == "ec8fba0f" && forkProgramDigest(0).size() == 64);
    CHECK(forkProgramDigest(11).substr(0, 8) == "e1475ac2");
    CHECK(forkProgramDigest(12).empty() && forkProgramDigest(-1).empty());
}

C5R_TEST(renderer_refusals) {
    NoFiles nf;
    ParticleRenderer r(nf);
    CHECK(!r.programsOpen());
    std::vector<std::vector<uint8_t>> none = {{1, 2, 3}};
    c5r::Status s = r.openFromBlobs(none);
    CHECK_ERR(s, Err::NotFound);
    CHECK(s.msg.find("ec8fba0f") != std::string::npos);   // names the first missing digest
    CHECK(!r.programsOpen());
    CHECK_ERR(r.create(nullptr), Err::Device);
    std::vector<DrawItem> items;
    ForkPass pass;
    CHECK_OK(r.draw(nullptr, items, pass));   // nothing to draw: nothing done
    std::vector<ParticleDraw> one = {particle()};
    EmitterStyle st;
    items.resize(1);
    items[0].draws = &one;
    items[0].style = &st;
    CHECK_ERR(r.draw(nullptr, items, pass), Err::Device);   // not created
    ID3D11ShaderResourceView* srv = nullptr;
    CHECK(!r.texture("missing.dds", &srv) && srv == nullptr);
}

// ---------------------------------------------------------------------------------------------- install
// Every emitter block of every .psb decodes a style; counts only (D83).
C5R_TEST(install_every_style_decodes) {
    c5r::gamefs::GameFiles gf;
    CHECK_OK(gf.open(c5r::gamefs::fromUtf8(c5r::test::gameDir())));
    size_t files = 0, blocks = 0, refused = 0, unknownBlend = 0, notCaptured = 0, disagree = 0, noTexture = 0;
    size_t streaks = 0, facesEm = 0, gradients = 0, gradientNotFirst = 0, gradientInFrames = 0, volumeNoGradient = 0;
    size_t stripsManyFrames = 0;
    std::map<std::string, size_t> blends, facings, sets, builders;
    for (const std::string& n : gf.names()) {
        if (n.size() < 4 || n.compare(n.size() - 4, 4, ".psb") != 0) continue;
        std::vector<uint8_t> bytes;
        if (!gf.read(n, bytes).ok()) continue;
        c5m::PsbFile pf;
        if (!c5m::parse_psb(bytes, pf, nullptr)) continue;
        ++files;
        for (const c5m::PsbEmitter& em : pf.emitters) {
            ++blocks;
            EmitterStyle s;
            if (!decodeStyle(em, s).ok()) {
                ++refused;
                continue;
            }
            ++blends[forkBlendName(s.blend)];
            ++facings[forkFacingName(s.facing)];
            ++sets[std::to_string(static_cast<int>(s.set))];
            unknownBlend += !s.blendKnown;
            notCaptured += !s.setCaptured;
            disagree += !s.volumeAgrees;
            noTexture += s.textures.empty();
            ++builders[forkBuilderName(s.builder)];
            if (s.builder == ForkBuilder::Strip && em.raw.size() >= c5r::effects::psbf::kFrameCount + 4) {
                uint32_t frames = 0;
                std::memcpy(&frames, em.raw.data() + c5r::effects::psbf::kFrameCount, 4);
                stripsManyFrames += frames > 1;
            }
            streaks += s.velocityStreak;
            facesEm += s.facesEmitter;
            if (!s.aux.empty()) {
                ++gradients;
                gradientNotFirst += s.auxSlot != 0;
            } else if (s.volumeField == 1) {
                ++volumeNoGradient;
            }
            for (const std::string& t : s.textures) gradientInFrames += s.volumeField == 1 && t.rfind("fx_gradient", 0) == 0;
        }
    }
    std::printf("install: %zu .psb, %zu blocks, %zu refused, blend unknown %zu, set not captured %zu, +0x290 disagrees %zu,"
                " no texture %zu\n", files, blocks, refused, unknownBlend, notCaptured, disagree, noTexture);
    std::printf("install: streaks %zu, faces the emitter %zu, set-49 gradients %zu (not at texture index 0: %zu; left in a"
                " frame list: %zu), +0x290 = 1 without a gradient %zu\n", streaks, facesEm, gradients, gradientNotFirst,
                gradientInFrames, volumeNoGradient);
    for (auto& b : blends) std::printf("  blend %s x %zu\n", b.first.c_str(), b.second);
    for (auto& f : facings) std::printf("  facing %s x %zu\n", f.first.c_str(), f.second);
    for (auto& s : sets) std::printf("  set %s x %zu\n", s.first.c_str(), s.second);
    for (auto& b : builders) std::printf("  builder %s x %zu\n", b.first.c_str(), b.second);
    std::printf("install: strip blocks with more than one frame %zu\n", stripsManyFrames);
    // 5359: buildStrip's cell rule is only ever met with one frame (the whole texture, as stock's records); a strip with
    // several frames would take the newest particle's cell for its texture [I], so it fails here first
    CHECK(stripsManyFrames == 0);
    CHECK(files >= 360 && blocks >= 1162);
    CHECK(refused == 0);
    CHECK(disagree == 0);   // 5.13: +0x290 = 1 exactly in the blocks with a .txt slot
    CHECK(unknownBlend == 0);   // 5.14.1: the install uses 0-7 only
    // 5.14.1's builder counts over the 1,162 distinct blocks (these are all blocks, so at least those)
    CHECK(builders["axis"] >= 479 && builders["corner"] >= 650 && builders["strip"] >= 32 && builders["triangle"] >= 1);
    // the gradient rule (t1 by its fx_gradient_ name when +0x290 = 1 [I]) rests on its place: the first texture slot
    // in 338 of 338 distinct blocks. A block that breaks the pattern fails here (lead-0042 #35260).
    CHECK(gradients >= 338 && gradientNotFirst == 0 && gradientInFrames == 0);
}

// The twelve programs are in the player's EXE (by digest; nothing of them is printed but the digests' heads).
C5R_TEST(exe_holds_the_twelve_programs) {
    c5r::shaders::ShaderSection sec;
    CHECK_OK(sec.open(c5r::gamefs::fromUtf8(c5r::test::exePath())));
    NoFiles nf;
    ParticleRenderer r(nf);
    CHECK_OK(r.openPrograms(sec));
    CHECK(r.programsOpen());
}

// ---------------------------------------------------------------------------------------------- GPU
namespace {
template <class T> void rel(T*& p) {
    if (p) p->Release();
    p = nullptr;
}
// Draws `ps` with the style into a 128 x 128 target (depth cleared to `clearDepth`); returns the pixels whose colour
// changed from the clear, or -1 when the draw failed. `view` replaces the sweep's camera; `box` (x0, y0, x1, y1) gets
// the changed pixels' bounds (x0 > x1 when none changed).
long drawCount(ID3D11Device* dev, ID3D11DeviceContext* ctx, ParticleRenderer& r, const std::vector<ParticleDraw>& ps,
               const EmitterStyle& st, float clearDepth, ForkDrawStats* stats, const EmitterAxes& em = EmitterAxes(),
               const ForkView* view = nullptr, long box[4] = nullptr) {
    const UINT W = 128, H = 128;
    D3D11_TEXTURE2D_DESC td = {};
    td.Width = W;
    td.Height = H;
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_DEFAULT;
    td.BindFlags = D3D11_BIND_RENDER_TARGET;
    ID3D11Texture2D* rt = nullptr;
    ID3D11RenderTargetView* rtv = nullptr;
    ID3D11Texture2D* ds = nullptr;
    ID3D11DepthStencilView* dsv = nullptr;
    ID3D11Texture2D* stg = nullptr;
    long changed = -1;
    D3D11_TEXTURE2D_DESC dd = td;
    dd.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    dd.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    D3D11_TEXTURE2D_DESC sd = td;
    sd.Usage = D3D11_USAGE_STAGING;
    sd.BindFlags = 0;
    sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    if (SUCCEEDED(dev->CreateTexture2D(&td, nullptr, &rt)) && SUCCEEDED(dev->CreateRenderTargetView(rt, nullptr, &rtv)) &&
        SUCCEEDED(dev->CreateTexture2D(&dd, nullptr, &ds)) && SUCCEEDED(dev->CreateDepthStencilView(ds, nullptr, &dsv)) &&
        SUCCEEDED(dev->CreateTexture2D(&sd, nullptr, &stg))) {
        const float clear[4] = {0, 0, 0, 0};
        ctx->ClearRenderTargetView(rtv, clear);
        ctx->ClearDepthStencilView(dsv, D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, clearDepth, 0);
        ForkPass pass;
        pass.rtv = rtv;
        pass.dsv = dsv;
        pass.viewport.Width = static_cast<float>(W);
        pass.viewport.Height = static_cast<float>(H);
        pass.viewport.MaxDepth = 1;
        pass.view = view ? *view : sweepView(200);
        std::vector<DrawItem> items(1);
        items[0].draws = &ps;
        items[0].style = &st;
        items[0].emitter = em;
        c5r::Status s = r.draw(ctx, items, pass, DrawOptions(), stats);
        if (!s.ok()) std::printf("draw: %s\n", s.str().c_str());
        if (s.ok()) {
            ctx->CopyResource(stg, rt);
            D3D11_MAPPED_SUBRESOURCE ms = {};
            if (SUCCEEDED(ctx->Map(stg, 0, D3D11_MAP_READ, 0, &ms))) {
                changed = 0;
                if (box) {
                    box[0] = box[1] = 1 << 20;
                    box[2] = box[3] = -1;
                }
                for (UINT y = 0; y < H; ++y) {
                    const uint8_t* row = static_cast<const uint8_t*>(ms.pData) + y * ms.RowPitch;
                    for (UINT x = 0; x < W; ++x)
                        if (row[4 * x] || row[4 * x + 1] || row[4 * x + 2] || row[4 * x + 3]) {
                            ++changed;
                            if (box) {
                                box[0] = std::min<long>(box[0], x);
                                box[1] = std::min<long>(box[1], y);
                                box[2] = std::max<long>(box[2], x);
                                box[3] = std::max<long>(box[3], y);
                            }
                        }
                }
                ctx->Unmap(stg, 0);
            }
        }
    }
    rel(stg);
    rel(dsv);
    rel(ds);
    rel(rtv);
    rel(rt);
    return changed;
}
}  // namespace

// One emitter's quads at the origin drawn with the EXE's own Fork programs: pixels are written; with the depth
// cleared to the near plane (0) the LESS_EQUAL test hides them all; nothing is written to depth.
C5R_TEST(gpu_draws_and_depth_tests) {
    c5r::gamefs::GameFiles gf;
    CHECK_OK(gf.open(c5r::gamefs::fromUtf8(c5r::test::gameDir())));
    c5r::shaders::ShaderSection sec;
    CHECK_OK(sec.open(c5r::gamefs::fromUtf8(c5r::test::exePath())));
    c5r::units::GameFilesProvider files(gf);
    // the first Default (45), ONE / ONE emitter of the install with a texture that loads
    ParticleRenderer r(files);
    CHECK_OK(r.openPrograms(sec));
    EmitterStyle st;
    bool found = false;
    for (const std::string& n : gf.names()) {
        if (found || n.size() < 4 || n.compare(n.size() - 4, 4, ".psb") != 0) continue;
        std::vector<uint8_t> bytes;
        c5m::PsbFile pf;
        if (!gf.read(n, bytes).ok() || !c5m::parse_psb(bytes, pf, nullptr)) continue;
        for (const c5m::PsbEmitter& em : pf.emitters) {
            EmitterStyle s;
            ID3D11ShaderResourceView* srv = nullptr;
            if (decodeStyle(em, s).ok() && s.set == ForkSet::Default && s.blend == ForkBlend::OneOne &&
                s.facing == ForkFacing::Camera && s.builder == ForkBuilder::Corner && !s.velocityStreak &&
                !s.textures.empty()) {
                st = s;
                found = true;
                break;
            }
            (void)srv;
        }
    }
    // the first FakeVolume (49) camera-facing emitter with a gradient, axis quad, no streak (5.14.2 items 1, 3, 8)
    EmitterStyle vol;
    bool volFound = false;
    for (const std::string& n : gf.names()) {
        if (volFound || n.size() < 4 || n.compare(n.size() - 4, 4, ".psb") != 0) continue;
        std::vector<uint8_t> bytes;
        c5m::PsbFile pf;
        if (!gf.read(n, bytes).ok() || !c5m::parse_psb(bytes, pf, nullptr)) continue;
        for (const c5m::PsbEmitter& em : pf.emitters) {
            EmitterStyle s;
            if (decodeStyle(em, s).ok() && s.set == ForkSet::FakeVolume && s.facing == ForkFacing::Camera &&
                s.builder == ForkBuilder::Axis && !s.velocityStreak && !s.aux.empty() && !s.textures.empty()) {
                vol = s;
                volFound = true;
                break;
            }
        }
    }
    CHECK(volFound);
    if (!found) {
        CHECK(found);
        return;
    }
    ID3D11Device* dev = nullptr;
    ID3D11DeviceContext* ctx = nullptr;
    const D3D_FEATURE_LEVEL fl = D3D_FEATURE_LEVEL_11_0;
    const char* kind = "hardware";
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, &fl, 1, D3D11_SDK_VERSION, &dev,
                                   nullptr, &ctx);
    if (FAILED(hr)) {
        hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, &fl, 1, D3D11_SDK_VERSION, &dev, nullptr, &ctx);
        kind = "WARP";
    }
    if (FAILED(hr)) c5r::test::skip("no D3D11 device (hardware and WARP refused)");
    std::printf("gpu: %s device\n", kind);
    CHECK_OK(r.create(dev));
    ID3D11ShaderResourceView* srv = nullptr;
    CHECK(r.texture(st.textures[0], &srv) && srv);
    std::vector<ParticleDraw> ps;
    for (int i = 0; i < 5; ++i) {
        ParticleDraw d = particle(static_cast<float>(i * 4 - 8), 0, 0);
        d.size[0] = d.size[1] = d.size[2] = 60;
        d.rgba[0] = d.rgba[1] = d.rgba[2] = d.rgba[3] = 1;
        d.tint[0] = d.tint[1] = d.tint[2] = d.tint[3] = 1;
        ps.push_back(d);
    }
    ForkDrawStats a, b;
    const long shown = drawCount(dev, ctx, r, ps, st, 1.0f, &a);
    const long hidden = drawCount(dev, ctx, r, ps, st, 0.0f, &b);
    std::printf("gpu: %ld pixels written (depth 1), %ld (depth 0); draws %zu quads %zu\n", shown, hidden, a.draws, a.quads);
    CHECK(shown > 0);
    CHECK(hidden == 0);
    CHECK(a.items == 1 && a.draws == 1 && a.quads == 5 && a.noTexture == 0 && a.noProgram == 0);
    // a missing texture: the item is not drawn, counted
    EmitterStyle gone = st;
    gone.textures = {"no_such_texture_4790.dds"};
    ForkDrawStats c;
    CHECK(drawCount(dev, ctx, r, ps, gone, 1.0f, &c) == 0);
    CHECK(c.noTexture == 1 && c.draws == 0);
    // more quads than one draw holds: split into draws of at most kForkMaxQuadsPerDraw
    std::vector<ParticleDraw> many(kForkMaxQuadsPerDraw + 10, ps[0]);
    ForkDrawStats m;
    CHECK(drawCount(dev, ctx, r, many, st, 1.0f, &m) > 0);
    CHECK(m.draws == 2 && m.quads == many.size());
    // 5359: a strip emitter is drawn (one segment per particle after the first, one draw), the triangle is not (counted)
    EmitterStyle strip = st;
    strip.builder = ForkBuilder::Strip;
    ForkDrawStats sp;
    std::vector<ParticleDraw> trail = ps;   // a trail across the camera's right: along world z
    for (size_t i = 0; i < trail.size(); ++i) trail[i].pos = V3{0, 0, 10.0f * static_cast<float>(i) - 20.0f};
    const long stripPixels = drawCount(dev, ctx, r, trail, strip, 1.0f, &sp);
    std::printf("gpu: strip of %zu particles: %ld pixels, draws %zu, segments %zu\n", trail.size(), stripPixels, sp.draws,
                sp.segments);
    CHECK(stripPixels > 0);
    CHECK(sp.strips == 1 && sp.segments == trail.size() - 1 && sp.quads == trail.size() - 1 && sp.draws == 1);
    CHECK(sp.builderNotDrawn == 0 && sp.items == 1);
    EmitterStyle tri = st;
    tri.builder = ForkBuilder::Triangle;
    ForkDrawStats tp;
    CHECK(drawCount(dev, ctx, r, ps, tri, 1.0f, &tp) == 0);
    CHECK(tp.builderNotDrawn == 1 && tp.draws == 0 && tp.items == 0);
    // 5359: an emitter whose particles face its origin (south of them): drawn, counted
    EmitterStyle face = st;
    face.facesEmitter = true;
    EmitterAxes south;
    south.origin = V3{0, -100, 0};
    ForkDrawStats fp;
    const long facePixels = drawCount(dev, ctx, r, ps, face, 1.0f, &fp, south);
    std::printf("gpu: facing the emitter: %ld pixels\n", facePixels);
    CHECK(facePixels > 0);
    CHECK(fp.facesEmitter == 1 && fp.quads == ps.size() && fp.draws == 1);
    // a +0x21C above 7: drawn with the state bound before (the first: AlphaInvAlpha), counted
    EmitterStyle odd = st;
    odd.blendKnown = false;
    ForkDrawStats ob;
    CHECK(drawCount(dev, ctx, r, ps, odd, 1.0f, &ob) > 0);
    CHECK(ob.blendUnknown == 1 && ob.draws == 1);
    // the FakeVolume programs draw pixels with the frame texture as t0 and the gradient as t1 (5.14.2 item 8: 0 offline
    // before stage 3)
    if (volFound) {
        ForkDrawStats fv;
        const long volPixels = drawCount(dev, ctx, r, ps, vol, 1.0f, &fv);
        std::printf("gpu: FakeVolume (t0 %s, t1 %s): %ld pixels, draws %zu, gradient bound %zu, missing %zu\n",
                    vol.textures[0].c_str(), vol.aux.c_str(), volPixels, fv.draws, fv.auxBound, fv.auxMissing);
        CHECK(volPixels > 0);
        CHECK(fv.auxBound == 1 && fv.auxMissing == 0 && fv.noTexture == 0);
        EmitterStyle noGrad = vol;   // its gradient absent: drawn with the white t1, counted
        noGrad.aux = "no_such_gradient_4790.dds";
        ForkDrawStats ng;
        CHECK(drawCount(dev, ctx, r, ps, noGrad, 1.0f, &ng) >= 0);
        CHECK(ng.auxMissing == 1 && ng.auxBound == 0 && ng.draws == 1);
    }
    r.release();
    rel(ctx);
    rel(dev);
}

// 5385 (effects-server.md 5.21): the swordsman's trail, UNIT_SWORD_TRAIL_01, through the server's whole chain (the
// install's definitions resolved at run time, the set, a record swinging about a figure's hand at a figure's scale,
// collect, buildStrip, the GPU draw), against stock's rules read from the same definitions: w = 0.5 x the size curve at
// the particle's age x the size row x the Transform Scale x the record's scale (5.14.1, 5.13.1's size check); COLOR1 =
// the block's tint x 255; COLOR0 = the colour keys at u; R = the emitter's placed z (0x40), which the Transform's
// Rotation (0, 90, 90) turns onto the record's x. The GPU part: the strip's drawn pixels must fill the bounds of its own
// triangles as projected on the CPU (a strip drawn narrower or shorter than its vertices say fails here).
C5R_TEST(sword_strip_chain_as_stock) {
    c5r::gamefs::GameFiles gf;
    CHECK_OK(gf.open(c5r::gamefs::fromUtf8(c5r::test::gameDir())));
    c5r::units::GameFilesProvider files(gf);
    c5m::EffectLibrary lib;
    std::string err;
    if (!loadInstallEffects(gf, files, lib, err)) {
        std::printf("effects: %s\n", err.c_str());
        CHECK(false);
        return;
    }
    const std::string name = "ART_DEF_VEFFECT_UNIT_SWORD_TRAIL_01";
    ParticleEffectArt art;
    std::string why;
    if (!resolveParticleEffect(lib, files, name, art, &why, false)) {
        std::printf("resolve: %s\n", why.c_str());
        CHECK(false);
        return;
    }
    CHECK(art.emitters.size() == 1);
    if (art.emitters.size() != 1) return;
    const ParticleEmitterArt& ea = art.emitters[0];
    // the definitions, read again from the install (not from the decoded params)
    c5m::Bytes bytes;
    c5m::PsbFile pf;
    CHECK(files.read(ea.psb, bytes, nullptr) && c5m::parse_psb(bytes, pf, nullptr) && pf.emitters.size() == 1);
    if (pf.emitters.size() != 1) return;
    const auto& raw = pf.emitters[0].raw;
    auto fl = [&](uint32_t off) {
        float v = 0;
        std::memcpy(&v, raw.data() + off, 4);
        return v;
    };
    c5m::FxSubstitutions subs;
    subs.set_terrain("DIRT").set_base_terrain("DIRT").set_weapon("");
    c5m::ResolvedEffect re;
    c5m::Error e;
    CHECK(lib.resolve(files, name, subs, re, &e) && re.def && re.def->has_transform);
    if (!re.def) return;
    const float visScale = re.def->scale, recScale = 0.14f;   // a figure's scale
    CHECK(approx(art.visScale, visScale));
    const EmitterStyle& st = ea.style;
    CHECK(st.builder == ForkBuilder::Strip && st.facing == ForkFacing::Emitter && st.set == ForkSet::Default &&
          st.blend == ForkBlend::OneOne && st.textures.size() == 1);
    std::printf("sword: Scale %.3f, size keys %.1f -> %.1f (mid t %.2f), row %.2f, life %.3f, rate %.1f, tint (%.3f, %.3f, "
                "%.3f, %.3f), texture %s\n", visScale, fl(psbf::kSizeMin), fl(psbf::kSizeMin + 4), fl(psbf::kSizeMidT),
                fl(psbf::kSizeRow), fl(psbf::kLifeMin), fl(psbf::kRate), fl(psbf::kColour1), fl(psbf::kColour1 + 4),
                fl(psbf::kColour1 + 8), fl(psbf::kColour1 + 12), st.textures.empty() ? "-" : st.textures[0].c_str());

    // a record swinging about the hand at the origin: its x axis turns about world z at 20 rad/s, tilted 0.3 down
    ParticleEffectSet set;
    CHECK_OK(set.addArt(art));
    auto record = [](float a) {
        M4 m;
        const float c = std::cos(a), s = std::sin(a), cz = std::cos(0.3f), sz = std::sin(0.3f);
        const V3 x{c * cz, s * cz, -sz}, z{c * sz, s * sz, cz};
        const V3 y{z.y * x.z - z.z * x.y, z.z * x.x - z.x * x.z, z.x * x.y - z.y * x.x};   // z x x
        const V3 r[3] = {x, y, z};
        for (int k = 0; k < 3; ++k) {
            m.m[k * 4 + 0] = r[k].x;
            m.m[k * 4 + 1] = r[k].y;
            m.m[k * 4 + 2] = r[k].z;
        }
        m.m[12] = 0;
        m.m[13] = 0;
        m.m[14] = 20;
        return m;
    };
    const float dt = 1.0f / 60.0f, omega = 20.0f;
    ParticleEffectStart s;
    s.handle = 1;
    s.effect = name;
    s.world = record(0);
    s.scale = recScale;
    s.lasting = true;
    s.seed = 5;
    if (set.start(s) != ParticleEffectSet::Result::Started) {
        CHECK(false);
        return;
    }
    const int ticks = 9;
    for (int i = 1; i <= ticks; ++i) {
        set.tick(dt);
        set.move(1, record(omega * dt * static_cast<float>(i)), PlotSight::Visible);
    }
    std::vector<DrawItem> items;
    set.collect(items);
    CHECK(items.size() == 1);
    if (items.size() != 1) return;
    const DrawItem& it = items[0];
    const M4 now = record(omega * dt * ticks);
    const V3 recX{now.m[0], now.m[1], now.m[2]};
    const V3 R = it.emitter.z;
    const float dotR = std::fabs(R.x * recX.x + R.y * recX.y + R.z * recX.z);
    std::vector<uint32_t> order;
    particleOrder(*it.draws, sweepView(30), it.offset, false, order);
    FrameCell cell;
    cell.texture = 0;
    cell.uv[0] = cell.uv[1] = 0;
    cell.uv[2] = cell.uv[3] = 1;
    std::vector<ForkVertex> out;
    const size_t segs = buildStrip(*it.draws, order, st, sweepView(30), it.emitter, it.offset, cell, DrawOptions(), out);
    std::printf("sword: %zu particles, %zu segments, |R . record x| %.4f\n", it.draws->size(), segs, dotR);
    CHECK(dotR > 0.999f);
    CHECK(it.draws->size() >= 5 && segs == it.draws->size() - 1);
    // the size keys (min = max in this block), their middle time, the row's x
    const float k0 = fl(psbf::kSizeMin), k1 = fl(psbf::kSizeMin + 4), k2 = fl(psbf::kSizeMin + 8);
    const float mid = fl(psbf::kSizeMidT), row = fl(psbf::kSizeRow);
    CHECK(approx(k0, fl(psbf::kSizeMax)) && approx(k1, fl(psbf::kSizeMax + 4)) && approx(k2, fl(psbf::kSizeMax + 8)));
    size_t badW = 0, badC1 = 0, badC0 = 0, badBin = 0;
    float pathLen = 0;
    for (size_t k = 0; k < order.size(); ++k) {
        const ParticleDraw& d = (*it.draws)[order[k]];
        const float u = d.life > 0 ? std::min(1.0f, d.age / d.life) : 0.0f;
        const float size = u <= mid ? k0 + (k1 - k0) * (mid > 0 ? u / mid : 1.0f)
                                    : k1 + (k2 - k1) * (mid < 1 ? (u - mid) / (1 - mid) : 1.0f);
        const float wantW = 0.5f * size * row * visScale * recScale;
        // the vertices of particle k: its pair is the segment k-1's older pair (v2, v3), the first one's newer (v0, v1)
        const ForkVertex& q = k == 0 ? out[0] : out[(k - 1) * 4 + 2];
        if (k < 2 || k + 1 == order.size())
            std::printf("  particle %zu: age %.4f, w %.4f (stock's rule %.4f), COLOR0 (%u, %u, %u, %u), COLOR1 (%u, %u, %u, %u)\n",
                        k, d.age, q.tangent[0], wantW, q.c0[0], q.c0[1], q.c0[2], q.c0[3], q.c1[0], q.c1[1], q.c1[2],
                        q.c1[3]);
        badW += !approx(q.tangent[0], wantW, 1e-3f);
        for (int c = 0; c < 4; ++c) {
            const int want1 = static_cast<int>(fl(psbf::kColour1 + 4 * c) * 255.0f + 0.5f);
            badC1 += std::abs(static_cast<int>(q.c1[c]) - want1) > 1;
        }
        // COLOR0 = the keys at u (key 0 at t = 0, key 1 at kColourT1, ...): the newest checks key 0 to key 1
        if (k == 0) {
            const float t1 = fl(psbf::kColourT1);
            const float f = t1 > 0 ? std::min(1.0f, u / t1) : 1.0f;
            for (int c = 0; c < 4; ++c) {
                const float key = fl(psbf::kColourKeys + 4 * c) + (fl(psbf::kColourKeys + 16 + 4 * c) -
                                                                   fl(psbf::kColourKeys + 4 * c)) * f;
                badC0 += std::abs(static_cast<int>(q.c0[c]) - static_cast<int>(key * 255.0f + 0.5f)) > 1;
            }
        }
        const V3 b{q.binormal[0], q.binormal[1], q.binormal[2]};
        badBin += !approx(std::fabs(b.x * R.x + b.y * R.y + b.z * R.z), 1.0f, 1e-3f);
        if (k > 0) {
            const V3 p = (*it.draws)[order[k - 1]].pos;
            pathLen += std::sqrt((p.x - d.pos.x) * (p.x - d.pos.x) + (p.y - d.pos.y) * (p.y - d.pos.y) +
                                 (p.z - d.pos.z) * (p.z - d.pos.z));
        }
    }
    std::printf("sword: path %.2f world units, mismatches: w %zu, COLOR1 %zu, COLOR0 %zu, BINORMAL %zu\n", pathLen, badW,
                badC1, badC0, badBin);
    CHECK(badW == 0 && badC1 == 0 && badC0 == 0 && badBin == 0);

    // the GPU: the strip's pixels against its triangles' projected bounds, at a close camera (sweepView(30))
    c5r::shaders::ShaderSection sec;
    CHECK_OK(sec.open(c5r::gamefs::fromUtf8(c5r::test::exePath())));
    ParticleRenderer r(files);
    CHECK_OK(r.openPrograms(sec));
    ID3D11Device* dev = nullptr;
    ID3D11DeviceContext* ctx = nullptr;
    const D3D_FEATURE_LEVEL flv = D3D_FEATURE_LEVEL_11_0;
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, &flv, 1, D3D11_SDK_VERSION, &dev, nullptr,
                                   &ctx);
    if (FAILED(hr))
        hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, &flv, 1, D3D11_SDK_VERSION, &dev, nullptr, &ctx);
    if (FAILED(hr)) c5r::test::skip("no D3D11 device (hardware and WARP refused)");
    CHECK_OK(r.create(dev));
    // the pivot (the hand) is 20 above the origin; the camera looks at it from 30 away
    float v[16], p[16];
    const V3 c0{0, -30 * kR2, 20 + 30 * kR2};
    makeView(c0, V3{1, 0, 0}, V3{0, kR2, kR2}, V3{0, kR2, -kR2}, v);
    makeProj(kPi / 3, 1.0f, 1.0f, 1000.0f, p);
    const ForkView view = forkView(v, p);
    double bx0 = 1e9, by0 = 1e9, bx1 = -1e9, by1 = -1e9;
    for (const ForkVertex& q : out) {   // the vertex program's corner: POSITION + BINORMAL x TANGENT.x [C 5.14.1]
        const double w4[4] = {q.pos[0] + q.binormal[0] * q.tangent[0], q.pos[1] + q.binormal[1] * q.tangent[0],
                              q.pos[2] + q.binormal[2] * q.tangent[0], 1.0};
        double e4[4], h[4];   // row vectors: the view, then the projection
        for (int c = 0; c < 4; ++c) {
            e4[c] = 0;
            for (int k = 0; k < 4; ++k) e4[c] += w4[k] * v[k * 4 + c];
        }
        for (int c = 0; c < 4; ++c) {
            h[c] = 0;
            for (int k = 0; k < 4; ++k) h[c] += e4[k] * p[k * 4 + c];
        }
        const double sx = (h[0] / h[3] + 1) * 0.5 * 128, sy = (1 - h[1] / h[3]) * 0.5 * 128;
        bx0 = std::min(bx0, sx);
        by0 = std::min(by0, sy);
        bx1 = std::max(bx1, sx);
        by1 = std::max(by1, sy);
    }
    ForkDrawStats ds;
    long box[4] = {0, 0, -1, -1};
    const long px = drawCount(dev, ctx, r, *it.draws, st, 1.0f, &ds, it.emitter, &view, box);
    std::printf("sword gpu: %ld pixels, drawn bounds (%ld, %ld)-(%ld, %ld), the triangles' bounds (%.1f, %.1f)-(%.1f, %.1f); "
                "draws %zu, segments %zu\n", px, box[0], box[1], box[2], box[3], bx0, by0, bx1, by1, ds.draws, ds.segments);
    CHECK(ds.strips == 1 && ds.segments == segs && ds.draws == 1);
    CHECK(px > 0);
    // inside the triangles' bounds (one pixel of rounding), and filling at least half of them along each axis
    CHECK(box[0] >= bx0 - 1 && box[1] >= by0 - 1 && box[2] <= bx1 + 1 && box[3] <= by1 + 1);
    CHECK(box[2] - box[0] + 1 >= 0.5 * (bx1 - bx0) && box[3] - box[1] + 1 >= 0.5 * (by1 - by0));
    r.release();
    rel(ctx);
    rel(dev);
}

// 5385 (effects-server.md 5.26), TEST ONLY switches of ParticleRenderer, read from the environment at create():
// unset, a strip is drawn as before (pixels with the depth at 1, none at 0) and no file is written; with
// VP64_TEST_STRIP_DUMP=1 the strip command lands in <VP64_TEST_PARTICLE_STATS>.strips byte for byte as buildStrip makes it,
// with cb1, the viewport and the texture, and the draw is unchanged; VP64_TEST_STRIP_DEPTH_OFF=1 draws the strip
// through a depth cleared to 0 (no depth view bound), and =alt does so exactly in the calls its record marks.
namespace {
void setEnv(const wchar_t* k, const wchar_t* v) { SetEnvironmentVariableW(k, v); }
struct DumpRec {
    uint32_t kind = 0;
    std::vector<uint8_t> body;
};
std::vector<DumpRec> readDump(const std::string& path, bool& magicOk) {
    std::vector<DumpRec> out;
    magicOk = false;
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return out;
    std::vector<uint8_t> all;
    uint8_t buf[4096];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) all.insert(all.end(), buf, buf + n);
    std::fclose(f);
    if (all.size() < 8 || std::memcmp(all.data(), "C5SD5385", 8) != 0) return out;
    magicOk = true;
    size_t at = 8;
    while (at + 8 <= all.size()) {
        uint32_t h[2];
        std::memcpy(h, all.data() + at, 8);
        at += 8;
        if (at + h[1] > all.size()) break;
        DumpRec r;
        r.kind = h[0];
        r.body.assign(all.begin() + static_cast<std::ptrdiff_t>(at), all.begin() + static_cast<std::ptrdiff_t>(at + h[1]));
        out.push_back(r);
        at += h[1];
    }
    return out;
}
// The kind-2 record's fixed part (particle_draw.cpp's StripRecord, 272 bytes): the offsets this test reads.
constexpr size_t kRecQpc = 0, kRecFreq = 8, kRecDepthOff = 24, kRecSet = 28, kRecBlend = 32, kRecSegments = 36;
constexpr size_t kRecViewport = 56, kRecCb = 80, kRecTexture = 208, kRecSize = 272;
uint32_t recU32(const DumpRec& r, size_t off) {
    uint32_t v = 0;
    std::memcpy(&v, r.body.data() + off, 4);
    return v;
}
int64_t recI64(const DumpRec& r, size_t off) {
    int64_t v = 0;
    std::memcpy(&v, r.body.data() + off, 8);
    return v;
}
}  // namespace

C5R_TEST(strip_dump_and_depth_off_test_only) {
    c5r::gamefs::GameFiles gf;
    CHECK_OK(gf.open(c5r::gamefs::fromUtf8(c5r::test::gameDir())));
    c5r::shaders::ShaderSection sec;
    CHECK_OK(sec.open(c5r::gamefs::fromUtf8(c5r::test::exePath())));
    c5r::units::GameFilesProvider files(gf);
    ParticleRenderer r(files);
    CHECK_OK(r.openPrograms(sec));
    EmitterStyle st;   // the first Default (45), ONE / ONE camera-facing emitter with a texture, drawn as a strip
    bool found = false;
    for (const std::string& n : gf.names()) {
        if (found || n.size() < 4 || n.compare(n.size() - 4, 4, ".psb") != 0) continue;
        std::vector<uint8_t> bytes;
        c5m::PsbFile pf;
        if (!gf.read(n, bytes).ok() || !c5m::parse_psb(bytes, pf, nullptr)) continue;
        for (const c5m::PsbEmitter& em : pf.emitters) {
            EmitterStyle s;
            if (decodeStyle(em, s).ok() && s.set == ForkSet::Default && s.blend == ForkBlend::OneOne &&
                s.facing == ForkFacing::Camera && !s.velocityStreak && !s.facesEmitter && !s.textures.empty()) {
                st = s;
                found = true;
                break;
            }
        }
    }
    if (!found) {
        CHECK(found);
        return;
    }
    st.builder = ForkBuilder::Strip;
    ID3D11Device* dev = nullptr;
    ID3D11DeviceContext* ctx = nullptr;
    const D3D_FEATURE_LEVEL fl = D3D_FEATURE_LEVEL_11_0;
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, &fl, 1, D3D11_SDK_VERSION, &dev, nullptr,
                                   &ctx);
    if (FAILED(hr))
        hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, &fl, 1, D3D11_SDK_VERSION, &dev, nullptr, &ctx);
    if (FAILED(hr)) c5r::test::skip("no D3D11 device (hardware and WARP refused)");
    std::vector<ParticleDraw> trail;   // across the camera's right, along world z (as gpu_draws_and_depth_tests' strip)
    for (int i = 0; i < 5; ++i) {
        ParticleDraw d = particle(0, 0, 10.0f * static_cast<float>(i) - 20.0f);
        d.size[0] = d.size[1] = d.size[2] = 60;
        d.rgba[0] = d.rgba[1] = d.rgba[2] = d.rgba[3] = 1;
        d.tint[0] = d.tint[1] = d.tint[2] = d.tint[3] = 1;
        trail.push_back(d);
    }
    char tmp[MAX_PATH] = {};
    GetTempPathA(MAX_PATH, tmp);
    const std::string stats = std::string(tmp) + "c5r_5385_" + std::to_string(GetCurrentProcessId()) + ".tsv";
    const std::string dump = stats + ".strips";
    std::remove(dump.c_str());
    const std::wstring statsW(stats.begin(), stats.end());
    auto unsetAll = [&]() {
        setEnv(L"VP64_TEST_STRIP_DUMP", nullptr);
        setEnv(L"VP64_TEST_STRIP_DEPTH_OFF", nullptr);
        setEnv(L"VP64_TEST_PARTICLE_STATS", nullptr);
    };

    // unset (the stats file named, as in a 4794 job, but no strip switch): drawn as before, hidden by a depth of 0, no dump
    unsetAll();
    setEnv(L"VP64_TEST_PARTICLE_STATS", statsW.c_str());
    CHECK_OK(r.create(dev));
    ForkDrawStats a, b;
    long boxA[4] = {0, 0, -1, -1};
    const long shown = drawCount(dev, ctx, r, trail, st, 1.0f, &a, EmitterAxes(), nullptr, boxA);
    const long hidden = drawCount(dev, ctx, r, trail, st, 0.0f, &b);
    std::printf("strip test only: unset: %ld pixels at depth 1, %ld at depth 0, segments %zu\n", shown, hidden, a.segments);
    CHECK(shown > 0 && hidden == 0 && a.strips == 1 && a.segments == trail.size() - 1);
    FILE* none = std::fopen(dump.c_str(), "rb");
    CHECK(none == nullptr);
    if (none) std::fclose(none);

    // the dump: the same pixels, and the record holds what was uploaded
    setEnv(L"VP64_TEST_STRIP_DUMP", L"1");
    CHECK_OK(r.create(dev));
    ForkDrawStats c;
    long boxC[4] = {0, 0, -1, -1};
    const long dumped = drawCount(dev, ctx, r, trail, st, 1.0f, &c, EmitterAxes(), nullptr, boxC);
    CHECK(dumped == shown && boxC[0] == boxA[0] && boxC[1] == boxA[1] && boxC[2] == boxA[2] && boxC[3] == boxA[3]);
    std::vector<uint32_t> order;
    const ForkView view = sweepView(200);
    particleOrder(trail, view, V3{}, false, order);
    const FrameCell cell = frameCell(st.textures.size(), 1, trail[order[0]].frame);
    std::vector<ForkVertex> want;
    const size_t segs = buildStrip(trail, order, st, view, EmitterAxes(), V3{}, cell, DrawOptions(), want);
    bool magic = false;
    std::vector<DumpRec> recs = readDump(dump, magic);
    CHECK(magic);
    size_t jsons = 0, strips = 0;
    for (const DumpRec& x : recs) {
        if (x.kind == 1) ++jsons;
        if (x.kind != 2) continue;
        ++strips;
        CHECK(x.body.size() == kRecSize + segs * 4 * sizeof(ForkVertex));
        if (x.body.size() != kRecSize + segs * 4 * sizeof(ForkVertex)) continue;
        CHECK(recU32(x, kRecSegments) == segs && recU32(x, kRecDepthOff) == 0);
        CHECK(recU32(x, kRecSet) == static_cast<uint32_t>(st.set) && recU32(x, kRecBlend) == st.blendField);
        CHECK(recI64(x, kRecFreq) > 0 && recI64(x, kRecQpc) > 0);
        CHECK(std::memcmp(x.body.data() + kRecSize, want.data(), want.size() * sizeof(ForkVertex)) == 0);
        float cb[32], vp[6];
        std::memcpy(cb, x.body.data() + kRecCb, sizeof(cb));
        std::memcpy(vp, x.body.data() + kRecViewport, sizeof(vp));
        CHECK(std::memcmp(cb, view.view.m, 64) == 0 && std::memcmp(cb + 16, view.proj.m, 64) == 0);
        CHECK(approx(vp[2], 128) && approx(vp[3], 128) && approx(vp[5], 1));
        CHECK(std::string(reinterpret_cast<const char*>(x.body.data() + kRecTexture)) == st.textures[0]);
    }
    std::printf("strip test only: dump: %ld pixels, %zu records (%zu JSON, %zu strips), %zu segments\n", dumped, recs.size(),
                jsons, strips, segs);
    CHECK(jsons == 2 && strips == 1);   // the switches, the target and depth; one strip command

    // depth off: the strip through a depth of 0; quads are not affected (a corner quad stays hidden)
    setEnv(L"VP64_TEST_STRIP_DEPTH_OFF", L"1");
    CHECK_OK(r.create(dev));
    ForkDrawStats d;
    const long through = drawCount(dev, ctx, r, trail, st, 0.0f, &d);
    EmitterStyle quad = st;
    quad.builder = ForkBuilder::Corner;
    ForkDrawStats q;
    const long quadHidden = drawCount(dev, ctx, r, trail, quad, 0.0f, &q);
    std::printf("strip test only: depth off: strip %ld pixels at depth 0 (%ld at 1), corner quads %ld\n", through, shown,
                quadHidden);
    CHECK(through == shown && quadHidden == 0 && q.quads == trail.size());
    recs = readDump(dump, magic);
    CHECK(!recs.empty() && recs.back().kind == 2 && recs.back().body.size() >= kRecSize &&
          recU32(recs.back(), kRecDepthOff) == 1);

    // alt: off exactly in the calls whose record says so (odd whole QPC seconds)
    setEnv(L"VP64_TEST_STRIP_DEPTH_OFF", L"alt");
    CHECK_OK(r.create(dev));
    size_t offSeen = 0, onSeen = 0;
    for (int i = 0; i < 4; ++i) {
        ForkDrawStats e;
        const long px = drawCount(dev, ctx, r, trail, st, 0.0f, &e);
        recs = readDump(dump, magic);
        CHECK(!recs.empty() && recs.back().kind == 2 && recs.back().body.size() >= kRecSize);
        if (recs.empty() || recs.back().body.size() < kRecSize) break;
        const DumpRec& x = recs.back();
        const int64_t qpc = recI64(x, kRecQpc), fq = recI64(x, kRecFreq);
        const uint32_t off = recU32(x, kRecDepthOff);
        CHECK(fq > 0 && off == static_cast<uint32_t>(((qpc / fq) & 1) != 0 ? 1 : 0));
        CHECK(off ? px == shown : px == 0);
        (off ? offSeen : onSeen) += 1;
        if (i < 3) Sleep(600);   // the next call in the other half of the second, most of the time
    }
    std::printf("strip test only: alt: %zu calls off, %zu on\n", offSeen, onSeen);

    // unset again: the file is closed, drawing as at the start
    unsetAll();
    CHECK_OK(r.create(dev));
    ForkDrawStats f;
    CHECK(drawCount(dev, ctx, r, trail, st, 0.0f, &f) == 0);
    CHECK(drawCount(dev, ctx, r, trail, st, 1.0f, &f) == shown);
    CHECK(std::remove(dump.c_str()) == 0);
    r.release();
    rel(ctx);
    rel(dev);
}

C5R_TEST_MAIN
