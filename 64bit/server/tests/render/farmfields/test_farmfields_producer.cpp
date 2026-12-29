// test_farmfields_producer.cpp - the farm producer of server.exe's renderer (server/src/render/srv_farmfields.cpp, epic
// 0528, ticket 4852). Written 2026-11-18 for this repository (GPL-3.0-or-later). Model: server/tests/render/forest/.
//
// CPU only (no device, no install, no EXE): a fake plot table (FowPlotTable), batches made here, farm_types.xml's shape
// set by hand (or read from a folder the case writes), the ids set or published through srv_farm_ids.h. Cases: the worker
// (busy, settle, a change in play from the cached block graphs, not threaded), the id-wait LOUD line, the ids by art
// define, the revealed-farm rule and its fallbacks, the seed fallback, the composition through Scene (forest(farm(tap))
// with the tap's farm records dropped or kept), the bundle round trip (the span text recorded, restored in a second
// producer: byte-equal decals) and its size, and a negative per error path. Ticket 0653: the farm buildings' list (one
// record per farm, the same step as the fields, built / pillaged / repaired / removed / era / owner, a new load's empty
// list, the worker's step, the rows' LOUD lines, the height hook, a restored span input).
// Ticket 0657: the points for the EXE's placer (vp_farm_points.h): PRODUCING at a load, DONE with one sorted entry per
// record in the world frame, a removal, a new frame, a second load, no DONE without a frame, the named section.
// Ticket 5175 ([Extras] FixFieldsOverRoads, fork #45): fields_under_routes, the fields' priority cap through Scene on the
// tap's set (ServerFarmFields 0) and on the server's own fields (1): a Crops_Asia field at 0.8 draws after a 0.7 route
// with the key off and before it with the key on; the other fields, the tracks, a pass-1 decal and other decals unchanged.
// Output: one line per case, `CASE <name> PASS|FAIL <detail>`; exit code = the number of failed cases, 2 on usage.
//
//   test_farmfields_producer.exe [case ...]      (no argument: every case)
#include "srv_farmfields.h"
#include "srv_farm_ids.h"
#include "feed/srv_feed_server.h"   // SrvFeed::EmptyRecord
#include "srv_render_common.h"
#include "srv_render_scene.h"
#include "srv_options.h"
#include "c5r/farmfields/farmfields.h"
#include "c5r/farmfields/layout.h"
#include "c5r/farmfields/buildings.h"     // ticket 0653
#include "c5r/heightfield/heightfield.h"  // ticket 0653: the height hook
#include "srv_scene_bundle.h"
#include "vp_farm_points.h"        // ticket 0657: the points for the EXE's placer
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <memory>
#include <map>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

// server.exe's SrvOptions() (server/src/srv_options.cpp) for the render units: every option at its default
static Vp64Opt::Options g_options;
const Vp64Opt::Options& SrvOptions() { return g_options; }

using namespace srvrender;
namespace cff = c5r::farmfields;

namespace {

std::vector<std::string> g_log;
void HostLog(const char* line) { g_log.push_back(line); }
int CountLog(const char* needle)
{
	int n = 0;
	for(const auto& l : g_log)
		if(l.find(needle) != std::string::npos)
			n++;
	return n;
}
#define CHECK(c, msg)        \
	do                       \
	{                        \
		if(!(c))             \
		{                    \
			why = (msg);     \
			return false;    \
		}                    \
	} while(0)

const uint32_t kW = 16, kH = 12;   // the table (DLL map) in plots
const int kFarm = 3, kWheat = 7;

struct FakeTable : FowPlotTable
{
	std::vector<SrvFeed::PlotRecord> rec;
	uint32_t gen = 1;
	void copy(std::vector<SrvFeed::PlotRecord>& out, uint32_t& g, uint32_t& w, uint32_t& h) override
	{
		out = rec;
		g = gen;
		w = kW;
		h = kH;
	}
};

SrvFeed::PlotRecord Plain(uint8_t terrain = 1)
{
	SrvFeed::PlotRecord r = SrvFeed::EmptyRecord();
	r.terrain = (int8_t)terrain;
	r.plotType = 2;
	r.feature = -1;
	r.improvement = -1;
	r.fow = 3;
	r.known = 3;
	return r;
}

// Every third plot a farm (Europe), laid out for the active team (known bit 1).
std::vector<SrvFeed::PlotRecord> Farmland()
{
	std::vector<SrvFeed::PlotRecord> v(kW * kH, Plain());
	for(uint32_t y = 0; y < kH; ++y)
		for(uint32_t x = 0; x < kW; ++x)
			if((x + 2 * y) % 3 == 0)
			{
				SrvFeed::PlotRecord& r = v[y * kW + x];
				r.improvement = kFarm;
				r.improvementState = 2;
				r.artType = 4;
			}
	return v;
}

cff::FarmTypes VpTypes()
{
	cff::FarmTypes t;
	const uint32_t n[cff::kCategoryCount] = {8, 8, 1, 1, 8, 1, 1, 1};
	for(uint32_t c = 0; c < cff::kCategoryCount; ++c)
		t.hasSpec[c].assign(n[c], 0);
	return t;
}

const float kWorld[4] = {0.0f, 0.0f, 64.0f * kW - 1.0f, 64.0f * (kH + 4) - 1.0f};

// A producer on a fake table with the ids and types set: `table` keeps a pointer to change the records.
std::unique_ptr<FarmFieldsProducer> Make(FakeTable** table, bool threaded = true, std::vector<SrvFeed::PlotRecord> rec = Farmland())
{
	FakeTable* t = new FakeTable();
	t->rec = std::move(rec);
	*table = t;
	std::unique_ptr<FarmFieldsProducer> p(new FarmFieldsProducer(std::unique_ptr<FowPlotTable>(t)));
	FarmFieldsOptions o;
	o.useFeedIds = false;
	o.pillageAtOnce = 1;   // 0891: the cases before 0891 test the fields following the state; CaseFieldLookLatch the stock rule
	o.threaded = threaded;
	p->setOptions(o);
	p->setFarmImprovementId(kFarm);
	p->setWheatResourceId(kWheat);
	p->setFarmTypes(VpTypes());
	return p;
}

uint64_t Hash(const cff::FarmDecals& d)
{
	uint64_t h = 0xcbf29ce484222325ull;
	auto add = [&](const void* p, size_t n) {
		const uint8_t* b = (const uint8_t*)p;
		for(size_t i = 0; i < n; ++i)
		{
			h ^= b[i];
			h *= 0x100000001b3ull;
		}
	};
	if(!d.decals.empty())
		add(d.decals.data(), d.decals.size() * sizeof(c5r::decal::Decal));
	if(!d.vertices.empty())
		add(d.vertices.data(), d.vertices.size() * sizeof(c5r::decal::DecalVertex));
	for(const std::string& s : d.textures)
		add(s.c_str(), s.size() + 1);
	return h;
}

SrvFeed::Batch ChangedBatch(uint32_t plot, uint32_t gen = 1)
{
	SrvFeed::Batch b;
	b.snapshotGen = gen;
	b.width = kW;
	b.height = kH;
	b.changedPlots.push_back(plot);
	return b;
}

// ---- cases ----

bool CaseSettleBusy(std::string& why)
{
	FakeTable* t = nullptr;
	auto p = Make(&t);
	p->setGameSeed(4242);
	p->setWorld(kWorld, 1);
	CHECK(!p->refresh(), "the first refresh only hands the job to the worker");
	CHECK(p->busy() || !p->producer().decals().empty(), "neither busy nor done after the hand-over");
	CHECK(p->settle(20000), "the worker did not settle within 20 s");
	CHECK(!p->busy(), "busy after settle");
	CHECK(!p->producer().decals().empty(), "no decals after the first production");
	CHECK(p->productions == 1 && p->lastMisses > 0, "productions " + std::to_string(p->productions) + ", blocks laid out " +
	                                                     std::to_string(p->lastMisses));
	std::vector<DecalChange> ch;
	CHECK(p->takeDecalChanges(ch) && ch.size() == 1 && ch[0].generation == kFarmDecalGenBase + 1 && !ch[0].rects.empty(),
	      "the first production's change");
	const uint64_t v1 = p->version();
	// a farm pillaged in play: the table changes, a batch names the plot; the change comes from the cached block graphs
	t->rec[0].improvementState = 3;
	CHECK(p->onBatch(ChangedBatch(0)), "onBatch did not see the farm plots change");
	p->refresh();
	CHECK(p->settle(20000), "no settle after the change");
	CHECK(p->version() > v1 && p->lastMisses == 0, "the change: version " + std::to_string(p->version()) + ", blocks laid out " +
	                                                    std::to_string(p->lastMisses) + " (expected 0: cached)");
	ch.clear();
	CHECK(p->takeDecalChanges(ch) && ch.size() == 1 && ch[0].generation == kFarmDecalGenBase + 2, "the change's DecalChange");
	// a batch that changes nothing of the farms: no production
	t->rec[1].feature = 5;
	CHECK(!p->onBatch(ChangedBatch(1)), "a non-farm change counted as a farm change");
	why = "productions " + std::to_string(p->productions) + ", " + std::to_string(p->producer().decals().decals.size()) + " decals, change " +
	      std::to_string(p->lastProduceMs) + " ms";
	return true;
}

bool CaseNotThreaded(std::string& why)
{
	FakeTable* t = nullptr;
	auto p = Make(&t, false);
	p->setGameSeed(4242);
	p->setWorld(kWorld, 1);
	CHECK(p->refresh(), "not threaded: the first refresh produces in place");
	CHECK(!p->busy(), "not threaded: busy");
	// the same input threaded gives the same bytes
	FakeTable* t2 = nullptr;
	auto q = Make(&t2, true);
	q->setGameSeed(4242);
	q->setWorld(kWorld, 1);
	q->refresh();
	CHECK(q->settle(20000), "threaded: no settle");
	CHECK(Hash(p->producer().decals()) == Hash(q->producer().decals()), "threaded and not threaded differ");
	why = std::to_string(p->producer().decals().decals.size()) + " decals both ways";
	return true;
}

bool CaseIdsWaitLoud(std::string& why)
{
	FakeTable* t = nullptr;
	auto p = Make(&t, false);
	p->setFarmImprovementId(-1);
	FarmFieldsOptions o;
	o.useFeedIds = false;
	o.pillageAtOnce = 1;   // 0891: the cases before 0891 test the fields following the state; CaseFieldLookLatch the stock rule
	o.threaded = false;
	o.idsWaitMs = 50;
	p->setOptions(o);
	g_log.clear();
	p->setWorld(kWorld, 1);
	p->refresh();
	CHECK(!p->idsMissing, "LOUD before the wait ran out");
	Sleep(120);
	p->refresh();
	p->refresh();
	CHECK(p->idsMissing && CountLog("LOUD: farmfields: render_farmfields=1 but no farm improvement id") == 1, "the LOUD line, once");
	// without an id the tap's set is handed on as it is
	auto tap = std::make_shared<c5r::decal::DecalSet>();
	tap->worldRect[2] = kWorld[2];
	tap->worldRect[3] = kWorld[3];
	const std::shared_ptr<const c5r::decal::DecalSet> ts = tap;
	CHECK(p->composeDecals(ts) == ts && p->composesWithoutId == 1, "compose without an id is not the tap's set");
	why = "one LOUD line after 50 ms";
	return true;
}

bool CaseIdsByName(std::string& why)
{
	FarmIdsReset();
	FarmImprovementTagSeen(9, "ART_DEF_IMPROVEMENT_PLANTATION");
	FarmImprovementTagSeen(kFarm, "ART_DEF_IMPROVEMENT_FARM");
	FarmImprovementTagSeen(11, "ART_DEF_IMPROVEMENT_FARM");   // a second type with the tag: the lowest id stays
	WheatResourceTagSeen(kWheat, "ART_DEF_RESOURCE_WHEAT");
	WheatResourceTagSeen(-1, "ART_DEF_RESOURCE_WHEAT");
	FarmImprovementTagSeen(4, nullptr);
	FarmIds ids = FarmIdsNow();
	CHECK(ids.farm == kFarm && ids.wheat == kWheat && !ids.resolved, "the ids before resolve");
	FarmIdsResolved();
	ids = FarmIdsNow();
	CHECK(ids.resolved, "not resolved");
	// the producer polls them (useFeedIds), and wheat reaches the farms through the resource
	std::vector<SrvFeed::PlotRecord> rec = Farmland();
	rec[0].resource = kWheat;
	FakeTable* t = nullptr;
	auto p = Make(&t, false, rec);
	p->setFarmImprovementId(-1);
	p->setWheatResourceId(-1);
	FarmFieldsOptions o;
	o.threaded = false;   // useFeedIds on
	p->setOptions(o);
	p->setWorld(kWorld, 1);
	p->refresh();
	CHECK(!p->input().plots.empty() && p->input().plots[0].wheat, "the polled ids did not reach the farm plots");
	FarmIdsReset();
	CHECK(!FarmIdsNow().resolved && FarmIdsNow().farm == -1, "reset");
	why = std::to_string(p->input().plots.size()) + " farms, the first on wheat";
	return true;
}

bool CaseRevealedRule(std::string& why)
{
	std::vector<SrvFeed::PlotRecord> rec(kW * kH, Plain());
	for(auto& r : rec)
	{
		r.improvement = kFarm;
		r.known = 1;   // getter fields only
		r.fow = 0;
	}
	std::vector<cff::FarmPlot> out;
	// (a) no plot laid out, no fog read: every farm counts
	CHECK(FarmPlotsFromTable(rec, kW, kH, kFarm, true, out) && out.size() == kW * kH, "no layout, no fog: every plot");
	// (b) fog read: the revealed ones
	rec[5].fow = 1;
	rec[6].fow = 3;
	CHECK(FarmPlotsFromTable(rec, kW, kH, kFarm, true, out) && out.size() == 2, "fog only: the 2 revealed");
	// (c) a layout seen anywhere: only plots with known bit 1 (their improvement is the revealed one)
	rec[7].known = 3;
	CHECK(FarmPlotsFromTable(rec, kW, kH, kFarm, true, out) && out.size() == 1 && out[0].x == 7, "layout: the 1 laid out");
	rec[8].known = 3;
	rec[8].improvement = 4;   // laid out, revealed as another improvement
	CHECK(FarmPlotsFromTable(rec, kW, kH, kFarm, true, out) && out.size() == 1, "a revealed non-farm counted");
	// revealedOnly off: every true farm
	CHECK(FarmPlotsFromTable(rec, kW, kH, kFarm, false, out) && out.size() == kW * kH - 1, "revealedOnly off");
	// states: half-built, pillaged by state or flag, art type out of range
	rec[7].improvementState = 1;
	CHECK(FarmPlotsFromTable(rec, kW, kH, kFarm, true, out) && out[0].state == cff::FarmState::HalfBuilt, "half-built");
	rec[7].improvementState = 2;
	rec[7].flags = 2;
	CHECK(FarmPlotsFromTable(rec, kW, kH, kFarm, true, out) && out[0].state == cff::FarmState::Pillaged, "pillaged by the flag");
	// negatives: a table of the wrong size, no size
	CHECK(!FarmPlotsFromTable(rec, kW, kH + 1, kFarm, true, out) && out.empty(), "a table of the wrong size accepted");
	CHECK(!FarmPlotsFromTable(rec, 0, 0, kFarm, true, out) && out.empty(), "a table without size accepted");
	why = "layout bit, fog bit, every plot, and the states";
	return true;
}

bool CaseSeedFallback(std::string& why)
{
	FakeTable* t = nullptr;
	auto p = Make(&t, false);
	p->setGameSeed(0);
	p->setWorld(kWorld, 1);
	p->refresh();
	const uint32_t st = StaticPlotSeed(t->rec);
	CHECK(st != 0 && p->producer().input().gameSeed == st, "mapSeed 0: the static plot seed");
	// another map's plots give another seed; the same plots the same
	std::vector<SrvFeed::PlotRecord> other = t->rec;
	other[3].terrain = 5;
	CHECK(StaticPlotSeed(other) != st && StaticPlotSeed(t->rec) == st, "the static seed does not follow the plots");
	// a feature changed in play does not move the seed of the load
	t->rec[2].feature = 5;
	p->onBatch(ChangedBatch(2));
	t->rec[0].improvementState = 3;
	p->onBatch(ChangedBatch(0));
	p->refresh();
	CHECK(p->producer().input().gameSeed == st, "the seed moved inside the load");
	// a map seed wins
	p->setGameSeed(99);
	p->refresh();
	CHECK(p->producer().input().gameSeed == 99, "mapSeed 99 not used");
	why = "static seed " + std::to_string(st);
	return true;
}

std::shared_ptr<c5r::decal::DecalSet> TapWithFarms()
{
	auto tap = std::make_shared<c5r::decal::DecalSet>();
	tap->generation = 5;
	tap->worldRect[2] = kWorld[2];
	tap->worldRect[3] = kWorld[3];
	tap->textures = {"ground.dds", "@farm_types.xml/Crops_Europe/0/albedo", "blank_texture.dds"};
	auto add = [&](float x0, float prio, uint32_t t0, uint32_t t1) {
		c5r::decal::Decal d;
		d.rect[0] = x0;
		d.rect[1] = 200;
		d.rect[2] = x0 + 10;
		d.rect[3] = 210;
		d.priority = prio;
		d.texture[0] = t0;
		d.texture[1] = t1;
		d.texture[2] = 2;
		d.firstVertex = (uint32_t)tap->vertices.size();
		d.vertexCount = 3;
		d.listOrder = (uint32_t)tap->decals.size();
		tap->vertices.resize(tap->vertices.size() + 3, c5r::decal::DecalVertex{0, 0, 0, 0});
		tap->decals.push_back(d);
	};
	add(100, 0.0f, 0, 0);                                                   // a ground
	add(120, 0.5f, 1, 1);                                                   // an EXE farm field
	add(140, 0.6f, c5r::decal::kNoTexture, c5r::decal::kNoTexture);         // an EXE farm track
	c5r::decal::buildIndex(*tap);
	return tap;
}

bool CaseComposeThroughScene(std::string& why)
{
	FakeTable* t = nullptr;
	auto p = Make(&t, false);
	p->setGameSeed(7);
	p->setWorld(kWorld, 1);
	p->refresh();
	const size_t farmDecals = p->producer().decals().decals.size();
	CHECK(farmDecals > 0, "no farm decals");
	Scene scene;
	scene.setFarm(std::move(p));
	const std::shared_ptr<const c5r::decal::DecalSet> tap = TapWithFarms();
	auto out = scene.decalsFor(tap);
	CHECK(out && out != tap, "the scene handed on the tap's set");
	CHECK(out->decals.size() == 1 + farmDecals, "the composed set holds " + std::to_string(out->decals.size()) + " decals, expected " +
	                                                std::to_string(1 + farmDecals) + " (the ground and the server's farms)");
	CHECK(cff::tapFarmCount(*out).fields + cff::tapFarmCount(*out).tracks == farmDecals, "the composed set's farm records are not the server's");
	CHECK(scene.decalsFor(tap) == out, "the composition is not cached per tap set");
	CHECK(scene.decalsFor(nullptr) == nullptr, "a null tap set");
	// keep_tap: a tap set with farm records is handed on as it is (the forest's rule)
	FarmFieldsOptions o;
	o.useFeedIds = false;
	o.pillageAtOnce = 1;   // 0891: the cases before 0891 test the fields following the state; CaseFieldLookLatch the stock rule
	o.threaded = false;
	o.removeTapFarm = false;
	scene.farm()->setOptions(o);
	CHECK(scene.decalsFor(tap) == tap && scene.farm()->tapRefusals == 1, "keep_tap: not the tap's set");
	why = std::to_string(out->decals.size()) + " decals composed";
	return true;
}

bool CaseBundleRoundTrip(std::string& why)
{
	// live: a production on the worker, its span text
	FakeTable* t = nullptr;
	auto live = Make(&t);
	live->setGameSeed(0);   // the static seed path, recorded as the seed in force
	live->setWorld(kWorld, 3);
	live->refresh();
	CHECK(live->settle(20000), "live: no settle");
	std::string text, w;
	CHECK(live->spanState(text, w), "live: no span state: " + w);
	CHECK(text.compare(0, 4, "fv1 ") == 0, "the span text's form");
	// replay: a producer without a table restores it, reads its own types, and produces the same bytes
	auto replay = std::unique_ptr<FarmFieldsProducer>(new FarmFieldsProducer(std::unique_ptr<FowPlotTable>(new FakeTable())));
	FarmFieldsOptions o;
	o.threaded = true;
	replay->setOptions(o);
	CHECK(replay->restoreSpanInput(text, w), "restore refused: " + w);
	replay->setFarmTypes(VpTypes());
	replay->setGameSeed(12345);   // the player's field: the recorded seed stands
	const float otherWorld[4] = {0, 0, 10, 10};
	replay->setWorld(otherWorld, 1);   // the recorded world stands
	SrvFeed::Batch b = ChangedBatch(0, 9);
	CHECK(!replay->onBatch(b), "a restored producer read a table");
	replay->refresh();
	CHECK(replay->settle(20000), "replay: no settle");
	const cff::FarmDecals& a = live->producer().decals();
	const cff::FarmDecals& r = replay->producer().decals();
	CHECK(a.decals.size() == r.decals.size() && Hash(a) == Hash(r), "replay differs: " + std::to_string(r.decals.size()) + " decals against " +
	                                                                    std::to_string(a.decals.size()));
	std::string again;
	CHECK(replay->spanState(again, w) && again == text, "the replay's span text differs");
	why = std::to_string(a.decals.size()) + " decals, hash " + std::to_string(Hash(a)) + ", span text " + std::to_string(text.size()) +
	      " bytes for " + std::to_string(live->producer().input().plots.size()) + " farms";
	return true;
}

// ---- a real bundle on disk (sb::Writer, CheckBundle, ReadManifest): frames and cameras only, as bundle_format_test's ----
namespace sb = scenebundle;

std::wstring TempBundle(const char* name)
{
	wchar_t tmp[MAX_PATH];
	GetTempPathW(MAX_PATH, tmp);
	std::wstring d = std::wstring(tmp) + L"c5_4852_" + std::to_wstring(GetCurrentProcessId()) + L"_";
	for(const char* p = name; *p; ++p)
		d += (wchar_t)*p;
	return d;
}

bool WriteBundle(const std::wstring& dir, const std::map<std::string, std::string>& rc, std::string& why)
{
	sb::Writer w;
	bool ok = w.open(dir).ok();
	ok = ok && w.appendStart("frames.bin", sb::MemberKind::Frames).ok() && w.appendStart("cameras.bin", sb::MemberKind::CameraBlocks).ok();
	for(int k = 0; k < 3; ++k)
	{
		sb::FrameRecord r;
		memset(&r, 0, sizeof(r));
		r.frameId = 100 + k;
		r.loopIter = 6 + (uint64_t)k;
		r.nowMs = 5000.0 + 16.6 * k;
		r.width = 8;
		r.height = 4;
		VPShellCamera c;
		memset(&c, 0, sizeof(c));
		c.status = 1;
		c.presentCount = 1000 + k;
		c.frameStamp = 100 + k;
		c.numViews = 1;
		c.vpW = c.bbW = 8;
		c.vpH = c.bbH = 4;
		c.gridSeq = 3;
		c.wrapPeriod = 127;
		c.sx = 1;
		c.sy = 0.866f;
		c.samplesX = 128;
		c.samplesY = 192;
		ok = ok && w.append("frames.bin", &r, sizeof(r)).ok() && w.append("cameras.bin", &c, sizeof(c)).ok();
	}
	sb::Manifest m;
	m.bundleId = "SYNTH-4852_20261118-000000_test";
	m.created = "2026-11-18T00:00:00-05:00";
	m.recorderKeys["render_test_record"] = "x";
	m.recorderKeys["render_test_record_frames"] = "3";
	m.serverExeSha256 = std::string(64, 'a');
	m.repoCommit = std::string(40, 'e');
	m.buildConfig = "release";
	m.pins["dll_lock.dll_sha256"] = std::string(64, 'b');
	m.pins["server_sha256"] = std::string(64, 'c');
	m.saveName = "SYNTH";
	m.saveSha256 = std::string(64, 'd');
	m.mapW = kW;
	m.mapH = kH;
	m.turn = 9;
	m.loadSeq = 1;
	m.vt = "absent";
	m.install = "C:/nowhere";
	m.machine = "test";
	m.adapterLuid = "00000000-0000abcd";
	m.adapterDescription = "Synthetic";
	m.adapterDriver = "1.2.3";
	m.renderConfig["render_pass"] = "-1";
	m.renderConfig["render_tiles"] = "bake";
	for(const auto& kv : rc)
		m.renderConfig[kv.first] = kv.second;
	m.versionNotes.push_back("gap: bake-cache tap left out (render_tiles=bake)");
	m.firstFrameId = 100;
	m.frameCount = 3;
	if(!ok || !w.finish(m).ok())
		return why = "the bundle was not written", false;
	sb::CheckResult r;
	if(!sb::CheckBundle(dir, &r).ok())
		return why = "CheckBundle refused the bundle: " + r.line(), false;
	return true;
}

// The bundle a farm-producing server records, played back by the player's rules (render_farmfields=1: the state from the
// manifest read off disk, restored into a producer that is not threaded and has no table, as sceneshot's): exactly the
// recorded producer output (count and hash of the records).
bool CaseBundlePlaybackEqualsRecorded(std::string& why)
{
	FakeTable* t = nullptr;
	auto live = Make(&t);
	live->setGameSeed(0);
	live->setWorld(kWorld, 3);
	live->refresh();
	CHECK(live->settle(20000), "live: no settle");
	std::string text, w;
	CHECK(live->spanState(text, w), "live: no span state: " + w);
	const std::wstring dir = TempBundle("playback");
	std::map<std::string, std::string> rc;
	rc["render_farmfields"] = "1";
	rc["render_farmfields_state"] = text;
	std::string ww;
	CHECK(WriteBundle(dir, rc, ww), ww);
	sb::Manifest m;
	sb::CheckResult r;
	CHECK(sb::ReadManifest(dir, &m, &r).ok(), "manifest not read back: " + r.line());
	CHECK(m.renderConfig["render_farmfields"] == "1" && m.renderConfig["render_farmfields_state"] == text, "the keys did not survive");
	// the player: not threaded, no table, the state restored, farm_types.xml from its install (here: the same shape)
	auto player = std::unique_ptr<FarmFieldsProducer>(new FarmFieldsProducer(std::unique_ptr<FowPlotTable>(new FakeTable())));
	FarmFieldsOptions o;
	o.threaded = false;
	player->setOptions(o);
	player->setFarmTypes(VpTypes());
	CHECK(player->restoreSpanInput(m.renderConfig["render_farmfields_state"], w), "restore refused: " + w);
	player->setWorld(kWorld, 1);
	player->refresh();
	const cff::FarmDecals& a = live->producer().decals();
	const cff::FarmDecals& b = player->producer().decals();
	CHECK(!a.decals.empty() && a.decals.size() == b.decals.size() && Hash(a) == Hash(b),
	      "played back " + std::to_string(b.decals.size()) + " decals (hash " + std::to_string(Hash(b)) + ") against recorded " +
	          std::to_string(a.decals.size()) + " (hash " + std::to_string(Hash(a)) + ")");
	why = "recorded = played back: " + std::to_string(a.decals.size()) + " records, hash " + std::to_string(Hash(a)) + "; state " +
	      std::to_string(text.size()) + " bytes";
	return true;
}

// An older player knows no farm keys: the same bundle loads (the checker refuses no render_config key it does not know,
// and the manifest's other content is unchanged), and with render_farmfields off (what an older player's options give) the
// scene hands the residency the tap's set as it is: the tap's own farm fields.
bool CaseOlderPlayerLoadsFarmBundle(std::string& why)
{
	const std::wstring dir = TempBundle("older");
	std::map<std::string, std::string> rc;
	rc["render_farmfields"] = "1";
	rc["render_farmfields_state"] = "fv1 seed=1 farm=3 wheat=-1 map=16,12 world=0x0p+0,0x0p+0,0x1.ffcp+9,0x1.ffcp+9 farms=1.1.2.4.0";
	rc["render_farmfields_from_a_later_ticket"] = "x";   // a key this reader does not know: not refused either
	std::string ww;
	CHECK(WriteBundle(dir, rc, ww), ww);
	sb::Manifest m;
	sb::CheckResult r;
	CHECK(sb::ReadManifest(dir, &m, &r).ok() && m.frameCount == 3, "the bundle does not read back: " + r.line());
	Scene older;   // no producer: render_farmfields not known, so off
	const std::shared_ptr<const c5r::decal::DecalSet> tap = TapWithFarms();
	CHECK(older.farm() == nullptr && older.decalsFor(tap) == tap, "without a producer the scene does not hand on the tap's set");
	why = "the farm bundle passes CheckBundle and reads back; the older scene draws the tap's farm fields";
	return true;
}

bool CaseNegatives(std::string& why)
{
	FarmFieldsProducer p(std::unique_ptr<FowPlotTable>(new FakeTable()));
	std::string text, w;
	CHECK(!p.spanState(text, w) && text.empty() && !w.empty(), "a span state without a production");
	const char* bad[] = {"", "xx1 seed=1", "fv2 seed=1 farm=3 wheat=-1 map=16,12 world=0x0p+0,0x0p+0,0x1p+10,0x1p+10 farms=",
	                     "fv1 seed=1 farm=3", "fv1 seed=1 farm=3 wheat=-1 map=16,12 world=0x0p+0,0x0p+0,0x1p+10,0x1p+10 farms=1.1.9.1.0",
	                     "fv1 seed=1 farm=3 wheat=-1 map=16,12 world=0x0p+0,0x0p+0,0x1p+10,0x1p+10 farms=1.1.2.1",
	                     "fv1 seed=1 farm=3 wheat=-1 map=16,12 world=0x0p+0,0x0p+0,0x1p+10,0x1p+10 farms=1.1.2.1.0;",
	                     "fv1 seed=1 farm=3 wheat=-1 map=16,12 world=0x0p+0,0x0p+0,0x1p+10,0x1p+10 farms=40.1.2.1.0",
	                     "fv1 seed=1 farm=3 wheat=-1 map=0,0 world=0x0p+0,0x0p+0,0x1p+10,0x1p+10 farms="};
	for(const char* s : bad)
	{
		w.clear();
		CHECK(!p.restoreSpanInput(s, w) && !w.empty() && !p.restored(), std::string("a bad span text restored: '") + s + "'");
	}
	cff::LayoutInput li;
	int f = 0, wh = 0;
	CHECK(cff::parseSpanText(bad[2], li, f, wh).code == c5r::Err::BadVersion, "fv2 is not BadVersion");
	// farm_types.xml that does not parse, or no install
	cff::FarmTypes ft;
	CHECK(!FarmTypesFromXml("<farm_types><Crops_Africa>", ft, w) && !w.empty(), "an unclosed farm_types.xml parsed");
	// 0891: the variants' priority attributes reach the types through the server's own parser (a file of VP's form,
	// written here: two Africa children at 0.5, one Asia at 0.8, the damage overlay at 0.51, a half-built without one)
	w.clear();
	CHECK(FarmTypesFromXml("<FarmTypes>\n <Crops_Africa>\n  <Crop_01 albedo=\"a1.dds\" heightmap=\"h1.dds\" priority=\"0.5\"/>\n"
	                       "  <Crop_02 albedo=\"a2.dds\" heightmap=\"h2.dds\" priority=\"0.5\"/>\n </Crops_Africa>\n"
	                       " <Crops_Asia>\n  <Crop_01 albedo=\"s.dds\" heightmap=\"sh.dds\" priority=\"0.8\"/>\n </Crops_Asia>\n"
	                       " <Crops_Damage>\n  <Crops_Damage_01 albedo=\"d.dds\" heightmap=\"dh.dds\" priority=\"0.51\"/>\n </Crops_Damage>\n"
	                       " <Crops_Half_Built>\n  <Crop_01 albedo=\"hb.dds\" heightmap=\"hbh.dds\"/>\n </Crops_Half_Built>\n</FarmTypes>\n",
	                       ft, w),
	      "the priority farm_types.xml did not parse: " + w);
	CHECK(ft.children(cff::kAfrica) == 2 && ft.children(cff::kAsia) == 1 && ft.children(cff::kDamage) == 1, "children of the priority file");
	CHECK(ft.priorityOf(cff::kDamage, 0) == 0.51f, "Crops_Damage's priority is not 0.51");
	CHECK(ft.priorityOf(cff::kAsia, 0) == 0.8f, "Crops_Asia's priority is not 0.8");
	CHECK(ft.priorityOf(cff::kAfrica, 1) == 0.5f && ft.priorityOf(cff::kHalfBuilt, 0) == cff::kFieldPriority,
	      "the 0.5 and the default priorities");
	g_log.clear();
	FarmFieldsOptions o;
	o.useFeedIds = false;
	o.pillageAtOnce = 1;   // 0891: the cases before 0891 test the fields following the state; CaseFieldLookLatch the stock rule
	o.threaded = true;
	p.setOptions(o);
	p.loadFarmTypesFrom(L"Z:\\no\\such\\install", std::vector<std::wstring>());
	CHECK(p.settle(20000), "no settle after the types read");
	p.refresh();
	CHECK(CountLog("LOUD: farmfields: farm_types.xml cannot be read") == 1, "no LOUD line for a missing farm_types.xml");
	// a table of the wrong size: counted, LOUD, no farms
	FakeTable* t = nullptr;
	std::vector<SrvFeed::PlotRecord> shortRec = Farmland();
	shortRec.pop_back();
	auto q = Make(&t, false, shortRec);
	q->setWorld(kWorld, 1);
	CHECK(q->tableErrors == 1 && q->input().plots.empty(), "a short table accepted");
	// (a production the invariants refuse is not reachable from the table: the feed stores art types 0..4 and states 1..3,
	// and a restored input passed checkInput; c5r::farmfields' own suite tests that path, render/tests/farmfields)
	why = "9 bad span texts, farm_types.xml, a short table";
	return true;
}

// Ticket 4853 (farm-fields-layout.md 14.2): the fields' footprints (bit 0x01) of the production in force, and through
// CutOverlaySlot in the forest's cut source (a CutTapReader without a control block: its own grid is empty, so every bit it
// reports is the overlay's).
bool CaseFootprintIntoCut(std::string& why)
{
	FakeTable* t = nullptr;
	auto p = Make(&t, false);
	const float ox = 31.5f, oy = 12.25f;
	p->setCutFrame(ox, oy);
	p->setGameSeed(4853);
	p->setWorld(kWorld, 1);
	CHECK(!p->footprint() && p->footprintVersion() == 0, "a footprint before the first production");
	p->refresh();
	CHECK(!p->producer().decals().empty() && p->footprint(), "no footprint with the first production");
	const uint64_t v1 = p->footprintVersion();
	CHECK(v1 == 1 && p->footprints == 1 && p->footprint()->generation() == 1, "footprint version " + std::to_string(v1));
	const size_t fields1 = p->producer().layout().fields.size();
	// the same cells as a footprint built from the layout in force
	cff::FieldFootprint ref;
	CHECK(ref.build(p->producer().layout(), kWorld).ok(), "the reference footprint did not build");
	CHECK(ref.hash() == p->footprint()->hash() && ref.cellsSet() == p->footprint()->cellsSet() && ref.cellsSet() > 0,
	      "the producer's footprint differs from the layout's (" + std::to_string(p->footprint()->cellsSet()) + " / " +
	          std::to_string(ref.cellsSet()) + " cells)");
	// a field's vertex mean in world units (cutCell's frame inverted) reads bit 0x01 through the reader and the slot
	int32_t col = -1, row = -1;
	for(const cff::FieldPolygon& f : p->producer().layout().fields)
	{
		double cx = 0, cy = 0;
		for(size_t k = 0; k < f.corners.size() / 2; ++k)
		{
			cx += f.corners[2 * k];
			cy += f.corners[2 * k + 1];
		}
		cx /= (double)(f.corners.size() / 2);
		cy /= (double)(f.corners.size() / 2);
		if(p->footprint()->cell((int32_t)cx >> 1, (int32_t)cy >> 1))
		{
			col = (int32_t)cx >> 1;
			row = (int32_t)cy >> 1;
			break;
		}
	}
	CHECK(col >= 0, "no field's vertex mean lies in a set cell");
	const float wx = (float)(2 * col + 1) - ox, wy = (float)(2 * row + 1) / c5r::forest::kCutRowScale - oy;
	CutTapReader reader(0xFFFFFFF0u, L"Local\\VPShellCutTap.test4853.none");
	CHECK(reader.bitsAt(wx, wy) == 0 && !CutOverlaySlot().active(), "bits before the overlay");
	const uint64_t g0 = reader.generation();
	CutOverlaySlot().set(p->footprint());
	CHECK(reader.bitsAt(wx, wy) == cff::kFieldFootprintBit && reader.generation() == g0 + 1, "the overlay's bit or generation missing");
	CHECK(reader.bitsAt(-5000.0f, wy) == 0, "a bit outside the world");
	// a pillage keeps the geometry (a Crops_Damage copy): the decals change, the footprint does not
	const uint32_t mid = 6 * kW + 6;   // plot (6, 6): a farm of Farmland() away from the map's edges
	CHECK(t->rec[mid].improvement == kFarm, "plot (6, 6) is not a farm");
	t->rec[mid].improvementState = 3;
	CHECK(p->onBatch(ChangedBatch(mid)), "the pillage not seen");
	p->refresh();
	CHECK(p->productions == 2 && p->footprintVersion() == v1, "a pillage moved the footprint (version " +
	                                                              std::to_string(p->footprintVersion()) + ", productions " +
	                                                              std::to_string(p->productions) + ")");
	// a farm removed: its fields go, the footprint moves
	t->rec[mid].improvement = -1;
	CHECK(p->onBatch(ChangedBatch(mid)), "the removal not seen");
	p->refresh();
	CHECK(p->footprintVersion() == v1 + 1 && p->footprint()->cellsSet() < ref.cellsSet(), "the removal did not shrink the footprint");
	CutOverlaySlot().set(p->footprint());
	CHECK(reader.generation() == g0 + 2, "the second overlay did not move the reader's generation");
	// a new load drops it
	p->setWorld(kWorld, 2);
	CHECK(!p->footprint() && p->footprintVersion() == v1 + 2, "the footprint survived a new load");
	CutOverlaySlot().set(nullptr);
	CHECK(reader.bitsAt(wx, wy) == 0 && !CutOverlaySlot().active(), "the cleared overlay still reports bits");
	char tl[1024];
	p->totalsLine(tl, sizeof(tl));
	CHECK(std::string(tl).find("footprints=2 footprint_err=0") != std::string::npos, std::string("totals: ") + tl);
	why = std::to_string(ref.cellsSet()) + " cells under " + std::to_string(fields1) + " fields at first";
	return true;
}

// ---- ticket 0653: the farm buildings' records ----

cff::FarmRowChoice Rows()
{   // the CP + VP table: three Ancient rows (level 1), three Industrial rows (level 3)
	cff::FarmRowChoice r;
	r.level[1] = {100, 101, 102};
	r.level[3] = {200, 201, 202};
	r.farmHandlerRows = 24;
	return r;
}

// Farmland() with owners: x < 8 player 1, else player 2
std::vector<SrvFeed::PlotRecord> OwnedFarmland()
{
	std::vector<SrvFeed::PlotRecord> v = Farmland();
	for(uint32_t y = 0; y < kH; ++y)
		for(uint32_t x = 0; x < kW; ++x)
			v[y * kW + x].owner = (int8_t)(x < 8 ? 1 : 2);
	return v;
}

// The records a direct placeBuildings gives for the production in force (owners from `rec`).
bool SameAsDirect(const FarmFieldsProducer& p, const std::vector<SrvFeed::PlotRecord>& rec, const cff::FarmRowChoice& rows, std::string& why)
{
	const cff::LayoutInput& in = p.producer().input();
	cff::BuildingFacts f;
	for(int i = 0; i < 64; ++i)
		f.eraOfPlayer[i] = p.ownerEra(i);
	for(const cff::FarmPlot& fp : in.plots)
		f.owner.push_back(rec[fp.y * kW + fp.x].owner);
	std::vector<cff::FarmBuilding> want;
	const c5r::Status st = cff::placeBuildings(in, p.producer().layout(), f, rows, nullptr, want);
	if(!st.ok())
		return why = "direct placeBuildings: " + st.str(), false;
	if(!(p.buildings()->buildings == want))
		return why = "the producer's records differ from a direct placeBuildings", false;
	return true;
}

const cff::FarmBuilding* Rec(const FarmFieldsProducer& p, int32_t x, int32_t y)
{
	for(const cff::FarmBuilding& b : p.buildings()->buildings)
		if(b.x == x && b.y == y)
			return &b;
	return nullptr;
}

bool CaseBuildingsFollowTheFields(std::string& why)
{
	FakeTable* t = nullptr;
	auto p = Make(&t, false, OwnedFarmland());
	FarmFieldsOptions o;
	o.useFeedIds = false;
	o.pillageAtOnce = 1;   // 0891: the cases before 0891 test the fields following the state; CaseFieldLookLatch the stock rule
	o.threaded = false;
	o.useFeedPlayers = false;
	p->setOptions(o);
	const uint64_t g0 = p->buildingsGeneration();
	CHECK(p->buildings() && p->buildings()->buildings.empty() && g0 == 0, "a new producer's list is not empty generation 0");
	p->setGameSeed(4242);
	p->setWorld(kWorld, 1);
	const uint64_t gLoad = p->buildingsGeneration();
	CHECK(gLoad == g0 + 1 && p->buildings()->buildings.empty() && p->buildings()->loadSeq == 1, "the load's first list is not an empty new generation");
	p->setOwnerEra(1, 0);   // Ancient -> level 1
	p->setOwnerEra(2, 5);   // Modern -> level 4 -> the rows of level 3
	p->setFarmRows(Rows());
	CHECK(p->refresh(), "the first production");
	const auto l1 = p->buildings();
	CHECK(l1->generation == gLoad + 1, "the first production made " + std::to_string(l1->generation - gLoad) + " lists (want 1)");
	CHECK(l1->buildings.size() == p->producer().input().plots.size() && !l1->buildings.empty(), "not one record per farm plot");
	CHECK(l1->fieldsVersion == p->version(), "the list names another fields version");
	if(!SameAsDirect(*p, t->rec, Rows(), why))
		return false;
	for(const cff::FarmBuilding& b : l1->buildings)
	{
		CHECK(b.owner == (b.x < 8 ? 1 : 2), "an owner not from the table at " + cff::buildingText(b));
		CHECK(b.rowLevel == (b.x < 8 ? 1 : 3), "a row level not from the owner's era at " + cff::buildingText(b));
		CHECK(!b.hasHeight, "a height without the hook");
	}
	// a farm pillaged: its record changes in the SAME refresh as its fields
	const int32_t mx = 6, my = 6;
	const uint32_t mid = my * kW + mx;
	CHECK(t->rec[mid].improvement == kFarm && Rec(*p, mx, my) && !Rec(*p, mx, my)->pillaged, "plot (6, 6) is no unpillaged farm");
	t->rec[mid].improvementState = 3;
	const uint64_t v1 = p->version(), gb1 = p->buildingsGeneration();
	CHECK(p->onBatch(ChangedBatch(mid)), "the pillage not seen");
	p->refresh();
	CHECK(p->version() > v1 && p->buildingsGeneration() == gb1 + 1, "the pillage: fields version " + std::to_string(p->version() - v1) +
	                                                                     " steps, building generation " +
	                                                                     std::to_string(p->buildingsGeneration() - gb1) + " steps (want both in one refresh)");
	CHECK(Rec(*p, mx, my) && Rec(*p, mx, my)->pillaged, "the record is not pillaged");
	CHECK(l1->buildings.size() == p->buildings()->buildings.size() && l1->generation == gb1, "the earlier list changed after it was handed out");
	// repaired
	t->rec[mid].improvementState = 2;
	p->onBatch(ChangedBatch(mid));
	p->refresh();
	CHECK(p->buildingsGeneration() == gb1 + 2 && !Rec(*p, mx, my)->pillaged, "the repair");
	// removed
	t->rec[mid].improvement = -1;
	p->onBatch(ChangedBatch(mid));
	p->refresh();
	CHECK(p->buildingsGeneration() == gb1 + 3 && !Rec(*p, mx, my) && p->buildings()->buildings.size() == l1->buildings.size() - 1, "the removal");
	// built again: the same record as at first
	t->rec[mid].improvement = kFarm;
	p->onBatch(ChangedBatch(mid));
	p->refresh();
	CHECK(p->buildingsGeneration() == gb1 + 4 && Rec(*p, mx, my), "the farm built again");
	bool same = p->buildings()->buildings == l1->buildings;
	CHECK(same, "built again: the records differ from the first list");
	// nothing of the farms changes: no new list
	t->rec[1].feature = 5;
	p->onBatch(ChangedBatch(1));
	p->refresh();
	p->refresh();
	CHECK(p->buildingsGeneration() == gb1 + 4, "a non-farm change made a new list");
	// an era change: the rows of player 1's farms change (level 1 -> 3), nothing else
	p->setOwnerEra(1, 4);
	p->refresh();
	CHECK(p->buildingsGeneration() == gb1 + 5 && Rec(*p, 0, 0) && Rec(*p, 0, 0)->rowLevel == 3, "the era change");
	// an owner change in the table: the record follows (culture flip of plot (6, 6) to player 2)
	t->rec[mid].owner = 2;
	p->onBatch(ChangedBatch(mid));
	p->refresh();
	CHECK(p->buildingsGeneration() == gb1 + 6 && Rec(*p, mx, my)->owner == 2, "the owner change");
	if(!SameAsDirect(*p, t->rec, Rows(), why))
		return false;
	// a new load starts from an empty list, filled only by that load's production
	const uint64_t gb7 = p->buildingsGeneration();
	p->setWorld(kWorld, 2);
	CHECK(p->buildingsGeneration() == gb7 + 1 && p->buildings()->buildings.empty() && p->buildings()->loadSeq == 2, "the new load's list is not empty");
	CHECK(p->ownerEra(1) == -1, "the eras survived the new load");
	p->refresh();
	CHECK(p->buildingsGeneration() == gb7 + 2 && p->buildings()->buildings.size() == l1->buildings.size() && p->buildings()->loadSeq == 2,
	      "the new load's production");
	char tl[1024];
	p->totalsLine(tl, sizeof(tl));
	CHECK(std::string(tl).find("buildings=") != std::string::npos, std::string("totals: ") + tl);
	why = std::to_string(l1->buildings.size()) + " records; " + std::to_string(p->buildingLists) + " lists";
	return true;
}

bool CaseBuildingsThreaded(std::string& why)
{
	FakeTable* t = nullptr;
	auto p = Make(&t, true, OwnedFarmland());
	FarmFieldsOptions o;
	o.useFeedIds = false;
	o.pillageAtOnce = 1;   // 0891: the cases before 0891 test the fields following the state; CaseFieldLookLatch the stock rule
	o.useFeedPlayers = false;
	p->setOptions(o);
	p->setGameSeed(4242);
	p->setWorld(kWorld, 1);
	p->setFarmRows(Rows());
	const uint64_t g1 = p->buildingsGeneration();
	p->refresh();
	CHECK(p->buildings()->buildings.empty(), "records before the worker's production was put in force");
	CHECK(p->settle(20000), "no settle");
	CHECK(p->buildingsGeneration() == g1 + 1 && !p->buildings()->buildings.empty(), "no records after the worker's production");
	// a pillage: the records change only in the refresh that puts the worker's production in force
	const uint32_t mid = 6 * kW + 6;
	t->rec[mid].improvementState = 3;
	const uint64_t v1 = p->version(), g2 = p->buildingsGeneration();
	p->onBatch(ChangedBatch(mid));
	int steps = 0;
	while(p->version() == v1 && steps < 2000)
	{
		CHECK(p->buildingsGeneration() == g2, "the records changed before the fields");
		p->refresh();
		Sleep(5);
		steps++;
	}
	CHECK(p->version() > v1 && p->buildingsGeneration() == g2 + 1 && Rec(*p, 6, 6)->pillaged, "the pillage's records not in the fields' step");
	why = std::to_string(steps) + " refreshes until the worker's result";
	return true;
}

bool CaseBuildingsRowsAndHeight(std::string& why)
{
	FakeTable* t = nullptr;
	auto p = Make(&t, false, OwnedFarmland());
	FarmFieldsOptions o;
	o.useFeedIds = false;
	o.pillageAtOnce = 1;   // 0891: the cases before 0891 test the fields following the state; CaseFieldLookLatch the stock rule
	o.threaded = false;
	o.useFeedPlayers = true;   // the batch's player rows (the feed itself is empty here)
	p->setOptions(o);
	p->setGameSeed(4242);
	p->setWorld(kWorld, 1);
	// eras from a batch's player rows
	SrvFeed::Batch b;
	b.snapshotGen = 1;
	b.width = kW;
	b.height = kH;
	SrvFeed::PlayerRecord pr = {};
	pr.player = 2;
	pr.era = 4;
	b.players.push_back(pr);
	p->onBatch(b);
	CHECK(p->ownerEra(2) == 4, "the batch's player row did not set the era");
	// rows: two refused rows are two LOUD lines naming them; the same table again writes nothing
	cff::FarmRowChoice r = Rows();
	cff::FarmRowRefusal f1, f2;
	f1.row = 300;
	f1.text = "row 300 (ART_DEF_IMPROVEMENT_FARM / no resource / Era Ancient / X.fxsxml): its model cannot be read (test)";
	f2.row = 301;
	f2.text = "row 301 (ART_DEF_IMPROVEMENT_FARM / no resource / Era Ancient / NULL model): the row names no model";
	r.refused = {f1, f2};
	g_log.clear();
	p->setFarmRows(r);
	CHECK(CountLog("LOUD: farmfields: farm building row 300") == 1 && CountLog("LOUD: farmfields: farm building row 301") == 1,
	      "the refused rows' LOUD lines");
	p->setFarmRows(r);
	CHECK(CountLog("LOUD:") == 2, "the same table wrote again");
	p->refresh();
	CHECK(!p->buildings()->buildings.empty() && p->buildings()->withoutRow == 0, "records without a row with a table");
	// no row at all: one LOUD line, every record row -1 (nothing drawn, no stand-in)
	g_log.clear();
	const uint64_t g = p->buildingsGeneration();
	p->setFarmRows(cff::FarmRowChoice());
	CHECK(CountLog("LOUD: farmfields: no FARM row of ArtDefine_Landmarks can be drawn") == 1, "the no-row LOUD line");
	p->refresh();
	CHECK(p->buildingsGeneration() == g + 1 && !p->buildings()->buildings.empty() &&
	          p->buildings()->withoutRow == p->buildings()->buildings.size(),
	      "records with a row without a table");
	// the height hook: every record gets the field's height at its position
	auto hg = std::make_shared<c5r::heightfield::HeightGrid>();
	hg->mapW = kW;
	hg->mapH = kH + 4;
	hg->samplesX = kW * 64;
	hg->samplesY = (kH + 4) * 64;
	hg->sz = 0.25f;
	hg->h.assign((size_t)hg->samplesX * hg->samplesY, 200);
	p->setHeightField(hg);
	p->refresh();
	CHECK(p->buildingsGeneration() == g + 2 && p->buildings()->withHeight == p->buildings()->buildings.size(), "the height hook");
	const float want = 200.0f / 255.0f * 0.25f;
	for(const cff::FarmBuilding& rb : p->buildings()->buildings)
		CHECK(rb.hasHeight && std::fabs(rb.z - want) < 1e-6f, "a record's height " + std::to_string(rb.z));
	p->setHeightField(nullptr);
	p->refresh();
	CHECK(p->buildings()->withHeight == 0, "the height stayed after the hook was cleared");
	why = std::to_string(p->buildings()->buildings.size()) + " records";
	return true;
}

bool CaseBuildingsRestoredSpan(std::string& why)
{
	// the bundle's player: a restored span input has no table, so no owners: every record era level 1 (said in the contract)
	FakeTable* t = nullptr;
	auto p = Make(&t, false, OwnedFarmland());
	FarmFieldsOptions o;
	o.useFeedIds = false;
	o.pillageAtOnce = 1;   // 0891: the cases before 0891 test the fields following the state; CaseFieldLookLatch the stock rule
	o.threaded = false;
	o.useFeedPlayers = false;
	p->setOptions(o);
	p->setGameSeed(4242);
	p->setWorld(kWorld, 1);
	p->setFarmRows(Rows());
	p->setOwnerEra(2, 5);
	p->refresh();
	std::string text, w;
	CHECK(p->spanState(text, w), "no span text: " + w);
	auto q = std::make_unique<FarmFieldsProducer>(std::unique_ptr<FowPlotTable>(new FakeTable()));
	q->setOptions(o);
	q->setFarmTypes(VpTypes());
	q->setWorld(kWorld, 1);
	CHECK(q->restoreSpanInput(text, w), "restore: " + w);
	q->setFarmRows(Rows());
	q->refresh();
	CHECK(!p->buildings()->buildings.empty() && q->buildings()->buildings.size() == p->buildings()->buildings.size(),
	      "a restored input's record count");
	for(size_t i = 0; i < q->buildings()->buildings.size(); ++i)
	{
		const cff::FarmBuilding& a = p->buildings()->buildings[i];
		const cff::FarmBuilding& b = q->buildings()->buildings[i];
		CHECK(b.owner == -1 && b.eraLevel == 1, "a restored record with an owner");
		CHECK(memcmp(a.pos, b.pos, sizeof(a.pos)) == 0 && a.facing == b.facing && a.pick == b.pick, "a restored record's place differs");
	}
	why = std::to_string(q->buildings()->buildings.size()) + " records, positions equal";
	return true;
}

// Ticket 0657: the points for the EXE's placer (vp_farm_points.h), read back as the farm guard reads them.
struct PointsCopy
{
	VPFarmHeader h;
	std::vector<VPFarmEntry> e;
};
bool ReadPoints(const void* block, PointsCopy& out)
{
	const VPFarmHeader* h = (const VPFarmHeader*)block;
	const uint32_t s1 = h->seq;
	if(!s1 || (s1 & 1))
		return false;
	MemoryBarrier();
	out.h = *h;
	out.e.assign(VPFARM_ENTRIES(block), VPFARM_ENTRIES(block) + (h->count <= VPFARM_CAPACITY ? h->count : 0));
	MemoryBarrier();
	return h->seq == s1;
}

bool CaseBuildingPoints(std::string& why)
{
	FakeTable* t = nullptr;
	auto p = Make(&t, false, OwnedFarmland());
	FarmFieldsOptions o;
	o.useFeedIds = false;
	o.pillageAtOnce = 1;   // 0891: the cases before 0891 test the fields following the state; CaseFieldLookLatch the stock rule
	o.threaded = false;
	o.useFeedPlayers = false;
	p->setOptions(o);
	std::vector<char> block(VPFARM_SECTION_BYTES, 0);
	p->attachPointMemory(block.data());
	PointsCopy c;
	CHECK(ReadPoints(block.data(), c) && c.h.state == VPFARM_PRODUCING && c.h.count == 0, "an attached block is not PRODUCING and empty");
	const float sx = 1.0f, sy = 0.866f, ox = 512.0f, oy = 300.5f;
	p->setPointFrame(sx, sy, ox, oy);
	p->setGameSeed(4242);
	p->setWorld(kWorld, 7);
	CHECK(ReadPoints(block.data(), c) && c.h.magic == VPFARM_MAGIC && c.h.version == VPFARM_VERSION, "no header after the new load");
	CHECK(c.h.loadSeq == 7 && c.h.state == VPFARM_PRODUCING && c.h.count == 0, "the new load is not PRODUCING with 0 entries");
	const uint32_t gen1 = c.h.generation;
	p->setFarmRows(Rows());
	CHECK(p->refresh(), "the first production");
	CHECK(ReadPoints(block.data(), c) && c.h.state == VPFARM_DONE && c.h.loadSeq == 7, "not DONE after the production");
	CHECK(c.h.generation > gen1 && c.h.serverPid == GetCurrentProcessId(), "generation or pid");
	const auto l1 = p->buildings();
	const auto& bl = l1->buildings;
	CHECK(c.h.count == bl.size() && !bl.empty() && c.h.dropped == 0, "one entry per record");
	// sorted by (hexY, hexX), unique; each entry the record's point in the world frame (or the centre kind)
	uint32_t points = 0;
	for(size_t i = 0; i < c.e.size(); ++i)
	{
		if(i)
			CHECK(VPFarmKeyCmp(c.e[i - 1].hexX, c.e[i - 1].hexY, c.e[i].hexX, c.e[i].hexY) < 0, "entries not sorted and unique");
	}
	for(const cff::FarmBuilding& b : bl)
	{
		const int32_t hx = b.x - (b.y - (b.y & 1)) / 2;
		const VPFarmEntry* e = VPFarmFind(c.e.data(), (uint32_t)c.e.size(), hx, b.y);
		CHECK(e != nullptr, "no entry for " + cff::buildingText(b));
		CHECK(e->kind == (b.field >= 0 ? (uint32_t)VPFARM_KIND_POINT : (uint32_t)VPFARM_KIND_CENTRE), "kind of " + cff::buildingText(b));
		CHECK(e->wx == b.pos[0] * sx - ox && e->wy == b.pos[1] * sy - oy, "world point of " + cff::buildingText(b));
		points += e->kind == VPFARM_KIND_POINT ? 1 : 0;
	}
	CHECK(points == c.h.points && points > 0, "the points count");
	CHECK(!VPFarmFind(c.e.data(), (uint32_t)c.e.size(), 9999, 0), "an entry found for a plot that has none");
	// nothing changed: no new publish
	const uint32_t gen2 = c.h.generation;
	p->refresh();
	CHECK(ReadPoints(block.data(), c) && c.h.generation == gen2, "a publish without a change");
	// a farm removed: its entry goes in the same refresh
	const int32_t mx = 6, my = 6;
	const uint32_t mid = my * kW + mx;
	t->rec[mid].improvement = -1;
	p->onBatch(ChangedBatch(mid));
	p->refresh();
	CHECK(ReadPoints(block.data(), c) && c.h.generation > gen2 && c.h.count == bl.size() - 1 && c.h.state == VPFARM_DONE, "the removal's publish");
	CHECK(!VPFarmFind(c.e.data(), (uint32_t)c.e.size(), mx - (my - (my & 1)) / 2, my), "the removed farm's entry stayed");
	// the frame moves the points
	const uint32_t gen3 = c.h.generation;
	p->setPointFrame(sx, sy, ox + 10.0f, oy);
	CHECK(ReadPoints(block.data(), c) && c.h.generation > gen3, "a new frame not published");
	// a new load: PRODUCING with the new loadSeq at once, 0 entries (the guard never takes the old load's points)
	p->setWorld(kWorld, 8);
	CHECK(ReadPoints(block.data(), c) && c.h.loadSeq == 8 && c.h.state == VPFARM_PRODUCING && c.h.count == 0, "the second load");
	p->refresh();
	CHECK(ReadPoints(block.data(), c) && c.h.loadSeq == 8 && c.h.state == VPFARM_DONE && c.h.count > 0, "the second load's DONE");
	// no frame yet on a fresh producer: never DONE (the points' frame is unknown)
	FakeTable* t2 = nullptr;
	auto q = Make(&t2, false, OwnedFarmland());
	q->setOptions(o);
	std::vector<char> block2(VPFARM_SECTION_BYTES, 0);
	q->attachPointMemory(block2.data());
	q->setGameSeed(4242);
	q->setWorld(kWorld, 1);
	q->setFarmRows(Rows());
	q->refresh();
	CHECK(ReadPoints(block2.data(), c) && c.h.state == VPFARM_PRODUCING && c.h.count == 0, "DONE without a frame");
	q->setPointFrame(sx, sy, ox, oy);
	CHECK(ReadPoints(block2.data(), c) && c.h.state == VPFARM_DONE && c.h.count > 0, "the frame's arrival did not publish DONE");
	// the section by name: made, mapped, published; a second handle sees the same bytes
	const std::wstring base = L"Local\\VP0657Test." + std::to_wstring(GetCurrentProcessId());
	q->setPointSection(base);
	HANDLE h = OpenFileMappingW(FILE_MAP_READ, FALSE, (base + VPFARM_SECTION_SUFFIX).c_str());
	CHECK(h != nullptr, "the section was not made");
	const void* v = MapViewOfFile(h, FILE_MAP_READ, 0, 0, VPFARM_SECTION_BYTES);
	CHECK(v != nullptr, "the section could not be mapped");
	PointsCopy viaName;
	const bool okName = ReadPoints(v, viaName);
	UnmapViewOfFile(v);
	CloseHandle(h);
	CHECK(okName && viaName.h.state == VPFARM_DONE && viaName.h.count == c.h.count, "the named section's contents");
	why = std::to_string(bl.size()) + " records, " + std::to_string(points) + " at a field's centroid; " +
	      std::to_string(p->pointPublishes) + " publishes";
	return true;
}

// The Crops_Damage records of the production in force, and of them those whose owner is plot (x, y).
size_t DamageDecals(const FarmFieldsProducer& p, int32_t x = -1, int32_t y = -1)
{
	const cff::FarmDecals& d = p.producer().decals();
	const cff::LayoutInput& in = p.producer().input();
	size_t n = 0;
	for(size_t i = 0; i < d.decals.size(); ++i)
	{
		if(d.track[i] || d.decals[i].texture[0] >= d.textures.size())
			continue;
		if(d.textures[d.decals[i].texture[0]].find("Crops_Damage") == std::string::npos)
			continue;
		if(x >= 0 && !(d.owner[i] < in.plots.size() && in.plots[d.owner[i]].x == x && in.plots[d.owner[i]].y == y))
			continue;
		++n;
	}
	return n;
}

// Ticket 0891 ([Extras] FixPillageAtOnce): with it off (as stock) a farm's fields keep the damage look of the first
// production that held the farm in this load: a farm pillaged before the load's production shows the copies, one
// pillaged later does not (its building does), a repaired one keeps them, a new load makes every farm afresh. With it on
// the fields follow the state at once.
bool CaseFieldLookLatch(std::string& why)
{
	FakeTable* t = nullptr;
	auto p = Make(&t, false);
	FarmFieldsOptions o;
	o.useFeedIds = false;
	o.threaded = false;
	o.useFeedPlayers = false;
	o.pillageAtOnce = 0;
	p->setOptions(o);
	const uint32_t mid = 6 * kW + 6;   // (6, 6): a farm of Farmland() away from the edges
	const uint32_t early = 3 * kW + 3; // (3, 3): another farm, pillaged before the load's first production
	CHECK(t->rec[mid].improvement == kFarm && t->rec[early].improvement == kFarm, "the two plots are not farms");
	t->rec[early].improvementState = 3;
	p->setGameSeed(4242);
	p->setWorld(kWorld, 1);
	p->refresh();
	const size_t dEarly = DamageDecals(*p, 3, 3), d0 = DamageDecals(*p);
	CHECK(dEarly > 0 && d0 == dEarly, "the farm pillaged before the load's production has no damage copies (" +
	                                      std::to_string(dEarly) + " of " + std::to_string(d0) + ")");
	// pillaged in play: the building follows, the fields keep their look
	t->rec[mid].improvementState = 3;
	CHECK(p->onBatch(ChangedBatch(mid)), "the pillage not seen");
	p->refresh();
	CHECK(Rec(*p, 6, 6) && Rec(*p, 6, 6)->pillaged, "the building of the farm pillaged in play is not pillaged");
	CHECK(DamageDecals(*p, 6, 6) == 0 && DamageDecals(*p) == d0, "the farm pillaged in play got damage copies (" +
	                                                                 std::to_string(DamageDecals(*p, 6, 6)) + ")");
	// repaired in play: the building follows, the fields keep the damage look of the load
	t->rec[early].improvementState = 2;
	CHECK(p->onBatch(ChangedBatch(early)), "the repair not seen");
	p->refresh();
	CHECK(Rec(*p, 3, 3) && !Rec(*p, 3, 3)->pillaged, "the repaired farm's building is still pillaged");
	CHECK(DamageDecals(*p, 3, 3) == dEarly, "the repaired farm's fields lost their damage look in play");
	// a farm removed and built again in play (pillaged meanwhile) is made afresh, with its state then
	t->rec[early].improvement = -1;
	CHECK(p->onBatch(ChangedBatch(early)), "the removal not seen");
	p->refresh();
	t->rec[early].improvement = kFarm;
	t->rec[early].improvementState = 3;
	CHECK(p->onBatch(ChangedBatch(early)), "the rebuild not seen");
	p->refresh();
	CHECK(DamageDecals(*p, 3, 3) > 0, "the farm made afresh in play lacks the damage look of its state");
	t->rec[early].improvementState = 2;
	CHECK(p->onBatch(ChangedBatch(early)), "the second repair not seen");
	p->refresh();
	// a new load: every farm's fields with its state now (mid pillaged: copies; early repaired: none)
	p->setWorld(kWorld, 2);
	p->refresh();
	const size_t dMid = DamageDecals(*p, 6, 6);
	CHECK(dMid > 0 && DamageDecals(*p, 3, 3) == 0 && DamageDecals(*p) == dMid,
	      "after a new load: (6, 6) " + std::to_string(dMid) + ", (3, 3) " + std::to_string(DamageDecals(*p, 3, 3)));
	// on (FixPillageAtOnce = 1): the fields follow the state at once
	FakeTable* t2 = nullptr;
	auto q = Make(&t2, false);   // Make: pillageAtOnce = 1
	q->setGameSeed(4242);
	q->setWorld(kWorld, 1);
	q->refresh();
	CHECK(DamageDecals(*q) == 0, "damage copies before any pillage");
	t2->rec[mid].improvementState = 3;
	CHECK(q->onBatch(ChangedBatch(mid)), "on: the pillage not seen");
	q->refresh();
	CHECK(DamageDecals(*q, 6, 6) == dMid, "on: the pillaged farm's fields do not follow at once (" +
	                                          std::to_string(DamageDecals(*q, 6, 6)) + " of " + std::to_string(dMid) + ")");
	t2->rec[mid].improvementState = 2;
	CHECK(q->onBatch(ChangedBatch(mid)), "on: the repair not seen");
	q->refresh();
	CHECK(DamageDecals(*q) == 0, "on: the repaired farm keeps damage copies");
	why = "load-time pillage " + std::to_string(dEarly) + " copies kept through the repair; in-play pillage 0 copies until the "
	      "next load (" + std::to_string(dMid) + "); at once with the key on";
	return true;
}

struct Case
{
	const char* name;
	bool (*fn)(std::string&);
};
// Ticket 5175: the position of decal `k` in the draw list of the tile at (ox, oy); -1 when it is not there.
int DrawPos(const c5r::decal::DecalSet& s, int ox, int oy, uint32_t k)
{
	const c5r::decal::TileDecalList l = c5r::decal::decalsForTile(s, ox, oy);
	for(size_t i = 0; i < l.indices.size(); ++i)
		if(l.indices[i] == k)
			return (int)i;
	return -1;
}

// Ticket 5175 ([Extras] FixFieldsOverRoads, fork #45; research/05 extras.md X3.19). VP's farm_types.xml gives Crops_Asia
// (the rice paddies) priority 0.8, above the route curves' 0.7, so a road across a rice farm draws under its fields (5174
// [L], stock VP the same). With the cap on, every farm field at or above 0.7 is drawn at 0.65, on the composed set.
bool CaseFieldsUnderRoutes(std::string& why)
{
	// (1) ServerFarmFields 0: the tap's own records, no producer
	auto tap = std::make_shared<c5r::decal::DecalSet>();
	tap->generation = 9;
	tap->worldRect[2] = kWorld[2];
	tap->worldRect[3] = kWorld[3];
	tap->textures = {"route.dds", "@farm_types.xml/Crops_Asia/0/albedo", "@farm_types.xml/Crops_Europe/0/albedo",
	                 "@farm_types.xml/Crops_Damage/0/albedo", "blank_texture.dds", "other.dds"};
	auto add = [&](float prio, uint32_t pass, uint32_t t0, uint32_t t1) {
		c5r::decal::Decal d;
		d.rect[0] = 100;
		d.rect[1] = 200;
		d.rect[2] = 110;
		d.rect[3] = 210;
		d.priority = prio;
		d.pass = pass;
		d.texture[0] = t0;
		d.texture[1] = t1;
		d.texture[2] = 4;
		d.firstVertex = (uint32_t)tap->vertices.size();
		d.vertexCount = 3;
		d.listOrder = (uint32_t)tap->decals.size();
		tap->vertices.resize(tap->vertices.size() + 3, c5r::decal::DecalVertex{0, 0, 0, 0});
		tap->decals.push_back(d);
	};
	add(0.7f, 0, 0, 0);                                                // 0 a road (Main_Road's 0.7)
	add(0.8f, 0, 1, 1);                                                // 1 a rice field (VP's Crops_Asia 0.8)
	add(0.5f, 0, 2, 2);                                                // 2 a Europe field
	add(0.51f, 0, 3, 3);                                               // 3 a pillaged farm's damage copy
	add(0.6f, 0, c5r::decal::kNoTexture, c5r::decal::kNoTexture);     // 4 a farm track
	add(0.8f, 1, 1, 1);                                                // 5 pass 1: no field (tapClass kOther)
	add(0.9f, 0, 5, 5);                                                // 6 another decal above the roads
	add(0.7f, 0, 1, 1);                                                // 7 a field exactly at the routes' priority
	c5r::decal::buildIndex(*tap);
	const int ox = 64, oy = 192;   // the tile holding them
	CHECK(DrawPos(*tap, ox, oy, 0) >= 0 && DrawPos(*tap, ox, oy, 1) > DrawPos(*tap, ox, oy, 0),
	      "the tap set: the rice field does not draw after the road (the fault the key fixes)");
	{
		Scene off;   // the key off: the tap's set as it is (byte for byte: the same object)
		CHECK(!off.fieldCap().on() && off.decalsFor(tap) == tap, "key off: not the tap's set itself");
	}
	Scene scene;
	scene.setFieldsUnderRoutes(true);
	const std::shared_ptr<const c5r::decal::DecalSet> out = scene.decalsFor(tap);
	CHECK(out && out != tap && out->decals.size() == tap->decals.size(), "key on: no capped copy");
	CHECK(out->decals[1].priority == kFieldUnderRoutePriority && out->decals[7].priority == kFieldUnderRoutePriority,
	      "key on: the fields at or above 0.7 are at " + std::to_string(out->decals[1].priority) + " and " +
	          std::to_string(out->decals[7].priority) + ", not 0.65");
	const float keep[] = {0.7f, -1, 0.5f, 0.51f, 0.6f, 0.8f, 0.9f};
	for(uint32_t k = 0; k < 7; ++k)
		if(k != 1)
			CHECK(out->decals[k].priority == keep[k], "key on: decal " + std::to_string(k) + " moved to " +
			                                              std::to_string(out->decals[k].priority));
	CHECK(DrawPos(*out, ox, oy, 1) < DrawPos(*out, ox, oy, 0) && DrawPos(*out, ox, oy, 7) < DrawPos(*out, ox, oy, 0),
	      "key on: a rice field still draws after the road");
	CHECK(DrawPos(*out, ox, oy, 1) > DrawPos(*out, ox, oy, 4) && DrawPos(*out, ox, oy, 1) > DrawPos(*out, ox, oy, 3),
	      "key on: the rice field no longer draws over the track and the damage copy");
	CHECK(scene.decalsFor(tap) == out, "key on: the capped set is not cached per tap set");
	CHECK(scene.fieldCap().sets() == 1 && scene.fieldCap().fieldsCapped() == 2 && scene.fieldCap().last().capped == 2,
	      "key on: the cap's counters (sets " + std::to_string(scene.fieldCap().sets()) + ", fields " +
	          std::to_string(scene.fieldCap().fieldsCapped()) + ")");
	CHECK(tap->decals[1].priority == 0.8f, "key on: the tap's own set was changed");
	auto plain = std::make_shared<c5r::decal::DecalSet>(*tap);   // no field at or above 0.7: the input itself
	plain->decals[1].priority = 0.5f;
	plain->decals[7].priority = 0.5f;
	CHECK(scene.decalsFor(plain) == plain && scene.fieldCap().setsCapped() == 1, "key on: a set with nothing to cap was copied");
	CHECK(scene.decalsFor(nullptr) == nullptr, "key on: a null tap set");

	// (2) ServerFarmFields 1: the server's own fields of Asian-art farms at VP's 0.8
	std::vector<SrvFeed::PlotRecord> rec = Farmland();
	for(SrvFeed::PlotRecord& r : rec)
		if(r.improvement == kFarm)
			r.artType = 2;   // Asia (VP's rice farms)
	uint32_t asia = 0;
	CHECK(cff::categoryOf("Crops_Asia", asia), "no Crops_Asia category");
	cff::FarmTypes vt = VpTypes();
	vt.priority[asia].assign(vt.hasSpec[asia].size(), 0.8f);
	int asiaOff = 0, asiaOn = 0, other = 0;
	for(int on = 0; on < 2; ++on)
	{
		FakeTable* t = nullptr;
		auto p = Make(&t, false, rec);
		p->setFarmTypes(vt);
		p->setGameSeed(7);
		p->setWorld(kWorld, 1);
		p->refresh();
		CHECK(!p->producer().decals().decals.empty(), "no farm decals");
		for(const c5r::decal::Decal& d : p->producer().decals().decals)
			CHECK(d.priority != kFieldUnderRoutePriority, "the producer's own decals were capped (checkDecals keeps the file's)");
		Scene s2;
		s2.setFieldsUnderRoutes(on != 0);
		s2.setFarm(std::move(p));
		auto t2 = std::make_shared<c5r::decal::DecalSet>(*TapWithFarms());
		const std::shared_ptr<const c5r::decal::DecalSet> o2 = s2.decalsFor(t2);
		CHECK(o2, "no composed set");
		for(size_t k = 0; k < o2->decals.size(); ++k)
		{
			const c5r::decal::Decal& d = o2->decals[k];
			uint32_t c = 0, child = 0;
			std::string attr;
			if(d.texture[0] < o2->textures.size() && cff::parseFarmTypesRef(o2->textures[d.texture[0]], c, child, attr) &&
			   c == asia && d.pass == cff::kFarmPass)
			{
				const float want = on ? kFieldUnderRoutePriority : 0.8f;
				CHECK(d.priority == want, std::string("ServerFarmFields 1, key ") + (on ? "on" : "off") + ": a rice field at " +
				                              std::to_string(d.priority));
				++(on ? asiaOn : asiaOff);
			}
			else if(d.priority >= kRoutePriority && cff::tapClass(*o2, k) == cff::TapClass::kField)
				++other;
		}
	}
	CHECK(asiaOff > 0 && asiaOn == asiaOff && other == 0, "ServerFarmFields 1: rice fields off " + std::to_string(asiaOff) +
	                                                          ", on " + std::to_string(asiaOn) + ", others at or above 0.7 " +
	                                                          std::to_string(other));
	why = "tap: 2 of 8 capped; server's fields: " + std::to_string(asiaOn) + " rice fields at 0.65 with the key on, 0.8 off";
	return true;
}

// Ticket 5660: the coast's source. An island of farms in an ocean: with setCoastSource the input carries the load's first
// table's class letters, the seed and the wrap, the span text has the coast and a replay of it gives the same bytes; a
// change of the land in play keeps the load's coast (stock: CreateTerrain's, once per load); without a seed no coast.
bool CaseCoastSource(std::string& why)
{
	std::vector<SrvFeed::PlotRecord> rec(kW * kH, Plain(6));   // ocean
	const int cx = 8, cy = 6;
	for(uint32_t y = 0; y < kH; ++y)
		for(uint32_t x = 0; x < kW; ++x)
		{
			const int q = (int)x - ((int)y >> 1), cq = cx - (cy >> 1), dq = q - cq, dr = (int)y - cy;
			const int d = (abs(dq) + abs(dr) + abs(dq + dr)) / 2;
			SrvFeed::PlotRecord& r = rec[y * kW + x];
			if(d <= 3)
			{
				r.terrain = 0;
				if(d >= 1)
				{
					r.improvement = kFarm;
					r.improvementState = 2;
					r.artType = 4;
				}
			}
			else if(d <= 5)
				r.terrain = 5;
			r.plotType = d <= 3 ? 2 : 3;
		}
	FakeTable* t = nullptr;
	auto p = Make(&t, true, rec);
	p->setGameSeed(4242);
	p->setWorld(kWorld, 1);
	p->setCoastSource(true, 0x3DFC9816u, false, 1, "");
	CHECK(CountLog("the coast lines from map seed 1039964182") == 1, "no coast line in the log");
	p->refresh();
	CHECK(p->settle(20000), "no settle");
	const cff::LayoutInput& in = p->producer().input();
	CHECK(in.coast.have && in.coast.seed == 0x3DFC9816u && !in.coast.wrapX && in.coast.cls.size() == kW * kH, "the input's coast");
	CHECK(in.coast.cls[cy * kW + cx] == 'L' && in.coast.cls[0] == 'o' && in.coast.cls[cy * kW + cx + 4] == 'c', "the class letters");
	std::string text, w;
	CHECK(p->spanState(text, w) && text.find(" coast=1039964182,0,") != std::string::npos, "the span text has no coast");
	const uint64_t h = Hash(p->producer().decals());
	// the replay of that text gives the same bytes
	auto replay = std::unique_ptr<FarmFieldsProducer>(new FarmFieldsProducer(std::unique_ptr<FowPlotTable>(new FakeTable())));
	FarmFieldsOptions o;
	replay->setOptions(o);
	CHECK(replay->restoreSpanInput(text, w), "restore refused: " + w);
	replay->setFarmTypes(VpTypes());
	replay->setWorld(kWorld, 1);
	replay->setCoastSource(false, 0, false, 1, "a tool");   // a restored input keeps its own coast
	replay->refresh();
	CHECK(replay->settle(20000), "replay: no settle");
	CHECK(Hash(replay->producer().decals()) == h, "the replay's decals differ");
	// land turned to water in play: the load's coast stands (the farm plots change, the classes do not)
	t->rec[(cy - 3) * kW + cx].terrain = 5;
	t->rec[(cy - 3) * kW + cx].plotType = 3;
	t->rec[(cy - 3) * kW + cx].improvement = -1;
	CHECK(p->onBatch(ChangedBatch((cy - 3) * kW + cx)), "the farm change was not seen");
	p->refresh();
	CHECK(p->settle(20000), "no settle after the change");
	CHECK(p->producer().input().coast.cls == in.coast.cls, "the coast changed in play");
	// the same map without the coast's seed: no coast, other fields
	FakeTable* t2 = nullptr;
	auto q = Make(&t2, true, rec);
	q->setGameSeed(4242);
	q->setWorld(kWorld, 1);
	q->setCoastSource(false, 0, false, 1, "no map seed reader in this process");
	CHECK(CountLog("laid out without the coast lines") >= 1, "no line for the missing seed");
	q->refresh();
	CHECK(q->settle(20000), "q: no settle");
	CHECK(!q->producer().input().coast.have, "a coast without a seed");
	CHECK(Hash(q->producer().decals()) != h, "the coast changed no field");
	why = std::to_string(p->producer().decals().decals.size()) + " decals with the coast, " +
	      std::to_string(q->producer().decals().decals.size()) + " without";
	return true;
}

// ---- ticket 5919: a new load's plot table before its field (the farm form of 5837; live-options.md 6.12) ----

// A plot table whose size the case sets (FakeTable's is kW x kH).
struct SizedTable : FowPlotTable
{
	std::vector<SrvFeed::PlotRecord> rec;
	uint32_t gen = 1, w = 0, h = 0;
	void copy(std::vector<SrvFeed::PlotRecord>& out, uint32_t& g, uint32_t& ow, uint32_t& oh) override
	{
		out = rec;
		g = gen;
		ow = w;
		oh = h;
	}
	void set(uint32_t nw, uint32_t nh, uint32_t ngen)   // a map of nw x nh with a farm on every third plot
	{
		w = nw;
		h = nh;
		gen = ngen;
		rec.assign((size_t)nw * nh, Plain());
		for(uint32_t y = 0; y < nh; ++y)
			for(uint32_t x = 0; x < nw; ++x)
				if((x + 2 * y) % 3 == 0)
				{
					SrvFeed::PlotRecord& r = rec[(size_t)y * nw + x];
					r.improvement = kFarm;
					r.improvementState = 2;
					r.artType = 4;
				}
	}
};

// The world rectangle of a wrapping map of w x h plots: its field's grid is w x (h + 4) (c5r::heightfield::gridFitsMap).
struct MapWorld
{
	float r[4];
};
MapWorld WrapWorld(uint32_t w, uint32_t h) { return MapWorld{{0.0f, 0.0f, 64.0f * w - 1.0f, 64.0f * (h + 4) - 1.0f}}; }

std::unique_ptr<FarmFieldsProducer> MakeSized(SizedTable** table, uint32_t w, uint32_t h, bool threaded)
{
	SizedTable* t = new SizedTable();
	t->set(w, h, 1);
	*table = t;
	std::unique_ptr<FarmFieldsProducer> p(new FarmFieldsProducer(std::unique_ptr<FowPlotTable>(t)));
	FarmFieldsOptions o;
	o.useFeedIds = false;
	o.pillageAtOnce = 1;
	o.threaded = threaded;
	p->setOptions(o);
	p->setFarmImprovementId(kFarm);
	p->setWheatResourceId(kWheat);
	p->setFarmTypes(VpTypes());
	p->setGameSeed(4242);
	return p;
}

// The decal tap's set of a load: a ground decal and one EXE farm field (dropped by the compose), in the load's world.
std::shared_ptr<const c5r::decal::DecalSet> TapOf(const MapWorld& w, uint32_t loadSeq, uint32_t generation)
{
	auto tap = TapWithFarms();
	tap->generation = generation;
	tap->loadSeq = loadSeq;
	memcpy(tap->worldRect, w.r, sizeof(tap->worldRect));
	tap->decals.pop_back();   // the track: the ground and one field stay
	c5r::decal::buildIndex(*tap);
	return tap;
}

SrvFeed::Batch SnapshotBatch(const SizedTable& t)
{
	SrvFeed::Batch b;
	b.snapshotGen = t.gen;
	b.width = t.w;
	b.height = t.h;
	return b;
}

// A producer that only ever had this map: the decals the field of the map must give.
uint64_t OnlyThisMap(uint32_t w, uint32_t h, uint32_t loadSeq, size_t* n)
{
	SizedTable* t = nullptr;
	auto q = MakeSized(&t, w, h, false);
	const MapWorld wd = WrapWorld(w, h);
	q->setFieldMargin(0);
	q->setWorld(wd.r, loadSeq);
	q->refresh();
	if(n)
		*n = q->producer().decals().decals.size();
	return Hash(q->producer().decals());
}

std::string FirstLine(const char* needle)
{
	for(const auto& l : g_log)
		if(l.find(needle) != std::string::npos)
			return l;
	return std::string();
}

bool AnyOutside(const cff::FarmDecals& d, const MapWorld& w)
{
	for(const c5r::decal::Decal& k : d.decals)
		if(k.rect[2] > w.r[2] || k.rect[3] > w.r[3])
			return true;
	return false;
}

// The live order (5872's log, 2026-12-20; live-options.md 6.12): a big map's farms in force; the smaller map's plot table
// comes with the load's snapshot, then the load's decal set (the new map's world) is joined before the farm producer has
// laid anything out, and only seconds later the field. Before 5919 the old map's farms met the new map's world: "LOUD:
// farmfields: the farm decals were not joined to the tap's set ... farm decal K ... outside the tap's world". Now the
// table waits for its field (one plain line per held table), the old farms are dropped at once, and the field gives the
// same decals as a producer that only had the new map. Then the other way (bigger after smaller), a decal that fails
// while the table fits (still LOUD), a host whose field never fitted its table (as before: not held), and the worker's
// production in flight at the hold (thrown away).
bool CaseSmallerTableBeforeField(std::string& why)
{
	const uint32_t bw = 24, bh = 16, sw = 10, sh = 8;
	const MapWorld big = WrapWorld(bw, bh), lesser = WrapWorld(sw, sh);
	size_t nSmall = 0, nBig = 0;
	const uint64_t hSmall = OnlyThisMap(sw, sh, 2, &nSmall), hBig = OnlyThisMap(bw, bh, 3, &nBig);
	CHECK(nSmall > 0 && nBig > nSmall, "the reference producers made no farms");
	g_log.clear();
	SizedTable* t = nullptr;
	auto p = MakeSized(&t, bw, bh, false);
	p->setFieldMargin(0);
	p->setWorld(big.r, 1);
	p->refresh();
	CHECK(!p->held() && p->producer().decals().decals.size() == nBig, "the big map's farms are not in force");
	CHECK(AnyOutside(p->producer().decals(), lesser), "no farm decal of the big map lies outside the small world (the case shows nothing)");
	CHECK(p->composeDecals(TapOf(big, 1, 5)) && p->composeErrors == 0, "the big map's own set was refused");
	// (1) the small map's table, then its decal set, before the field
	t->set(sw, sh, 2);
	p->onBatch(SnapshotBatch(*t));
	const std::shared_ptr<const c5r::decal::DecalSet> tap7 = TapOf(lesser, 2, 7);
	std::shared_ptr<const c5r::decal::DecalSet> out = p->composeDecals(tap7);
	const char* kLoud = "LOUD: farmfields: the farm decals were not joined";
	CHECK(CountLog(kLoud) == 0, "the live form: " + FirstLine(kLoud));
	CHECK(out && out != tap7 && out->decals.size() == 1 && cff::tapFarmCount(*out).fields == 0,
	      "the new map's set is not its ground alone (the old map's farms or the EXE's field joined)");
	CHECK(p->held() && CountLog("farmfields: the plot table (10x8, generation 2) is not of the field's map (grid 24x20, wrap 1, load 1)") == 1,
	      "no plain line for the held table");
	p->refresh();
	CHECK(p->producer().decals().empty() && p->buildings()->buildings.empty(), "farms laid out from the held table on the old field");
	// a patch of the held table: read again, still held, no second line
	t->rec[1].improvement = kFarm;
	SrvFeed::Batch patch = SnapshotBatch(*t);
	patch.changedPlots.push_back(1);
	p->onBatch(patch);
	p->refresh();
	CHECK(p->held() && p->tablesHeld == 2 && CountLog("is not of the field's map") == 1, "the patch: held " +
	                                                                                         std::to_string(p->tablesHeld) + " times");
	CHECK(p->composeDecals(TapOf(lesser, 2, 8)) && CountLog(kLoud) == 0, "the patch's compose was refused");
	t->rec[1].improvement = -1;
	p->onBatch(patch);
	// (2) the small map's field: its farms, as a producer that only had it
	p->setFieldMargin(0);
	p->setWorld(lesser.r, 2);
	p->refresh();
	CHECK(!p->held() && Hash(p->producer().decals()) == hSmall, "the small field's farms are not the small map's alone");
	out = p->composeDecals(TapOf(lesser, 2, 9));
	CHECK(out && cff::tapFarmCount(*out).fields + cff::tapFarmCount(*out).tracks == nSmall && CountLog(kLoud) == 0,
	      "the small map's farms were not joined to its set");
	// (3) the other way: the big map's table before its field (the forest's 5837 order)
	t->set(bw, bh, 3);
	p->onBatch(SnapshotBatch(*t));
	CHECK(p->composeDecals(TapOf(big, 3, 10)) && CountLog(kLoud) == 0, "bigger after smaller: refused");
	p->refresh();
	CHECK(p->held() && p->producer().decals().empty() && CountLog("is not of the field's map") == 2, "bigger after smaller: not held");
	p->setFieldMargin(0);
	p->setWorld(big.r, 3);
	p->refresh();
	CHECK(!p->held() && Hash(p->producer().decals()) == hBig, "the big field's farms are not the big map's alone");
	CHECK(CountLog("LOUD:") == 0, "a LOUD line: " + FirstLine("LOUD:"));
	// (4) a farm decal that fails while the table fits its field stays LOUD
	out = p->composeDecals(TapOf(lesser, 3, 11));
	CHECK(out && out->decals.size() == 2 && CountLog(kLoud) == 1 && p->composeErrors == 1, "a failure with a fitting table was not LOUD");
	// (5) a host whose field never fitted its table (test_decal_wiring.py's synthetic 6 x 6 field, not wrapping, under a 6 x 2
	// table): nothing held, the farms laid out as before 5919
	SizedTable* t2 = nullptr;
	auto q = MakeSized(&t2, 6, 2, false);
	q->setFieldMargin(2);
	const float synth[4] = {0.0f, 0.0f, 64.0f * 6 - 1.0f, 64.0f * 6 - 1.0f};
	q->setWorld(synth, 1);
	q->refresh();
	CHECK(!q->held() && !q->producer().decals().empty() && q->tablesHeld == 0, "a field that never fitted its table held it");
	t2->set(4, 2, 2);
	q->onBatch(SnapshotBatch(*t2));
	CHECK(!q->held(), "a field that never fitted held another table");
	// (6) threaded: a production in flight when the table is held is thrown away
	SizedTable* t3 = nullptr;
	auto r = MakeSized(&t3, bw, bh, true);
	r->setFieldMargin(0);
	r->setWorld(big.r, 1);
	r->refresh();
	CHECK(r->settle(20000) && r->producer().decals().decals.size() == nBig, "threaded: the big map's farms");
	t3->rec[0].improvementState = 3;   // a pillage in play: a production on the worker
	SrvFeed::Batch ch = SnapshotBatch(*t3);
	ch.changedPlots.push_back(0);
	CHECK(r->onBatch(ch), "threaded: the pillage was not seen");
	r->refresh();
	const int64_t stale = r->staleResults;
	t3->set(sw, sh, 2);
	r->onBatch(SnapshotBatch(*t3));
	CHECK(r->settle(20000) && r->held() && r->producer().decals().empty() && r->staleResults == stale + 1,
	      "threaded: the production in flight was put in force (stale " + std::to_string(r->staleResults - stale) + ")");
	CHECK(r->composeDecals(TapOf(lesser, 2, 7)) && CountLog(kLoud) == 1, "threaded: refused");
	r->setFieldMargin(0);
	r->setWorld(lesser.r, 2);
	r->refresh();
	CHECK(r->settle(20000) && !r->held() && Hash(r->producer().decals()) == hSmall, "threaded: the small field's farms");
	why = "big " + std::to_string(nBig) + " -> small " + std::to_string(nSmall) + " decals: 2 tables held, 2 plain lines, 0 LOUD lines "
	      "of the live form; a failure with a fitting table LOUD once";
	return true;
}

const Case kCases[] = {{"settle_busy", CaseSettleBusy},       {"not_threaded", CaseNotThreaded},
                       {"ids_wait_loud", CaseIdsWaitLoud},    {"ids_by_name", CaseIdsByName},
                       {"revealed_rule", CaseRevealedRule},   {"seed_fallback", CaseSeedFallback},
                       {"compose_through_scene", CaseComposeThroughScene}, {"bundle_round_trip", CaseBundleRoundTrip},
                       {"bundle_playback_equals_recorded", CaseBundlePlaybackEqualsRecorded},
                       {"older_player_loads_farm_bundle", CaseOlderPlayerLoadsFarmBundle},
                       {"negatives", CaseNegatives},          {"footprint_into_cut", CaseFootprintIntoCut},
                       {"buildings_follow_the_fields", CaseBuildingsFollowTheFields},
                       {"buildings_threaded", CaseBuildingsThreaded},
                       {"buildings_rows_and_height", CaseBuildingsRowsAndHeight},
                       {"buildings_restored_span", CaseBuildingsRestoredSpan},
                       {"building_points", CaseBuildingPoints},
                       {"field_look_latch", CaseFieldLookLatch},
                       {"fields_under_routes", CaseFieldsUnderRoutes},
                       {"coast_source", CaseCoastSource},
                       {"smaller_table_before_field", CaseSmallerTableBeforeField}};   // ticket 5919

}  // namespace

int main(int argc, char** argv)
{
	LogOpen(nullptr, HostLog);
	std::vector<const Case*> run;
	for(const Case& c : kCases)
	{
		bool want = argc < 2;
		for(int i = 1; i < argc; ++i)
			want = want || std::string(argv[i]) == c.name;
		if(want)
			run.push_back(&c);
	}
	if(run.empty())
	{
		printf("no case matches\n");
		return 2;
	}
	int failed = 0;
	for(const Case* c : run)
	{
		std::string why;
		const bool ok = c->fn(why);
		printf("CASE %s %s %s\n", c->name, ok ? "PASS" : "FAIL", why.c_str());
		fflush(stdout);
		failed += ok ? 0 : 1;
	}
	return failed;
}
