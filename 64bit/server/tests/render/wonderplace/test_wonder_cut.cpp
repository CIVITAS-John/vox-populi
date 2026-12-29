// test_wonder_cut.cpp - the tests of server/src/render/landmarks/srv_wonder_cut.h, the tree cut read beside the ground names
// (srv_wonder_ground.cpp StencilTrianglesOf) and CutOverlay::setWonders (srv_cut_tap.cpp) (ticket 5887: a moved wonder's
// tree clearing goes with it; research/05 wonder-placement.md 7.10.13). Written 2026-12-21 for this repository
// (GPL-3.0-or-later). Test program only: no device, no install, no section; c5render for c5r::forest::cutCell, c5r_models for
// the .gr2 structures and the file basis.
//
// The hand-counted triangle: in the sample frame (-0.5, -0.5), (9.5, -0.5), (-0.5, 9.5); its cells (low corner (2c, 2r)
// inside) are the 15 with c, r >= 0 and c + r <= 4 (no low corner lies on an edge: 2c + 2r is even, the long edge is x + y = 9).
// The plot world: 8 x 8 plots, frame ox = 256, oy = 221.696 (plot (0, 0)'s row at sample y 0); a stencil of three triangles
// around the centre of plot (3, 3), moved two plots east.
// Cases:
//   raster          RasterCut: the 15 cells, in two frames; a refused triangle (NaN, a huge span) counted
//   mask            CellMask: bitsAt at cell centres in and out, has(), repeats made unique
//   plot_at_world   PlotAtWorld: plot centres give their own plot, points 30 units off a centre too, off the map -1,
//                   a wrap copy one period to the right gives the plot it copies
//   stencil_world   StencilToWorld: rows of a 90-degree turn, a scale and a translation
//   stencil_of      StencilTrianglesOf: only the LandmarkShader_Stencil group's triangles, by the file's basis; a bad index:
//                   none and a reason
//   none            FAILING-FIRST companion: no move, moves without a stencil: no masks, hash 0
//   clear_grown     FAILING-FIRST: on bare plots the clear is the stock cells grown by one cell (3 x 3), exactly
//   plot_rule       FAILING-FIRST: a route, an improvement or a city on the stock plot keeps its cells (counted kept); a plot
//                   table not ready clears nothing (noWorld)
//   add_moved       FAILING-FIRST: the add is the moved stencil's raster exactly, bit 0x02, never at the stock cells
//   wrap            FAILING-FIRST: a stencil across the seam of a wrapping map: its cells on both sides, a lookup one
//                   period away reads the same
//   hash            FAILING-FIRST: the same input gives the same hash; another plot table or another move another one
//   overlay         FAILING-FIRST: CutOverlay with the roads' and the wonders' sources: the reader's rule (exe & ~clear) | add
//                   clears the EXE's 0x02 at the stock cell and adds it at the moved one, keeps bit 0x01, the roads' clear
//                   still holds; setWonders(null, null) gives the values without wonders back; generation moves each time
// C5_WC_TEST_BEFORE=1: the build gives no masks and the overlay takes no wonder sources (the state before this ticket: the
// clearing stays at the stock spot), so that the failing-first cases can be shown failing.
// Output: `CASE <name> PASS|FAIL <detail>`; exit code = failed cases.
#include "srv_wonder_cut.h"
#include "srv_wonder_ground.h"
#include "srv_cut_tap.h"
#include "c5models/gr2.h"
#include "c5models/unit_mesh.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <cmath>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace srvwonders;

namespace {

bool g_before = false;
int g_failed = 0;

struct Case
{
	const char* name;
	bool ok = true;
	std::string detail;
	explicit Case(const char* n) : name(n) {}
	void check(bool c, const std::string& what)
	{
		if(!c && ok)
		{
			ok = false;
			detail = what;
		}
	}
	~Case()
	{
		printf("CASE %s %s %s\n", name, ok ? "PASS" : "FAIL", detail.c_str());
		if(!ok)
			g_failed++;
	}
};

const float kRS = c5r::forest::kCutRowScale;

WonderCut Build(const WonderMoves& wm, const World& w, const CutFrame& f, uint64_t gen = 1)
{
	if(g_before)
		return WonderCut();   // main: no masks
	return BuildWonderCut(wm, w, f, gen);
}

void SetWonders(srvrender::CutOverlay& o, std::shared_ptr<const c5r::forest::CutSource> add,
                std::shared_ptr<const c5r::forest::CutSource> clear)
{
	if(g_before)
		return;   // main has no wonder sources
	o.setWonders(std::move(add), std::move(clear));
}

// a sample-frame triangle as world x, y in frame f
std::vector<float> WorldTri(const CutFrame& f, float x0, float y0, float x1, float y1, float x2, float y2)
{
	return {x0 - f.ox, y0 / kRS - f.oy, x1 - f.ox, y1 / kRS - f.oy, x2 - f.ox, y2 / kRS - f.oy};
}
// the world point at the centre of cell (c, r)
void CellCentre(const CutFrame& f, int32_t c, int32_t r, float& wx, float& wy)
{
	wx = 2.0f * (float)c + 1.0f - f.ox;
	wy = (2.0f * (float)r + 1.0f) / kRS - f.oy;
}
std::set<uint64_t> KeySet(const std::vector<uint64_t>& v) { return std::set<uint64_t>(v.begin(), v.end()); }
std::set<uint64_t> HandTriangle()
{
	std::set<uint64_t> s;
	for(int r = 0; r <= 4; ++r)
		for(int c = 0; c + r <= 4; ++c)
			s.insert(detail::CutKey(c, r));
	return s;
}
std::set<uint64_t> Grow(const std::set<uint64_t>& s, uint32_t period = 0)
{
	std::set<uint64_t> g;
	for(uint64_t k : s)
		for(int dr = -1; dr <= 1; ++dr)
			for(int dc = -1; dc <= 1; ++dc)
			{
				const int64_t r = detail::CutKeyRow(k) + dr, c = detail::CutWrap(detail::CutKeyCol(k) + dc, period);
				if(r >= 0 && c >= 0)
					g.insert(detail::CutKey((int32_t)c, (int32_t)r));
			}
	return g;
}

// the 8 x 8 plot world and its frame
const uint32_t kW = 8, kH = 8;
CutFrame PlotFrame()
{
	CutFrame f;
	f.ox = 32.0f * kW;
	f.oy = kRowScale * 32.0f * kH;
	return f;
}
World BareWorld()
{
	World w;
	w.width = kW;
	w.height = kH;
	w.cells.resize(kW * kH);
	for(Cell& c : w.cells)
	{
		c.plotType = 2;
		c.route = -1;
		c.improvement = -1;
	}
	return w;
}
// a stencil of three triangles around the centre of plot (px, py), world x, y
std::vector<float> StencilAt(int px, int py, float dx = 0)
{
	float cx, cy;
	PlotCentre(px, py, kW, kH, cx, cy);
	cx += dx;
	// its two lower corners (x +- 30, y - 26) lie outside the plot's hexagon (its lower edges pass y - 19.6 there)
	return {cx - 30, cy - 26, cx + 30, cy - 26, cx, cy + 4,   cx - 30, cy - 26, cx, cy + 4, cx - 18, cy + 24,
	        cx + 30, cy - 26, cx + 18, cy + 24, cx, cy + 4};
}
WonderMoves OneMove(const std::vector<float>& stock, const std::vector<float>& moved)
{
	WonderMoves wm;
	wm.version = 1;
	WonderMove m;
	m.file = 7;
	m.cutStock = stock;
	m.cutMoved = moved;
	wm.moves.push_back(m);
	return wm;
}
std::set<uint64_t> RasterSet(const std::vector<float>& tri, const CutFrame& f)
{
	std::vector<uint64_t> k;
	RasterCut(tri, f, k);
	return KeySet(k);
}

void TestRaster()
{
	Case c("raster");
	for(int pass = 0; pass < 2; ++pass)
	{
		CutFrame f;
		if(pass)
		{
			f.ox = 10.5f;
			f.oy = 20.25f;
		}
		std::vector<uint64_t> k;
		const uint32_t bad = RasterCut(WorldTri(f, -0.5f, -0.5f, 9.5f, -0.5f, -0.5f, 9.5f), f, k);
		c.check(bad == 0, "no triangle refused");
		c.check(KeySet(k) == HandTriangle(), std::string("the 15 hand-counted cells, frame ") + (pass ? "offset" : "zero") + ": got " +
		                                         std::to_string(KeySet(k).size()));
	}
	CutFrame f;
	std::vector<uint64_t> k;
	std::vector<float> t = WorldTri(f, -0.5f, -0.5f, 9.5f, -0.5f, -0.5f, 9.5f);
	t[0] = NAN;
	c.check(RasterCut(t, f, k) == 1 && k.empty(), "a corner not finite: refused, no cell");
	c.check(RasterCut(WorldTri(f, 0, 0, 100000, 0, 0, 10), f, k) == 1 && k.empty(), "a span over 4096 cells: refused");
	c.check(RasterCut(WorldTri(f, -20, -20, -11, -20, -20, -11), f, k) == 0 && k.empty(), "off the grid (negative): no cell");
}

void TestMask()
{
	Case c("mask");
	CutFrame f;
	f.ox = 10.5f;
	f.oy = 20.25f;
	std::vector<uint64_t> keys = {detail::CutKey(3, 4), detail::CutKey(5, 4), detail::CutKey(3, 4)};
	CellMask m(keys, f, 0x02, 9);
	c.check(m.size() == 2 && m.generation() == 9, "unique keys, generation");
	float x, y;
	CellCentre(f, 3, 4, x, y);
	c.check(m.bitsAt(x, y) == 0x02, "set cell");
	CellCentre(f, 4, 4, x, y);
	c.check(m.bitsAt(x, y) == 0, "a cell between");
	CellCentre(f, 5, 4, x, y);
	c.check(m.bitsAt(x, y) == 0x02 && m.has(5, 4) && !m.has(5, 5) && !m.has(-1, 4), "second cell; has()");
	CellMask e(std::vector<uint64_t>(), f, 0x02, 0);
	c.check(e.bitsAt(x, y) == 0 && e.size() == 0, "empty");
}

void TestPlotAtWorld()
{
	Case c("plot_at_world");
	for(uint32_t y = 0; y < kH; ++y)
		for(uint32_t x = 0; x < kW; ++x)
		{
			float wx, wy;
			PlotCentre((int)x, (int)y, kW, kH, wx, wy);
			const int32_t want = (int32_t)(y * kW + x);
			c.check(PlotAtWorld(wx, wy, kW, kH, false) == want, "centre of plot " + std::to_string(want));
			c.check(PlotAtWorld(wx + 30, wy, kW, kH, false) == want, "30 units east of plot " + std::to_string(want));
			c.check(PlotAtWorld(wx + 34, wy, kW, kH, false) == (x + 1 < kW ? want + 1 : -1),
			        "34 units east of plot " + std::to_string(want) + ": the next plot");
			c.check(PlotAtWorld(wx, wy + 20, kW, kH, false) == want, "20 units north of plot " + std::to_string(want));
		}
	float wx, wy;
	PlotCentre(0, 0, kW, kH, wx, wy);
	c.check(PlotAtWorld(wx - 64, wy, kW, kH, false) == -1, "west of the map, no wrap: -1");
	c.check(PlotAtWorld(wx - 64, wy, kW, kH, true) == (int32_t)(kW - 1), "west of the map, wrap: the last column");
	PlotCentre(2, 5, kW, kH, wx, wy);
	c.check(PlotAtWorld(wx + 64.0f * kW, wy, kW, kH, true) == (int32_t)(5 * kW + 2), "a wrap copy one period east");
	c.check(PlotAtWorld(NAN, 0, kW, kH, false) == -1 && PlotAtWorld(0, 0, 0, kH, false) == -1, "NaN, no map");
	PlotCentre(3, 7, kW, kH, wx, wy);
	c.check(PlotAtWorld(wx, wy + 60, kW, kH, false) == -1, "north of the map: -1");
}

void TestStencilWorld()
{
	Case c("stencil_world");
	// rows: x' = -2 y + 100, y' = 2 x + 50 (a turn of 90 degrees, scale 2), z' = z
	const float rows[16] = {0, 2, 0, 0, -2, 0, 0, 0, 0, 0, 1, 0, 100, 50, 7, 1};
	std::vector<float> out;
	StencilToWorld({1, 0, 0, 0, 1, 0, 3, 4, 5}, rows, out);
	const float want[6] = {100, 52, 98, 50, 92, 56};
	bool same = out.size() == 6;
	for(int i = 0; same && i < 6; ++i)
		same = std::fabs(out[(size_t)i] - want[i]) < 1e-5f;
	c.check(same, "one triangle through the rows");
	StencilToWorld({1, 2, 3, 4}, rows, out);
	c.check(out.empty(), "an incomplete triangle: nothing");
}

void TestStencilOf()
{
	Case c("stencil_of");
	c5m::FileInfo fi;
	c5m::Material ms, mb;
	ms.name = "TreeCut";
	ms.shader_set = "LandmarkShader_Stencil";
	mb.name = "Building";
	mb.shader_set = "BuildingShader";
	fi.materials = {mb, ms};
	c5m::Mesh m;
	m.name = "mesh";
	c5m::VertexComponent pc;
	pc.type = c5m::MemberType::Real32;
	pc.name = "Position";
	pc.count = 3;
	pc.offset = 0;
	m.format.components.push_back(pc);
	m.format.stride = 12;
	const float v[5][3] = {{0, 0, 0}, {10, 0, 0}, {0, 10, 0}, {10, 10, 1}, {5, 5, 2}};
	m.vertex_count = 5;
	m.vertices.resize(sizeof(v));
	memcpy(m.vertices.data(), v, sizeof(v));
	m.index_size = 2;
	m.indices = {0, 1, 2, 1, 3, 2, 2, 3, 4};
	c5m::TriGroup gb, gs;
	gb.material = 0;
	gb.tri_first = 0;
	gb.tri_count = 1;
	gs.material = 1;
	gs.tri_first = 1;
	gs.tri_count = 2;
	m.groups = {gb, gs};
	m.materials = {0, 1};
	fi.meshes.push_back(m);
	std::vector<float> out;
	std::string why;
	StencilTrianglesOf(fi, 2.0f, out, &why);
	c5m::UnitBasis b;
	std::string err;
	const bool bok = c5m::unit_basis(fi, 2.0f, b, &err);
	c.check(bok, "the basis of the synthetic file: " + err);
	c.check(why.empty() && out.size() == 18, "two stencil triangles, nine floats each (got " + std::to_string(out.size()) + ")");
	const uint32_t idx[6] = {1, 3, 2, 2, 3, 4};
	for(int i = 0; i < 6 && out.size() == 18; ++i)
	{
		const float* p = v[idx[i]];
		const float* L = b.L;
		const float e[3] = {b.A[0] + ((L[0] * p[0] + L[1] * p[1]) + L[2] * p[2]), b.A[1] + ((L[3] * p[0] + L[4] * p[1]) + L[5] * p[2]),
		                    b.A[2] + ((L[6] * p[0] + L[7] * p[1]) + L[8] * p[2])};
		for(int k = 0; k < 3; ++k)
			c.check(std::fabs(out[(size_t)(3 * i + k)] - e[k]) < 1e-4f, "vertex " + std::to_string(i) + " by the basis");
	}
	fi.meshes[0].groups[1].tri_count = 5;   // past the indices
	StencilTrianglesOf(fi, 2.0f, out, &why);
	c.check(out.empty() && !why.empty(), "a group past its indices: none, with a reason");
	fi.meshes[0].groups.resize(1);
	why.clear();
	StencilTrianglesOf(fi, 2.0f, out, &why);
	c.check(out.empty() && why.empty(), "no stencil group: none, no reason");
}

void TestNone()
{
	Case c("none");
	const CutFrame f = PlotFrame();
	const World w = BareWorld();
	WonderMoves wm;
	WonderCut a = BuildWonderCut(wm, w, f, 1);
	c.check(!a.add && !a.clear && a.hash == 0, "no move: no masks, hash 0");
	wm = OneMove({}, {});
	a = BuildWonderCut(wm, w, f, 1);
	c.check(!a.add && !a.clear && a.hash == 0 && a.st.withCut == 0 && a.st.moves == 1, "a move without a stencil: no masks");
}

void TestClearGrown()
{
	Case c("clear_grown");
	const CutFrame f = PlotFrame();
	const World w = BareWorld();
	const std::vector<float> st = StencilAt(3, 3), mv = StencilAt(5, 3);
	const WonderCut a = Build(OneMove(st, mv), w, f);
	const std::set<uint64_t> stock = RasterSet(st, f);
	c.check(!stock.empty(), "the stock stencil has cells");
	c.check((bool)a.clear, "a clear mask");
	if(!a.clear)
		return;
	c.check(KeySet(a.clear->keys()) == Grow(stock), "clear = stock grown by one cell (got " + std::to_string(a.clear->size()) +
	                                                   ", want " + std::to_string(Grow(stock).size()) + ")");
	c.check(a.st.stockCells == stock.size() && a.st.keptCells == 0 && a.st.clearCells == a.clear->size(), "counts");
	float x, y;
	const uint64_t k0 = *stock.begin();
	CellCentre(f, detail::CutKeyCol(k0), detail::CutKeyRow(k0), x, y);
	c.check(a.clear->bitsAt(x, y) == kWonderCutBit, "the clear's lookup gives bit 0x02");
}

void TestPlotRule()
{
	Case c("plot_rule");
	const CutFrame f = PlotFrame();
	const std::vector<float> st = StencilAt(3, 3), mv = StencilAt(5, 3);
	const int32_t P = 3 * (int32_t)kW + 3;
	const std::set<uint64_t> grown = Grow(RasterSet(st, f));
	for(int variant = 0; variant < 3; ++variant)
	{
		World w = BareWorld();
		const char* what = variant == 0 ? "a route" : variant == 1 ? "an improvement" : "a city";
		if(variant == 0)
			w.cells[(size_t)P].route = 0;
		else if(variant == 1)
			w.cells[(size_t)P].improvement = 4;
		else
		{
			City ci;
			ci.x = 3;
			ci.y = 3;
			w.cities.push_back(ci);
		}
		const WonderCut a = Build(OneMove(st, mv), w, f);
		std::set<uint64_t> want;
		uint64_t kept = 0;
		for(uint64_t k : grown)
		{
			float x, y;
			x = 2.0f * (float)detail::CutKeyCol(k) - f.ox;
			y = 2.0f * (float)detail::CutKeyRow(k) / kRS - f.oy;
			if(PlotAtWorld(x, y, kW, kH, false) != P)
				want.insert(k);
			else
				kept++;
		}
		c.check(kept > 0 && !want.empty(), std::string("the stencil reaches plot (3, 3) and its neighbours (") + what + ")");
		c.check(a.clear && KeySet(a.clear->keys()) == want, std::string(what) + " on the stock plot keeps its cells");
		c.check(a.st.keptCells == kept, std::string(what) + ": kept counted");
	}
	World nw;   // no plot table
	const WonderCut b = Build(OneMove(st, mv), nw, f);
	c.check(!b.clear && b.add && b.st.noWorld, "no plot table: nothing cleared, the add stays, noWorld");
}

void TestAddMoved()
{
	Case c("add_moved");
	const CutFrame f = PlotFrame();
	const std::vector<float> st = StencilAt(3, 3), mv = StencilAt(5, 3);
	const WonderCut a = Build(OneMove(st, mv), BareWorld(), f);
	const std::set<uint64_t> want = RasterSet(mv, f), stock = RasterSet(st, f);
	c.check(a.add && KeySet(a.add->keys()) == want, "add = the moved stencil's raster");
	if(!a.add)
		return;
	c.check(a.st.addCells == want.size(), "count");
	for(uint64_t k : stock)
		c.check(!a.add->has(detail::CutKeyCol(k), detail::CutKeyRow(k)), "no add at the stock cells");
	float x, y;
	const uint64_t k0 = *want.begin();
	CellCentre(f, detail::CutKeyCol(k0), detail::CutKeyRow(k0), x, y);
	c.check(a.add->bitsAt(x, y) == kWonderCutBit, "the add's lookup gives bit 0x02");
}

void TestWrap()
{
	Case c("wrap");
	CutFrame f;
	f.periodCells = 100;   // 200 samples
	// triangles across the seam (sample 0 = 200): row 1 (sample y 2) holds the low corners x 196 .. 204 of the moved one,
	// cells 98, 99, 0, 1, 2; the stock one's -4 .. 4, the same cells
	const std::vector<float> st = WorldTri(f, -6.5f, 0.5f, 6.5f, 0.5f, 0.0f, 7.5f);
	const std::vector<float> mv = WorldTri(f, 193.5f, 0.5f, 206.5f, 0.5f, 200.0f, 7.5f);
	const WonderCut a = Build(OneMove(st, mv), World(), f);
	c.check((bool)a.add, "an add on a wrapping map");
	if(!a.add)
		return;
	c.check(a.add->has(98, 1) && a.add->has(99, 1) && a.add->has(0, 1) && a.add->has(2, 1) && !a.add->has(97, 1) &&
	            !a.add->has(3, 1) && a.add->size() == 9,
	        "cells at both ends of the rows (" + std::to_string(a.add->size()) + ")");
	for(uint64_t k : a.add->keys())
		c.check(detail::CutKeyCol(k) >= 0 && detail::CutKeyCol(k) < 100, "every column inside the period");
	float x, y;
	CellCentre(f, 99, 1, x, y);
	c.check(a.add->bitsAt(x, y) == kWonderCutBit && a.add->bitsAt(x - 200.0f, y) == kWonderCutBit &&
	            a.add->bitsAt(x + 200.0f, y) == kWonderCutBit,
	        "a lookup one period away reads the same");
	std::vector<uint64_t> raw;
	RasterCut(st, f, raw);
	c.check(KeySet(raw) == KeySet(a.add->keys()), "the stock raster wraps to the same cells");
}

void TestHash()
{
	Case c("hash");
	const CutFrame f = PlotFrame();
	const std::vector<float> st = StencilAt(3, 3), mv = StencilAt(5, 3);
	World w = BareWorld();
	const WonderCut a = Build(OneMove(st, mv), w, f, 1), b = Build(OneMove(st, mv), w, f, 2);
	c.check(a.hash != 0 && a.hash == b.hash, "the same cells: the same hash (the generation is not in it)");
	w.cells[3 * kW + 3].route = 0;
	const WonderCut d = Build(OneMove(st, mv), w, f, 3);
	c.check(d.hash != 0 && d.hash != a.hash, "a road on the stock plot: another hash");
	const WonderCut e = Build(OneMove(st, StencilAt(5, 4)), BareWorld(), f, 4);
	c.check(e.hash != 0 && e.hash != a.hash, "another new spot: another hash");
}

void TestOverlay()
{
	Case c("overlay");
	CutFrame f;
	// cells: S (5, 5) a wonder's stock cell, the EXE has 0x03 there; M (20, 5) its new spot, EXE 0; R (40, 5) a road's stock
	// route cell, EXE 0x02; F (60, 5) a farm footprint (0x01, ours); N (80, 5) the EXE's 0x02 elsewhere, untouched
	auto mask = [&](std::vector<std::pair<int, int>> cells, uint8_t bits) {
		std::vector<uint64_t> k;
		for(auto& p : cells)
			k.push_back(detail::CutKey(p.first, p.second));
		return std::make_shared<CellMask>(k, f, bits, 1);
	};
	const std::shared_ptr<CellMask> exe02 = mask({{5, 5}, {40, 5}, {80, 5}}, 0x02), exe01 = mask({{5, 5}}, 0x01);
	srvrender::CutOverlay o;
	o.set(mask({{60, 5}}, 0x01));
	o.setRoads(mask({{41, 5}}, 0x02), mask({{40, 5}}, 0x02));
	auto reader = [&](int col, int row) {
		float x, y;
		CellCentre(f, col, row, x, y);
		const uint8_t exe = (uint8_t)(exe02->bitsAt(x, y) | exe01->bitsAt(x, y));
		return (uint8_t)((exe & ~o.clearAt(x, y)) | o.bitsAt(x, y));   // CutTapReader::bitsAt's rule
	};
	const uint8_t before[5] = {reader(5, 5), reader(20, 5), reader(40, 5), reader(60, 5), reader(80, 5)};
	c.check(before[0] == 0x03 && before[1] == 0 && before[2] == 0 && before[3] == 0x01 && before[4] == 0x02 && !o.wondersActive(),
	        "without wonders: the values before this ticket");
	const uint64_t g0 = o.generation();
	SetWonders(o, mask({{20, 5}}, kWonderCutBit), mask({{5, 5}, {6, 5}}, kWonderCutBit));
	c.check(o.wondersActive() && o.generation() == g0 + 1, "setWonders: active, generation + 1");
	c.check(reader(5, 5) == 0x01, "the stock cell: the EXE's 0x02 cleared, its 0x01 kept");
	c.check(reader(20, 5) == kWonderCutBit, "the new spot: 0x02 added");
	c.check(reader(40, 5) == 0 && reader(41, 5) == 0x02 && reader(60, 5) == 0x01 && reader(80, 5) == 0x02,
	        "the roads' clear and add, the farm's and the EXE's other cells as before");
	SetWonders(o, nullptr, nullptr);
	c.check(!o.wondersActive() && o.generation() == g0 + 2, "setWonders(null, null): inactive, generation + 1");
	c.check(reader(5, 5) == before[0] && reader(20, 5) == before[1] && reader(40, 5) == before[2] && reader(60, 5) == before[3] &&
	            reader(80, 5) == before[4],
	        "back to the values without wonders");
}

}  // namespace

int main()
{
	const char* b = getenv("C5_WC_TEST_BEFORE");
	g_before = b && b[0] == '1';
	if(g_before)
		printf("C5_WC_TEST_BEFORE=1: no masks, no wonder sources (the clearing before ticket 5887)\n");
	TestRaster();
	TestMask();
	TestPlotAtWorld();
	TestStencilWorld();
	TestStencilOf();
	TestNone();
	TestClearGrown();
	TestPlotRule();
	TestAddMoved();
	TestWrap();
	TestHash();
	TestOverlay();
	printf("test_wonder_cut: %d failed\n", g_failed);
	return g_failed;
}
