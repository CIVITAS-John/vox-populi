// c5r/terrain/factor2grid.h - the terrain's main passes at tessellation factor 2 drawn as one shared, indexed grid per
// tile instead of the hull and domain stages (ticket 5677).
//
// The idea and its first, isolated measurements are CIVITAS-John's (VP64 fork issue #102, 2026-12-17): DXMT (Wine on
// macOS) translates the tessellation stages slowly, and at factor 2 the tessellator's output is a fixed pattern, so a
// vertex shader can evaluate the same bicubic surface at the same points. This module's code is our own, written from
// the knowledge base's description of the EXE's terrain VS and DS (research/05-graphics-composition/terrain-surface.md
// section 16); nothing of the EXE is copied here.
//
// What it gives c5r::terrain (Options::factor2Grid, off by default, D255):
// - one triangle list per LOD level: patch (a, b) of a tile with n patches per edge is the tessellator's factor-2 quad,
//   3 x 3 domain points (0, 1/2, 1 on each axis) in 8 triangles around the patch centre, in the tessellator's own
//   triangle and vertex order (terrain-surface.md 16.2); neighbouring patches of a row share their edge vertices (the
//   DS gives them bit-equal values), patch rows do not (the DS gives the point a patch row shares with the next one two
//   heights one rounding apart, 16.3), so a tile has (2n + 1) x 3n distinct vertices against 9 n^2 domain points;
// - a vertex ID per grid vertex that names the patch and the domain point the DS would evaluate it in, so the grid VS
//   repeats that evaluation operation for operation (same 16 height samples, same BicubicBasis polynomial, same
//   transforms) and outputs the DS's output signature to the EXE's own pixel shaders.
#pragma once
#include <cstdint>
#include <vector>
#include "c5r/status.h"

namespace c5r { namespace terrain {

// Patches per tile edge the grid supports (the vertex ID keeps 8 bits of patch per axis, as the EXE's VS scheme).
const uint32_t kFactor2GridMaxPatches = 256;
// Indices per patch: 8 triangles.
const uint32_t kFactor2GridIndicesPerPatch = 24;

// The vertex ID of the grid vertex at half step hx (0..2n) of patch row b (0..n-1), domain step dv (0, 1, 2 = v 0, 1/2,
// 1), of a tile with n patches per edge: codeX = (a << 2) | k with the patch a = min(hx >> 1, n - 1) and the domain
// step k = hx - 2a; codeY = (b << 2) | dv; id = codeX | (codeY << 10). So a point two patches of a row share is
// evaluated once, as the right-hand patch's domain 0 (the tile's last column as the last patch's domain 1), and each
// patch row evaluates its own v edges, as the tessellated draw does. n outside 1..kFactor2GridMaxPatches, hx > 2n,
// b >= n or dv > 2: 0xFFFFFFFF.
uint32_t factor2GridVertexId(uint32_t hx, uint32_t b, uint32_t dv, uint32_t n);

// The triangle list of a tile with n patches per edge: 24 n^2 indices (patch rows b outer, columns a inner: the patch
// list's order), each patch's 8 triangles in the tessellator's order. Errors: BadLayout for n outside
// 1..kFactor2GridMaxPatches (out unchanged).
Status factor2GridIndices(uint32_t n, std::vector<uint32_t>& out);

// The 8 triangles of one patch as domain points in half steps (du, dv = 0, 1, 2), three per triangle, in the order the
// D3D11 tessellator emits them at factor 2 (quad domain, integer partitioning, triangle_ccw): tri t vertex v is
// (kFactor2GridFan[t][v][0], kFactor2GridFan[t][v][1]).
extern const uint8_t kFactor2GridFan[8][3][2];

// HLSL of the grid vertex shader: entry "gridVs", target vs_5_0. Inputs: SV_VertexID (factor2GridVertexId), TerrainTile
// at b0 and TerrainFrame at b1 (the EXE's layouts, asset-pipeline.md 3.3), the height page at t0 with sampler s0.
// Output: the EXE DS's output signature (SV_POSITION, NORMAL, TEXCOORD0..3).
const char* factor2GridHlsl();

}} // namespace c5r::terrain
