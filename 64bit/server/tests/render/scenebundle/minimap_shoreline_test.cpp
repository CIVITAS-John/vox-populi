// minimap_shoreline_test.cpp - the server's minimap takes its coast from the live terrain's journal of the load (ticket 5946;
// research/05-graphics-composition/minimap-server.md section 8). Written 2026-12-22 for this repository (GPL-3.0-or-later).
// Synthetic journals over the recorded maps of render/tests/minimap/coast_cases.inl; no bundle, no install.
//
//   minimap_shoreline_test.exe --work DIR   (writes nothing); last line RESULT: <n> passed, <f> failed, 0 skipped
#include "srv_liveterrain.h"
#include "srv_minimap.h"
#include "feed/srv_feed.h"
#include "c5r/minimap/minimap.h"
#include <windows.h>
#include <memory>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

namespace mm = c5r::minimap;
namespace lt = srvrender::liveterrain;
using srvrender::MinimapShore;

namespace {
struct CoastMap { const char* name; int w, h; bool wrap; uint32_t seed; const char* runs; };
struct CoastCase { const char* name; int map; int box[4]; int first, count, good; bool fog; };
#include "../../../../render/tests/minimap/coast_cases.inl"

int g_pass = 0, g_fail = 0;
#define CHECK(cond)                                                       \
	do                                                                    \
	{                                                                     \
		if(cond)                                                          \
			++g_pass;                                                     \
		else                                                              \
		{                                                                 \
			++g_fail;                                                     \
			printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);        \
		}                                                                 \
	} while(0)

const uint32_t kBase = 0xD90FBC;   // the grid constants block (producer.cpp MapFrame::fromConstantsBlock)

// The block of a W x H map with exact grid constants.
std::vector<uint8_t> Constants(int w, int h, bool wrap)
{
	std::vector<uint8_t> b(880, 0);
	auto i32 = [&](uint32_t va, int32_t v) { memcpy(&b[va - kBase], &v, 4); };
	auto f32 = [&](uint32_t va, float v) { memcpy(&b[va - kBase], &v, 4); };
	const int m = wrap ? 0 : 2;
	i32(0xD90FBC, wrap ? 1 : 0);
	i32(0xD911C4, w);
	i32(0xD911C8, h);
	i32(0xD91264, w + 2 * m);
	i32(0xD91268, h + 4);
	const float h2w[16] = {64, 0, 0, 0, 32, 64, 0, 0, 0, 0, 0, 0, 32.0f + 48.0f * m, 128, 0, 1};
	for(int i = 0; i < 16; ++i)
		f32(0xD91030 + 4 * i, h2w[i]);
	for(int i = 0; i < 4; ++i)
	{
		i32(0xD911D0 + 20 * i, 1);
		i32(0xD91210 + 20 * i, 1);
	}
	const int t[3] = {wrap ? -1 : 1, 2, wrap ? -1 : -3};
	for(int i = 0; i < 3; ++i)
	{
		i32(0xD911D0 + 4 * (12 + i), t[i]);
		i32(0xD91210 + 4 * (12 + i), -t[i]);
	}
	return b;
}

std::vector<SrvFeed::PlotRecord> Plots(const CoastMap& m)
{
	std::vector<SrvFeed::PlotRecord> v;
	for(const char* p = m.runs; *p;)
	{
		char* e = nullptr;
		const long n = strtol(p, &e, 10);
		SrvFeed::PlotRecord r;
		memset(&r, 0, sizeof(r));
		r.feature = -1;
		r.owner = -1;
		r.terrain = *e == 'c' ? 5 : (*e == 'o' ? 6 : 1);
		r.plotType = *e == 'm' ? 0 : (*e == 'l' ? 2 : 3);
		v.insert(v.end(), (size_t)n, r);
		p = e + 1;
	}
	return v;
}

lt::Journal JournalOf(const CoastMap& m, uint32_t loadSeq)
{
	lt::Journal j;
	j.open = true;
	j.loadSeq = loadSeq;
	j.W = (uint32_t)m.w;
	j.H = (uint32_t)m.h;
	j.constants = Constants(m.w, m.h, m.wrap);
	j.baseline = Plots(m);
	j.haveMapSeed = true;
	j.mapSeed = m.seed;
	return j;
}

bool Same(const std::vector<mm::ShoreEdge>& a, const std::vector<mm::ShoreEdge>& b)
{
	return a.size() == b.size() && (a.empty() || memcmp(a.data(), b.data(), a.size() * sizeof(a[0])) == 0);
}

std::vector<mm::ShoreEdge> EdgesOf(const lt::Journal& j)
{
	std::vector<mm::ShoreEdge> e;
	std::string why;
	CHECK(srvrender::MinimapShoreline(j, &e, &why));
	CHECK(why.empty());
	return e;
}

const CoastMap &kFlat = kCoastMaps[0], &kHuge = kCoastMaps[1], &kRing = kCoastMaps[2];

// The recorded cases again, now by the server's way from the feed's records and the EXE's block.
void TestRecordedPictures()
{
	static const uint8_t col[mm::kTexCount][4] = {{0, 0, 200, 255}, {0, 0, 255, 255}, {0, 200, 0, 255}, {255, 255, 255, 255},
	                                              {240, 240, 250, 255}, {200, 0, 0, 255}, {255, 255, 255, 255}};
	mm::Textures tex;
	for(int i = 0; i < mm::kTexCount; ++i)
	{
		std::vector<uint8_t> px(4 * 4 * 4);
		for(size_t k = 0; k < px.size(); k += 4)
			memcpy(&px[k], col[i], 4);
		tex.t[i] = mm::Textures::fromPixels(4, 4, px);
	}
	for(const CoastCase& c : kCoastCases)
	{
		const CoastMap& m = kCoastMaps[c.map];
		const lt::Journal j = JournalOf(m, 1);
		mm::Inputs in;
		std::vector<SrvFeed::PlotRecord> seen = j.baseline;
		for(SrvFeed::PlotRecord& r : seen)
			r.fow = 1;
		srvrender::MinimapFillPlots(seen, m.w, m.h, &in);
		for(mm::Plot& p : in.plots)
			p.flags = mm::kExplored;   // no mountain sprites over the land the cases ask for
		in.map.wrapX = m.wrap;
		in.map.gridWorldW = 64.0f * (m.wrap ? m.w : m.w + 4);
		in.map.setDefaults();
		in.box.lowCol = c.box[0];
		in.box.lowRow = c.box[1];
		in.box.highCol = c.box[2];
		in.box.highRow = c.box[3];
		in.shoreline = EdgesOf(j);
		mm::Minimap pass;
		CHECK(pass.init(tex).ok() && pass.update(in).ok() && pass.shoreNote().empty());
		int right = 0;
		for(int i = c.first; i < c.first + c.count; ++i)
		{
			const uint8_t* t = &pass.rgba()[4 * (size_t)abs(kCoastPixels[i])];
			const bool is = c.fog ? !(t[0] > 100 && t[1] < 50) : (t[1] > 100 && t[2] < 50);
			right += is == (kCoastPixels[i] > 0);
		}
		printf("%s: %d of %d pixels right, wanted %d\n", c.name, right, c.count, c.good - c.count / 50);
		CHECK(right >= c.good - c.count / 50);
	}
}

// Condition 3: each broken journal gives nothing and one line for its load, and the next good load is taken.
void TestBrokenJournals()
{
	for(int k = 0; k < 9; ++k)
	{
		lt::Journal j = JournalOf(kFlat, 7);
		if(k == 0)
			j.open = false;   // the load's producer could not be made (onFieldUnavailable)
		if(k == 1)
			j.haveMapSeed = false;
		if(k == 2)
			j.mapSeed = 0;
		if(k == 3)
			j.baseline.pop_back();
		if(k == 4)
			j.constants.resize(100);
		if(k == 5)
			j.constants = Constants(kFlat.w, kFlat.h + 1, false);   // another map's block
		if(k == 6)
			j.constants.clear();
		if(k == 7)
			j.constants[0xD91264 - kBase] ^= 1;                       // a grid that does not fit the map
		if(k == 8)
			j.baseline.clear();
		const std::vector<SrvFeed::PlotRecord> plots = Plots(kFlat);
		MinimapShore s;
		int lines = 0;
		std::string line;
		for(int t = 0; t < 2000; ++t)
		{
			CHECK(!s.step(&j, plots, (uint32_t)kFlat.w, (uint32_t)kFlat.h, 16.0 * t, &line));
			lines += !line.empty();
			if(!line.empty() && t < 700)
				printf("  %s\n", line.c_str());
		}
		CHECK(s.edges().empty());
		CHECK(lines == 1);
		s.loadBegin();
		const lt::Journal good = JournalOf(kFlat, 8);
		CHECK(s.step(&good, plots, (uint32_t)kFlat.w, (uint32_t)kFlat.h, 99999.0, &line) && !line.empty());
		CHECK(Same(s.edges(), EdgesOf(good)));
	}
}

// Condition 4: always the last load's coast, and nothing while the terrain is not there yet.
void TestLoads()
{
	std::string line;
	MinimapShore s;
	const std::vector<SrvFeed::PlotRecord> flat = Plots(kFlat), huge = Plots(kHuge);
	const uint32_t fw = (uint32_t)kFlat.w, fh = (uint32_t)kFlat.h, hw = (uint32_t)kHuge.w, hh = (uint32_t)kHuge.h;
	// the first load: no terrain, a terrain without a load, then its journal
	lt::Journal none;
	CHECK(!s.step(nullptr, flat, fw, fh, 0, &line) && line.empty() && s.edges().empty());
	CHECK(!s.step(&none, flat, fw, fh, 9000, &line) && line.empty() && s.edges().empty());
	const lt::Journal j1 = JournalOf(kFlat, 1);
	CHECK(s.step(&j1, flat, fw, fh, 9500, &line) && !line.empty() && s.loadSeq() == 1);
	printf("  %s\n", line.c_str());
	const std::vector<mm::ShoreEdge> e1 = EdgesOf(j1);
	CHECK(Same(s.edges(), e1) && !e1.empty());
	CHECK(!s.step(&j1, flat, fw, fh, 9516, &line) && line.empty());
	// land that turns to water in play does not move the load's lines
	std::vector<SrvFeed::PlotRecord> later = flat;
	later[0].terrain = 5;
	CHECK(!s.step(&j1, later, fw, fh, 9532, &line) && Same(s.edges(), e1));
	// a second game on another map: the old journal is still there under the load screen
	CHECK(s.loadBegin() && s.edges().empty());
	CHECK(!s.step(&j1, huge, hw, hh, 20000, &line) && s.edges().empty() && line.empty());
	const lt::Journal j2 = JournalOf(kHuge, 2);
	CHECK(s.step(&j2, huge, hw, hh, 21000, &line) && Same(s.edges(), EdgesOf(j2)) && s.loadSeq() == 2);
	// a second game of the same size on another map, and another seed
	CHECK(s.loadBegin());
	std::vector<SrvFeed::PlotRecord> other = huge;
	other[40 * hw + 60].terrain = other[40 * hw + 60].terrain == 1 ? (int8_t)5 : (int8_t)1;
	CHECK(!s.step(&j2, other, hw, hh, 30000, &line) && s.edges().empty());
	lt::Journal j3 = JournalOf(kHuge, 3);
	j3.baseline = other;
	j3.mapSeed = 12345;
	CHECK(s.step(&j3, other, hw, hh, 31000, &line) && Same(s.edges(), EdgesOf(j3)) && !Same(s.edges(), EdgesOf(j2)));
	// the same save loaded again: the old journal's coast is this map's, then the new journal's
	CHECK(s.loadBegin());
	CHECK(s.step(&j3, other, hw, hh, 40000, &line) && Same(s.edges(), EdgesOf(j3)));
	lt::Journal j4 = j3;
	j4.loadSeq = 4;
	CHECK(s.step(&j4, other, hw, hh, 41000, &line) && Same(s.edges(), EdgesOf(j4)) && s.loadSeq() == 4);
	// a load whose terrain failed after a good one: nothing of the good one stays
	s.loadBegin();
	lt::Journal j5;
	j5.loadSeq = 5;
	CHECK(!s.step(&j5, other, hw, hh, 50000, &line) && !line.empty() && s.edges().empty());
	// a terrain that never comes: one line after 10 s, none before
	s.loadBegin();
	int lines = 0, early = 0;
	for(int t = 0; t < 2000; ++t)
	{
		CHECK(!s.step(nullptr, other, hw, hh, 60000.0 + 16 * t, &line));
		lines += !line.empty();
		early += !line.empty() && 16 * t < 10000;
	}
	CHECK(lines == 1 && early == 0);
	// switched off: nothing kept; on again in the same load: the journal in force
	CHECK(s.step(&j4, other, hw, hh, 99000, &line));
	CHECK(s.off() && s.edges().empty() && s.edges().capacity() == 0);
	CHECK(s.step(&j4, later.size() == other.size() ? later : other, hw, hh, 99100, &line) && Same(s.edges(), EdgesOf(j4)));
}

// The live terrain's own journal is the last load's.
void TestLiveTerrainJournal()
{
	lt::LiveTerrain::Config c;
	c.threaded = false;
	c.factory = []() { return std::unique_ptr<lt::RegionProducer>(); };
	lt::LiveTerrain t(c);
	CHECK(t.journal().loadSeq == 0 && !t.journal().open);
	std::string line;
	MinimapShore s;
	uint32_t seq = 10;
	const CoastMap* const order[3] = {&kFlat, &kHuge, &kRing};
	for(const CoastMap* m : order)
	{
		lt::LoadIn in;
		in.loadSeq = ++seq;
		in.constants = Constants(m->w, m->h, m->wrap);
		in.table.W = (uint32_t)m->w;
		in.table.H = (uint32_t)m->h;
		in.haveMapSeed = true;
		in.mapSeed = m->seed;
		in.riverBand = in.landWater = false;
		s.loadBegin();
		const std::vector<SrvFeed::PlotRecord> plots = Plots(*m);
		in.table.plots.resize(plots.size());
		t.onField(std::move(in), plots);
		CHECK(t.journal().loadSeq == seq && t.journal().open);
		CHECK(s.step(&t.journal(), plots, (uint32_t)m->w, (uint32_t)m->h, 0, &line) && s.loadSeq() == seq);
		CHECK(Same(s.edges(), EdgesOf(JournalOf(*m, seq))));
	}
	t.onFieldUnavailable(++seq, "a test");
	s.loadBegin();
	CHECK(!s.step(&t.journal(), Plots(kRing), (uint32_t)kRing.w, (uint32_t)kRing.h, 0, &line) && !line.empty() && s.edges().empty());
}

// Condition 1: with the pass off (ServerMinimap = 0, what players have) the terrain is not even remembered.
void TestOff()
{
	lt::LiveTerrain::Config c;
	c.threaded = false;
	lt::LiveTerrain t(c);
	srvrender::MinimapPass p;
	CHECK(!p.on());
	p.shoreline(&t);
	CHECK(!p.shorelinePending());
	p.configure(true, L"");
	p.shoreline(&t);
	CHECK(p.shorelinePending());
	p.setLive(false, L"", nullptr);
	CHECK(!p.shorelinePending());
	p.shoreline(&t);
	CHECK(!p.shorelinePending());
}
}  // namespace

int wmain(int argc, wchar_t** argv)
{
	if(argc != 3 || wcscmp(argv[1], L"--work"))
	{
		printf("usage: minimap_shoreline_test --work DIR\n");
		return 2;
	}
	TestRecordedPictures();
	TestBrokenJournals();
	TestLoads();
	TestLiveTerrainJournal();
	TestOff();
	printf("RESULT: %d passed, %d failed, 0 skipped\n", g_pass, g_fail);
	return g_fail ? 1 : 0;
}
