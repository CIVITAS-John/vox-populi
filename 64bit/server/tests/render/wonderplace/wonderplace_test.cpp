// wonderplace_test.cpp - unit tests of [Extras] WonderPlacement's rule (ticket 5512, server/src/render/landmarks/
// srv_wonder_place.h). Written 2026-12-12 for this repository (GPL-3.0-or-later). Synthetic maps only: no device, no
// install, no feed. Exit 0 when every check passed, 1 otherwise; the last line is "wonderplace_test: N checks, F failed".
//
// The geometry cases use 3910's measured layout (research/05-graphics-composition/wonder-placement.md 1.3): Tiny 56 x 36,
// wrapping, city (40, 12) with Stonehenge (class 4) at 90 degrees, city (43, 12) with the Taj Mahal (class 2) at -150.
#include "landmarks/srv_wonder_place.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <set>
#include <vector>

using namespace srvwonders;

namespace {

int g_checks = 0, g_failed = 0;
#define CHECK(c)                                                                     \
	do                                                                               \
	{                                                                                \
		++g_checks;                                                                  \
		if(!(c))                                                                     \
		{                                                                            \
			++g_failed;                                                              \
			std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #c);               \
		}                                                                            \
	} while(0)

bool Near(float a, float b, float tol = 0.01f) { return std::fabs(a - b) <= tol; }

const uint32_t W = 56, H = 36;
int32_t Idx(int x, int y) { return y * (int)W + x; }

// A map of one plot type everywhere (2 land, 3 ocean), owner -1, no feature.
World MakeWorld(int plotType, bool wrap = true)
{
	World w;
	w.loadSeq = 1;
	w.generation = 1;
	w.width = W;
	w.height = H;
	w.wrapX = wrap;
	w.cells.assign((size_t)W * H, Cell());
	for(Cell& c : w.cells)
		c.plotType = (int8_t)plotType;
	return w;
}
void AddCity(World& w, int x, int y, int owner = 0)
{
	City c;
	c.x = x;
	c.y = y;
	c.owner = owner;
	c.zOk = true;
	for(int r = 0; r < 2; ++r)
		for(int k = 0; k < kCorners; ++k)
			c.z[r][k] = 12.0f + (float)(r * 10 + k);   // distinct heights so that dz is visible
	w.cells[(size_t)Idx(x, y)].plotType = 2;
	w.cells[(size_t)Idx(x, y)].owner = (int8_t)owner;
	w.cities.push_back(c);
}
void SetCorner(World& w, int x, int y, int ring, int k, int plotType, int owner = -2, int feature = -2)
{
	int32_t p[3];
	if(!CornerPlots(x, y, ring, k, w.width, w.height, w.wrapX, p))
		return;
	for(int i = 0; i < 3; ++i)
	{
		if(p[i] == Idx(x, y))
			continue;   // the city's own plot stays land
		Cell& c = w.cells[(size_t)p[i]];
		c.plotType = (int8_t)plotType;
		if(owner != -2)
			c.owner = (int8_t)owner;
		if(feature != -2)
			c.feature = (int8_t)feature;
	}
}
// A wonder's rows: a 38.5 degree turn about z (as at (40, 12) class 2) and its origin at (x, y, z).
void Rows(float r[16], float x, float y, float z)
{
	const float a = 38.5f * 3.14159265f / 180.0f;
	const float c = std::cos(a), s = std::sin(a);
	const float m[16] = {c, s, 0, 0, -s, c, 0, 0, 0, 0, 1, 0, x, y, z, 1};
	std::memcpy(r, m, sizeof(m));
}

void TestGeometry()
{
	const float want[6] = {90, 30, -30, -90, -150, 150};
	for(int k = 0; k < 6; ++k)
		CHECK(Near(CornerAngleDeg(k), want[k]));
	CHECK(RingOfClass(2) == 1 && RingOfClass(4) == 2);
	CHECK(RingOfClass(1) == 0 && RingOfClass(8) == 0 && RingOfClass(16) == 0 && RingOfClass(64) == 0 && RingOfClass(0) == 0);
	float x = 0, y = 0;
	PlotCentre(40, 12, W, H, x, y);   // objects.py: (64*40 + 0 + 32 - 32*56, (64*12 + 128)*0.866 - 40*32*0.866)
	CHECK(Near(x, 800.0f) && Near(y, -332.544f, 0.01f));
	PlotCentre(37, 9, W, H, x, y);    // odd row: +32
	CHECK(Near(x, 64.0f * 37 + 32 + 32 - 32 * 56) && Near(y, 0.866f * (64 * 9 - 32 * 36), 0.01f));
	// the measured distances: class 2 at R (36.9-37.0), class 4 at 2R (73.7-74.1)
	float cx, cy;
	PlotCentre(40, 12, W, H, cx, cy);
	for(int k = 0; k < 6; ++k)
	{
		CornerPoint(40, 12, 1, k, W, H, x, y);
		CHECK(Near(std::hypot(x - cx, y - cy), kCornerR, 0.01f));
		CHECK(Near(std::atan2(y - cy, x - cx) * 180.0f / 3.14159265f, want[k], 0.01f) ||
		      Near(std::fabs(std::atan2(y - cy, x - cx) * 180.0f / 3.14159265f), 180.0f, 0.01f));
		CornerPoint(40, 12, 2, k, W, H, x, y);
		CHECK(Near(std::hypot(x - cx, y - cy), 2 * kCornerR, 0.02f));
	}
	// the three plots under a corner: ring 1 north of (40, 12) = the city, NW (39, 13), NE (40, 13) (row 13 is shifted +32)
	int32_t p[3] = {-1, -1, -1};
	CHECK(CornerPlots(40, 12, 1, 0, W, H, true, p));
	std::set<int32_t> got(p, p + 3);
	CHECK(got == std::set<int32_t>({Idx(40, 12), Idx(39, 13), Idx(40, 13)}));
	// ring 2 north: NW (39, 13), NE (40, 13) and the second-ring plot straight north (40, 14)
	CHECK(CornerPlots(40, 12, 2, 0, W, H, true, p));
	got = std::set<int32_t>(p, p + 3);
	CHECK(got == std::set<int32_t>({Idx(39, 13), Idx(40, 13), Idx(40, 14)}));
	// ring 2 at -150 (k = 4) of (43, 12): W (42, 12), SW (42, 11), and the second-ring plot (41, 11)... checked by distance
	CHECK(CornerPlots(43, 12, 2, 4, W, H, true, p));
	CornerPoint(43, 12, 2, 4, W, H, x, y);
	for(int i = 0; i < 3; ++i)
	{
		float px, py;
		PlotCentre(p[i] % (int)W, p[i] / (int)W, W, H, px, py);
		CHECK(Near(std::hypot(px - x, py - y), kCornerR, 0.05f));
	}
	// x wraps: city (0, 12), ring 1 at -150 (SW): the city, W (55, 12) and SW (55, 11)
	CHECK(CornerPlots(0, 12, 1, 4, W, H, true, p));
	got = std::set<int32_t>(p, p + 3);
	CHECK(got == std::set<int32_t>({Idx(0, 12), Idx(55, 12), Idx(55, 11)}));
	CHECK(!CornerPlots(0, 12, 1, 4, W, H, false, p));   // off a map that does not wrap
	CHECK(!CornerPlots(40, 35, 1, 0, W, H, true, p));   // off the top row
	CHECK(!CornerPlots(40, 12, 3, 0, W, H, true, p));   // no ring 3
}

void TestMatch()
{
	World w = MakeWorld(2);
	AddCity(w, 40, 12);
	AddCity(w, 46, 12);
	float x, y;
	CornerPoint(40, 12, 2, 0, W, H, x, y);
	MatchResult m = Match(w, 2, x + 0.3f, y - 0.2f);
	CHECK(m.city == 0 && m.corner == 0 && m.candidates == 1);
	m = Match(w, 1, x, y);   // a ring-1 corner of no city is there
	CHECK(m.city == -1);
	m = Match(w, 2, x + 10.0f, y);
	CHECK(m.city == -1 && m.candidates == 0);
	CornerPoint(46, 12, 1, 3, W, H, x, y);
	m = Match(w, 1, x, y);
	CHECK(m.city == 1 && m.corner == 3);
	// the map's period: a city at x 0, its corner given one period east, matches only when the map wraps
	World ww = MakeWorld(2, true);
	AddCity(ww, 0, 12);
	CornerPoint(0, 12, 1, 4, W, H, x, y);
	m = Match(ww, 1, x + 64.0f * W, y);
	CHECK(m.city == 0 && m.corner == 4);
	ww.wrapX = false;
	m = Match(ww, 1, x + 64.0f * W, y);
	CHECK(m.city == -1);
	// two cities that share a ring-1 corner (neighbours: never in a game, the guard's case): ambiguous, not moved
	World wa = MakeWorld(2);
	AddCity(wa, 20, 12);
	AddCity(wa, 21, 12);
	float ax, ay, bx, by;
	CornerPoint(20, 12, 1, 1, W, H, ax, ay);
	CornerPoint(21, 12, 1, 5, W, H, bx, by);
	CHECK(Near(ax, bx, 0.1f) && Near(ay, by, 0.1f));
	CHECK(Match(wa, 1, ax, ay).candidates == 2 && Match(wa, 1, ax, ay).city == -1);
}

void TestCellFit()
{
	World w = MakeWorld(2);
	AddCity(w, 40, 12);
	AddCity(w, 44, 12);
	CHECK(CellFit(w, Idx(10, 10)));
	w.cells[(size_t)Idx(10, 10)].plotType = 1;   // hills
	CHECK(CellFit(w, Idx(10, 10)));
	w.cells[(size_t)Idx(10, 10)].plotType = 3;   // water
	CHECK(!CellFit(w, Idx(10, 10)));
	w.cells[(size_t)Idx(10, 10)].plotType = 0;   // mountain
	CHECK(!CellFit(w, Idx(10, 10)));
	w.cells[(size_t)Idx(10, 10)].plotType = -1;  // unknown
	CHECK(!CellFit(w, Idx(10, 10)));
	w.cells[(size_t)Idx(11, 10)].flags = 8;      // natural wonder
	CHECK(!CellFit(w, Idx(11, 10)));
	CHECK(!CellFit(w, Idx(44, 12)));             // a city's plot
	CHECK(!CellFit(w, -1) && !CellFit(w, (int32_t)(W * H)));
}

void TestChoose()
{
	const std::set<int> none, wooded = {5, 7};   // FEATURE ids of forest and jungle in this synthetic map
	int why = -1;
	// all land: the stock corner, kept
	{
		World w = MakeWorld(2);
		AddCity(w, 40, 12);
		CHECK(ChooseCorner(w, 0, 2, 0, none, wooded, &why) == 0 && why == kWhyStockOnLand);
		CHECK(ChooseCorner(w, 0, 1, 3, none, wooded, &why) == 3 && why == kWhyStockOnLand);
	}
	// a coastal city: water north of row 12, land south; stock ring 2 corner 0 (north) is over water
	{
		World w = MakeWorld(3);
		for(int y = 0; y <= 12; ++y)
			for(int x = 0; x < (int)W; ++x)
				w.cells[(size_t)Idx(x, y)].plotType = 2;
		AddCity(w, 40, 12);
		const int c = ChooseCorner(w, 0, 2, 0, none, wooded, &why);
		CHECK(why == kWhyMoved && (c == 2 || c == 3 || c == 4));   // the southern corners (-30, -90, -150) are on land
		int32_t p[3];
		CHECK(CornerPlots(40, 12, 2, c, W, H, true, p) && CellFit(w, p[0]) && CellFit(w, p[1]) && CellFit(w, p[2]));
		// ownership first: own only the plots of corner 3 (straight south)
		World wo = w;
		SetCorner(wo, 40, 12, 2, 3, 2, 0);
		CHECK(ChooseCorner(wo, 0, 2, 0, none, wooded, &why) == 3 && why == kWhyMoved);
		// then fewer woods: own corners 2 and 4 alike (the same distance from 0... 2 is 2 steps, 4 is 2 steps), wood on 2
		World wf = w;
		SetCorner(wf, 40, 12, 2, 2, 2, 0, 5);
		SetCorner(wf, 40, 12, 2, 4, 2, 0, -1);
		CHECK(ChooseCorner(wf, 0, 2, 0, none, wooded, &why) == 4);
		// a feature that is not wooded is no reason
		World wn = w;
		SetCorner(wn, 40, 12, 2, 2, 2, 0, 9);
		SetCorner(wn, 40, 12, 2, 4, 2, 0, -1);
		CHECK(ChooseCorner(wn, 0, 2, 0, none, wooded, &why) == 2);   // equal: the lower index at equal distance
		// a mountain on the best one (its second-ring plot (40, 10), which no other corner shares): the next, corners 2 and
		// 4 own one plot each (SE / SW), equal distance: the lower index
		World wm = wo;
		wm.cells[(size_t)Idx(40, 10)].plotType = 0;
		const int cm = ChooseCorner(wm, 0, 2, 0, none, wooded, &why);
		CHECK(why == kWhyMoved && cm == 2);
		// taken: never a corner another wonder of the city and ring holds
		std::set<int> taken = {3};
		CHECK(ChooseCorner(wo, 0, 2, 0, taken, wooded, &why) != 3 && why == kWhyMoved);
		// nearest to the stock corner among equals: stock 1 (30 degrees, over water), land at 2, 3, 4: 2 is one step away
		CHECK(ChooseCorner(w, 0, 2, 1, none, wooded, &why) == 2 && why == kWhyMoved);
	}
	// an island city: only the city plot is land
	{
		World w = MakeWorld(3);
		AddCity(w, 40, 12);
		CHECK(ChooseCorner(w, 0, 1, 0, none, wooded, &why) == 0 && why == kWhyNoLandCorner);
		CHECK(ChooseCorner(w, 0, 2, 4, none, wooded, &why) == 4 && why == kWhyNoLandCorner);
	}
	// another city's plot under a corner is not fit
	{
		World w = MakeWorld(2);
		AddCity(w, 40, 12);
		AddCity(w, 40, 14);   // straight north, under ring-2 corner 0 of (40, 12)
		w.cells[(size_t)Idx(39, 13)].plotType = 3;   // and make every other choice equal: stock 0 over water anyway
		const int c = ChooseCorner(w, 0, 2, 0, none, wooded, &why);
		CHECK(c != 0 && why == kWhyMoved);
	}
}

void TestPlacer()
{
	float r[16], r0[16];
	// no world: nothing moves, byte for byte (the option off, rule E2)
	{
		Placer pl;
		Rows(r, 800.0f, -258.6f, 12.0f);
		std::memcpy(r0, r, sizeof(r));
		pl.note(4, r);
		const PlaceResult res = pl.place(4, r);
		CHECK(!res.moved && std::memcmp(r, r0, sizeof(r)) == 0);
		CHECK(pl.counters().moved == 0);
	}
	// a coastal Pyramids (class 4) over water at corner 0 of (40, 12): moved by the corner's offset and height difference
	World w = MakeWorld(3);
	for(int y = 0; y <= 12; ++y)
		for(int x = 0; x < (int)W; ++x)
			w.cells[(size_t)Idx(x, y)].plotType = 2;
	AddCity(w, 40, 12);
	Placer pl;
	pl.setWorld(&w);
	float sx, sy;
	CornerPoint(40, 12, 2, 0, W, H, sx, sy);
	Rows(r, sx + 0.2f, sy - 0.1f, 22.0f);
	std::memcpy(r0, r, sizeof(r));
	pl.note(4, r);
	PlaceResult res = pl.place(4, r);
	CHECK(res.moved && res.decidedNow && res.why == kWhyMoved && res.city == 0 && res.ring == 2 && res.stock == 0);
	float nx, ny;
	CornerPoint(40, 12, 2, res.corner, W, H, nx, ny);
	CHECK(Near(r[12], r0[12] + (nx - sx), 0.01f) && Near(r[13], r0[13] + (ny - sy), 0.01f));
	CHECK(Near(r[14], r0[14] + (w.cities[0].z[1][res.corner] - w.cities[0].z[1][0]), 0.001f));
	CHECK(std::memcmp(r, r0, 12 * sizeof(float)) == 0 && r[15] == r0[15]);   // the turn and scale as the EXE gave them
	const int first = res.corner;
	// the same wonder next frame: the same corner, not decided again
	Rows(r, sx + 0.2f, sy - 0.1f, 22.0f);
	res = pl.place(4, r);
	CHECK(res.moved && !res.decidedNow && res.corner == first);
	// never jumps: the plots change in play (same load), the decision stays
	World w2 = w;
	w2.generation = 2;
	SetCorner(w2, 40, 12, 2, 0, 2);   // the stock corner is land now
	pl.setWorld(&w2);
	Rows(r, sx + 0.2f, sy - 0.1f, 22.0f);
	res = pl.place(4, r);
	CHECK(res.moved && res.corner == first);
	// a new load decides again: the stock corner on land, kept
	w2.loadSeq = 2;
	pl.setWorld(&w2);
	Rows(r, sx + 0.2f, sy - 0.1f, 22.0f);
	std::memcpy(r0, r, sizeof(r));
	res = pl.place(4, r);
	CHECK(!res.moved && res.decidedNow && res.why == kWhyStockOnLand && std::memcmp(r, r0, sizeof(r)) == 0);
	// class 1 and class 8 never move
	pl.setWorld(&w);
	Rows(r, sx, sy, 22.0f);
	std::memcpy(r0, r, sizeof(r));
	CHECK(!pl.place(1, r).moved && !pl.place(8, r).moved && std::memcmp(r, r0, sizeof(r)) == 0);
	// no city at the origin: kept, counted
	const uint64_t nc = pl.counters().noCity;
	Rows(r, sx + 500.0f, sy, 22.0f);
	CHECK(!pl.place(4, r).moved && pl.counters().noCity == nc + 1);
	// a world without its plot table: not decided (counted), decided once it comes
	{
		World e = w;
		e.loadSeq = 7;
		e.cells.clear();
		Placer pe;
		pe.setWorld(&e);
		Rows(r, sx, sy, 22.0f);
		CHECK(!pe.place(4, r).moved && pe.counters().notReady == 1);
		e.cells = w.cells;
		Rows(r, sx, sy, 22.0f);
		CHECK(pe.place(4, r).moved);
	}
}

// Two wonders of one city and class: B (stock over water) is never put on the corner where the EXE keeps A, in either order.
void TestTwoWonders()
{
	World w = MakeWorld(3);
	AddCity(w, 40, 12);
	SetCorner(w, 40, 12, 2, 3, 2, 0);   // corner 3 (south): land, owned: the best for a moved wonder
	SetCorner(w, 40, 12, 2, 4, 2, -1);  // corner 4: land, not owned
	float ax, ay, bx, by;
	CornerPoint(40, 12, 2, 3, W, H, ax, ay);   // A stands on corner 3 in the EXE's picture
	CornerPoint(40, 12, 2, 0, W, H, bx, by);   // B over water at corner 0
	for(int order = 0; order < 2; ++order)
	{
		Placer pl;
		pl.setWorld(&w);
		float ra[16], rb[16];
		Rows(ra, ax, ay, 20.0f);
		Rows(rb, bx, by, 20.0f);
		pl.note(4, ra);
		pl.note(4, rb);
		PlaceResult a, b;
		if(order == 0)
		{
			a = pl.place(4, ra);
			b = pl.place(4, rb);
		}
		else
		{
			b = pl.place(4, rb);
			a = pl.place(4, ra);
		}
		CHECK(!a.moved && a.why == kWhyStockOnLand);
		CHECK(b.moved && b.corner == 4);
	}
}

// The height field's frame (world = sample x s - o; c5r::heightfield::HeightGrid's members, as the EXE's terrain system
// gives them): a stand-in with the same members. A wrapping 8 x 6 map has a grid of 8 x 10 plots (4 margin rows), so the
// DLL's plot (x, y) is grid plot (x, y + 2) and its centre sample (64 x + 32 + 32 (y & 1), 64 (y + 2)).
struct FakeGrid
{
	uint32_t samplesX = 0, samplesY = 0;
	bool wrapX = true;
	float sx = 1.0f, sy = 0.866f, sz = 0.2f, ox = 0, oy = 0;
	std::vector<uint16_t> h;
};
void TestGridHeight()
{
	const uint32_t mw = 8, mh = 6;
	FakeGrid g;
	g.samplesX = mw * 64;
	g.samplesY = (mh + 4) * 64;
	g.ox = 32.0f * (float)mw;
	g.oy = 32.0f * (float)(mh + 4) * 0.866f;
	g.h.assign((size_t)g.samplesX * g.samplesY, (uint16_t)(60 * 255));   // 12.0, the flat studio's height (1.3)
	float x, y, z = -1;
	PlotCentre(3, 2, mw, mh, x, y);
	CHECK(GridHeightAt(g, x, y, z) && Near(z, 12.0f, 0.001f));
	// the frame: a marker at the centre sample of plot (3, 2) = (64 * 3 + 32, 64 * 4) is read at that plot's world centre
	g.h[(size_t)(64 * 4) * g.samplesX + (size_t)(64 * 3 + 32)] = (uint16_t)(100 * 255);
	CHECK(GridHeightAt(g, x, y, z) && Near(z, 20.0f, 0.01f));
	// bilinear: half a sample east, half the step between the marker (20) and its neighbour (12)
	CHECK(GridHeightAt(g, x + 0.5f, y, z) && Near(z, 16.0f, 0.01f));
	// odd row: plot (3, 3) is shifted +32
	g.h[(size_t)(64 * 5) * g.samplesX + (size_t)(64 * 3 + 64)] = (uint16_t)(80 * 255);
	PlotCentre(3, 3, mw, mh, x, y);
	CHECK(GridHeightAt(g, x, y, z) && Near(z, 16.0f, 0.01f));
	// x wraps on a wrapping field, not on one that does not; never above or below the field
	PlotCentre(0, 2, mw, mh, x, y);
	CHECK(GridHeightAt(g, x - 40.0f, y, z) && Near(z, 12.0f, 0.001f));
	g.wrapX = false;
	CHECK(!GridHeightAt(g, x - 40.0f, y, z));
	CHECK(!GridHeightAt(g, x, y + 10000.0f, z) && !GridHeightAt(g, x, y - 10000.0f, z));
	CHECK(!GridHeightAt(g, NAN, y, z));
	g.h.pop_back();   // sizes that do not hold
	CHECK(!GridHeightAt(g, x, y, z));
}

}  // namespace

int main()
{
	TestGridHeight();
	TestGeometry();
	TestMatch();
	TestCellFit();
	TestChoose();
	TestPlacer();
	TestTwoWonders();
	std::printf("wonderplace_test: %d checks, %d failed\n", g_checks, g_failed);
	return g_failed ? 1 : 0;
}
