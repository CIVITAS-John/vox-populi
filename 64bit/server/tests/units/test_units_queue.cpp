// test_units_queue.cpp - tests of the per-unit hold and the held view (server/src/units/srv_units_queue.*; epic 0042,
// issue 4774). Written 2026-11-20 for this repository (GPL-3.0-or-later). Built and run by run_units_queue_test.py.
//
//   test_units_queue.exe        every check; "test_units_queue: <n> passed, <m> failed", exit 0 only when m == 0
//
// The sequences follow the EXE's queue as combat-choreography.md 3.4 describes it (0321): one unit fighting twice in a row
// (fight A, its damage, death and advance, then fight B), a uninvolved unit passing, and the negative cases: an end for an
// unknown fight, a load during a fight, a unit queue and the total over their limits.
//
// Ticket 5171 (unit-server-scene.md 17.7.6; fork #42), built only with /DUNITS_QUEUE_CORE (run_units_queue_test.py --units:
// linked with build_units_tests.py's objects): UnitsCore and AnimFeed in mode exe hold a walking unit's embark or disembark
// (kind 21) until the EXE's position reaches the plot it was posted on. /DUNITS_QUEUE_MAIN_API leaves out the checks of
// 5171's own API (counters, the switch), so the same cases build against main's UnitsCore (the failing-first run).
#include "units/srv_units_queue.h"
#ifdef UNITS_QUEUE_CORE
#include <cmath>
#include "units/srv_units_core.h"
#include "units/srv_units_anim.h"
#include "c5r/unitanim/timeline.h"
#include "c5r/units/placement.h"
#include "srv_options.h"
#endif

#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

using namespace srvunits;
namespace cu = c5r::units;

static int g_pass = 0, g_fail = 0;
#define CHECK(c)                                                                                                         \
	do                                                                                                                   \
	{                                                                                                                    \
		if(c)                                                                                                            \
			++g_pass;                                                                                                    \
		else                                                                                                             \
		{                                                                                                                \
			++g_fail;                                                                                                    \
			printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                                          \
		}                                                                                                                \
	} while(0)

static HeldOp Op(uint32_t seq, uint16_t kind, int owner, int id, int a2 = 0, int a3 = 0, int dest = -1)
{
	HeldOp o;
	o.seq = seq;
	o.kind = kind;
	o.owner = owner;
	o.id = id;
	o.a2 = a2;
	o.a3 = a3;
	o.dest = dest;
	return o;
}

static std::string Seqs(const std::vector<HeldOp>& v)
{
	std::string s;
	for(const HeldOp& o : v)
		s += (s.empty() ? "" : ",") + std::to_string(o.seq);
	return s;
}

static UnitHold::Result Take(UnitHold& h, const HeldOp& o)
{
	std::vector<HeldOp> fl;
	std::string why;
	return h.take(o, fl, why);
}

static void TestWaitsKinds()
{
	const uint16_t yes[] = {12, 13, 14, 15, 16, 30, kHoldArrive, kHoldSwap};   // ticket 5470: kHoldSwap
	for(uint16_t k : yes)
		CHECK(UnitHold::waits(k));
	const uint16_t no[] = {11, 17, 18, 19, 20, 21, 22, 23, 24, 25, 28, 29, 31, 32, 33, 101, 102};
	for(uint16_t k : no)
		CHECK(!UnitHold::waits(k));
}

// One unit U (0, 1) fights A (seq 10) against V (1, 7), then B (seq 20) against W (1, 8); X (2, 9) is not involved.
static void TestTwoFightsOneUnit()
{
	UnitHold h;
	CHECK(Take(h, Op(5, 12, 0, 1)) == UnitHold::Pass);   // before any fight: passes
	h.begin(0, 1, 10);
	h.begin(1, 7, 10);
	CHECK(h.held(0, 1) && h.held(1, 7) && !h.held(1, 8) && !h.held(2, 9));
	CHECK(Take(h, Op(11, 16, 1, 7, 100, 60)) == UnitHold::Held);   // V's damage
	CHECK(Take(h, Op(12, 15, 1, 7)) == UnitHold::Held);            // V died in combat
	CHECK(Take(h, Op(13, 14, 1, 7)) == UnitHold::Held);            // V removed
	CHECK(Take(h, Op(14, 16, 0, 1, 20, 10)) == UnitHold::Held);    // U's damage
	CHECK(Take(h, Op(15, 12, 0, 1, 0, 0, 33)) == UnitHold::Held);  // U advances
	CHECK(Take(h, Op(16, 17, 0, 1, 1)) == UnitHold::Pass);         // a fortify does not wait
	CHECK(Take(h, Op(17, 12, 2, 9)) == UnitHold::Pass);            // another unit passes
	h.begin(0, 1, 20);
	h.begin(1, 8, 20);
	CHECK(Take(h, Op(21, 16, 0, 1, 40, 20)) == UnitHold::Held);    // U's damage of B: owned by B
	CHECK(Take(h, Op(22, 16, 1, 8, 30, 0)) == UnitHold::Held);
	HeldOp arrive = Op(0, kHoldArrive, 0, 1);
	CHECK(Take(h, arrive) == UnitHold::Held);
	CHECK(h.queued() == 8 && h.queued(0, 1) == 4 && h.queued(1, 7) == 3);
	// A ends: V's three and U's two of A come back, in order; U's B part stays; V is free, U still held by B
	std::vector<HeldOp> out;
	CHECK(h.end(10, out));
	CHECK(Seqs(out) == "14,15,11,12,13");   // units in key order: (0, 1) before (1, 7); each unit in its own order
	CHECK(h.held(0, 1) && !h.named(1, 7) && h.held(1, 8));
	CHECK(h.queued() == 3 && h.queued(0, 1) == 2);
	out.clear();
	CHECK(h.end(20, out));
	CHECK(Seqs(out) == "21,0,22" && h.queued() == 0 && h.units() == 0 && !h.held(0, 1));
	CHECK(h.counters().held == 8 && h.counters().released == 8 && h.counters().passedHeldUnit == 1);
	CHECK(h.counters().maxUnit == 4 && h.counters().maxTotal == 8);
	// after the end everything passes
	CHECK(Take(h, Op(30, 14, 0, 1)) == UnitHold::Pass);
}

// The fights on one unit end out of order (a reset / unit-gone end of B first): what A owns still waits for A.
static void TestOutOfOrderEnd()
{
	UnitHold h;
	h.begin(0, 1, 10);
	CHECK(Take(h, Op(11, 16, 0, 1, 10)) == UnitHold::Held);
	h.begin(0, 1, 20);
	CHECK(Take(h, Op(21, 16, 0, 1, 20)) == UnitHold::Held);
	std::vector<HeldOp> out;
	CHECK(h.end(20, out));
	CHECK(out.empty() && h.held(0, 1) && h.queued(0, 1) == 2);   // B's op is behind A's: it waits with it
	CHECK(h.end(10, out));
	CHECK(Seqs(out) == "11,21" && !h.named(0, 1));
}

static void TestUnknownEnd()
{
	UnitHold h;
	std::vector<HeldOp> out;
	CHECK(!h.end(99, out) && out.empty() && h.counters().endsUnknown == 1);
	h.begin(0, 1, 10);
	CHECK(Take(h, Op(11, 16, 0, 1)) == UnitHold::Held);
	CHECK(!h.end(98, out) && out.empty() && h.queued() == 1 && h.counters().endsUnknown == 2);
	CHECK(h.end(10, out) && out.size() == 1);
	CHECK(!h.end(10, out) && h.counters().endsUnknown == 3);   // an end taken twice: the second is unknown
	h.begin(5, -1, 30);   // a city side is no unit
	CHECK(h.units() == 0);
}

static void TestLoadDuringFight()
{
	UnitHold h;
	h.begin(0, 1, 10);
	h.begin(1, 2, 10);
	CHECK(Take(h, Op(11, 16, 0, 1)) == UnitHold::Held);
	CHECK(Take(h, Op(12, 14, 1, 2)) == UnitHold::Held);
	h.clear();
	CHECK(h.queued() == 0 && h.units() == 0 && !h.held(0, 1) && h.counters().droppedLoad == 2 && h.counters().clears == 1);
	CHECK(Take(h, Op(13, 16, 0, 1)) == UnitHold::Pass);
	std::vector<HeldOp> out;
	CHECK(!h.end(10, out) && out.empty());   // the clock's Reset end after the load: nothing left
}

static void TestOverflowUnit()
{
	UnitHold h;
	h.begin(0, 1, 10);
	for(uint32_t i = 0; i < kHoldUnitMax; ++i)
		CHECK(Take(h, Op(100 + i, 16, 0, 1, (int)i)) == UnitHold::Held);
	std::vector<HeldOp> fl;
	std::string why;
	CHECK(h.take(Op(1000, 16, 0, 1), fl, why) == UnitHold::Overflow);
	CHECK(fl.size() == kHoldUnitMax && fl.front().seq == 100 && fl.back().seq == 100 + kHoldUnitMax - 1);
	CHECK(why.find("its held ops reached 256") != std::string::npos && why.find("unit (0, 1)") != std::string::npos);
	CHECK(h.queued() == 0 && h.named(0, 1) && !h.held(0, 1) && h.counters().overflowUnit == 1 && h.counters().flushed == kHoldUnitMax);
	CHECK(Take(h, Op(1001, 16, 0, 1)) == UnitHold::Pass && h.counters().passedBroken == 1);   // broken: passes
	std::vector<HeldOp> out;
	CHECK(h.end(10, out) && out.empty() && !h.named(0, 1));
	h.begin(0, 1, 20);   // a new fight holds it again
	CHECK(Take(h, Op(1002, 16, 0, 1)) == UnitHold::Held);
}

static void TestOverflowTotal()
{
	UnitHold h;
	const uint32_t units = (uint32_t)(kHoldTotalMax / 128);
	for(uint32_t u = 0; u < units; ++u)
	{
		h.begin(0, (int)u, 10);
		for(uint32_t i = 0; i < 128; ++i)
			CHECK(Take(h, Op(1 + u * 128 + i, 16, 0, (int)u)) == UnitHold::Held);
	}
	CHECK(h.queued() == kHoldTotalMax);
	h.begin(0, 999, 10);
	std::vector<HeldOp> fl;
	std::string why;
	CHECK(h.take(Op(900000, 16, 0, 999), fl, why) == UnitHold::Overflow);
	CHECK(fl.empty() && why.find("all held ops reached 8192") != std::string::npos && h.counters().overflowTotal == 1);
	CHECK(h.take(Op(900001, 16, 0, 5), fl, why) == UnitHold::Overflow && fl.size() == 128);   // the next one's unit too
	std::vector<HeldOp> out;
	CHECK(h.end(10, out) && out.size() == kHoldTotalMax - 128 && h.queued() == 0 && h.units() == 0);
}

static cu::UnitScene Scene(std::vector<cu::UnitInput> units)
{
	cu::UnitScene s;
	s.units = std::move(units);
	cu::PlayerInput p;
	p.player = 1;
	p.colour = "C1";
	s.players.push_back(p);
	cu::PlayerInput q;
	q.player = 0;
	q.colour = "C0";
	s.players.push_back(q);
	return s;
}

static cu::UnitInput Unit(int player, int id, int x, int y, int damage, int facing = 2)
{
	cu::UnitInput u;
	u.player = player;
	u.id = id;
	u.unit_type = "UNIT_WARRIOR";
	u.plot_x = x;
	u.plot_y = y;
	u.damage = (int16_t)damage;
	u.facing = (int8_t)facing;
	u.formation_seed = 7;
	u.flags = cu::kFlagVisible;
	return u;
}

static void TestView()
{
	HoldView v;
	// frame 1: U (0, 1) at (2, 2) and V (1, 7) at (3, 2), both in copy 1; V also in copy 2 (the wrap copy +1)
	v.beginFrame();
	cu::UnitScene c0 = Scene({}), c1 = Scene({Unit(0, 1, 2, 2, 0), Unit(1, 7, 3, 2, 60)}), c2 = Scene({Unit(1, 7, 3, 2, 60)});
	CHECK(v.nextCopy() == 0);
	v.applyTo(c0, 0);
	v.remember(c0, 0);
	CHECK(v.nextCopy() == 1);
	v.applyTo(c1, 1);
	v.remember(c1, 1);
	CHECK(v.nextCopy() == 2);
	v.applyTo(c2, 2);
	v.remember(c2, 2);
	CHECK(v.nextCopy() == 2);   // a fourth call stays at the last copy
	// frame 2: the batch had the fight; the table is final: V removed, U advanced to (3, 2) with damage 20
	v.beginFrame();
	CHECK(v.freeze(0, 1) && v.freeze(1, 7) && v.freeze(0, 1));
	CHECK(!v.freeze(4, 4) && v.counters().missing == 1);   // not listed last frame: drawn from the table
	CHECK(v.views() == 2 && v.frozen(0, 1) && !v.frozen(4, 4));
	cu::UnitScene d1 = Scene({Unit(0, 1, 3, 2, 20, 1)}), d2 = Scene({});
	d2.players.clear();
	cu::UnitScene d0 = Scene({});
	v.applyTo(d0, 0);
	v.applyTo(d1, 1);
	v.applyTo(d2, 2);
	CHECK(d0.units.empty());
	CHECK(d1.units.size() == 2 && d1.units[0].plot_x == 2 && d1.units[0].damage == 0 && d1.units[0].facing == 2);   // U frozen
	CHECK(d1.units[1].player == 1 && d1.units[1].id == 7 && d1.units[1].plot_x == 3 && d1.units[1].damage == 60);   // V relisted
	CHECK(d2.units.size() == 1 && d2.units[0].id == 7 && d2.players.size() == 1 && d2.players[0].colour == "C1");   // its row
	CHECK(v.counters().substituted == 1 && v.counters().relisted == 2);
	// the fight ends: its ops come back and change the views; V's removal ends its listing
	v.apply(Op(11, 16, 1, 7, 100, 60), 10, -1);
	v.apply(Op(12, 15, 1, 7), 10, -1);
	v.apply(Op(14, 16, 0, 1, 20, 0), 10, -1);
	v.apply(Op(15, 12, 0, 1, 0, 0, 23), 10, 1);   // the path's last plot 23 = (3, 2) on a 10-wide map; facing 1
	v.apply(Op(99, 17, 0, 1, 1), 10, -1);          // a kind the view does not take: unchanged
	cu::UnitScene e1 = Scene({Unit(0, 1, 3, 2, 20, 1)});
	v.applyTo(e1, 1);
	CHECK(e1.units.size() == 2 && e1.units[0].plot_x == 3 && e1.units[0].plot_y == 2 && e1.units[0].damage == 20 && e1.units[0].facing == 1);
	CHECK(e1.units[1].damage == 100 && (e1.units[1].flags & cu::kFlagDead));
	v.apply(Op(13, 14, 1, 7), 10, -1);
	cu::UnitScene f1 = Scene({Unit(0, 1, 3, 2, 20, 1)});
	v.applyTo(f1, 1);
	CHECK(f1.units.size() == 1 && v.counters().applied == 5);
	v.apply(Op(16, 13, 0, 1, 45), 10, 4);   // teleport to plot 45 = (5, 4)
	v.apply(Op(17, 30, 0, 1, 45, 51), 10, 3);   // rebase to plot 51 = (1, 5)
	cu::UnitScene g1 = Scene({Unit(0, 1, 3, 2, 20, 1)});
	v.applyTo(g1, 1);
	CHECK(g1.units[0].plot_x == 1 && g1.units[0].plot_y == 5 && g1.units[0].facing == 3);
	v.release(0, 1);
	v.release(1, 7);
	v.release(1, 7);
	CHECK(v.views() == 0 && v.counters().released == 2);
	cu::UnitScene h1 = Scene({Unit(0, 1, 3, 2, 20, 1)});
	v.applyTo(h1, 1);
	CHECK(h1.units.size() == 1 && h1.units[0].plot_x == 3);   // the table again
	v.clear();
	CHECK(!v.freeze(0, 1));   // the load cleared the remembered frame too
}

#ifdef UNITS_QUEUE_CORE
// ---------------------------------------------------------------------------------------------- ticket 5171: UnitsCore
// server.exe's SrvOptions() (server/src/srv_options.cpp) for the render units: every option at its default
static Vp64Opt::Options g_options;
const Vp64Opt::Options& SrvOptions() { return g_options; }

namespace {
namespace ca = c5r::unitanim;
std::vector<std::string> g_log;
void Log(const char* line) { g_log.push_back(line); }
size_t LogCount(const std::string& needle)
{
	size_t n = 0;
	for(const std::string& l : g_log)
		n += l.find(needle) != std::string::npos;
	return n;
}

struct FakePort : FeedPort
{
	std::vector<SrvFeed::UnitRecord> units;
	std::vector<SrvFeed::PlayerRecord> players;
	void copyUnits(std::vector<SrvFeed::UnitRecord>& out, uint32_t& g) override
	{
		out = units;
		g = 0;
	}
	void copyPlayers(std::vector<SrvFeed::PlayerRecord>& out) override { out = players; }
	bool unitDatabase(std::wstring&, uint32_t&) override { return false; }
};

const uint8_t V = cu::kFlagVisible, E = cu::kFlagEmbarked;
const int W = 10;   // the feed's map width (BatchOf); plot = y * W + x

SrvFeed::UnitRecord Rec(int id, int plot, uint8_t flags)
{
	SrvFeed::UnitRecord r;
	memset(&r, 0, sizeof(r));
	r.owner = 0;
	r.id = id;
	r.unitType = 7;
	r.plot = plot;
	r.facing = 2;
	r.flags = flags;
	r.maxHP = 100;
	return r;
}

SrvFeed::Event Ev(uint32_t seq, uint16_t kind, int id, int a2 = 0, int plot = -1, int turn = 1, int a3 = 0)
{
	SrvFeed::Event e;
	memset(&e, 0, sizeof(e));
	e.seq = seq;
	e.kind = kind;
	e.plot = plot;
	e.turn = turn;
	e.a[0] = 0;
	e.a[1] = id;
	e.a[2] = a2;
	e.a[3] = a3;
	return e;
}

int FloatBits(float f)
{
	int i;
	memcpy(&i, &f, 4);
	return i;
}

// a kind-6 record (srv_remote.h UiRec::ToEvent): plot = the player, turn 1 arrival / 0 position, a[1..3] x, y, z
SrvFeed::Event Pos(uint32_t seq, int id, float x, float y, bool arrival = false)
{
	SrvFeed::Event e;
	memset(&e, 0, sizeof(e));
	e.seq = seq;
	e.kind = SrvFeed::kUiMirror;
	e.flags = kUiKindUnitPosition;
	e.plot = 0;
	e.turn = arrival ? 1 : 0;
	e.a[0] = id;
	e.a[1] = FloatBits(x);
	e.a[2] = FloatBits(y);
	e.a[3] = FloatBits(0);
	return e;
}

SrvFeed::Batch BatchOf(std::vector<SrvFeed::Event> ev)
{
	SrvFeed::Batch b;
	b.events = std::move(ev);
	b.width = W;
	b.height = 8;
	return b;
}

// a kind 12 with its path (appended to b.paths / b.pathPlots; a[2] = its index)
SrvFeed::Event Move(SrvFeed::Batch& b, uint32_t seq, int id, std::vector<int32_t> plots, int turn = 1)
{
	SrvFeed::PathEntry pe;
	pe.seq = seq;
	pe.first = (uint32_t)b.pathPlots.size();
	pe.length = (uint32_t)plots.size();
	b.paths.push_back(pe);
	b.pathPlots.insert(b.pathPlots.end(), plots.begin(), plots.end());
	return Ev(seq, SrvFeed::kUnitMoved, id, (int)b.paths.size() - 1, -1, turn);
}

Lookups TestLookups()
{
	Lookups l;
	l.units = {{7, "UNIT_WARRIOR"}};
	l.colours = {{3, "PLAYERCOLOR_POLYNESIA"}};
	l.civs = {{5, "CIVILIZATION_POLYNESIA"}};
	l.eras = {{0, "ERA_ANCIENT"}};
	l.artStyles = {{5, "ARTSTYLE_POLYNESIAN"}};
	l.lastEmbarkArtEra = 4;
	l.allWaterEra = 3;
	l.embarkOverride = {{5, "ART_DEF_UNIT_U_POLYNESIAN_WAR_CANOE"}};
	return l;
}

std::string Kinds(const ca::TimelineFrame& f)
{
	std::string s;
	for(const ca::TimelineEvent& e : f.events)
		s += std::string(s.empty() ? "" : ",") + ca::eventKindName(e.kind) + ":" + std::to_string(e.id);
	return s;
}

// One UnitsCore in mode exe with its controller and a flat 10 x 8 grid (hexToWorld as test_scene_units' Grid()).
struct Rig
{
	FakePort port;
	UnitsCore core;
	AnimFeed af;
	c5r::heightfield::HeightGrid g;
	BuiltFrame bf;
	ca::TimelineFrame f;
	std::vector<cu::PlayerInput> pl;
	int64_t frame = 10;
	double t = 0;
	uint32_t seq = 0;
	explicit Rig(bool hold = true) : core(port, Log)
	{
		g.mapW = 10;
		g.mapH = 12;
		g.samplesX = g.mapW * 64;
		g.samplesY = g.mapH * 64;
		g.h.assign((size_t)g.samplesX * g.samplesY, 0);
		g.hexToWorld[0] = 64;
		g.hexToWorld[4] = 32;
		g.hexToWorld[5] = 64;
		g.hexToWorld[10] = 1;
		g.hexToWorld[15] = 1;
		port.players.resize(1);
		memset(&port.players[0], 0, sizeof(port.players[0]));
		port.players[0].player = 0;
		port.players[0].team = 0;
		port.players[0].alive = 1;
		port.players[0].colour = 3;
		port.players[0].civilization = 5;
		port.players[0].era = 0;
		port.players[0].artStyle = 5;
		core.setDatabase(TestLookups(), nullptr);
		core.setPositionsExe(true);
#ifndef UNITS_QUEUE_MAIN_API
		core.setHoldWalkEmbarks(hold);
		af.setMoveWaitsFirstPos(false);   // ticket 5176: these cases test 5171 at main's move timing (moveheld_embark: on)
#else
		(void)hold;
#endif
		core.setAnimFeed(&af);
	}
	uint32_t s() { return ++seq; }
	void batch(const SrvFeed::Batch& b)
	{
		t += 10;
		core.onBatch(b, t);
	}
	void draw() { core.build(nullptr, &g, t, bf, frame++); }
	std::string close()
	{
		af.close(core, t, frame - 1, f, pl);
		return Kinds(f);
	}
	// creates the units at their records' plots, starts the controller and gives each a first position at its plot
	void begin()
	{
		std::vector<SrvFeed::Event> ev;
		for(const SrvFeed::UnitRecord& r : port.units)
			ev.push_back(Ev(s(), SrvFeed::kUnitCreated, r.id, 7, r.plot));
		batch(BatchOf(ev));
		draw();
		af.start();
		close();
		std::vector<SrvFeed::Event> pos;
		for(const SrvFeed::UnitRecord& r : port.units)
			pos.push_back(Pos(s(), r.id, cx(r.plot), cy(r.plot)));
		batch(BatchOf(pos));
		draw();
		close();
	}
	SrvFeed::UnitRecord& rec(int id)
	{
		for(SrvFeed::UnitRecord& r : port.units)
			if(r.id == id)
				return r;
		return port.units[0];
	}
	float cx(int plot)
	{
		float x = 0, y = 0;
		cu::plotCentre(g, plot % W, plot / W, x, y);
		return x;
	}
	float cy(int plot)
	{
		float x = 0, y = 0;
		cu::plotCentre(g, plot % W, plot / W, x, y);
		return y;
	}
	// a position of unit id at (x, y), then a drawn frame: -1 not drawn, 0 land art, 1 embarked art
	int posAt(int id, float x, float y)
	{
		batch(BatchOf({Pos(s(), id, x, y)}));
		return drawn(id);
	}
	int drawn(int id)
	{
		draw();
		for(const cu::UnitInput& u : bf.copies[1].units)
			if(u.id == id)
				return (u.flags & E) ? 1 : 0;
		return -1;
	}
	float rootX(int id)
	{
		for(const cu::UnitInput& u : bf.copies[1].units)
			if(u.id == id)
				return u.has_root ? u.root_x : -1.0e9f;
		return -2.0e9f;
	}
	std::string artRow(int id)
	{
		for(const cu::UnitInput& u : bf.copies[1].units)
			if(u.id == id)
				return u.art_row;
		return "(none)";
	}
};

// The DLL's call of a land unit ordered onto water (5168, CvUnit::move): the hops so far (kind 12, `hops`), the embark
// (kind 21 on the last of them, pOldPlot), the rest of the move (kind 12, `rest`); the table after it: `dest`, flags.
void EmbarkCall(Rig& r, int id, std::vector<int32_t> hops, bool embark, std::vector<int32_t> rest, int dest, uint8_t flagsAfter)
{
	SrvFeed::Batch b = BatchOf({});
	b.events.push_back(Move(b, r.s(), id, hops));
	b.events.push_back(Ev(r.s(), SrvFeed::kUnitEmbark, id, embark ? 1 : 0, hops.back()));
	if(!rest.empty())
		b.events.push_back(Move(b, r.s(), id, rest));
	r.rec(id).plot = dest;
	r.rec(id).flags = flagsAfter;
	r.batch(b);
}

// (1) out: S 22 -> A..C = 23, 24, embark at 24, D = 25. The figure keeps its land art at S, B, half-way, 6 units short of C
// and at C itself (the EXE pauses there before it swaps, 17.7.6 [L]); its root follows every position (the walk's stream
// is not delayed: no F7, positions in the walk). The EXE's arrival record on C (posted in the frame it swaps) gives the
// swap and the queued move; the walk stays open (no arrive, the root kept); then the boat; the last arrival ends the walk.
void TestOut()
{
	Rig r;
	r.port.units = {Rec(1001, 22, V)};
	r.begin();
	const PosCounters& p = r.core.posCounters();
	const uint64_t pos0 = p.positions;
	EmbarkCall(r, 1001, {23, 24}, true, {25}, 25, V | E);
	CHECK(r.drawn(1001) == 0);   // the land art while the EXE has not shown the walk
	CHECK(r.close() == "move:1001");
	CHECK(r.core.walking(0, 1001) && p.moves == 2 && p.walks == 1);   // the second kind 12 was taken (the walk goes on)
	CHECK(r.core.frozen(0, 1001));
	SrvFeed::UnitRecord rec;
	CHECK(r.core.record(0, 1001, rec) && !(rec.flags & E) && rec.plot == 25);   // AnimFeed's view (4739's follow)
	CHECK(r.posAt(1001, r.cx(23), r.cy(23)) == 0 && r.rootX(1001) == r.cx(23));
	// the controller may turn the walking figure (4772's headings); no model swap, no move
	const std::string k1 = r.close();
	CHECK(k1.find("create") == std::string::npos && k1.find("remove") == std::string::npos && k1.find("move") == std::string::npos);
	const float midX = (r.cx(23) + r.cx(24)) / 2;
	CHECK(r.posAt(1001, midX, r.cy(24)) == 0 && r.rootX(1001) == midX);
	CHECK(r.posAt(1001, r.cx(24) - 6, r.cy(24)) == 0);
	const std::string k2 = r.close();
	CHECK(k2.find("create") == std::string::npos && k2.find("move") == std::string::npos);
	CHECK(p.positions == pos0 + 3 && p.inWalk >= 3 && p.beforeMove == 0);
	CHECK(r.posAt(1001, r.cx(24) + 1, r.cy(24)) == 0);   // at C, the EXE's pause: still the land art
	CHECK(r.posAt(1001, r.cx(24) + 1, r.cy(24)) == 0);
	r.batch(BatchOf({Pos(r.s(), 1001, 0, 0, true)}));   // the arrival record on C, in the frame of the EXE's swap
	CHECK(r.drawn(1001) == 1 && r.artRow(1001) == "ART_DEF_UNIT_U_POLYNESIAN_WAR_CANOE" && r.rootX(1001) == r.cx(24) + 1);
	CHECK(!r.core.frozen(0, 1001) && r.core.walking(0, 1001));
	CHECK(r.close() == "remove:1001,create:1001,move:1001");
	CHECK(r.posAt(1001, r.cx(25), r.cy(25)) == 1 && r.rootX(1001) == r.cx(25));
	r.batch(BatchOf({Pos(r.s(), 1001, r.cx(25), r.cy(25), true)}));
	CHECK(r.drawn(1001) == 1 && !r.core.walking(0, 1001));
	CHECK(r.close() == "arrive:1001");
	CHECK(p.quietEnds == 0 && p.beforeMove == 0);
#ifndef UNITS_QUEUE_MAIN_API
	CHECK(p.ewHeld == 1 && p.ewQueued == 2 && p.ewGiven == 2 && p.ewByArrival == 2 && p.ewWalkGoesOn == 1 && p.ewByPass == 0 &&
	      p.ewFrames >= 6);
	CHECK(p.arrived == 1 && p.arrivals >= 2);   // the walk ended once, by its last arrival
	CHECK(p.visQueued == 0 && p.visFrozen == 0 && p.visGiven == 0);   // 0973's counters untouched
	CHECK(r.core.walkEmbarksWaiting() == 0 && r.core.visualsWaiting() == 0);
#endif
}

// (2) in: an embarked unit at 26 sails 25, disembarks at 25 (pOldPlot) onto land 24: boat until 25, land art after
void TestIn()
{
	Rig r;
	r.port.units = {Rec(1002, 26, V | E)};
	r.begin();
	CHECK(r.drawn(1002) == 1);
	EmbarkCall(r, 1002, {25}, false, {24}, 24, V);
	CHECK(r.drawn(1002) == 1);
	CHECK(r.posAt(1002, r.cx(26) - 20, r.cy(26)) == 1);
	CHECK(r.posAt(1002, r.cx(25) + 5, r.cy(25)) == 1);
	CHECK(r.posAt(1002, r.cx(25) + 3, r.cy(25)) == 1);
	r.batch(BatchOf({Pos(r.s(), 1002, 0, 0, true)}));
	CHECK(r.drawn(1002) == 0 && r.artRow(1002).empty() && r.core.walking(0, 1002));
	CHECK(r.close() == "move:1002,remove:1002,create:1002,move:1002");
	CHECK(r.posAt(1002, r.cx(24), r.cy(24)) == 0);
}

// (3) a kind 21 with no walk open passes at once (as before): also the hidden-embark flush, which the DLL posts at setXY
// before the move it shows (hidden-embarks.md 1): 21, then the kind 12, the EXE swaps first and walks
void TestNoWalk()
{
	Rig r;
	r.port.units = {Rec(1003, 24, V), Rec(1004, 34, V)};
	r.begin();
	r.rec(1003).flags = V | E;
	r.batch(BatchOf({Ev(r.s(), SrvFeed::kUnitEmbark, 1003, 1, 24)}));
	CHECK(r.drawn(1003) == 1 && !r.core.frozen(0, 1003));
	CHECK(r.close() == "remove:1003,create:1003");
	SrvFeed::Batch b = BatchOf({Ev(r.s(), SrvFeed::kUnitEmbark, 1004, 1, 34)});
	b.events.push_back(Move(b, r.s(), 1004, {35}));
	r.rec(1004).flags = V | E;
	r.rec(1004).plot = 35;
	r.batch(b);
	CHECK(r.drawn(1004) == 1 && !r.core.frozen(0, 1004) && r.core.walking(0, 1004));
	CHECK(r.close() == "remove:1004,create:1004,move:1004");
#ifndef UNITS_QUEUE_MAIN_API
	CHECK(r.core.posCounters().ewHeld == 0);
#endif
}

// (4) the hidden-embark flush of a unit whose earlier walk is still open (the EXE still walks it to 33): held until that
// walk ends on the flush's plot (its arrival), as the EXE plays it
void TestFlushBehindWalk()
{
	Rig r;
	r.port.units = {Rec(1005, 31, V)};
	r.begin();
	SrvFeed::Batch b = BatchOf({});
	b.events.push_back(Move(b, r.s(), 1005, {32, 33}));
	r.rec(1005).plot = 33;
	r.batch(b);
	r.draw();
	r.close();
	r.rec(1005).flags = V | E;
	r.batch(BatchOf({Ev(r.s(), SrvFeed::kUnitEmbark, 1005, 1, 33)}));
	CHECK(r.drawn(1005) == 0 && r.core.frozen(0, 1005));
	CHECK(r.posAt(1005, r.cx(32), r.cy(32)) == 0);
	CHECK(r.posAt(1005, r.cx(33), r.cy(33)) == 0);
	r.batch(BatchOf({Pos(r.s(), 1005, 0, 0, true)}));
	CHECK(r.drawn(1005) == 1 && !r.core.walking(0, 1005) && !r.core.frozen(0, 1005));
	CHECK(r.close() == "remove:1005,create:1005,arrive:1005");
}

// (5) a load drops the queue; (6) the bound gives it (a unit event kHoldTeleportTurns turns after the queued one)
void TestLoadAndBound()
{
	Rig r;
	r.port.units = {Rec(1006, 22, V), Rec(1007, 42, V), Rec(1008, 52, V)};
	r.begin();
	EmbarkCall(r, 1006, {23, 24}, true, {25}, 25, V | E);
	CHECK(r.core.frozen(0, 1006));
	r.batch(BatchOf({Ev(r.s(), SrvFeed::kLoadBegin, 0)}));
	CHECK(!r.core.frozen(0, 1006) && !r.core.walking(0, 1006));
#ifndef UNITS_QUEUE_MAIN_API
	CHECK(r.core.posCounters().ewDropped == 2 && r.core.walkEmbarksWaiting() == 0);
#endif
	Rig q;
	q.port.units = {Rec(1007, 42, V), Rec(1008, 52, V)};
	q.begin();
	EmbarkCall(q, 1007, {43, 44}, true, {45}, 45, V | E);
	CHECK(q.posAt(1007, q.cx(43), q.cy(43)) == 0);   // a first position: F9's start bound (0974) is not the one tested
	q.batch(BatchOf({Ev(q.s(), SrvFeed::kUnitShouldDimFlag, 1008, 0, 52, 2)}));
	CHECK(q.drawn(1007) == 0 && q.core.frozen(0, 1007));   // turn 2: still held
	q.batch(BatchOf({Ev(q.s(), SrvFeed::kUnitShouldDimFlag, 1008, 0, 52, 3)}));
	CHECK(q.drawn(1007) == 1 && !q.core.frozen(0, 1007));
#ifndef UNITS_QUEUE_MAIN_API
	CHECK(q.core.posCounters().ewByTurn == 2 && LogCount("the walk embark of unit (0, 1007) given by the bound") == 1);
	CHECK(LogCount("units: positions: walk embarks held at turn 3: held=1 queued=2 given=2") >= 1);
#endif
}

// (7) the walk's arrival, (8) F9's end of the walk, (9) a teleport and (10) a combat naming the unit give the queue
void TestOtherReleases()
{
	Rig r;
	r.port.units = {Rec(1011, 22, V), Rec(1012, 42, V), Rec(1013, 62, V), Rec(1014, 72, V)};
	r.begin();
	EmbarkCall(r, 1011, {23, 24}, true, {}, 25, V | E);
	CHECK(r.drawn(1011) == 0);
	r.batch(BatchOf({Pos(r.s(), 1011, r.cx(23), r.cy(23), true)}));
	CHECK(r.drawn(1011) == 1 && !r.core.walking(0, 1011));
	EmbarkCall(r, 1012, {43, 44}, true, {45}, 45, V | E);
	CHECK(r.posAt(1012, r.cx(43), r.cy(43)) == 0);
	for(int i = 0; i <= (int)(kWalkQuietMs / 20.0) + 2; ++i)   // ticket 5150: F9 in time (was kWalkQuietFrames + 2 frames)
	{
		r.t += 20;
		r.draw();
	}
	CHECK(r.drawn(1012) == 1 && !r.core.walking(0, 1012) && r.core.posCounters().quietEnds == 1);
	EmbarkCall(r, 1013, {63, 64}, true, {65}, 65, V | E);
	CHECK(r.drawn(1013) == 0);
	r.rec(1013).plot = 66;
	r.batch(BatchOf({Ev(r.s(), SrvFeed::kUnitTeleported, 1013, 66, -1)}));
	CHECK(r.drawn(1013) == 1 && !r.core.frozen(0, 1013) && !r.core.walking(0, 1013));
	EmbarkCall(r, 1014, {73, 74}, true, {75}, 75, V | E);
	CHECK(r.drawn(1014) == 0);
	SrvFeed::Batch cb = BatchOf({Ev(r.s(), SrvFeed::kUnitCombat, 1014, 0, 74)});
	SrvFeed::CombatRecord c;
	memset(&c, 0, sizeof(c));
	c.seq = cb.events[0].seq;
	c.kind = SrvFeed::kUnitCombat;
	c.plot = 74;
	c.attackerOwner = 0;
	c.attackerUnit = 1014;
	c.attackerCity = -1;
	c.defenderOwner = 0;
	c.defenderUnit = 1011;
	c.defenderCity = -1;
	cb.combats = {c};
	r.batch(cb);
	CHECK(!r.core.frozen(0, 1014));
	SrvFeed::UnitRecord rec;
	CHECK(r.core.record(0, 1014, rec) && (rec.flags & E));
#ifndef UNITS_QUEUE_MAIN_API
	const PosCounters& p = r.core.posCounters();
	CHECK(p.ewByArrival == 1 && p.ewByQuiet == 2 && p.ewByTeleport == 2 && p.ewByFight == 2 && p.ewHeld == 4);
	CHECK(p.ewQueued == p.ewGiven + p.ewDropped + r.core.walkEmbarksWaiting());
#endif
}

// (11) a unit whose newest position is already at the embark plot is not held (the EXE is there); (12) two embarks in one
// walk each wait for their own arrival; (13) the backup without an arrival: the walk leaving the plot gives the queue
void TestEdges()
{
	Rig r;
	r.port.units = {Rec(1021, 22, V), Rec(1022, 42, V), Rec(1023, 62, V)};
	r.begin();
	SrvFeed::Batch b = BatchOf({});
	b.events.push_back(Move(b, r.s(), 1021, {23, 24}));
	r.rec(1021).plot = 24;
	r.batch(b);
	CHECK(r.posAt(1021, r.cx(24), r.cy(24)) == 0);
	r.rec(1021).flags = V | E;
	r.rec(1021).plot = 25;
	SrvFeed::Batch b2 = BatchOf({Ev(r.s(), SrvFeed::kUnitEmbark, 1021, 1, 24)});
	b2.events.push_back(Move(b2, r.s(), 1021, {25}));
	r.batch(b2);
	CHECK(r.drawn(1021) == 1 && !r.core.frozen(0, 1021));
	// 42 -> 43 (embark at 43) -> 44 (disembark at 44) -> 45
	SrvFeed::Batch t = BatchOf({});
	t.events.push_back(Move(t, r.s(), 1022, {43}));
	t.events.push_back(Ev(r.s(), SrvFeed::kUnitEmbark, 1022, 1, 43));
	t.events.push_back(Move(t, r.s(), 1022, {44}));
	t.events.push_back(Ev(r.s(), SrvFeed::kUnitEmbark, 1022, 0, 44));
	t.events.push_back(Move(t, r.s(), 1022, {45}));
	r.rec(1022).plot = 45;
	r.batch(t);
	CHECK(r.drawn(1022) == 0);
	CHECK(r.posAt(1022, r.cx(43), r.cy(43)) == 0);
	r.batch(BatchOf({Pos(r.s(), 1022, 0, 0, true)}));   // the arrival on 43: the embark, the walk goes on
	CHECK(r.drawn(1022) == 1 && r.core.walking(0, 1022) && r.core.frozen(0, 1022));
	CHECK(r.posAt(1022, (r.cx(43) + r.cx(44)) / 2, r.cy(44)) == 1);
	CHECK(r.posAt(1022, r.cx(44), r.cy(44)) == 1);
	r.batch(BatchOf({Pos(r.s(), 1022, 0, 0, true)}));   // the arrival on 44: the disembark
	CHECK(r.drawn(1022) == 0 && r.core.walking(0, 1022) && !r.core.frozen(0, 1022));
	CHECK(r.posAt(1022, r.cx(45), r.cy(45)) == 0);
	r.batch(BatchOf({Pos(r.s(), 1022, 0, 0, true)}));
	CHECK(r.drawn(1022) == 0 && !r.core.walking(0, 1022));
	// no arrival on the plot (a dropped record): the walk leaving the plot gives it
	EmbarkCall(r, 1023, {63, 64}, true, {65}, 65, V | E);
	CHECK(r.posAt(1023, r.cx(64) - 20, r.cy(64) + 8) == 0);
	CHECK(r.posAt(1023, r.cx(64), r.cy(64) + 8) == 0);   // 8 units off, the nearest
	CHECK(r.posAt(1023, r.cx(64) + 1, r.cy(64) + 8) == 0);   // within kEmbarkPassUnits of the nearest: still waits
	CHECK(r.posAt(1023, r.cx(64) + 12, r.cy(64) + 8) == 1);   // moving away: given
#ifndef UNITS_QUEUE_MAIN_API
	const PosCounters& p = r.core.posCounters();
	CHECK(p.ewNotHeld == 1 && p.ewHeld == 3 && p.ewByArrival == 4 && p.ewWalkGoesOn == 2 && p.ewByPass == 2);
	CHECK(LogCount("units: positions: the walk embark of unit (0, 1023) given as the walk left its plot") == 1);
	CHECK(LogCount("units: positions: the walk embark of unit (0, 1022) given by the arrival on its plot, the walk goes on") == 2);
#endif
}

#ifndef UNITS_QUEUE_MAIN_API
// (14) the switch off: main's rule byte for byte (the art at the DLL's call)
void TestOff()
{
	Rig r(false);
	const size_t lines0 = LogCount("walk embarks held");
	r.port.units = {Rec(1031, 22, V)};
	r.begin();
	CHECK(!r.core.holdWalkEmbarks());
	EmbarkCall(r, 1031, {23, 24}, true, {25}, 25, V | E);
	CHECK(r.drawn(1031) == 1 && !r.core.frozen(0, 1031));
	CHECK(r.close() == "move:1031,remove:1031,create:1031,move:1031");
	r.batch(BatchOf({Ev(r.s(), SrvFeed::kUnitShouldDimFlag, 1031, 0, 25, 2)}));   // a new turn: no 5171 line
	CHECK(r.core.posCounters().ewHeld == 0 && LogCount("walk embarks held") == lines0);
}
#endif
}  // namespace
#endif

int main()
{
#ifdef UNITS_QUEUE_CORE
	TestOut();
	TestIn();
	TestNoWalk();
	TestFlushBehindWalk();
	TestLoadAndBound();
	TestOtherReleases();
	TestEdges();
#ifndef UNITS_QUEUE_MAIN_API
	TestOff();
#else
	(void)&LogCount;
#endif
#endif
	TestWaitsKinds();
	TestTwoFightsOneUnit();
	TestOutOfOrderEnd();
	TestUnknownEnd();
	TestLoadDuringFight();
	TestOverflowUnit();
	TestOverflowTotal();
	TestView();
#ifdef QUEUE_TEST_INJECT_FAIL
	CHECK(!"injected");
	printf("FAIL injected\n");
#endif
	printf("test_units_queue: %d passed, %d failed\n", g_pass, g_fail);
	return g_fail ? 1 : 0;
}
