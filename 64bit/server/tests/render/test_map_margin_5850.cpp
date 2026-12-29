// test_map_margin_5850.cpp - ticket 5850: the roads on a map that does not wrap. SPDX-License-Identifier: GPL-3.0-or-later
// Built and run by server/tests/extras/run_extras_test.py (clang-cl x64 /W4 /WX, and MSVC ASan with --asan), with the road
// producer's sources. No GPU, no game: synthetic plot tables and tap sets.
//
// The EXE's terrain grid of a map that does not wrap is (W + 4) x (H + 4): 2 margin columns each side as well as the 2 margin
// rows every map has (research/05-graphics-composition/fog-of-war.md 15.2 [C]). Before 5850 the road layout put plot x at
// field column x (the rows' margin only), so on the owner's Boreal game (VP Duel 32 x 20, field 36 x 24, 2026-12-19) every
// road was drawn 2 plots west of its plots, and the stock route clear and the footprint looked up the wrong plots.
// Every case runs a map that wraps and one that does not, in both orders, as loads of one producer (a load takes its own
// frame). Failing first: on the code before the fix this file does not compile (FieldMarginLeft and PlotAtSample's margin
// are new); with those two stubbed to the old rule (margin 0) every "field frame" check below fails.
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <memory>
#include <string>
#include <vector>
#include "extras/srv_extra_roads.h"
#include "extras/srv_extras.h"
#include "feed/srv_feed.h"
#include "c5r/bake/grid.h"

// srv_cut_tap.cpp's log and clock (srv_render_common.cpp is not linked here)
namespace srvrender {
int64_t Qpc() { return 0; }
int64_t QpcFreq() { return 1; }
double QpcToMs(int64_t) { return 0; }
void RLog(const char*, ...) {}
void RNote(const char*, ...) {}
}  // namespace srvrender

using namespace srvextras;
namespace rx = c5r::extras::roads;

static int g_pass = 0, g_fail = 0;
#define CHECK(x) Check((x), #x, __LINE__)
static void Check(bool ok, const char* what, int line)
{
	if(ok)
		g_pass++;
	else
	{
		g_fail++;
		printf("FAIL line %d: %s\n", line, what);
	}
}

// the registry: srv_render_scene.cpp holds it in server.exe; this program links no scene
static SceneExtrasFactory g_xf = nullptr;
static SceneRoadsFactory g_rf = nullptr;
namespace srvextras {
void RegisterSceneExtrasFactory(SceneExtrasFactory f) { g_xf = f; }
std::unique_ptr<SceneExtras> MakeSceneExtras() { return g_xf ? g_xf() : std::unique_ptr<SceneExtras>(); }
void RegisterSceneRoadsFactory(SceneRoadsFactory f) { g_rf = f; }
std::unique_ptr<SceneRoads> MakeSceneRoads() { return g_rf ? g_rf() : std::unique_ptr<SceneRoads>(); }
}  // namespace srvextras

namespace {

SrvFeed::PlotRecord Blank()
{
	SrvFeed::PlotRecord r;
	memset(&r, 0, sizeof(r));
	r.route = -1;
	r.routeState = -1;
	r.improvement = -1;
	r.resource = -1;
	r.feature = -1;
	r.owner = -1;
	r.improvementState = -1;
	r.fow = 3;
	return r;
}

// a w x h table with a road along row 4 from x = 0 to x = 3 (the map's west edge)
std::vector<SrvFeed::PlotRecord> Table(uint32_t w, uint32_t h)
{
	std::vector<SrvFeed::PlotRecord> t(w * h, Blank());
	for(uint32_t x = 0; x <= 3; ++x)
	{
		t[4 * w + x].route = 0;
		t[4 * w + x].routeState = 0;
	}
	return t;
}

struct TableSrc
{
	std::vector<SrvFeed::PlotRecord> rec;
	uint32_t gen = 1, w = 0, h = 0;
	RoadsTableFn fn()
	{
		return [this](std::vector<SrvFeed::PlotRecord>& out, uint32_t& g, uint32_t& ww, uint32_t& hh) {
			out = rec;
			g = gen;
			ww = w;
			hh = h;
		};
	}
};

// the field's world rectangle (0, 0, samples - 1) of a grid of gw x (h + 4) plots
void World(uint32_t gw, uint32_t h, float wr[4])
{
	wr[0] = 0.0f;
	wr[1] = 0.0f;
	wr[2] = 64.0f * gw - 1.0f;
	wr[3] = 64.0f * (h + 4) - 1.0f;
}

void TestFieldMarginLeft()
{
	float wr[4];
	World(36, 20, wr);
	CHECK(FieldMarginLeft(wr, true, false, 32) == 2);    // Boreal VP Duel: 32 x 20 in a 36 x 24 field
	CHECK(FieldMarginLeft(wr, true, true, 36) == 0);     // a 36-wide map that wraps: the same field, no margin
	CHECK(FieldMarginLeft(wr, true, false, 36) == 0);    // negative: a field as wide as the map (a test's world)
	CHECK(FieldMarginLeft(wr, true, true, 32) == 0);     // negative: wrapping maps never have margin columns
	CHECK(FieldMarginLeft(wr, false, false, 32) == 0);   // negative: no field yet
	CHECK(FieldMarginLeft(nullptr, true, false, 32) == 0);
	World(70, 42, wr);
	CHECK(FieldMarginLeft(wr, true, false, 66) == 2);    // a bigger map after a smaller one
}

void TestPlotAtSample()
{
	const uint32_t W = 8, H = 6;
	float cx, cy;
	rx::plotCentre(0, 3, cx, cy);   // (64, 320) without the margin
	CHECK(PlotAtSample(cx + 128.0f, cy, W, H, 2) == (int32_t)(3 * W + 0));
	CHECK(PlotAtSample(cx, cy, W, H, 2) != (int32_t)(3 * W));   // the margin column is not plot (0, 3) (nearest-plot search: a neighbour row's, or none)
	CHECK(PlotAtSample(cx + 128.0f, cy, W, H, 0) == (int32_t)(3 * W + 2));   // negative: the old frame reads 2 plots east
	CHECK(PlotAtSample(cx, cy, W, H, 0) == (int32_t)(3 * W));   // negative: the frame of a map that wraps
	rx::plotCentre((int)W - 1, 3, cx, cy);
	CHECK(PlotAtSample(cx + 128.0f, cy, W, H, 2) == (int32_t)(3 * W + W - 1));
	CHECK(PlotAtSample(cx, cy, W, H, 2) == (int32_t)(3 * W + W - 3));   // the old place of (W - 1, 3) is plot (W - 3, 3)
	// the plot centre of the map's MapIn moves with its margin
	rx::MapIn m;
	m.width = W;
	m.height = H;
	float mx, my;
	rx::plotCentre(m, 2, 3, mx, my);
	rx::plotCentre(2, 3, cx, cy);
	CHECK(mx == cx && my == cy);
	m.marginLeft = 2;
	rx::plotCentre(m, 2, 3, mx, my);
	CHECK(mx == cx + 128.0f && my == cy);
}

// One load of the producer on a w x h table in a field gw plots wide; returns the footprint's bits at the field centre of
// the road's plot (1, 4) and at the same place without the margin, and the decals' smallest x.
struct LoadResult
{
	uint8_t atField = 0xFF, atPlain = 0xFF;
	float minX = 1e30f;
};
LoadResult Load(RoadLayoutProducer& p, TableSrc& src, uint32_t w, uint32_t h, uint32_t gw, bool wrap, uint32_t loadSeq)
{
	LoadResult r;
	src.rec = Table(w, h);
	src.w = w;
	src.h = h;
	src.gen++;
	float wr[4];
	World(gw, h, wr);
	p.setWorld(wr, loadSeq, wrap, 0.0f, 0.0f);
	CHECK(p.settle(10000));
	CHECK(p.haveDecals() && p.lastRoutePlots == 4);
	for(const c5r::decal::Decal& d : p.decals().decals)
		r.minX = (std::min)(r.minX, d.rect[0]);
	std::shared_ptr<const c5r::forest::CutSource> fp = p.footprint();
	CHECK(fp != nullptr);
	if(fp)
	{
		float cx, cy;
		rx::plotCentre(1, 4, cx, cy);
		const float shift = 64.0f * (float)(gw - w) / 2.0f;
		r.atField = fp->bitsAt(cx + shift, cy * rx::kIsoY);
		r.atPlain = fp->bitsAt(cx, cy * rx::kIsoY);
	}
	return r;
}

void TestProducerLoads(bool threaded)
{
	for(int order = 0; order < 2; ++order)
	{
		RoadLayoutProducer p;
		SceneRoadsOptions o;
		o.threaded = threaded;
		p.setOptions(o);
		TableSrc src;
		p.setTable(src.fn());
		for(int k = 0; k < 2; ++k)
		{
			const bool notWrapping = (k == 0) == (order == 0);   // order 0: not wrapping, then wrapping; order 1: the reverse
			// both maps fill a 36 x 24 field: 32 x 20 not wrapping (2 margin columns), 36 x 20 wrapping (none)
			const uint32_t w = notWrapping ? 32u : 36u, h = 20, gw = 36;
			const LoadResult r = Load(p, src, w, h, gw, !notWrapping, (uint32_t)(10 * order + k + 1));
			if(notWrapping)
			{
				CHECK(r.atField == rx::kRoadFootprintBit);   // the road under its own plots
				CHECK(r.atPlain == 0);                       // and not 2 plots west of them (the owner's report)
				CHECK(r.minX >= 128.0f - 40.0f);             // no road decal reaches into the west margin's first column
			}
			else
			{
				CHECK(r.atField == rx::kRoadFootprintBit && r.atPlain == rx::kRoadFootprintBit);   // shift 0: the same place
				CHECK(r.minX < 64.0f);
			}
		}
	}
}

// the EXE's route curve over the field place of plots (3, 2) and (4, 2); plots (5, 2) and (6, 2), where the frame without
// the margin would look, carry an improvement (kept): with the margin the cells are cleared, without it they are kept
void TestStockClear()
{
	const uint32_t W = 10, H = 8;
	std::shared_ptr<c5r::decal::DecalSet> s(new c5r::decal::DecalSet());
	s->generation = 1;
	s->loadSeq = 1;
	float wr[4];
	World(W + 4, H, wr);
	memcpy(s->worldRect, wr, sizeof(wr));
	s->textures = {"RoadsandRails_new_D.dds", "RoadsandRails_new_H.dds", "RoadsandRails_new_SREF.dds"};
	c5r::decal::Decal d;
	float ax, ay, bx, by;
	rx::plotCentre(3, 2, ax, ay);
	rx::plotCentre(4, 2, bx, by);
	d.rect[0] = ax + 128.0f;
	d.rect[1] = ay - 20.0f;
	d.rect[2] = bx + 128.0f;
	d.rect[3] = by + 20.0f;
	d.priority = 0.7f;
	d.texture[0] = 0;
	d.firstVertex = 0;
	d.vertexCount = 6;
	d.listOrder = 0;
	const float mid = 0.5f, hh = 2.5f / (d.rect[3] - d.rect[1]);
	const float pts[6][2] = {{0, mid - hh}, {1, mid - hh}, {1, mid + hh}, {0, mid - hh}, {1, mid + hh}, {0, mid + hh}};
	for(int k = 0; k < 6; ++k)
		s->vertices.push_back(c5r::decal::DecalVertex{c5r::bake::floatToHalf(pts[k][0]), c5r::bake::floatToHalf(pts[k][1]),
		                                              c5r::bake::floatToHalf(pts[k][0]), c5r::bake::floatToHalf(0.35f)});
	s->decals.push_back(d);
	CHECK(rx::isTapRouteCurve(*s, s->decals[0]));
	std::vector<SrvFeed::PlotRecord> t(W * H, Blank());
	t[2 * W + 5].improvement = 3;
	t[2 * W + 6].improvement = 3;
	StockRouteClear withMargin, without;
	CHECK(withMargin.build(*s, t, W, H, 3.75f, 2).ok());
	CHECK(without.build(*s, t, W, H, 3.75f, 0).ok());
	CHECK(withMargin.cellsCleared > 0 && withMargin.cellsKept == 0 && withMargin.plotsCleared == 2);
	CHECK(without.cellsCleared == 0 && without.cellsKept > 0);   // negative: the old frame finds the improved plots
}

}  // namespace

int main()
{
	TestFieldMarginLeft();
	TestPlotAtSample();
	TestProducerLoads(false);
	TestProducerLoads(true);
	TestStockClear();
	printf("test_map_margin_5850: %d passed, %d failed\n", g_pass, g_fail);
	return g_fail ? 1 : 0;
}
