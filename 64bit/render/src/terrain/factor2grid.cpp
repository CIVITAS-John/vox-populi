// factor2grid.cpp - the factor-2 shared grid of c5r::terrain (ticket 5677; idea: CIVITAS-John, VP64 fork issue #102).
// Own code, written from research/05-graphics-composition/terrain-surface.md section 16 (the EXE's terrain VS and DS as
// the knowledge base describes them, operation by operation); nothing of the EXE is copied here.
#include "c5r/terrain/factor2grid.h"

#include <algorithm>
#include <string>

namespace c5r { namespace terrain {

// The tessellator's triangles at factor 2, read by stream output from the EXE's HS / DS on 2026-12-17 (terrain-surface.md
// 16.2; render/tests/terrain/factor2grid_test.cpp, stream_tessellator_triangles_are_the_fan_table), in the RTX 4080's
// order: the centre first, then the ring from the domain origin along +v, +u, -v, -u. WARP gives the same triangles in
// another order; D3D11 leaves the order inside a patch to the implementation.
const uint8_t kFactor2GridFan[8][3][2] = {
    {{1, 1}, {0, 0}, {0, 1}}, {{1, 1}, {0, 1}, {0, 2}}, {{1, 1}, {0, 2}, {1, 2}}, {{1, 1}, {1, 2}, {2, 2}},
    {{1, 1}, {2, 2}, {2, 1}}, {{1, 1}, {2, 1}, {2, 0}}, {{1, 1}, {2, 0}, {1, 0}}, {{1, 1}, {1, 0}, {0, 0}},
};

uint32_t factor2GridVertexId(uint32_t hx, uint32_t b, uint32_t dv, uint32_t n) {
    if (n == 0 || n > kFactor2GridMaxPatches || hx > 2 * n || b >= n || dv > 2) return 0xFFFFFFFFu;
    const uint32_t a = std::min(hx >> 1, n - 1);
    return ((a << 2) | (hx - 2 * a)) | (((b << 2) | dv) << 10);
}

Status factor2GridIndices(uint32_t n, std::vector<uint32_t>& out) {
    if (n == 0 || n > kFactor2GridMaxPatches)
        return Status::fail(Err::BadLayout, "factor2GridIndices: " + std::to_string(n) + " patches per edge outside 1.." +
                                                std::to_string(kFactor2GridMaxPatches));
    std::vector<uint32_t> idx;
    idx.reserve(static_cast<size_t>(n) * n * kFactor2GridIndicesPerPatch);
    for (uint32_t b = 0; b < n; ++b)
        for (uint32_t a = 0; a < n; ++a)
            for (const auto& tri : kFactor2GridFan)
                for (const auto& v : tri) idx.push_back(factor2GridVertexId(2 * a + v[0], b, v[1], n));
    out.swap(idx);
    return Status::Ok();
}

// The grid VS. Each block names the part of terrain-surface.md 16.1 it follows; the operations are written in the order
// that section gives, so that the compiled program rounds as the EXE's VS + DS pair does (16.3 checks the result bit
// for bit against the tessellated draw).
static const char kHlsl[] = R"(
// c5r::terrain factor-2 grid VS (ticket 5677; idea: CIVITAS-John, VP64 fork issue #102). Own code.
cbuffer TerrainTile : register(b0) {
    row_major float4x4 TileWorld : packoffset(c0);
    float4 TileOffset : packoffset(c4);
    float2 InvGridSize : packoffset(c5);
    float2 LodStep : packoffset(c6);
    float LodMip : packoffset(c6.z);
};
cbuffer TerrainFrame : register(b1) {
    row_major float4x4 ViewProj : packoffset(c0);
    row_major float4x4 OverlayProj : packoffset(c4);
    float4 FOWAnim : packoffset(c9);
    row_major float4x4 BicubicBasis : packoffset(c10);
    float3 HexScale : packoffset(c16);
    float2 HeightTexelScale : packoffset(c22);
};
Texture2D<float4> gHeight : register(t0);
SamplerState gHeightSampler : register(s0);

struct GridOut {
    float4 pos : SV_POSITION;
    float3 n : NORMAL;
    float4 t0 : TEXCOORD0;
    float4 t1 : TEXCOORD1;
    float3 wp : TEXCOORD2;
    float2 t3 : TEXCOORD3;
};

// 16.1 (a): the height of the control point with vertex index (i, j): local = (i - 3, j - 3) * LodStep, read at
// ((local + TileOffset.xy) + TileOffset.zw + 0.5) * HeightTexelScale, mip LodMip, alpha * HexScale.z * 255.
float controlHeight(uint2 ij) {
    float2 l = float2(ij) + -3.0;
    float2 t = l * LodStep + TileOffset.xy;
    t = t + TileOffset.zw;
    t = t + 0.5;
    t = t * HeightTexelScale;
    float h = gHeight.SampleLevel(gHeightSampler, t, LodMip).w;
    h = h * HexScale.z;
    return h * 255.0;
}

GridOut gridVs(uint id : SV_VertexID) {
    // the patch (a, b) and its domain point d from the vertex ID (factor2GridVertexId)
    uint2 code = uint2(id & 1023u, (id >> 10) & 1023u);
    uint2 a = code >> 2;
    float2 d = float2(code & 3u) * 0.5;
    // 16.1 (b): the 16 control points of patch (a, b): vertex indices (a + c + 2, b + r + 2), row r, column c
    float4 cp[4];
    [unroll] for (uint r = 0; r < 4; ++r) {
        cp[r].x = controlHeight(a + uint2(2u, r + 2u));
        cp[r].y = controlHeight(a + uint2(3u, r + 2u));
        cp[r].z = controlHeight(a + uint2(4u, r + 2u));
        cp[r].w = controlHeight(a + uint2(5u, r + 2u));
    }
    // 16.1 (c): z = the bicubic over the control heights
    float2 d2 = d * d;
    float2 d3 = d2 * d;
    float4 w = d2.x * BicubicBasis[1];
    w = BicubicBasis[0] * d3.x + w;
    w = BicubicBasis[2] * d.x + w;
    w = w + BicubicBasis[3];
    float4 rows = float4(dot(w, cp[0]), dot(w, cp[1]), dot(w, cp[2]), dot(w, cp[3]));
    float4 coef = float4(dot(BicubicBasis[0], rows), dot(BicubicBasis[1], rows), dot(BicubicBasis[2], rows),
                         dot(BicubicBasis[3], rows));
    float z = dot(coef, float4(d3.y, d2.y, d.y, 1.0));
    // 16.1 (d): the point's local position, the cache uv, world and clip
    float2 local5 = (float2(a + 3u) + -3.0) * LodStep;
    float2 p = d * LodStep + local5;
    float2 q = p + TileOffset.xy;
    GridOut o;
    o.t0.xy = (p + 2.0) * InvGridSize;
    float2 xy = q * HexScale.xy;
    float4 world = xy.y * TileWorld[1];
    world = xy.x * TileWorld[0] + world;
    world = z * TileWorld[2] + world;
    world = world + TileWorld[3];
    float4 clip = world.y * ViewProj[1];
    clip = world.x * ViewProj[0] + clip;
    clip = world.z * ViewProj[2] + clip;
    clip = world.w * ViewProj[3] + clip;
    o.pos = clip;
    o.t3 = clip.xy / clip.w;
    o.n = float3(0.0, 0.0, 0.0);
    o.t0.zw = (world.xy + FOWAnim.zw) * FOWAnim.xy;
    float4 ov = world.y * OverlayProj[1];
    ov = world.x * OverlayProj[0] + ov;
    ov = world.z * OverlayProj[2] + ov;
    ov = world.w * OverlayProj[3] + ov;
    o.wp = world.xyz;
    o.t1 = ov * float4(0.5, -0.5, 1.0, 1.0) + float4(0.5, 0.5, 0.0, 0.0);
    return o;
}
)";

const char* factor2GridHlsl() { return kHlsl; }

}} // namespace c5r::terrain
