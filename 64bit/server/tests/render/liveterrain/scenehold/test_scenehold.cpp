// test_scenehold.cpp - ticket 5895 (research/03-dll-engine-boundary/server-host.md 22.7): Scene::liveTerrainStep's steps
// per poll (server/src/render/srv_liveterrain_scene.h, PlanLiveStep and LoadSnapshotHold) on the real feed
// (server/src/feed/srv_feed.cpp: MarkLoadSnapshot, LoadSnapshotGen), driven as the remote feed and the render host drive
// them. Own code, 2026-12-20, impl-5895 (GPL-3.0-or-later). Built and run by run_scenehold_test.py (same folder).
// Exit 0 when every check passed, 1 otherwise; every failing check prints one FAIL line, the checks of the window the
// ticket closes carry [5895]. -DLIVE_HOLD_TODAY (the scene never holds) and -DFEED_LOADGEN_TODAY (the feed never records
// a load snapshot) are the failing-first builds: both must fail [5895] checks only.
// Ticket 5898 (2026-12-21, impl-5898): the hold's bound (kLoadSnapshotHoldBoundMs): a load snapshot published after its own
// field, a real hold that never meets the bound, a newer load snapshot under the same screen. -DLIVE_HOLD_UNBOUNDED (the
// hold of 5895, no bound) is its failing-first build: it must fail [5898] checks only. 5898's cases need the hold, so the
// two 5895 builds leave them out (5895's cases and their FAIL lines are unchanged).
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <vector>
#include "../../../../src/feed/srv_feed.h"
#include "../../../../src/feed/srv_feed_server.h"
#include "../../../../src/render/srv_liveterrain_scene.h"

using srvrender::liveterrain::LiveStepIn;
using srvrender::liveterrain::LiveStepPlan;
using srvrender::liveterrain::LoadSnapshotHold;
using srvrender::liveterrain::PlanLiveStep;

static int g_pass = 0, g_fail = 0;
static const char* g_test = "";

#define CHECK(cond)                                                                                                   \
	do                                                                                                                \
	{                                                                                                                 \
		if (cond) ++g_pass;                                                                                           \
		else { ++g_fail; printf("FAIL %s: %s (line %d)\n", g_test, #cond, __LINE__); }                                \
	} while (0)

// A stand-in of the scene: its field (load seq, size), the hook's last load and table, the residency's table (a copy of
// the feed's, taken as the residency takes it: CopyPlots after a Drain) and its plotsChanged. poll() is one
// Scene::liveTerrainStep up to IceWavesPoll, with the same inputs and the same bookkeeping.
struct Scene
{
	uint32_t fieldLoadSeq = 0, fieldW = 0, fieldH = 0;
	bool haveLoad = false;
	uint32_t liveLoad = 0, liveTableGen = 0;
	int64_t livePlotsSeen = 0;
	std::vector<SrvFeed::PlotRecord> recs;
	uint32_t gen = 0, w = 0, h = 0;
	int64_t plotsChanged = 0;
	LoadSnapshotHold hold;
	int onFields = 0, onTables = 0, icePosts = 0, holdLines = 0;
	uint64_t nowMs = 0;   // ticket 5898: the poll's clock (5895's cases leave it at 0)
	int boundLines = 0;   // ticket 5898: the LOUD line of a hold ended by its bound

	// the render host's Drain and the residency's intake (onPlotsChanged / onFeedGeneration)
	void drain()
	{
		SrvFeed::Batch b;
		SrvFeed::Drain(b);
		plotsChanged += (int64_t)b.changedPlots.size();
		SrvFeed::CopyPlots(recs, gen, w, h);
	}
	// the EXE hands over a field (a load's)
	void field(uint32_t seq, uint32_t fw, uint32_t fh)
	{
		fieldLoadSeq = seq;
		fieldW = fw;
		fieldH = fh;
	}
	LiveStepPlan poll()
	{
		drain();
		LiveStepIn in;
		in.haveLoad = haveLoad;
		in.liveLoad = liveLoad;
		in.fieldLoadSeq = fieldLoadSeq;
		in.tableFits = fieldW && w == fieldW && h == fieldH && recs.size() == (size_t)w * h;
		in.tableGen = gen;
		in.liveTableGen = liveTableGen;
		in.plotsChanged = plotsChanged;
		in.livePlotsSeen = livePlotsSeen;
		in.loadSnapshotGen = SrvFeed::LoadSnapshotGen();
		in.nowMs = nowMs;
		const LiveStepPlan p = PlanLiveStep(in, hold);
		if (p.newLoad)
		{
			haveLoad = true;
			liveLoad = fieldLoadSeq;
			liveTableGen = gen;
			livePlotsSeen = plotsChanged;
			++onFields;
		}
		else if (p.takeTable)
		{
			liveTableGen = gen;
			livePlotsSeen = plotsChanged;
			++onTables;
		}
		if (p.holdBegan)
			++holdLines;
		if (p.holdBoundEnded)
			++boundLines;
		// IceWavesPoll posts only with tableFits (a new request needs a moved table; counted here as "would post")
		if (p.iceTableFits && (p.newLoad || p.takeTable))
			++icePosts;
		return p;
	}
};

static SrvFeed::PlotRecord Getters(int8_t terrain, int8_t feature)
{
	SrvFeed::PlotRecord v = SrvFeed::EmptyRecord();
	v.terrain = terrain;
	v.plotType = 2;
	v.feature = feature;
	v.owner = -1;
	v.fow = 3;
	return v;
}

// The remote feed's snapshot: every plot read, then (at a load, AfterSetupGraphical) MarkLoadSnapshot, then EndSnapshot
static void Snapshot(uint32_t w, uint32_t h, int8_t feature, bool atLoad)
{
	SrvFeed::BeginSnapshot(w, h);
	for (uint32_t i = 0; i < w * h; ++i)
		SrvFeed::UpdatePlot(i, SrvFeed::kFGetterAll, Getters(1, (int8_t)((i % 3) ? -1 : feature)));
	if (atLoad)
		SrvFeed::MarkLoadSnapshot();
	SrvFeed::EndSnapshot();
}

static void Fresh()
{
	SrvFeed::ResetForTest();
	SrvFeed::SetEnabled(true);
}

// The feed: a load snapshot's generation is published with its table; other snapshots and a call outside one leave it
static void TestFeedLoadGen()
{
	g_test = "feed load gen [5895]";
	Fresh();
	CHECK(SrvFeed::LoadSnapshotGen() == 0);
	Snapshot(8, 6, 0, true);
	std::vector<SrvFeed::PlotRecord> r;
	uint32_t gen = 0, w = 0, h = 0;
	SrvFeed::CopyPlots(r, gen, w, h);
	CHECK(gen == 1 && SrvFeed::LoadSnapshotGen() == 1);
	g_test = "feed load gen, other snapshots";
	Snapshot(8, 6, 0, false);   // an Update's or an overflow's snapshot
	SrvFeed::CopyPlots(r, gen, w, h);
	CHECK(gen == 2 && SrvFeed::LoadSnapshotGen() <= 1);
	SrvFeed::MarkLoadSnapshot();   // outside a snapshot: nothing
	Snapshot(8, 6, 0, false);
	CHECK(SrvFeed::LoadSnapshotGen() <= 1);
	g_test = "feed load gen, second load [5895]";
	Snapshot(8, 6, 0, true);
	SrvFeed::CopyPlots(r, gen, w, h);
	CHECK(gen == 4 && SrvFeed::LoadSnapshotGen() == 4);
	g_test = "feed load gen, feed off";
	SrvFeed::SetEnabled(false);
	SrvFeed::MarkLoadSnapshot();
	SrvFeed::SetEnabled(true);
	Snapshot(8, 6, 0, false);
	CHECK(SrvFeed::LoadSnapshotGen() <= 4);
	Fresh();
	CHECK(SrvFeed::LoadSnapshotGen() == 0);
}

// 5891's live Restart Game in miniature: load A (8 x 6), play, then Restart Game: the new game's table of the same size is
// published under the load screen while the scene still holds A's field, then B's field comes
static void TestRestartSameSize()
{
	g_test = "restart same size";
	Fresh();
	Scene s;
	CHECK(!s.hold.hold(7));   // no field load yet: never held
	Snapshot(8, 6, 0, true);   // load A's snapshot under the load screen
	s.field(3, 8, 6);          // A's field
	LiveStepPlan p = s.poll();
	CHECK(p.newLoad && !p.held && s.onFields == 1 && s.hold.baseline() == SrvFeed::LoadSnapshotGen());
	// a live change in play (the plot's feature): step 3, an ice request may follow
	p = s.poll();
	CHECK(!p.takeTable && !p.held);   // nothing moved
	SrvFeed::UpdatePlot(5, SrvFeed::kFFeature, Getters(1, 0));
	p = s.poll();
	CHECK(p.takeTable && !p.held && p.iceTableFits && s.onTables == 1);
	// a snapshot that is not a load's (an overflow): a change of this load, never held
	g_test = "restart same size, overflow snapshot";
	Snapshot(8, 6, 0, false);
	p = s.poll();
	CHECK(p.takeTable && !p.held && s.onTables == 2);
	// Restart Game: the stale mark at Init (the map script's writes are dropped), then the new game's load snapshot
	g_test = "restart same size, the window [5895]";
	SrvFeed::MarkTableStale();
	SrvFeed::UpdatePlot(7, SrvFeed::kFFeature, Getters(1, 0));   // the map script: dropped (5891)
	Snapshot(8, 6, 4, true);   // B's table, same size, another map
	const int tablesBefore = s.onTables, postsBefore = s.icePosts;
	p = s.poll();
	CHECK(p.held && p.holdBegan && !p.takeTable && !p.iceTableFits);
	CHECK(s.onTables == tablesBefore && s.icePosts == postsBefore && s.holdLines == 1);
	p = s.poll();   // the load screen goes on: still held, no second line
	CHECK(p.held && !p.holdBegan && !p.takeTable && !p.iceTableFits && s.holdLines == 1);
	CHECK(s.hold.holding() && s.hold.heldPolls() == 2);
	// B's field: step 2 takes B's table and its load snapshot generation; the hold ends
	g_test = "restart same size, B's field [5895]";
	s.field(5, 8, 6);
	p = s.poll();
	CHECK(p.newLoad && !p.held && s.onFields == 2 && s.hold.baseline() == SrvFeed::LoadSnapshotGen() && !s.hold.holding());
	CHECK(s.onTables == tablesBefore && s.hold.holds() == 1);
	// B's own live change: step 3 again
	g_test = "restart same size, B in play";
	const int tablesB = s.onTables;
	SrvFeed::UpdatePlot(9, SrvFeed::kFFeature, Getters(1, 0));
	p = s.poll();
	CHECK(p.takeTable && !p.held && p.iceTableFits && s.onTables == tablesB + 1);
}

// Tiny then Tiny over the menu and a same-size save of another map: the same window (the same calls; a Read mark instead
// of an Init mark), and another size (never fits the old field: no step 3 anyway)
static void TestOtherLoads()
{
	g_test = "same-size save load [5895]";
	Fresh();
	Scene s;
	Snapshot(8, 6, 0, true);
	s.field(3, 8, 6);
	s.poll();
	SrvFeed::MarkTableStale();   // ICvGame1::Read
	Snapshot(8, 6, 4, true);     // the save's table under the load screen
	LiveStepPlan p = s.poll();
	CHECK(p.held && !p.takeTable && !p.iceTableFits);
	s.field(6, 8, 6);
	p = s.poll();
	CHECK(p.newLoad && !p.held);
	g_test = "another size";
	const int tablesBefore = s.onTables;
	SrvFeed::MarkTableStale();
	Snapshot(10, 6, 4, true);
	p = s.poll();
	CHECK(!p.takeTable && !p.iceTableFits && !p.newLoad);
	s.field(8, 10, 6);
	p = s.poll();
	CHECK(p.newLoad && !p.held && s.onTables == tablesBefore);
	// two loads before a field (a load abandoned under its screen, then another): one hold, ended by the field
	g_test = "two load snapshots, one field [5895]";
	Snapshot(10, 6, 0, true);
	p = s.poll();
	Snapshot(10, 6, 4, true);
	LiveStepPlan p2 = s.poll();
	CHECK(p.held && p2.held && s.holdLines == 3 && s.hold.holds() == 3);
	s.field(10, 10, 6);
	p = s.poll();
	CHECK(p.newLoad && s.hold.baseline() == SrvFeed::LoadSnapshotGen());
	p = s.poll();
	CHECK(!p.held);
}

// A load whose snapshot is not taken under the load screen (no active team, no grid, feed_load_snapshot=0: the first
// Update takes it): LoadSnapshotGen does not move, nothing is held (the behaviour before 5895 for that case)
static void TestNoLoadSnapshot()
{
	g_test = "no load snapshot";
	Fresh();
	Scene s;
	Snapshot(8, 6, 0, true);
	s.field(3, 8, 6);
	s.poll();
	SrvFeed::MarkTableStale();
	s.field(5, 8, 6);   // the next load's field, its table still the old one (the snapshot comes at the first Update)
	LiveStepPlan p = s.poll();
	CHECK(p.newLoad);
	Snapshot(8, 6, 4, false);   // the first Update's snapshot
	p = s.poll();
	CHECK(!p.held && p.takeTable);
}

#if !defined(LIVE_HOLD_TODAY) && !defined(FEED_LOADGEN_TODAY)
using srvrender::liveterrain::kLoadSnapshotHoldBoundMs;

// Ticket 5898: a same-size load whose snapshot comes AFTER its own field (never seen live). The field load takes the old
// table and the previous load snapshot as its baseline; the load snapshot that follows is the field's own, but the scene
// cannot tell it from a next load's under the load screen: it holds, and the bound ends the hold
static void TestSnapshotAfterField()
{
	g_test = "snapshot after its field [5898]";
	Fresh();
	Scene s;
	Snapshot(8, 6, 0, true);   // load A's snapshot, then A's field
	s.field(3, 8, 6);
	s.nowMs = 1000;
	LiveStepPlan p = s.poll();
	CHECK(p.newLoad);
	SrvFeed::MarkTableStale();   // load B (same size): its field first, the table still A's
	s.field(5, 8, 6);
	s.nowMs = 20000;
	p = s.poll();
	CHECK(p.newLoad && s.onFields == 2 && !s.hold.holding());
	Snapshot(8, 6, 4, true);   // B's load snapshot, after B's field
	s.nowMs = 20500;
	p = s.poll();
	CHECK(p.held && p.holdBegan && !p.takeTable && !p.iceTableFits && !p.holdBoundEnded);
	s.nowMs = 20500 + kLoadSnapshotHoldBoundMs - 1;   // 1 ms short of the bound: still held
	p = s.poll();
	CHECK(p.held && !p.holdBoundEnded && s.boundLines == 0);
	s.nowMs = 20500 + kLoadSnapshotHoldBoundMs;   // the bound: the hold ends, step 3 takes B's table in the same poll
	const int tablesBefore = s.onTables;
	p = s.poll();
	CHECK(!p.held && p.holdBoundEnded && p.takeTable && p.iceTableFits);
	CHECK(s.onTables == tablesBefore + 1 && s.boundLines == 1 && s.holdLines == 1);
	CHECK(!s.hold.holding() && s.hold.baseline() == SrvFeed::LoadSnapshotGen() && s.hold.boundEnds() == 1);
	CHECK(s.hold.waitedMs() == kLoadSnapshotHoldBoundMs);
	g_test = "snapshot after its field, B in play [5898]";
	s.nowMs += 600000;   // ten minutes on: never held again, no second LOUD line
	p = s.poll();
	CHECK(!p.held && !p.holdBoundEnded && !p.takeTable && s.boundLines == 1);
	SrvFeed::UpdatePlot(9, SrvFeed::kFFeature, Getters(1, 0));
	p = s.poll();
	CHECK(p.takeTable && !p.held && p.iceTableFits && s.onTables == tablesBefore + 2);
	g_test = "snapshot after its field, the next load [5898]";   // the next load's snapshot is held as before
	SrvFeed::MarkTableStale();
	Snapshot(8, 6, 0, true);
	s.nowMs += 1000;
	p = s.poll();
	CHECK(p.held && p.holdBegan && s.hold.holds() == 2);
	s.field(7, 8, 6);
	s.nowMs += 3200;
	p = s.poll();
	CHECK(p.newLoad && !s.hold.holding() && s.hold.boundEnds() == 1 && s.boundLines == 1);
}

// Ticket 5898: the bound never ends a real hold (snapshot before its field, as in all 20 live loads): the field load is
// asked first; a hold 1 ms short of the bound still holds; a newer load snapshot under the same screen starts the bound
// again
static void TestBoundKeepsRealHolds()
{
	g_test = "bound, real hold";
	Fresh();
	Scene s;
	Snapshot(8, 6, 0, true);
	s.field(3, 8, 6);
	s.nowMs = 5000;
	s.poll();
	SrvFeed::MarkTableStale();
	Snapshot(8, 6, 4, true);   // Restart Game's load snapshot
	s.nowMs = 10000;
	LiveStepPlan p = s.poll();
	CHECK(p.held && p.holdBegan);
	s.nowMs = 13200;   // 3.2 s: the longest Tiny gap measured
	p = s.poll();
	CHECK(p.held && !p.holdBoundEnded);
	s.nowMs = 10000 + kLoadSnapshotHoldBoundMs - 1;
	p = s.poll();
	CHECK(p.held && !p.holdBoundEnded && s.hold.pollsThisHold() == 3);
	s.field(5, 8, 6);   // its field, even at the bound itself: the field load wins
	s.nowMs = 10000 + kLoadSnapshotHoldBoundMs;
	p = s.poll();
	CHECK(p.newLoad && !p.holdBoundEnded && !p.held && s.hold.boundEnds() == 0 && s.boundLines == 0);
	CHECK(s.hold.baseline() == SrvFeed::LoadSnapshotGen() && !s.hold.holding());
	g_test = "bound, a newer load snapshot starts it again [5898]";
	SrvFeed::MarkTableStale();
	Snapshot(8, 6, 0, true);   // a load abandoned under its screen
	s.nowMs = 200000;
	p = s.poll();
	CHECK(p.held && p.holdBegan);
	SrvFeed::MarkTableStale();
	Snapshot(8, 6, 4, true);   // the next load's, 50 s later
	s.nowMs = 250000;
	static_assert(kLoadSnapshotHoldBoundMs > 50000, "the newer snapshot comes inside the first one's bound");
	p = s.poll();
	CHECK(p.held && !p.holdBegan && !p.holdBoundEnded);
	s.nowMs = 200000 + kLoadSnapshotHoldBoundMs;   // the bound after the first, 50 s short of it after the newer: held
	p = s.poll();
	CHECK(p.held && !p.holdBoundEnded);
	s.nowMs = 250000 + kLoadSnapshotHoldBoundMs;   // the bound after the newer
	p = s.poll();
	CHECK(!p.held && p.holdBoundEnded && s.boundLines == 1 && s.hold.boundEnds() == 1);
	CHECK(s.hold.baseline() == SrvFeed::LoadSnapshotGen() && s.holdLines == 2);
	g_test = "bound, a clock that goes back";   // a scene of its own: 5895's hold alone passes it
	Fresh();
	Scene c;
	Snapshot(8, 6, 0, true);
	c.field(3, 8, 6);
	c.nowMs = 300000;
	c.poll();
	Snapshot(8, 6, 4, true);
	c.nowMs = 400000;
	p = c.poll();
	CHECK(p.held && p.holdBegan);
	c.nowMs = 1000;   // 399 s back: an unsigned difference would pass any bound; it never ends a hold
	p = c.poll();
	CHECK(p.held && !p.holdBoundEnded);
}
#endif

int main(int argc, char** argv)
{
	(void)argc;
	(void)argv;
	TestFeedLoadGen();
	TestRestartSameSize();
	TestOtherLoads();
	TestNoLoadSnapshot();
#if !defined(LIVE_HOLD_TODAY) && !defined(FEED_LOADGEN_TODAY)
	TestSnapshotAfterField();   // ticket 5898
	TestBoundKeepsRealHolds();
#else
	printf("build: 5898's cases left out (they need 5895's hold)\n");
#endif
#ifdef LIVE_HOLD_UNBOUNDED
	printf("build: LIVE_HOLD_UNBOUNDED (the hold has no bound: the code before 5898)\n");
#endif
#ifdef LIVE_HOLD_TODAY
	printf("build: LIVE_HOLD_TODAY (the scene never holds: the code before 5895)\n");
#endif
#ifdef FEED_LOADGEN_TODAY
	printf("build: FEED_LOADGEN_TODAY (the feed records no load snapshot: the code before 5895)\n");
#endif
	printf("test_scenehold: %d passed, %d failed\n", g_pass, g_fail);
	return g_fail ? 1 : 0;
}
