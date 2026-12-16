// test_aircraft_damage_smoke.cpp - tests of AircraftDamageSmoke (epic 0455, ticket 4989; server/src/extras/units/
// srv_unit_damage_smoke.h): the hit-point threshold, the choice per unit, the scene through the units seam (which units the
// built frame names in BuiltFrame::smoke: flying and damaged, held in a fight and damaged; never parked, healthy, dead or
// not drawn; a held unit keeps its smoke while the seam drops its root), the module's particle request (only while the
// extra runs), the flag off (E2: the scene field for field as without the module) and E5/E6, the maker's place (last).
// Written 2026-12-08 for this repository. SPDX-License-Identifier: GPL-3.0-or-later
// Build: build_units_extras_tests.py --test test_aircraft_damage_smoke. Run: test_aircraft_damage_smoke.exe [case ...];
// "CASE <name> PASS|FAIL <why>" per case. Exit: 0 every case passed, 1 a case failed, 2 no case matched. No install.
#include <windows.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "units/srv_units_core.h"
#include "extras/units/srv_units_extras.h"
#include "extras/units/srv_unit_damage_smoke.h"
#include "c5r/heightfield/heightfield.h"
#include "srv_options.h"

// server.exe's SrvOptions() (server/src/srv_options.cpp) for the render units: every option at its default
static Vp64Opt::Options g_options;
const Vp64Opt::Options& SrvOptions() { return g_options; }

using namespace srvunits;
namespace cu = c5r::units;
using srvextras::DamageSmokeChoice;
using srvextras::DamageSmokeCounts;

namespace {

std::vector<std::string> g_log;
std::string g_fail;

void Log(const char* line) { g_log.push_back(line); }

#define EXPECT(c)                                                                                                          \
	do                                                                                                                     \
	{                                                                                                                      \
		if(!(c))                                                                                                           \
		{                                                                                                                  \
			char b_[512];                                                                                                  \
			snprintf(b_, sizeof(b_), "line %d: %s", __LINE__, #c);                                                       \
			g_fail = b_;                                                                                                   \
			return false;                                                                                                  \
		}                                                                                                                  \
	} while(0)

size_t LogCount(const std::string& needle)
{
	size_t n = 0;
	for(const std::string& l : g_log)
		n += l.find(needle) != std::string::npos;
	return n;
}

size_t Loud()
{
	size_t n = 0;
	for(const std::string& l : g_log)
		if(l.find("LOUD") != std::string::npos)
		{
			printf("  LOUD line: %s\n", l.c_str());
			++n;
		}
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

const int kWarrior = 7, kFighter = 8;
const int8_t kAir = 1, kLand = 2;

SrvFeed::UnitRecord Rec(int owner, int id, int type, int8_t domain, int plot, uint8_t flags, int16_t damage = 0)
{
	SrvFeed::UnitRecord r;
	memset(&r, 0, sizeof(r));
	r.owner = (int8_t)owner;
	r.id = id;
	r.unitType = type;
	r.domain = domain;
	r.plot = plot;
	r.facing = 2;
	r.flags = flags;
	r.damage = damage;
	r.maxHP = 100;
	r.seq = 1;
	return r;
}

SrvFeed::PlayerRecord Player(int p, int team, int activeTeam)
{
	SrvFeed::PlayerRecord r;
	memset(&r, 0, sizeof(r));
	r.player = (int8_t)p;
	r.team = (int8_t)team;
	r.alive = 1;
	r.colour = 3;
	r.civilization = 5;
	r.era = 0;
	r.artStyle = 5;
	r.activeTeam = activeTeam;
	return r;
}

SrvFeed::Event Ev(uint32_t seq, uint16_t kind, int owner, int id, int a2 = 0, int a3 = 0, int plot = -1)
{
	SrvFeed::Event e;
	memset(&e, 0, sizeof(e));
	e.seq = seq;
	e.kind = kind;
	e.plot = plot;
	e.turn = 1;
	e.a[0] = owner;
	e.a[1] = id;
	e.a[2] = a2;
	e.a[3] = a3;
	return e;
}

Lookups TestLookups()
{
	Lookups l;
	l.units = {{kWarrior, "UNIT_WARRIOR"}, {kFighter, "UNIT_FIGHTER"}};
	l.colours = {{3, "PLAYERCOLOR_POLYNESIA"}};
	l.civs = {{5, "CIVILIZATION_POLYNESIA"}};
	l.eras = {{0, "ERA_ANCIENT"}};
	l.artStyles = {{5, "ARTSTYLE_POLYNESIAN"}};
	return l;
}

// A flat synthetic height field (test_air_rebase_flight.cpp's)
c5r::heightfield::HeightGrid Grid()
{
	c5r::heightfield::HeightGrid g;
	g.mapW = 10;
	g.mapH = 12;
	g.samplesX = g.mapW * 64;
	g.samplesY = g.mapH * 64;
	g.h.assign((size_t)g.samplesX * g.samplesY, 0.0f);
	g.waterZ = -5.0f;
	g.hexToWorld[0] = 64;
	g.hexToWorld[4] = 32;
	g.hexToWorld[5] = 64;
	g.hexToWorld[10] = 1;
	g.hexToWorld[15] = 1;
	return g;
}

UnitExtraUnit XU(const SrvFeed::UnitRecord& r)
{
	UnitExtraUnit u;
	u.rec = &r;
	u.plotX = 3;
	u.plotY = 2;
	u.listed = true;
	u.facing = r.facing;
	return u;
}

Vp64Opt::ExtraState Forced(bool on)
{
	Vp64Opt::ExtraState s;
	s.on = on;
	s.value = on ? 1 : 0;
	s.why = on ? Vp64Opt::kExtraOn : Vp64Opt::kExtraFlagOff;
	s.decidedBy = Vp64Opt::kCount;
	return s;
}

// A stand-in flight (AirInterceptPatrol / AirRebaseFlight set io.flying, 5196): flies the named units, and with `root` also
// moves them (a root the seam must drop for a unit held in a fight)
struct FlyStandIn : srvextras::UnitExtra
{
	std::vector<int> ids;
	bool root = false;
	const char* name() const override { return "FlyStandIn"; }
	Vp64Opt::ExtraState state(const Vp64Opt::Options&) const override { return Forced(true); }
	bool unit(const UnitExtraUnit& u, UnitOverride& io, std::string&) override
	{
		for(int id : ids)
			if(u.rec && u.rec->id == id)
			{
				io.flying = true;
				if(root)
				{
					io.root = true;
					io.rootX = 100;
					io.rootY = 100;
				}
			}
		return true;
	}
};

// AircraftDamageSmoke with its state forced (made with no row: kCount; the row check is CaseOff's)
struct ForcedOn : srvextras::UnitExtra
{
	std::unique_ptr<srvextras::UnitExtra> in;
	bool on = true;
	ForcedOn() : in(srvextras::MakeAircraftDamageSmoke(Vp64Opt::kCount)) {}
	const char* name() const override { return in->name(); }
	bool configure(const Vp64Opt::Options&, std::string&) override { return true; }
	Vp64Opt::ExtraState state(const Vp64Opt::Options&) const override { return Forced(on); }
	bool beginFrame(const UnitExtrasFrame& f, std::string& why) override { return in->beginFrame(f, why); }
	bool unit(const UnitExtraUnit& u, UnitOverride& io, std::string& why) override { return in->unit(u, io, why); }
	bool wantsParticles() const override { return in->wantsParticles(); }
	const char* particleEffect() const override { return in->particleEffect(); }
};

std::unique_ptr<UnitsExtras> Module(std::vector<srvextras::UnitExtra*> xs, bool ours = true)
{
	std::vector<std::unique_ptr<srvextras::UnitExtra>> v;
	for(srvextras::UnitExtra* x : xs)
		v.emplace_back(x);
	std::unique_ptr<UnitsExtras> m = srvextras::MakeUnitsExtrasWith(std::move(v));
	m->setLog([](void*, const char* line) { Log(line); }, nullptr);
	m->configure(Vp64Opt::Options(), ours);
	return m;
}

bool CountsOf(ForcedOn* x, DamageSmokeCounts& c) { return x && srvextras::DamageSmokeCountsOf(*x->in, c); }

// The table, a 10 x 8 grid, active team 0; city at plot 23 = (3, 2):
//   4001 own fighter, 60 damage, flown          -> smokes
//   4002 own fighter, 0 damage, flown           -> healthy
//   4003 own fighter, 60 damage, parked         -> parked
//   4004 own fighter, 49 damage, flown          -> healthy (above half)
//   4005 own fighter, 50 damage, flown          -> smokes (exactly half)
//   4006 warrior, 80 damage                     -> not an aircraft
//   4007 own fighter, 70 damage, flown, dead    -> dead
//   2001 player 1's fighter, 90 damage, flown   -> smokes (a drawn aircraft of any team)
struct Fixture
{
	FakePort port;
	UnitsCore core;
	c5r::heightfield::HeightGrid grid;
	uint32_t seq = 1;
	Fixture() : core(port, Log), grid(Grid())
	{
		const uint8_t v = cu::kFlagVisible;
		port.players = {Player(0, 0, 0), Player(1, 1, 0)};
		port.units = {Rec(0, 4001, kFighter, kAir, 23, v, 60), Rec(0, 4002, kFighter, kAir, 23, v, 0),
		              Rec(0, 4003, kFighter, kAir, 23, v, 60), Rec(0, 4004, kFighter, kAir, 23, v, 49),
		              Rec(0, 4005, kFighter, kAir, 23, v, 50), Rec(0, 4006, kWarrior, kLand, 23, v, 80),
		              Rec(0, 4007, kFighter, kAir, 23, (uint8_t)(v | cu::kFlagDead), 70),
		              Rec(1, 2001, kFighter, kAir, 25, v, 90)};
		core.setDatabase(TestLookups(), nullptr);
		std::vector<SrvFeed::Event> ev;
		for(const SrvFeed::UnitRecord& u : port.units)
			ev.push_back(Ev(seq++, SrvFeed::kUnitCreated, u.owner, u.id, u.unitType, 0, u.plot));
		SrvFeed::Batch b;
		b.events = std::move(ev);
		b.width = 10;
		b.height = 8;
		core.onBatch(b, 1000);
	}
};

bool Has(const BuiltFrame& b, int owner, int id)
{
	for(int64_t k : b.smoke)
		if(k == UnitKeyOf(owner, id))
			return true;
	return false;
}

const cu::UnitInput* Find(const BuiltFrame& f, int owner, int id)
{
	for(const cu::UnitInput& u : f.copies[1].units)
		if(u.player == owner && u.id == id)
			return &u;
	return nullptr;
}

// ------------------------------------------------------------------------------------------------------------- cases
// At or below half: 2 x damage >= maxHP, damage > 0, maxHP > 0
bool CaseThreshold()
{
	using srvextras::DamagedForSmoke;
	EXPECT(!DamagedForSmoke(0, 100) && !DamagedForSmoke(49, 100) && DamagedForSmoke(50, 100) && DamagedForSmoke(99, 100));
	EXPECT(DamagedForSmoke(100, 100) && DamagedForSmoke(1, 1) && DamagedForSmoke(1, 2) && !DamagedForSmoke(0, 1));
	EXPECT(!DamagedForSmoke(50, 101) && DamagedForSmoke(51, 101));   // an odd maxHP: at or below half, never rounded up
	EXPECT(!DamagedForSmoke(0, 0) && !DamagedForSmoke(50, 0) && !DamagedForSmoke(-5, 100) && !DamagedForSmoke(50, -100));
	EXPECT(DamagedForSmoke(32767, 32767) && !DamagedForSmoke(16383, 32767) && DamagedForSmoke(16384, 32767));   // no overflow
	EXPECT(std::string(srvextras::kDamageSmokeEffect) == "ART_DEF_VEFFECT_TRAIL_PLANE_DEATH_02");
	return true;
}

bool CaseChoice()
{
	using srvextras::ChooseDamageSmoke;
	const SrvFeed::UnitRecord air = Rec(0, 1, kFighter, kAir, 23, cu::kFlagVisible, 60),
	                          healthy = Rec(0, 2, kFighter, kAir, 23, cu::kFlagVisible, 10),
	                          land = Rec(0, 3, kWarrior, kLand, 23, cu::kFlagVisible, 90),
	                          dead = Rec(0, 4, kFighter, kAir, 23, cu::kFlagDead, 60),
	                          dd = Rec(0, 5, kFighter, kAir, 23, cu::kFlagDelayedDeath, 60);
	DamageSmokeChoice c = ChooseDamageSmoke(XU(air), true, false);
	EXPECT(c.kind == DamageSmokeChoice::Flying && c.smoke);
	c = ChooseDamageSmoke(XU(air), false, false);
	EXPECT(c.kind == DamageSmokeChoice::Parked && !c.smoke);
	UnitExtraUnit held = XU(air);
	held.heldInFight = true;
	c = ChooseDamageSmoke(held, false, false);
	EXPECT(c.kind == DamageSmokeChoice::Held && c.smoke);
	c = ChooseDamageSmoke(held, true, false);
	EXPECT(c.kind == DamageSmokeChoice::Held && c.smoke);
	c = ChooseDamageSmoke(XU(healthy), true, false);
	EXPECT(c.kind == DamageSmokeChoice::Healthy && !c.smoke);
	UnitExtraUnit heldHealthy = XU(healthy);
	heldHealthy.heldInFight = true;
	EXPECT(ChooseDamageSmoke(heldHealthy, true, false).kind == DamageSmokeChoice::Healthy);
	EXPECT(ChooseDamageSmoke(XU(land), true, false).kind == DamageSmokeChoice::NotAircraft);
	EXPECT(ChooseDamageSmoke(XU(dead), true, false).kind == DamageSmokeChoice::Dead);
	EXPECT(ChooseDamageSmoke(XU(dd), true, false).kind == DamageSmokeChoice::Dead);
	UnitExtraUnit hidden = XU(air);
	hidden.listed = false;
	hidden.hiding = true;
	c = ChooseDamageSmoke(hidden, true, false);
	EXPECT(c.kind == DamageSmokeChoice::NotDrawn && !c.smoke);
	c = ChooseDamageSmoke(hidden, true, true);   // an extra before it shows the unit stock hides (a flight): drawn
	EXPECT(c.kind == DamageSmokeChoice::Flying && c.smoke);
	UnitExtraUnit none;
	EXPECT(ChooseDamageSmoke(none, true, true).kind == DamageSmokeChoice::NotAircraft && !ChooseDamageSmoke(none, true, true).smoke);
	return true;
}

// Through the seam: the flown and damaged units in BuiltFrame::smoke, nothing else; the extra moves nothing
bool CaseScene()
{
	g_log.clear();
	Fixture plain, f;
	FlyStandIn* fly = new FlyStandIn();
	fly->ids = {4001, 4002, 4004, 4005, 4006, 4007, 2001};
	ForcedOn* x = new ForcedOn();
	std::unique_ptr<UnitsExtras> m = Module({fly, x});
	EXPECT(m->anyOn() && LogCount("units extra AircraftDamageSmoke: in effect") == 1);
	EXPECT(m->wantsParticles() && m->particleEffect() && std::string(m->particleEffect()) == srvextras::kDamageSmokeEffect);
	f.core.setExtras(m.get());
	BuiltFrame b, bp;
	f.core.build(nullptr, &f.grid, 2000, b);
	plain.core.build(nullptr, &plain.grid, 2000, bp);
	EXPECT(b.smoke.size() == 3 && Has(b, 0, 4001) && Has(b, 0, 4005) && Has(b, 1, 2001));
	EXPECT(!Has(b, 0, 4002) && !Has(b, 0, 4003) && !Has(b, 0, 4004) && !Has(b, 0, 4006) && !Has(b, 0, 4007));
	EXPECT(bp.smoke.empty() && b.xforms.empty());
	// the drawn units field for field as without the module (the smoke moves nothing)
	EXPECT(b.copies[1].units.size() == bp.copies[1].units.size() && b.listed == bp.listed);
	for(size_t i = 0; i < bp.copies[1].units.size(); ++i)
	{
		const cu::UnitInput &u = bp.copies[1].units[i], &v = b.copies[1].units[i];
		EXPECT(u.id == v.id && u.has_root == v.has_root && u.root_x == v.root_x && u.root_y == v.root_y &&
		       u.formation_seed == v.formation_seed && u.fade_from == v.fade_from && u.damage == v.damage);
	}
	DamageSmokeCounts n;
	EXPECT(CountsOf(x, n) && n.frames == 1 && n.aircraft == 7 && n.flying == 3 && n.parked == 1 && n.healthy == 2 && n.dead == 1);
	// healed above half: no longer smokes; damaged again: smokes again
	auto send = [&](SrvFeed::Event e, double tMs) {
		SrvFeed::Batch bb;
		bb.events = {e};
		bb.width = 10;
		bb.height = 8;
		f.core.onBatch(bb, tMs);
	};
	f.port.units[0].damage = 40;
	f.port.units[0].seq = f.seq;
	send(Ev(f.seq++, SrvFeed::kUnitSetDamage, 0, 4001, 40, 60, 23), 3000);
	f.core.build(nullptr, &f.grid, 3000, b);
	EXPECT(!Has(b, 0, 4001) && Has(b, 0, 4005));
	f.port.units[0].damage = 75;
	f.port.units[0].seq = f.seq;
	send(Ev(f.seq++, SrvFeed::kUnitSetDamage, 0, 4001, 75, 40, 23), 3100);
	f.core.build(nullptr, &f.grid, 3100, b);
	EXPECT(Has(b, 0, 4001));
	// hidden by stock (the visible flag clear) and shown by no extra: not drawn, no smoke
	f.port.units[4].flags = 0;
	f.port.units[4].seq = f.seq;
	send(Ev(f.seq++, SrvFeed::kUnitVisibility, 0, 4005, 0, 0, 23), 3200);
	f.core.build(nullptr, &f.grid, 9000, b);   // after the fade out
	EXPECT(!Find(b, 0, 4005) && !Has(b, 0, 4005) && Has(b, 0, 4001));
	EXPECT(Loud() == 0);
	return true;
}

// Held in a fight: the seam keeps the smoke and drops the root an extra gave it (epic 0042's contract)
bool CaseHeld()
{
	g_log.clear();
	Fixture f;
	FlyStandIn* fly = new FlyStandIn();
	fly->ids = {4001};
	fly->root = true;
	ForcedOn* x = new ForcedOn();
	std::unique_ptr<UnitsExtras> m = Module({fly, x});
	f.core.setExtras(m.get());
	BuiltFrame b;
	f.core.build(nullptr, &f.grid, 2000, b);
	const cu::UnitInput* p = Find(b, 0, 4001);
	EXPECT(p && p->has_root && p->root_x == 100 && Has(b, 0, 4001));   // not held: flown and moved
	f.core.setHeldInFight(0, 4001, true);
	f.core.setHeldInFight(0, 4003, true);   // parked and damaged, now in a fight (an air strike): smokes
	f.core.build(nullptr, &f.grid, 2100, b);
	p = Find(b, 0, 4001);
	EXPECT(p && !p->has_root && Has(b, 0, 4001) && Has(b, 0, 4003));
	EXPECT(f.core.counters().xHeld >= 1);
	f.core.setHeldInFight(0, 4001, false);
	f.core.setHeldInFight(0, 4003, false);
	f.core.build(nullptr, &f.grid, 2200, b);
	EXPECT(Has(b, 0, 4001) && !Has(b, 0, 4003));
	DamageSmokeCounts n;
	EXPECT(CountsOf(x, n) && n.held >= 2);
	EXPECT(Loud() == 0);
	return true;
}

// E2: the flag off is the scene with no module and no particle request; E5; E6; the row check; the maker's place
bool CaseOff()
{
	g_log.clear();
	Fixture plain, f;
	FlyStandIn* fly = new FlyStandIn();
	fly->ids = {4001, 4005, 2001};
	ForcedOn* x = new ForcedOn();
	x->on = false;
	std::unique_ptr<UnitsExtras> m = Module({fly, x});
	EXPECT(LogCount("units AircraftDamageSmoke: off:") == 1 && !m->wantsParticles() && m->particleEffect() == nullptr);
	f.core.setExtras(m.get());
	BuiltFrame b, bp;
	f.core.build(nullptr, &f.grid, 2000, b);
	plain.core.build(nullptr, &plain.grid, 2000, bp);
	EXPECT(b.smoke.empty() && bp.smoke.empty());
	// the real extra under the default options: off (EnableVisualAdditions = 0), no request
	std::vector<std::unique_ptr<srvextras::UnitExtra>> v;
	v.emplace_back(srvextras::MakeAircraftDamageSmoke(Vp64Opt::kAircraftDamageSmoke));
	std::unique_ptr<UnitsExtras> mr = srvextras::MakeUnitsExtrasWith(std::move(v));
	mr->setLog([](void*, const char* line) { Log(line); }, nullptr);
	mr->configure(Vp64Opt::Options(), true);
	EXPECT(!mr->anyOn() && !mr->wantsParticles() && LogCount("AircraftDamageSmoke: off: EnableVisualAdditions = 0") == 1);
	// on by its options: in effect, the request names the effect
	Vp64Opt::Options on;
	on.value[Vp64Opt::kEnableVisualAdditions] = 1;
	on.value[Vp64Opt::kAircraftDamageSmoke] = 1;
	std::vector<std::unique_ptr<srvextras::UnitExtra>> v2;
	v2.emplace_back(srvextras::MakeAircraftDamageSmoke(Vp64Opt::kAircraftDamageSmoke));
	std::unique_ptr<UnitsExtras> mo = srvextras::MakeUnitsExtrasWith(std::move(v2));
	mo->setLog([](void*, const char* line) { Log(line); }, nullptr);
	mo->configure(on, true);
	EXPECT(mo->anyOn() && mo->wantsParticles() && std::string(mo->particleEffect()) == srvextras::kDamageSmokeEffect);
	// E5: ServerUnits = 0
	g_log.clear();
	std::unique_ptr<UnitsExtras> m5 = Module({new ForcedOn()}, false);
	EXPECT(!m5->anyOn() && !m5->wantsParticles() && LogCount("units extra AircraftDamageSmoke: off: ServerUnits = 0") == 1);
	// the row check (made with another option's id): configure refuses, one line, off
	std::string why;
	EXPECT(!srvextras::MakeAircraftDamageSmoke(Vp64Opt::kAirRebaseFlight)->configure(Vp64Opt::Options(), why) &&
	       why == "its option row is not AircraftDamageSmoke");
	why.clear();
	EXPECT(srvextras::MakeAircraftDamageSmoke(Vp64Opt::kAircraftDamageSmoke)->configure(Vp64Opt::Options(), why) && why.empty());
	// the maker list: AircraftDamageSmoke last (it reads the flying level the flights before it set)
	const std::vector<srvextras::UnitExtraMaker>& makers = srvextras::UnitExtraMakers();
	EXPECT(!makers.empty());
	std::unique_ptr<srvextras::UnitExtra> last = makers.back()();
	EXPECT(last && std::string(last->name()) == "AircraftDamageSmoke" && last->id() == Vp64Opt::kAircraftDamageSmoke &&
	       last->wantsParticles());
	for(size_t i = 0; i + 1 < makers.size(); ++i)
	{
		std::unique_ptr<srvextras::UnitExtra> e = makers[i]();
		EXPECT(e && !e->wantsParticles() && e->particleEffect() == nullptr);
	}
	// a module whose extra failed (E6) no longer asks for particles
	g_log.clear();
	struct Thrower : ForcedOn
	{
		bool unit(const UnitExtraUnit&, UnitOverride&, std::string&) override { throw std::runtime_error("boom"); }
	};
	Fixture ff;
	std::unique_ptr<UnitsExtras> mf = Module({new Thrower()});
	EXPECT(mf->wantsParticles());
	ff.core.setExtras(mf.get());
	BuiltFrame bf;
	ff.core.build(nullptr, &ff.grid, 2000, bf);
	EXPECT(!mf->wantsParticles() && bf.smoke.empty() && LogCount("units extra AircraftDamageSmoke: LOUD: failed") == 1);
	return true;
}

struct Case
{
	const char* name;
	bool (*fn)();
};

}  // namespace

int main(int argc, char** argv)
{
	const Case cases[] = {{"threshold", CaseThreshold}, {"choice", CaseChoice}, {"scene", CaseScene}, {"held", CaseHeld},
	                      {"off", CaseOff}};
	int ran = 0, failed = 0;
	for(const Case& c : cases)
	{
		bool want = argc < 2;
		for(int i = 1; i < argc; ++i)
			want |= strcmp(argv[i], c.name) == 0;
		if(!want)
			continue;
		++ran;
		g_fail.clear();
		bool ok = false;
		try
		{
			ok = c.fn();
		}
		catch(const std::exception& e)
		{
			g_fail = std::string("exception: ") + e.what();
		}
		printf("CASE %s %s %s\n", c.name, ok ? "PASS" : "FAIL", ok ? "" : g_fail.c_str());
		failed += ok ? 0 : 1;
	}
	if(!ran)
	{
		printf("no case matched\n");
		return 2;
	}
	printf("%d of %d cases passed\n", ran - failed, ran);
	return failed ? 1 : 0;
}
