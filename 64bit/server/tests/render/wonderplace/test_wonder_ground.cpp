// test_wonder_ground.cpp - the tests of server/src/render/landmarks/srv_wonder_ground.{h,cpp} (ticket 5885: a moved wonder's
// painted ground goes with it; research/05 wonder-placement.md 7.10.12). Written 2026-12-21 for this repository
// (GPL-3.0-or-later). Test program only: no device, no install; c5render for the decal set's index (buildIndex, hasWalk,
// decalsForTile) and c5r_models for the .gr2 structures.
//
// The synthetic world: a decal set of 512 x 512 samples (8 x 8 tiles of 64, an area block of 8 x 8), a walk of 8 x 8 cells
// of 64 samples. A city at sample (200, 200) with its ground (CityBase_Diff_anc.dds, priority 0) and a road beside it
// (RoadsandRails_new_D.dds, 0.7); Stonehenge's two grounds (Stonehenge_Decal_D.dds and HB_Stonehenge_Decal_D.dds, 0) at
// its stock origin (230, 180); a second Stonehenge ground of another city far away at (420, 420); a pass-1 record (a tree
// shadow) of the same name at the stock origin; a large record (side 300). Cases:
//   name_key        GroundNameKey: case, folder, extension
//   same_pointer    FAILING-FIRST companion: no move, a move with no name of the set, a null set: the input itself
//   moves_only      FAILING-FIRST: only the wonder's two grounds at its stock origin move, by the move's delta exactly;
//                   the city's ground, the road, the far Stonehenge ground and the pass-1 record stay bit for bit; vertices,
//                   priority, pass, names and list order of the moved ones stay, their hash changes; counts
//   walk            FAILING-FIRST: the moved records sit in the cell of their moved point at rank 0 (index order), the old
//                   cell's records keep their order with ranks from 0; hasWalk holds; the tile at the new spot lists them
//   area            FAILING-FIRST: the area block marks the tiles under the moved rectangles
//   seam            FAILING-FIRST: a move past the world rectangle leaves the record out (counted), the walk stays whole
//   two_wonders     FAILING-FIRST: two wonders of one stock origin with their own names follow their own moves
//   wrap            FAILING-FIRST: a stock origin given in a wrap copy (one period to the right) still finds its ground
//   no_walk         FAILING-FIRST: a set without a walk moves the same and has none after
//   stage           WonderGroundStage: the cache (one output per input), setMoves resets it, lastMoved, no moves = input
//   moves_for       GroundMovesFor: world -> samples, a wrap copy brought into the map, a move without names skipped
//   names_of        GroundNamesOf: LandmarkShader BaseTextureMaps once each, not the Stencil's, not BuildingShader's, not the
//                   shared names (CityBase_*, Generic_*)
// C5_WG_TEST_BEFORE=1: the stage is replaced by the identity (the set as before this ticket: the ground stays at the stock
// spot), so that the failing-first cases can be shown failing.
// Output: `CASE <name> PASS|FAIL <detail>`; exit code = failed cases.
#include "srv_wonder_ground.h"
#include "c5models/gr2.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace srvwonders;
namespace cd = c5r::decal;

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

std::shared_ptr<const cd::DecalSet> Stage(const std::shared_ptr<const cd::DecalSet>& s, const std::vector<GroundMove>& m, float period,
                                          GroundStats* st = nullptr, std::vector<MovedGround>* mv = nullptr)
{
	if(g_before)
	{
		if(st)
			*st = GroundStats();
		if(mv)
			mv->clear();
		return s;
	}
	return MoveWonderGrounds(s, m, period, st, mv);
}

uint32_t NameIndex(cd::DecalSet& s, const std::string& n)
{
	for(uint32_t i = 0; i < s.textures.size(); ++i)
		if(s.textures[i] == n)
			return i;
	s.textures.push_back(n);
	return (uint32_t)s.textures.size() - 1;
}

// A record centred at (cx, cy) of half sides (hw, hh), 6 vertices of its own
void Add(cd::DecalSet& s, const std::string& albedo, float cx, float cy, float hw, float hh, float prio, uint32_t pass = 0)
{
	cd::Decal d;
	d.rect[0] = cx - hw;
	d.rect[1] = cy - hh;
	d.rect[2] = cx + hw;
	d.rect[3] = cy + hh;
	d.priority = prio;
	d.pass = pass;
	d.texture[0] = NameIndex(s, albedo);
	d.texture[1] = d.texture[0];
	d.texture[2] = NameIndex(s, "CityBase_SREF.dds");
	d.firstVertex = (uint32_t)s.vertices.size();
	d.vertexCount = 6;
	for(int i = 0; i < 6; ++i)
		s.vertices.push_back(cd::DecalVertex{(uint16_t)(0x3800 + i), (uint16_t)(0x3400 + i), 0, 0});
	d.listOrder = (uint32_t)s.decals.size();
	d.hash = 0x1000ull + s.decals.size() * 7919ull;
	s.decals.push_back(d);
}

// The walk of a set built in add order (each cell's list newest first, the large list in add order), as the EXE's index
void MakeWalk(cd::DecalSet& s)
{
	cd::DecalWalk& w = s.walk;
	w.origin[0] = w.origin[1] = 0;
	w.inverse[0] = w.inverse[1] = 1.0f / 64.0f;
	w.cols = w.rows = 8;
	const size_t n = s.decals.size();
	w.cell.assign(n, 0);
	w.rank.assign(n, 0);
	w.point.assign(2 * n, 0);
	std::vector<uint32_t> inCell(64, 0);
	uint32_t large = 0;
	for(size_t k = 0; k < n; ++k)
	{
		const cd::Decal& d = s.decals[k];
		const float px = 0.5f * (d.rect[0] + d.rect[2]), py = 0.5f * (d.rect[1] + d.rect[3]);
		w.point[2 * k] = px;
		w.point[2 * k + 1] = py;
		if(d.rect[2] - d.rect[0] > cd::kLargeDecal || d.rect[3] - d.rect[1] > cd::kLargeDecal)
		{
			w.cell[k] = cd::kWalkLarge;
			w.rank[k] = large++;
			continue;
		}
		int cx = (int)(px / 64.0f), cy = (int)(py / 64.0f);
		cx = cx < 0 ? 0 : cx > 7 ? 7 : cx;
		cy = cy < 0 ? 0 : cy > 7 ? 7 : cy;
		w.cell[k] = (uint32_t)(cy * 8 + cx);
		inCell[w.cell[k]]++;
	}
	// newest first: the last added has rank 0
	std::vector<uint32_t> seen(64, 0);
	for(size_t k = n; k-- > 0;)
		if(w.cell[k] != cd::kWalkLarge)
			w.rank[k] = seen[w.cell[k]]++;
}

// Indices of the world: 0 city ground, 1 road, 2 Stonehenge, 3 HB Stonehenge, 4 far Stonehenge, 5 pass-1, 6 large
const float kStock[2] = {230.0f, 180.0f};
std::shared_ptr<cd::DecalSet> World(bool walk = true, bool area = true)
{
	std::shared_ptr<cd::DecalSet> s = std::make_shared<cd::DecalSet>();
	s->generation = 7;
	s->loadSeq = 2;
	s->worldRect[0] = 0;
	s->worldRect[1] = 0;
	s->worldRect[2] = 511;
	s->worldRect[3] = 511;
	Add(*s, "CityBase_Diff_anc.dds", 200, 200, 30, 30, 0.0f);
	Add(*s, "RoadsandRails_new_D.dds", 240, 200, 20, 6, 0.7f);
	Add(*s, "Stonehenge_Decal_D.dds", kStock[0] + 1.5f, kStock[1] - 4.0f, 27, 33, 0.0f);
	Add(*s, "HB_Stonehenge_Decal_D.dds", kStock[0] + 1.0f, kStock[1] - 3.0f, 26, 32, 0.0f);
	Add(*s, "Stonehenge_Decal_D.dds", 420, 420, 27, 33, 0.0f);
	Add(*s, "Stonehenge_Decal_D.dds", kStock[0], kStock[1], 10, 10, 0.1f, 1);
	Add(*s, "Tree_Shadow_2.dds", 256, 256, 160, 160, 0.1f, 1);
	if(walk)
		MakeWalk(*s);
	if(area)
	{
		s->areaTilesX = s->areaTilesY = 8;
		s->areaChanged.assign(64, 0);
	}
	cd::buildIndex(*s);
	return s;
}

GroundMove StoneMove(float dx, float dy)
{
	GroundMove m;
	m.names = {"stonehenge_decal_d", "hb_stonehenge_decal_d"};
	m.stock[0] = kStock[0];
	m.stock[1] = kStock[1];
	m.delta[0] = dx;
	m.delta[1] = dy;
	return m;
}

bool SameDecal(const cd::Decal& a, const cd::Decal& b)
{
	return memcmp(&a, &b, sizeof(cd::Decal)) == 0;
}

bool RectIs(const cd::Decal& d, const cd::Decal& o, float dx, float dy)
{
	return d.rect[0] == o.rect[0] + dx && d.rect[1] == o.rect[1] + dy && d.rect[2] == o.rect[2] + dx && d.rect[3] == o.rect[3] + dy;
}

void TestNameKey()
{
	Case c("name_key");
	c.check(GroundNameKey("Stonehenge_Decal_D.dds") == "stonehenge_decal_d", "plain");
	c.check(GroundNameKey("art/Wonders/STONEHENGE_DECAL_D.DDS") == "stonehenge_decal_d", "folder");
	c.check(GroundNameKey("a\\b\\Red_Fort_Ground_Diff") == "red_fort_ground_diff", "no extension");
	c.check(GroundNameKey("") == "", "empty");
}

void TestSamePointer()
{
	Case c("same_pointer");
	std::shared_ptr<const cd::DecalSet> s = World();
	c.check(Stage(s, {}, 0) == s, "no move");
	GroundMove other = StoneMove(64, 0);
	other.names = {"petra_grnd_diff"};
	GroundStats st;
	c.check(Stage(s, {other}, 0, &st) == s, "no name of the set");
	c.check(st.moved == 0 && st.movesMatched == 0, "no name: counts");
	GroundMove distant = StoneMove(64, 0);
	distant.stock[0] = 40;
	distant.stock[1] = 40;   // the names are there, the origin is not near any of them
	c.check(Stage(s, {distant}, 0) == s, "no record near the origin");
	c.check(!Stage(nullptr, {StoneMove(1, 1)}, 0), "null");
}

void TestMovesOnly()
{
	Case c("moves_only");
	std::shared_ptr<const cd::DecalSet> s = World();
	const float dx = 64.0f, dy = -73.900833f / 0.866f;
	GroundStats st;
	std::vector<MovedGround> mv;
	std::shared_ptr<const cd::DecalSet> o = Stage(s, {StoneMove(dx, dy)}, 0, &st, &mv);
	c.check(o && o != s, "a new set");
	if(!o || o == s)
		return;
	c.check(o->decals.size() == s->decals.size(), "record count");
	if(o->decals.size() != s->decals.size())
		return;
	for(size_t k : {0, 1, 4, 5, 6})
		c.check(SameDecal(o->decals[k], s->decals[k]), "record " + std::to_string(k) + " changed");
	for(size_t k : {2, 3})
	{
		const cd::Decal& a = o->decals[k];
		const cd::Decal& b = s->decals[k];
		c.check(RectIs(a, b, dx, dy), "record " + std::to_string(k) + " not moved by the delta");
		c.check(a.priority == b.priority && a.pass == b.pass && a.firstVertex == b.firstVertex && a.vertexCount == b.vertexCount &&
		            a.listOrder == b.listOrder && memcmp(a.texture, b.texture, sizeof(a.texture)) == 0,
		        "record " + std::to_string(k) + ": other fields changed");
		c.check(a.hash != b.hash, "record " + std::to_string(k) + ": hash kept");
	}
	c.check(o->vertices.size() == s->vertices.size() &&
	            memcmp(o->vertices.data(), s->vertices.data(), s->vertices.size() * sizeof(cd::DecalVertex)) == 0,
	        "vertices");
	c.check(o->textures == s->textures, "names");
	c.check(o->generation == s->generation && o->loadSeq == s->loadSeq, "generation");
	c.check(st.moved == 2 && st.left == 0 && st.movesMatched == 1 && st.moves == 1, "counts " + std::to_string(st.moved));
	c.check(mv.size() == 2 && !mv[0].left && mv[0].to.v[0] == mv[0].from.v[0] + dx, "moved list");
}

void TestWalk()
{
	Case c("walk");
	std::shared_ptr<const cd::DecalSet> s = World();
	const float dx = 64.0f, dy = 128.0f;   // (230, 180) -> (294, 308): cell (4, 4)
	std::shared_ptr<const cd::DecalSet> o = Stage(s, {StoneMove(dx, dy)}, 0);
	c.check(o && o != s && cd::hasWalk(*o), "a set with a walk");
	if(!o || o == s || !cd::hasWalk(*o))
		return;
	const uint32_t want = (uint32_t)((int)((kStock[1] - 4.0f + dy) / 64.0f) * 8 + (int)((kStock[0] + 1.5f + dx) / 64.0f));
	c.check(o->walk.cell[2] == want && o->walk.cell[3] == want, "moved cell " + std::to_string(o->walk.cell[2]) + " want " + std::to_string(want));
	c.check(o->walk.rank[2] == 0 && o->walk.rank[3] == 1, "moved ranks " + std::to_string(o->walk.rank[2]) + "," + std::to_string(o->walk.rank[3]));
	c.check(o->walk.point[4] == s->walk.point[4] + dx && o->walk.point[5] == s->walk.point[5] + dy, "moved point");
	// the old cell (3, 2): the city ground and the road (and the pass-1 record) keep their order, ranks from 0
	const uint32_t old = s->walk.cell[2];
	std::vector<std::pair<uint32_t, uint32_t>> before, after;   // (rank, index) of the records left in the old cell
	for(uint32_t k = 0; k < s->decals.size(); ++k)
		if(k != 2 && k != 3 && s->walk.cell[k] == old)
			before.push_back({s->walk.rank[k], k});
	for(uint32_t k = 0; k < o->decals.size(); ++k)
		if(o->walk.cell[k] == old)
			after.push_back({o->walk.rank[k], k});
	std::sort(before.begin(), before.end());
	std::sort(after.begin(), after.end());
	c.check(before.size() == after.size(), "old cell count");
	for(size_t i = 0; i < after.size() && i < before.size(); ++i)
		c.check(after[i].first == i && after[i].second == before[i].second, "old cell order");
	// the large record keeps its place in the large list
	c.check(o->walk.cell[6] == cd::kWalkLarge && o->walk.rank[6] == 0, "large");
	// the tile at the new spot lists both moved records, the old one neither
	const cd::TileDecalList at = cd::decalsForTile(*o, 256, 256);
	bool has2 = false, has3 = false;
	for(uint32_t i : at.indices)
	{
		has2 = has2 || i == 2;
		has3 = has3 || i == 3;
	}
	c.check(has2 && has3, "the tile at the new spot");
	const cd::TileDecalList was = cd::decalsForTile(*o, 192, 128);
	for(uint32_t i : was.indices)
		c.check(i != 2 && i != 3, "the tile at the old spot still lists a moved record");
}

void TestArea()
{
	Case c("area");
	std::shared_ptr<const cd::DecalSet> s = World();
	std::shared_ptr<const cd::DecalSet> o = Stage(s, {StoneMove(64.0f, 128.0f)}, 0);
	c.check(o && o != s, "a new set");
	if(!o || o == s)
		return;
	// moved rectangles: x 267..322, y 271..341 -> tiles x 4..5, y 4..5
	for(int y = 4; y <= 5; ++y)
		for(int x = 4; x <= 5; ++x)
			c.check(o->areaChanged[(size_t)y * 8 + x] == 1, "tile " + std::to_string(x) + "," + std::to_string(y) + " not marked");
	int marked = 0;
	for(uint8_t b : o->areaChanged)
		marked += b;
	c.check(marked == 4, "marked " + std::to_string(marked));
}

void TestSeam()
{
	Case c("seam");
	std::shared_ptr<const cd::DecalSet> s = World();
	GroundStats st;
	std::vector<MovedGround> mv;
	std::shared_ptr<const cd::DecalSet> o = Stage(s, {StoneMove(-210.0f, 0.0f)}, 0, &st, &mv);
	c.check(o && o != s, "a new set");
	if(!o || o == s)
		return;
	c.check(o->decals.size() == s->decals.size() - 2, "count " + std::to_string(o->decals.size()));
	c.check(st.left == 2 && st.moved == 0, "counts");
	c.check(mv.size() == 2 && mv[0].left && mv[1].left, "moved list");
	c.check(cd::hasWalk(*o), "walk kept");
	bool anyStone = false;
	for(const cd::Decal& d : o->decals)
		anyStone = anyStone || (d.pass == 0 && (o->textures[d.texture[0]] == "HB_Stonehenge_Decal_D.dds" ||
		                                        (o->textures[d.texture[0]] == "Stonehenge_Decal_D.dds" && d.rect[0] < 300)));
	c.check(!anyStone, "a left-out record is still there");
}

void TestTwoWonders()
{
	Case c("two_wonders");
	std::shared_ptr<const cd::DecalSet> s = World();
	GroundMove a = StoneMove(64, 0);
	a.names = {"stonehenge_decal_d"};
	GroundMove b = StoneMove(0, 64);
	b.names = {"hb_stonehenge_decal_d"};
	GroundStats st;
	std::shared_ptr<const cd::DecalSet> o = Stage(s, {a, b}, 0, &st);
	c.check(o && o != s, "a new set");
	if(!o || o == s)
		return;
	c.check(RectIs(o->decals[2], s->decals[2], 64, 0), "the first follows its own move");
	c.check(RectIs(o->decals[3], s->decals[3], 0, 64), "the second follows its own move");
	c.check(SameDecal(o->decals[4], s->decals[4]), "the far one stays");
	c.check(st.movesMatched == 2, "matched");
}

void TestWrap()
{
	Case c("wrap");
	std::shared_ptr<const cd::DecalSet> s = World();
	GroundMove m = StoneMove(16, 0);
	m.stock[0] += 512.0f;   // the wonder seen in the copy one period to the right
	std::shared_ptr<const cd::DecalSet> o = Stage(s, {m}, 512.0f);
	c.check(o && o != s && RectIs(o->decals[2], s->decals[2], 16, 0), "found across the period");
	std::shared_ptr<const cd::DecalSet> o2 = Stage(s, {m}, 0.0f);
	c.check(o2 == s, "without a period it is not");
}

void TestNoWalk()
{
	Case c("no_walk");
	std::shared_ptr<const cd::DecalSet> s = World(false, false);
	std::shared_ptr<const cd::DecalSet> o = Stage(s, {StoneMove(64, 64)}, 0);
	c.check(o && o != s && RectIs(o->decals[2], s->decals[2], 64, 64), "moved");
	if(o)
		c.check(!cd::hasWalk(*o) && o->areaChanged.empty(), "no walk, no area");
}

void TestStage()
{
	Case c("stage");
	if(g_before)
	{
		c.check(false, "C5_WG_TEST_BEFORE=1: the stage is the identity");
		return;
	}
	WonderGroundStage g;
	std::shared_ptr<const cd::DecalSet> s = World();
	c.check(g.apply(s) == s && !g.active() && g.lastMoved().empty(), "no moves");
	g.setMoves({StoneMove(64, 0)}, 0);
	std::shared_ptr<const cd::DecalSet> o1 = g.apply(s);
	std::shared_ptr<const cd::DecalSet> o2 = g.apply(s);
	c.check(o1 && o1 != s && o1 == o2, "one output per input");
	c.check(g.lastMoved().size() == 2 && g.sets() == 1 && g.movedTotal() == 2, "counts");
	g.setMoves({StoneMove(0, 64)}, 0);
	std::shared_ptr<const cd::DecalSet> o3 = g.apply(s);
	c.check(o3 != o1 && o3 && RectIs(o3->decals[2], s->decals[2], 0, 64), "setMoves resets the cache");
	g.setMoves({}, 0);
	c.check(g.apply(s) == s && g.lastMoved().empty(), "moves taken away: the input");
	c.check(!g.apply(nullptr), "null");
}

struct GridStub
{
	float sx = 1.0f, sy = 0.866f, ox = 0, oy = 0;
};

void TestMovesFor()
{
	Case c("moves_for");
	GridStub g;
	g.ox = 32.0f * 80;
	g.oy = 32.0f * 56 * 0.866f;
	WonderMoves wm;
	WonderMove m;
	m.file = 3;
	m.stock[0] = 100.0f;
	m.stock[1] = -50.0f;
	m.moved[0] = 164.0f;
	m.moved[1] = -50.0f - 55.4256f;
	m.ground = {"stonehenge_decal_d"};
	wm.moves.push_back(m);
	WonderMove none = m;
	none.ground.clear();
	wm.moves.push_back(none);
	WonderMove wrapped = m;
	wrapped.stock[0] += 80 * 64.0f;
	wrapped.moved[0] += 80 * 64.0f;
	wm.moves.push_back(wrapped);
	const std::vector<GroundMove> gm = GroundMovesFor(wm, g, 80 * 64.0f);
	c.check(gm.size() == 2, "count " + std::to_string(gm.size()));
	if(gm.size() != 2)
		return;
	c.check(std::fabs(gm[0].stock[0] - (100.0f + g.ox)) < 1e-3f && std::fabs(gm[0].stock[1] - (-50.0f + g.oy) / 0.866f) < 1e-3f, "stock");
	c.check(std::fabs(gm[0].delta[0] - 64.0f) < 1e-4f && std::fabs(gm[0].delta[1] + 55.4256f / 0.866f) < 1e-3f, "delta");
	c.check(std::fabs(gm[1].stock[0] - gm[0].stock[0]) < 1e-2f && gm[1].delta[0] == gm[0].delta[0], "the wrap copy brought in");
	c.check(gm[0].names == m.ground && gm[0].file == 3, "names, file");
}

void TestNamesOf()
{
	Case c("names_of");
	c5m::FileInfo fi;
	auto mat = [&](const char* name, const char* set, std::vector<std::pair<const char*, const char*>> maps) {
		c5m::Material m;
		m.name = name;
		m.shader_set = set;
		for(auto& p : maps)
		{
			c5m::TextureMap t;
			t.usage = p.first;
			t.file = std::string("D:\\art\\") + p.second;
			t.basename = p.second;
			for(char& ch : t.basename)
				ch = (char)tolower((unsigned char)ch);
			m.maps.push_back(t);
		}
		fi.materials.push_back(m);
	};
	mat("HB decal", "LandmarkShader", {{"BaseTextureMap", "HB_Stonehenge_Decal_D.dds"}, {"HeightTextureMap", "HB_Stonehenge_Decal_H.dds"}});
	mat("HBStonehenge", "BuildingShader", {{"Diffuse", "HBStonehenge_DIFF.dds"}});
	mat("Tree cut", "LandmarkShader_Stencil", {{"BaseTextureMap", "Generic_Grey_8.dds"}});
	mat("decal", "LandmarkShader", {{"BaseTextureMap", "Stonehenge_Decal_D.dds"}, {"SpecTextureMap", "CityBase_SREF.dds"}});
	mat("city", "LandmarkShader", {{"BaseTextureMap", "CityBase_Diff_anc.dds"}});
	auto mesh = [&](std::vector<int32_t> mats) {
		c5m::Mesh m;
		for(size_t i = 0; i < mats.size(); ++i)
		{
			c5m::TriGroup g;
			g.material = (uint32_t)i;
			m.groups.push_back(g);
		}
		m.materials = mats;
		fi.meshes.push_back(m);
	};
	mesh({0});
	mesh({1});
	mesh({2});
	mesh({3, 4});
	mesh({3});   // the same material again: its name once
	mesh({9});   // a material index out of range: skipped
	std::vector<std::string> out;
	GroundNamesOf(fi, out);
	c.check(out == std::vector<std::string>({"hb_stonehenge_decal_d", "stonehenge_decal_d"}),
	        "names " + std::to_string(out.size()) + (out.empty() ? "" : " first " + out[0]));
	c.check(GroundNameShared("citybase_diff_anc") && GroundNameShared("generic_grey_8") && !GroundNameShared("stonehenge_decal_d"),
	        "shared");
}

}  // namespace

int main()
{
	const char* b = getenv("C5_WG_TEST_BEFORE");
	g_before = b && *b == '1';
	if(g_before)
		printf("C5_WG_TEST_BEFORE=1: the stage is the identity (the picture before ticket 5885)\n");
	TestNameKey();
	TestSamePointer();
	TestMovesOnly();
	TestWalk();
	TestArea();
	TestSeam();
	TestTwoWonders();
	TestWrap();
	TestNoWalk();
	TestStage();
	TestMovesFor();
	TestNamesOf();
	printf("test_wonder_ground: %d failed\n", g_failed);
	return g_failed;
}
