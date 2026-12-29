// srv_units_anim.cpp - the controller fed from the server's unit scene (epic 0375, issue 4456). Contract: srv_units_anim.h.
// Written 2026-11-16 for this repository (GPL-3.0-or-later). No EXE code (D83): the mapping is unit-controller.md 3's and
// the controller is 0374's (c5r::unitanim), linked, not re-implemented.
#include "srv_units_anim.h"
#include "srv_fight_seam.h"   // ticket 5978

#include <algorithm>
#include <chrono>   // ticket 5347: ApplyTimes (steady clock; this file is also linked without srv_render_common)
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <iterator>
#include <map>

#include "c5r/units/draw.h"   // loadStringDatabases
#include "c5r/units/placement.h"   // 0685: facingYaw
#include "effects/srv_trigger_tap.h"   // issue 4722

namespace srvunits {

namespace cu = c5r::units;
namespace ca = c5r::unitanim;

// ---- Issue 4772: the walk's heading ---------------------------------------------------------------------------------
static const double kPi = 3.14159265358979323846;

int WalkDirection(float dx, float dy)
{
	if(!std::isfinite(dx) || !std::isfinite(dy) || (dx == 0.0f && dy == 0.0f))
		return -1;
	// heading(d) = 60 - 60 d degrees: d = (60 - heading) / 60, rounded to the nearest step
	const double h = std::atan2((double)dy, (double)dx) * 180.0 / kPi;
	double s = (60.0 - h) / 60.0;
	s = s - 6.0 * std::floor(s / 6.0);   // [0, 6)
	int d = (int)std::floor(s + 0.5);   // a tie (s = k + 0.5) goes up; mapped to the lower value below
	if(std::fabs(s - std::floor(s) - 0.5) < 1e-9)
		d = (int)std::floor(s);
	return d % 6;
}

float WalkOffsetDeg(int facing, float dx, float dy)
{
	if(facing < 0 || facing > 5 || !std::isfinite(dx) || !std::isfinite(dy) || (dx == 0.0f && dy == 0.0f))
		return 0.0f;
	double o = std::atan2((double)dy, (double)dx) * 180.0 / kPi - (60.0 - 60.0 * facing);
	o = o - 360.0 * std::floor(o / 360.0);   // [0, 360)
	if(o > 180.0)
		o -= 360.0;                          // (-180, 180]
	return (float)o;
}

// ---- AnimFeed -------------------------------------------------------------------------------------------------------
// Ticket 5461 F1 (civilian-work-pose.md 1.1, 3): the unit's kept work, from every event take() sees (before the start too)
void AnimFeed::keepWork(const SrvFeed::Event& e)
{
	if(e.kind == SrvFeed::kLoadBegin)
	{
		m_workKept.clear();
		return;
	}
	const int64_t key = UnitKeyOf(e.a[0], e.a[1]);
	switch(e.kind)
	{
	case SrvFeed::kUnitWork:
		if(e.a[2] >= 0)
			m_workKept[key] = e.a[2];
		else
			m_workKept.erase(key);
		break;
	case SrvFeed::kUnitFortify:
		if(e.a[2])
			m_workKept.erase(key);   // a fortify off is setupGraphical's Fortify(false), posted before the unit's work
		break;
	case SrvFeed::kUnitCreated:
	case SrvFeed::kUnitEmbark:
	case SrvFeed::kUnitDestroyed:
		m_workKept.erase(key);
		break;
	default:
		break;
	}
}

// Ticket 5465 F2 (civilian-work-pose.md 5): the activate hold (header: setActivateHolds)
bool AnimFeed::activateOpen(int32_t owner, int32_t id) const
{
	if(!m_activateHolds)
		return false;
	const int64_t key = UnitKeyOf(owner, id);
	return m_activateTaken.count(key) != 0 || m_activates.count(key) != 0;
}

// figure 0 plays code (1990: 1990 or 2990; 5098's 1440: 1440 or 2440): the test's query, else the runner's controller;
// neither: never (the grace ends the hold)
bool AnimFeed::playingNow(int32_t owner, int32_t id, int32_t code) const
{
	if(m_playingQuery)
		return m_playingQuery(owner, id, 0, code);
	if(m_runner)
		return m_runner->controller().playing(owner, id, 0, code);
	return false;
}

// Ticket 5098: the advance a fight walked waits for the attacker's run stop (header: setAdvanceAfterRunStop). The open
// waits first (the controller's state is the last apply's), then this close's ops in feed order (what the fights' hold gave
// back first): an op marked afterStop opens its unit's wait, a later op of a waiting unit waits behind it.
void AnimFeed::holdBehindRunStops(double tMs)
{
	if(!m_advanceAfterRunStop)
		return;
	std::vector<Op> in;
	for(auto it = m_advanceWaits.begin(); it != m_advanceWaits.end();)
	{
		const int32_t owner = (int32_t)(it->first >> 32), id = (int32_t)(uint32_t)it->first;
		AdvanceWait& w = it->second;
		const bool now = playingNow(owner, id, kRunStopCode);
		if(now)
			w.seen = true;
		const double age = (tMs - w.t0Ms) / 1000.0;
		if(m_hold.named(owner, id))
			m_c.advanceByEvent++;   // a fight names the unit again (added in this close's step): before it starts
		else if(w.seen && !now)
			m_c.advanceAfterStop++;
		else if(!w.seen && age >= kRunStopGraceSec)
			m_c.advanceNoStop++;
		else if(age >= kRunStopBoundSec)
		{
			m_c.advanceBound++;
			if(!m_advanceBoundLoud)
			{
				m_advanceBoundLoud = true;
				m_loud.push_back("ticket 5098: the run stop of unit (" + std::to_string(owner) + ", " + std::to_string(id) +
				                 ") still played at the bound (" + std::to_string(kRunStopBoundSec) +
				                 " s): its advance given now (once per launch)");
			}
		}
		else
		{
			++it;
			continue;
		}
		in.insert(in.end(), w.ops.begin(), w.ops.end());
		it = m_advanceWaits.erase(it);
	}
	if(in.empty() && m_advanceWaits.empty())
	{
		bool any = false;
		for(const Op& o : m_ops)
			if(o.afterStop)
			{
				any = true;
				break;
			}
		if(!any)
			return;   // nothing waits, nothing to open: m_ops as they are
	}
	in.insert(in.end(), m_ops.begin(), m_ops.end());
	std::vector<Op> pass;
	pass.reserve(in.size());
	auto flush = [&](std::map<int64_t, AdvanceWait>::iterator w) {
		pass.insert(pass.end(), w->second.ops.begin(), w->second.ops.end());
		m_c.advanceByEvent++;
		return m_advanceWaits.erase(w);
	};
	for(const Op& o : in)
	{
		const int64_t key = UnitKeyOf(o.owner, o.id);
		if(o.kind == SrvFeed::kLoadBegin)
		{
			for(auto w = m_advanceWaits.begin(); w != m_advanceWaits.end();)
				w = flush(w);   // the load's clear: the waiting ops first (feed order), then the load's removals
			pass.push_back(o);
			continue;
		}
		// a fight that names the unit (added in this close's step: it starts at the next) takes it as it stands: the waiting
		// ops first, and no new wait (its Place must not land in that fight)
		const bool named = m_hold.named(o.owner, o.id);
		auto w = m_advanceWaits.find(key);
		if(w != m_advanceWaits.end())
		{
			if(named || o.kind == SrvFeed::kUnitCreated || o.kind == SrvFeed::kUnitDestroyed ||
			   (o.kind == SrvFeed::kUnitEmbark && !m_held.count(key)))
				flush(w);   // the unit is replaced, removed or fights again: its advance first, then this op
			else
			{
				Op h = o;
				h.afterStop = false;
				w->second.ops.push_back(h);
				m_c.advanceHeldOps++;
				continue;
			}
		}
		if(o.afterStop && !named)
		{
			AdvanceWait& nw = m_advanceWaits[key];
			nw.t0Ms = tMs;
			nw.seen = false;
			Op h = o;
			h.afterStop = false;
			nw.ops.assign(1, h);
			m_c.advanceWaits++;
			continue;
		}
		pass.push_back(o);
	}
	m_ops.swap(pass);
}

// The open holds first (the controller's state is the last apply's), then this close's ops in feed order: the ops a hold
// gave back go first, then m_ops; a kind 20 of a held unit opens its hold after it passes, and the unit's later ops wait.
void AnimFeed::holdBehindActivates(double tMs)
{
	m_activateTaken.clear();
	if(!m_activateHolds)
		return;
	std::vector<Op> in;
	for(auto it = m_activates.begin(); it != m_activates.end();)
	{
		ActivateHold& h = it->second;
		const bool now = playingNow((int32_t)(it->first >> 32), (int32_t)(uint32_t)it->first);
		if(now)
			h.seen = true;
		const double age = (tMs - h.t0Ms) / 1000.0;
		if(h.seen && !now)
			m_c.activateEnded++;
		else if(!h.seen && age >= kActivateGraceSec)
			m_c.activateNoClip++;
		else if(age >= kActivateBoundSec)
		{
			m_c.activateBound++;
			if(!m_activateBoundLoud)
			{
				m_activateBoundLoud = true;
				m_loud.push_back("ticket 5465: the activate clip of unit (" + std::to_string((int32_t)(it->first >> 32)) + ", " +
				                 std::to_string((int32_t)(uint32_t)it->first) + ") still played at the bound (" +
				                 std::to_string((int)kActivateBoundSec) + " s): its waiting ops given now (once per launch)");
			}
		}
		else
		{
			++it;
			continue;
		}
		in.insert(in.end(), h.ops.begin(), h.ops.end());
		it = m_activates.erase(it);
	}
	if(in.empty() && m_activates.empty())
	{
		bool any = false;
		for(const Op& o : m_ops)
			if(o.kind == SrvFeed::kUnitActivate)
			{
				any = true;
				break;
			}
		if(!any)
			return;   // nothing held, nothing to open: m_ops as they are
	}
	in.insert(in.end(), m_ops.begin(), m_ops.end());
	std::vector<Op> pass;
	pass.reserve(in.size());
	std::set<int64_t> createdNow;
	auto flush = [&](std::map<int64_t, ActivateHold>::iterator h) {
		pass.insert(pass.end(), h->second.ops.begin(), h->second.ops.end());
		m_c.activateByEvent++;
		return m_activates.erase(h);
	};
	for(const Op& o : in)
	{
		const int64_t key = UnitKeyOf(o.owner, o.id);
		if(o.kind == SrvFeed::kLoadBegin)
		{
			for(auto h = m_activates.begin(); h != m_activates.end();)
				h = flush(h);   // the load's clear: the waiting ops first (feed order), then the load's removals
			pass.push_back(o);
			continue;
		}
		auto h = m_activates.find(key);
		if(h != m_activates.end())
		{
			if(o.kind == SrvFeed::kUnitCreated)
				flush(h);   // a creation of the unit (an era change, an embark's swap): its waiting ops first, then remove + create
			else if(o.kind != SrvFeed::kUnitCombat && o.kind != SrvFeed::kCityCombat)
			{
				h->second.ops.push_back(o);
				m_c.activateHeldOps++;
				continue;
			}
		}
		pass.push_back(o);
		if(o.kind == SrvFeed::kUnitCreated)
			createdNow.insert(key);
		else if(o.kind == SrvFeed::kUnitActivate && (m_held.count(key) || createdNow.count(key)))
		{
			ActivateHold& nh = m_activates[key];
			nh.t0Ms = tMs;
			nh.seen = false;
			nh.ops.clear();
			m_c.activateHolds++;
		}
	}
	m_ops.swap(pass);
}

void AnimFeed::take(const SrvFeed::Event& e, const SrvFeed::Batch& b)
{
	keepWork(e);   // ticket 5461 F1: before the start too (the load's setup comes before the first drawn units frame)
	if(!m_started)
		return;
	Op o;
	o.kind = e.kind;
	o.owner = e.a[0];
	o.id = e.a[1];
	o.a2 = e.a[2];
	o.a3 = e.a[3];
	o.seq = e.seq;   // issue 4774
	o.flags = e.flags;   // ticket 5222
	m_lastTakenSeq = e.seq;
	if(e.kind == SrvFeed::kUnitActivate && m_activateHolds)
		m_activateTaken.insert(UnitKeyOf(e.a[0], e.a[1]));   // ticket 5465 F2b: open for the core from its take on
	if(e.kind == SrvFeed::kUnitMoved && e.a[2] >= 0 && (size_t)e.a[2] < b.paths.size())
	{
		const SrvFeed::PathEntry& pe = b.paths[(size_t)e.a[2]];
		o.pathLen = (int32_t)pe.length;
		if(pe.length && (size_t)pe.first + pe.length <= b.pathPlots.size())
			o.dest = b.pathPlots[(size_t)pe.first + pe.length - 1];   // issue 4774: the held view's plot after the move
	}
	if(e.kind == SrvFeed::kUnitCombat || e.kind == SrvFeed::kCityCombat)
	{
		// issue 4774: the fight clock's input (the core hands combats on after its own checks)
		if(e.a[2] < 0 || (size_t)e.a[2] >= b.combats.size() || b.combats[(size_t)e.a[2]].seq != e.seq)
		{
			m_c.combatsBad++;
			return;
		}
		const SrvFeed::CombatRecord& r = b.combats[(size_t)e.a[2]];
		CombatIn c;
		c.rec = r;
		if(r.nMembers && (size_t)r.firstMember + r.nMembers <= b.combatMembers.size())
			c.members.assign(b.combatMembers.begin() + r.firstMember, b.combatMembers.begin() + r.firstMember + r.nMembers);
		if(e.kind == SrvFeed::kCityCombat && r.attackerCity >= 0 && e.a[3] > 0)
			c.cityPlot = e.a[3] - 1;   // ticket 5062: the attacking city's plot (srv_feed.h kind 28)
		o.combat = (int32_t)m_combats.size();
		m_combats.push_back(c);
		m_c.combats++;
	}
	m_ops.push_back(o);
}

bool AnimFeed::fightWaits() const
{
	if(!m_started || !m_clock)
		return false;
	if(m_clock->playing() + m_clock->queued() || !m_afterWalkCombats.empty())
		return true;
	for(const CombatIn& c : m_combats)
		if(c.rec.flags & SrvFeed::kCombatVisualize)
			return true;
	return false;
}

// Ticket 5470 (the header: setSwapWaitsBehind): the attacker's model swap, taken as take() takes it, then marked when on.
void AnimFeed::takeSwap(const SrvFeed::Event& e, const SrvFeed::Batch& b)
{
	const size_t before = m_ops.size();
	take(e, b);
	if(!m_swapWaitsBehind || e.kind != SrvFeed::kUnitCreated || m_ops.size() != before + 1)
		return;   // off (main's rule), or not taken (before the start)
	m_ops.back().swap = true;
	m_swapWaiting[UnitKeyOf(e.a[0], e.a[1])]++;
	m_c.swapsMarked++;
}

// Ticket 5470: whether a marked swap of the unit waits in a walk's queue or was given back for the next close (the fights'
// hold keeps its own: a unit a fight names is not followed anyway).
bool AnimFeed::swapQueued(int64_t key) const
{
	auto has = [key](const std::vector<Op>& v) {
		for(const Op& o : v)
			if(o.swap && UnitKeyOf(o.owner, o.id) == key)
				return true;
		return false;
	};
	if(has(m_ops) || has(m_afterWalkBack))
		return true;
	for(const auto& kv : m_afterWalkOps)
		if(has(kv.second))
			return true;
	return false;
}

void AnimFeed::arrive(int32_t owner, int32_t id)
{
	if(!m_started)
		return;
	Op o;
	o.kind = kOpArrive;
	o.owner = owner;
	o.id = id;
	o.seq = m_lastTakenSeq;   // issue 4774: the order of a held arrive among the fight's ops
	m_ops.push_back(o);
}

// ---- ticket 5802: walks under way at a switch of ServerUnits to 1 (the header: lateMove) ---------------------------------
void AnimFeed::lateMove(int32_t owner, int32_t id, int32_t destPlot)
{
	if(!m_started)
		return;   // the start's close gives it (startWalks)
	Op o;
	o.kind = SrvFeed::kUnitMoved;
	o.owner = owner;
	o.id = id;
	o.seq = m_lastTakenSeq;
	o.dest = destPlot;
	m_ops.push_back(o);
	m_c.lateMoves++;
}

void AnimFeed::startWalks(const UnitsCore& core, ca::TimelineFrame& out, std::set<int64_t>& movedNow)
{
	if(!m_posExe || !core.lateWalks())
		return;
	for(const SrvFeed::UnitRecord& r : core.table())
	{
		if(!core.walking(r.owner, r.id))
			continue;
		const int64_t key = UnitKeyOf(r.owner, r.id);
		const int facing = r.facing >= 0 && r.facing <= 5 ? r.facing : -1;
		if(!m_held.count(key) || core.stood(r.owner, r.id) || facing < 0)
		{
			m_c.startWalksSkipped++;   // not drawn by the controller, or its root stands (its arrive comes), or no facing
			continue;
		}
		ca::TimelineEvent mv;
		mv.kind = ca::EventKind::Move;
		mv.player = r.owner;
		mv.id = r.id;
		mv.a = facing;
		mv.b = 0;   // the path's length is not kept by the core (the controller does not read it)
		m_c.startWalks++;
		Walk& w = m_walks[key];
		if(m_moveWaitsFirstPos && !core.walkHasPos(r.owner, r.id))
		{
			w.heldMoves.push_back(mv);   // ticket 5176: the EXE has not started this walk yet
			m_c.movesHeld++;
			m_c.startWalksHeld++;
			continue;
		}
		out.events.push_back(mv);
		m_c.events++;
		movedNow.insert(key);
	}
}

// ---- ticket 5237: the figures stop with the EXE's root (the header: rootStopped) ---------------------------------------
void AnimFeed::rootStopped(int32_t owner, int32_t id, bool lastLeg)
{
	if(!m_started || !m_posExe)
		return;
	auto it = m_walks.find(UnitKeyOf(owner, id));
	if(it == m_walks.end())
	{
		m_c.standsDropped++;
		return;
	}
	it->second.stopWanted = lastLeg ? 1 : 2;
	it->second.resumeWanted = false;
}

void AnimFeed::rootMoved(int32_t owner, int32_t id)
{
	if(!m_started || !m_posExe)
		return;
	auto it = m_walks.find(UnitKeyOf(owner, id));
	if(it == m_walks.end())
		return;
	if(it->second.stopWanted)
		it->second.stopWanted = 0;   // stopped and moved on within one close: nothing to give
	else if(it->second.stood)
		it->second.resumeWanted = true;
}

// At the close's end, before the walks' turns: the stops and moves the core asked for in this close's batches.
void AnimFeed::walkStops(const UnitsCore& core, ca::TimelineFrame& out)
{
	for(auto& kv : m_walks)
	{
		Walk& w = kv.second;
		if(!w.stopWanted && !w.resumeWanted)
			continue;
		const int32_t owner = (int32_t)(kv.first >> 32), id = (int32_t)(uint32_t)kv.first;
		const int want = w.stopWanted;
		const bool resume = w.resumeWanted;
		w.stopWanted = 0;
		w.resumeWanted = false;
		const bool taken = m_hold.named(owner, id) || m_returning.count(std::make_pair(owner, id)) || !m_held.count(kv.first);
		SrvFeed::UnitRecord r;
		const int rec = core.record(owner, id, r) && r.facing >= 0 && r.facing <= 5 ? r.facing : -1;
		auto fc = m_face.find(kv.first);
		const int cur = fc != m_face.end() && fc->second >= 0 && fc->second <= 5 ? fc->second : -1;
		if(want)
		{
			// the last leg: the record's end facing (the arrival's); an earlier leg: the facing the walk has now
			const int facing = want == 1 ? (rec >= 0 ? rec : cur) : (cur >= 0 ? cur : rec);
			if(taken || !w.heldMoves.empty() || facing < 0 || w.stood)
			{
				m_c.standsDropped++;
				continue;
			}
			ca::TimelineEvent ar;
			ar.kind = ca::EventKind::Arrive;
			ar.player = owner;
			ar.id = id;
			ar.a = facing;
			out.events.push_back(ar);
			m_c.events++;
			m_c.stands++;
			m_face[kv.first] = (int8_t)facing;   // issue 4772's rule follows the arrive event (WalkFacings::follow)
			w.stood = true;
			w.stoodFacing = (int8_t)facing;
			continue;
		}
		if(!resume || !w.stood)
			continue;
		w.stood = false;
		if(taken)
			continue;   // a fight or a walk back has the figures: they take the unit's requests
		m_c.resumes++;
		if(!w.heldMoves.empty())
		{
			for(const ca::TimelineEvent& ev : w.heldMoves)
			{
				out.events.push_back(ev);
				m_c.events++;
			}
			w.heldMoves.clear();
			continue;
		}
		ca::TimelineEvent mv;
		mv.kind = ca::EventKind::Move;
		mv.player = owner;
		mv.id = id;
		mv.a = rec >= 0 ? rec : cur;
		mv.b = 0;
		out.events.push_back(mv);
		m_c.events++;
	}
}

// ---- ticket 5196 (hunk H3): the flight clip of a unit an extra flies (the header: flying) --------------------------------
void AnimFeed::flying(int32_t owner, int32_t id, bool on, bool held)
{
	if(!m_started)
		return;
	if(!on && m_flying.empty() && m_flightWant.empty())
		return;   // nothing flies: every grounded unit of the table passes here
	const int64_t key = UnitKeyOf(owner, id);
	if(held)
	{
		m_flightWant.erase(key);
		if(m_flying.erase(key))
			m_c.flightForgot++;   // the fight owns the figures: no event
		return;
	}
	if(on == (m_flying.count(key) != 0))
		m_flightWant.erase(key);
	else
		m_flightWant[key] = on;
}

// At the close's end, after the creates and the table follow, before the walks' stops and turns: the changes asked by this
// frame's build. Every want is asked again by the next build, so none is kept past the close.
void AnimFeed::flights(const UnitsCore& core, ca::TimelineFrame& out)
{
	for(const auto& kv : m_flightWant)
	{
		const int64_t key = kv.first;
		const bool on = kv.second;
		const int32_t owner = (int32_t)(key >> 32), id = (int32_t)(uint32_t)key;
		if(!m_held.count(key) || m_hold.named(owner, id) || m_returning.count(std::make_pair(owner, id)))
		{
			if(!m_held.count(key) && m_flightGone.count(key))
				m_c.flightForgot++;   // removed in this close with no create after it: forgotten, not waiting
			else
				m_c.flightWaits++;
			continue;
		}
		auto fc = m_face.find(key);
		int facing = fc != m_face.end() && fc->second >= 0 && fc->second <= 5 ? fc->second : -1;
		SrvFeed::UnitRecord r;
		if(facing < 0 && core.record(owner, id, r) && r.facing >= 0 && r.facing <= 5)
			facing = r.facing;
		ca::TimelineEvent ev;
		ev.player = owner;
		ev.id = id;
		if(facing >= 0)
		{
			ev.kind = on ? ca::EventKind::Move : ca::EventKind::Arrive;
			ev.a = facing;
			ev.b = 0;   // Move: no path
		}
		else
		{
			ev.kind = ca::EventKind::Action;
			ev.action = on ? ca::ActionKind::Run : ca::ActionKind::Idle;   // 1400 / 1000 for every figure
			m_c.flightNoFacing++;
		}
		out.events.push_back(ev);
		m_c.events++;
		if(on)
		{
			m_flying.insert(key);
			m_c.flightMoves++;
		}
		else
		{
			m_flying.erase(key);
			m_c.flightArrives++;
			if(facing >= 0)
				m_face[key] = (int8_t)facing;   // issue 4772's rule follows the arrive event (WalkFacings::follow)
		}
	}
	m_flightWant.clear();
	m_flightGone.clear();
}

void AnimFeed::start()
{
	m_started = true;
	m_startPending = true;
	m_flying.clear();       // ticket 5196: the start's creates park every unit; a flight is asked again by the next build
	m_flightWant.clear();
	m_flightGone.clear();
	m_ops.clear();
	m_swapWaiting.clear();   // ticket 5470: its ops are dropped with m_ops
	m_combats.clear();   // issue 4774
	m_late.clear();      // issue 4783
	m_givenUp.clear();   // ticket 5794
	m_unformed.clear();  // issue 4739: the start's creates try every unit again
	m_afterWalkOps.clear();    // ticket 5065
	m_afterWalkBack.clear();
	m_afterWalkCombats.clear();   // ticket 5066 (a)
	m_fightTaint.clear();
	m_fightHeldMoves.clear();
	m_fightHeldDest.clear();   // ticket 0987
	m_activates.clear();       // ticket 5465: the start's creates reset every unit
	m_activateTaken.clear();
	m_advanceWaits.clear();    // ticket 5098: the start's creates place every unit
}

// Ticket 0987: the winner's advance behind its combat, as the fights' hold keeps it (seq after the combat's)
int32_t AnimFeed::heldMoveDest(int32_t owner, int32_t id, uint32_t afterSeq) const
{
	auto it = m_fightHeldDest.find(UnitKeyOf(owner, id));
	return it != m_fightHeldDest.end() && it->second.second > afterSeq ? it->second.first : -1;
}

// ---- ticket 5066 (a): the mover's combat behind its open walk ---------------------------------------------------------
void AnimFeed::setFightAfterWalk(bool on)
{
	m_fightAfterWalk = on;
	holdAfterWalk(SrvFeed::kUnitCombat, on);
	holdAfterWalk(SrvFeed::kCityCombat, on);
}

bool AnimFeed::holdCombatsAfterWalk() const
{
	return m_posExe && m_clock && (holdsAfterWalk(SrvFeed::kUnitCombat) || holdsAfterWalk(SrvFeed::kCityCombat));
}

// The units a fight names, as fightsFrame begins them: the attacker, the defender, the members that are units (no city,
// no duplicate: the defender may be the interceptor too).
void AnimFeed::fightersOf(const SrvFeed::CombatRecord& rec, const std::vector<SrvFeed::CombatMember>& members,
                          std::vector<std::pair<int32_t, int32_t>>& out) const
{
	out.clear();
	std::vector<std::pair<int32_t, int32_t>> all;
	all.push_back(std::make_pair(rec.attackerOwner, rec.attackerUnit));
	all.push_back(std::make_pair(rec.defenderOwner, rec.defenderUnit));
	for(const SrvFeed::CombatMember& m : members)
		if(!(m.flags & 1u))
			all.push_back(std::make_pair(m.player, m.id));
	for(const auto& f : all)
		if(f.second >= 0 && std::find(out.begin(), out.end(), f) == out.end())
			out.push_back(f);
}

void AnimFeed::untaint(int64_t walkKey)
{
	for(auto it = m_fightTaint.begin(); it != m_fightTaint.end();)
	{
		it->second.erase(walkKey);
		it = it->second.empty() ? m_fightTaint.erase(it) : std::next(it);
	}
}

// W125 (the two-walks edge): a unit two waiting combats name may wait behind two walks; its ops wait while any of them still
// holds a queue. walkKey = the first such walk (an op given back by it is examined again and waits behind the next).
bool AnimFeed::taintedQueue(int64_t unitKey, int64_t& walkKey) const
{
	auto t = m_fightTaint.find(unitKey);
	if(t == m_fightTaint.end())
		return false;
	for(int64_t wk : t->second)
		if(m_afterWalkOps.count(wk))
		{
			walkKey = wk;
			return true;
		}
	return false;
}

// The close's end (ticket 5065's give-back): every op given back this close goes first at the next close, in feed order;
// ticket 5066 (a): a combat that waited takes its record back into m_combats (fightsFrame cleared it this close) and every
// op loses its wait mark (holdBehindWalks decides again: a walk opened since holds it once more).
void AnimFeed::giveBackAfterWalk(std::vector<Op>& back)
{
	std::stable_sort(back.begin(), back.end(), [](const Op& x, const Op& y) { return x.seq < y.seq; });
	for(Op& o : back)
	{
		if(!o.fightWait)
			continue;
		o.fightWait = false;
		if(o.combat != -2)
			continue;
		auto c = m_afterWalkCombats.find(o.seq);
		if(c == m_afterWalkCombats.end())
		{
			o.combat = -1;   // cannot happen (the record goes with its op); passes as a kind with no event
			continue;
		}
		o.combat = (int32_t)m_combats.size();
		m_combats.push_back(c->second);
		m_combats.back().resumed = true;   // ticket 0742: a later combat may have been added meanwhile (below the clock's last seq)
		m_afterWalkCombats.erase(c);
	}
	back.insert(back.end(), m_ops.begin(), m_ops.end());
	m_ops.swap(back);
	back.clear();
}

// After the fights' ops of a close: a view taken for a waiting combat is kept while a waiting combat names its unit; then
// a fight that names it owns it (its end releases it), a walk back keeps it, else it goes (Quick Combat, a refused fight).
void AnimFeed::preFrozenFrame()
{
	if(m_preFrozen.empty())
		return;
	std::set<std::pair<int32_t, int32_t>> need;
	std::vector<std::pair<int32_t, int32_t>> f;
	for(const auto& kv : m_afterWalkOps)
		for(const Op& w : kv.second)
		{
			if(w.combat != -2)
				continue;
			auto c = m_afterWalkCombats.find(w.seq);
			if(c == m_afterWalkCombats.end())
				continue;
			fightersOf(c->second.rec, c->second.members, f);
			need.insert(f.begin(), f.end());
		}
	for(auto it = m_preFrozen.begin(); it != m_preFrozen.end();)
	{
		if(need.count(*it))
		{
			++it;
			continue;
		}
		if(!m_hold.named(it->first, it->second) && !m_returning.count(*it))
			m_view.release(it->first, it->second);
		it = m_preFrozen.erase(it);
	}
}

void AnimFeed::holdAfterWalk(uint16_t kind, bool on)
{
	if(on)
		m_afterWalkKinds.insert(kind);
	else
		m_afterWalkKinds.erase(kind);
}

void AnimFeed::setOrdersAfterWalk(bool on)
{
	holdAfterWalk(SrvFeed::kUnitWork, on);
	holdAfterWalk(SrvFeed::kUnitFortify, on);
}

bool AnimFeed::ordersAfterWalk() const
{
	return holdsAfterWalk(SrvFeed::kUnitWork) && holdsAfterWalk(SrvFeed::kUnitFortify);
}

// Ticket 5065: the one point every taken op passes before it is routed (the fights' hold, the controller's events). A walk
// is open as the op loop below will see it, op by op in feed order: open at the close's start (m_walks), opened by a kind
// 12 of a held unit, closed by an arrive (not one whose move is in this close: the loop carries that to the next close), a
// teleport or rebase (a place), a removal, a creation or a load. An op whose kind is in the table and whose unit's walk is
// open waits in m_afterWalkOps[unit] (feed order); endWalk gives the unit's ops back. A unit a fight names is the fights'
// hold's (its ops keep their place in m_ops for it).
void AnimFeed::holdBehindWalks()
{
	if(!m_posExe || m_afterWalkKinds.empty() || m_ops.empty())
		return;
	const bool fw = holdCombatsAfterWalk();   // ticket 5066 (a)
	std::set<int64_t> open;
	for(const auto& kv : m_walks)
		open.insert(kv.first);
	std::set<int64_t> movedNow;
	std::set<int64_t> namedMoves;   // ticket 5066 (a): a kind 12 of a unit a fight names, earlier in this batch
	std::vector<std::pair<int32_t, int32_t>> fighters;
	std::vector<Op> keep;
	keep.reserve(m_ops.size());
	for(const Op& o : m_ops)
	{
		const int64_t key = UnitKeyOf(o.owner, o.id);
		if(o.kind == SrvFeed::kLoadBegin)
		{
			open.clear();
			movedNow.clear();
			namedMoves.clear();
			// ticket 5066 (a): a load drops the waiting combats and the ops behind them (the fights' hold drops its own)
			if(!m_afterWalkCombats.empty() || !m_fightTaint.empty())
			{
				for(auto it = m_afterWalkOps.begin(); it != m_afterWalkOps.end();)
				{
					std::vector<Op>& q = it->second;
					const size_t before = q.size();
					q.erase(std::remove_if(q.begin(), q.end(), [](const Op& w) { return w.fightWait; }), q.end());
					m_c.fightWalkDropped += before - q.size();
					it = q.empty() ? m_afterWalkOps.erase(it) : std::next(it);
				}
				m_afterWalkCombats.clear();
				m_fightTaint.clear();
			}
			keep.push_back(o);
			continue;
		}
		// ticket 5066 (a): the mover's combat waits behind its open walk (or behind a kind 12 the fights' hold keeps for it),
		// and behind a waiting combat that names one of its units (feed order); its units' later ops wait behind it
		if(fw && o.combat >= 0 && (size_t)o.combat < m_combats.size() && m_afterWalkKinds.count(o.kind))
		{
			const CombatIn& c = m_combats[(size_t)o.combat];
			fightersOf(c.rec, c.members, fighters);
			auto walking = [&](int64_t k) {
				return open.count(k) || namedMoves.count(k) || m_fightHeldMoves.count(k);
			};
			int64_t wk = 0;
			bool wait = false;
			for(const auto& f : fighters)
				if(taintedQueue(UnitKeyOf(f.first, f.second), wk))
				{
					wait = true;
					break;
				}
			const int64_t ak = UnitKeyOf(c.rec.attackerOwner, c.rec.attackerUnit);
			if(!wait && c.rec.attackerUnit >= 0 && walking(ak))
			{
				wk = ak;
				wait = true;
			}
			if(wait)
			{
				Op h = o;
				h.fightWait = true;
				h.combat = -2;   // the record waits by seq (m_combats is cleared every close)
				m_afterWalkCombats[o.seq] = c;
				m_afterWalkOps[wk].push_back(h);
				m_c.fightWalkHeld++;
				for(const auto& f : fighters)
				{
					const int64_t fk = UnitKeyOf(f.first, f.second);
					m_fightTaint[fk].insert(wk);   // W125: added to the walks it already waits behind, not in their place
					// a unit that does not walk keeps the frame before's view while the combat waits (stock: its records wait
					// behind the combat, so the EXE still draws it as it was)
					if(!walking(fk) && m_preFrozen.insert(f).second)
						m_freezeNow.push_back(f);
				}
				continue;
			}
		}
		if(fw && !m_fightTaint.empty())
		{
			int64_t tk = 0;
			if(taintedQueue(key, tk))
			{
				// the walking attacker's own walk ends pass (they end the walk, which gives the queue back); ticket 5470: its
				// marked model swap (the advance's disembark, posted after its combat) is no end: it waits in feed order
				const bool ends = m_fightTaint[key].count(key) && m_afterWalkOps.count(key) &&
				                  (o.kind == kOpArrive || o.kind == SrvFeed::kUnitTeleported || o.kind == SrvFeed::kUnitRebased ||
				                   o.kind == SrvFeed::kUnitDestroyed || (o.kind == SrvFeed::kUnitCreated && !o.swap));
				if(!ends)
				{
					if(o.swap)
						m_c.swapsHeldWalk++;   // ticket 5470
					Op h = o;
					h.fightWait = true;
					if(h.combat >= 0 && (size_t)h.combat < m_combats.size())
					{
						m_afterWalkCombats[h.seq] = m_combats[(size_t)h.combat];
						h.combat = -2;
					}
					m_afterWalkOps[tk].push_back(h);
					m_c.fightWalkBehind++;
					continue;
				}
			}
		}
		if(m_hold.named(o.owner, o.id))
		{
			if(fw && o.kind == SrvFeed::kUnitMoved)
				namedMoves.insert(key);   // ticket 5066 (a): the fights' hold keeps it; its walk opens at the fight's end
			keep.push_back(o);
			continue;
		}
		switch(o.kind)
		{
		case SrvFeed::kUnitMoved:
			if(m_held.count(key))
			{
				open.insert(key);
				movedNow.insert(key);
			}
			break;
		case kOpArrive:
			if(!movedNow.count(key))
				open.erase(key);
			break;
		case SrvFeed::kUnitTeleported:
		case SrvFeed::kUnitRebased:
		case SrvFeed::kUnitDestroyed:
		case SrvFeed::kUnitCreated:
			open.erase(key);
			movedNow.erase(key);
			break;
		default:
			// (a combat record is ticket 5066's, above: its op names a city for kind 28, and it needs its record)
			if(m_afterWalkKinds.count(o.kind) && open.count(key) && o.kind != SrvFeed::kUnitCombat && o.kind != SrvFeed::kCityCombat)
			{
				m_afterWalkOps[key].push_back(o);
				m_c.afterWalkHeld++;
				continue;
			}
			break;
		}
		keep.push_back(o);
	}
	m_ops.swap(keep);
}

size_t AnimFeed::afterWalkWaiting() const
{
	size_t n = 0;
	for(const auto& kv : m_afterWalkOps)
		n += kv.second.size();
	return n;
}

// ---- ticket 5176: a walk's move waits for the walk's first EXE position (the header: setMoveWaitsFirstPos) -------------
size_t AnimFeed::movesWaiting() const
{
	size_t n = 0;
	for(const auto& kv : m_walks)
		n += kv.second.heldMoves.size();
	return n;
}

void AnimFeed::heldWalkUnits(std::vector<int64_t>& out) const
{
	out.clear();
	for(const auto& kv : m_walks)
		if(!kv.second.heldMoves.empty())
			out.push_back(kv.first);
}

void AnimFeed::giveHeldMoves(const UnitsCore& core, ca::TimelineFrame& out, std::set<int64_t>& movedNow)
{
	bool any = false;
	for(const auto& kv : m_walks)
		if(!kv.second.heldMoves.empty())
		{
			any = true;
			break;
		}
	if(!any)
		return;
	// a fight in this close's ops that names the unit takes its figures: main gave the move before it, so the kept move
	// goes first (fightsFrame runs after this)
	std::set<int64_t> fought;
	std::vector<std::pair<int32_t, int32_t>> fighters;
	for(const Op& o : m_ops)
	{
		if(o.combat < 0 || (size_t)o.combat >= m_combats.size())
			continue;
		const CombatIn& c = m_combats[(size_t)o.combat];
		fightersOf(c.rec, c.members, fighters);
		for(const auto& f : fighters)
			fought.insert(UnitKeyOf(f.first, f.second));
	}
	for(auto& kv : m_walks)
	{
		Walk& w = kv.second;
		if(w.heldMoves.empty())
			continue;
		const int32_t owner = (int32_t)(kv.first >> 32), id = (int32_t)(uint32_t)kv.first;
		uint64_t* by = nullptr;
		if(fought.count(kv.first))
			by = &m_c.movesByFight;
		else if(core.walkHasPos(owner, id) && !core.stood(owner, id) && !m_hold.named(owner, id) &&
		        !m_returning.count(std::make_pair(owner, id)))
			by = &m_c.movesGiven;   // ticket 5237: not while the walk's root stands (its moves wait for the root to move)
		if(!by)
			continue;
		if(w.stood)
		{
			w.stood = false;   // ticket 5237: the root moved on (these moves are the resume), or a fight takes the unit
			w.resumeWanted = false;
			if(by == &m_c.movesGiven)
				m_c.resumes++;
		}
		for(const ca::TimelineEvent& ev : w.heldMoves)
		{
			out.events.push_back(ev);
			m_c.events++;
		}
		*by += w.heldMoves.size();
		w.heldMoves.clear();
		movedNow.insert(kv.first);
	}
}

// ---- ticket 5219: a walk the core does not follow (the header: setCorelessWalkEnds) ---------------------------------------
void AnimFeed::endCorelessWalks(const UnitsCore& core, int64_t frameId)
{
	if(!m_corelessWalkEnds)
		return;
	for(auto& kv : m_walks)
	{
		Walk& w = kv.second;
		if(!w.coreless)
			continue;
		const int32_t owner = (int32_t)(kv.first >> 32), id = (int32_t)(uint32_t)kv.first;
		if(core.walking(owner, id))
		{
			w.coreless = false;   // a kind 12 opened a core walk for the unit: its arrival or F9's end gives the arrive
			m_c.corelessAdopted++;
			continue;
		}
		uint32_t positions = 0, arrivals = 0;
		int64_t posFrame = -1;
		if(!core.exeSinceWalkEnd(owner, id, positions, arrivals, posFrame))
			continue;   // no core walk has ended for it (a kind 12 the core never took): left to the walk's other ends
		const bool arrived = arrivals > 0;
		bool quiet;
		if(m_corelessQuietByTime)
		{
			// ticket 5515: a combat behind the walk (the core took one naming the unit as attacker after the walk's newest kind
			// 12) ends it at 5150's fight bound
			const bool fight = m_corelessFightQuiet && w.moveSeq && core.fightBehindSince(owner, id, w.moveSeq);
			const double bound = fight ? kWalkFightQuietMs : kWalkQuietMs;
			quiet = !arrived && positions > 0 && posFrame >= 0 && corelessQuietMs(posFrame) > bound;   // ticket 5506
			if(quiet && fight)
				m_c.corelessQuietByFight++;
		}
		else
			quiet = !arrived && positions > 0 && posFrame >= 0 && frameId - posFrame > kWalkQuietFrames;
		if(!arrived && !quiet)
			continue;
		w.coreless = false;   // one arrive per such walk; it takes the walk's end through the walk holds as any arrive
		if(arrived)
			m_c.corelessArrived++;
		else
			m_c.corelessQuiet++;
		arrive(owner, id);
	}
}

// ---- ticket 5506: the quiet clock of the coreless walk end (the header: setCorelessQuietByTime) ------------------------------
void AnimFeed::noteQuietClock(double tMs, int64_t frameId)
{
	bool restart = !m_quietHaveMs || !std::isfinite(tMs);
	double step = 0;
	if(!restart)
	{
		if(tMs < m_quietLastMs || (!m_quietClock.empty() && frameId < m_quietClock.back().first))
			restart = true;   // the clock or the frame ids went back (a new composite): every count starts again here
		else
			step = (std::min)(tMs - m_quietLastMs, kWalkQuietDtCapMs);   // a stall counts as one capped step
	}
	if(std::isfinite(tMs))
	{
		m_quietLastMs = tMs;
		m_quietHaveMs = true;
	}
	if(restart)
	{
		m_quietClock.clear();
		m_quietSumMs = 0;
	}
	m_quietSumMs += step;
	if(m_quietClock.empty() || frameId > m_quietClock.back().first)
		m_quietClock.emplace_back(frameId, m_quietSumMs);   // a redraw of the same id keeps the id's first close
	// keep the newest entry at or below 2 x kWalkQuietMs before now as the front: an older posFrame then reads more than
	// kWalkQuietMs (once an entry has gone), and the list stays bounded at any frame rate
	while(m_quietClock.size() >= 2 && m_quietClock[1].second < m_quietSumMs - 2 * kWalkQuietMs)
		m_quietClock.pop_front();
}

double AnimFeed::corelessQuietMs(int64_t posFrame) const
{
	if(m_quietClock.empty())
		return 0;
	// the first close at or after posFrame's frame (posFrame is the frame the newest position was first drawn in); an older
	// posFrame, or one above every id (the ids went back since), counts from the list's front (the restart or the bound)
	auto it = std::lower_bound(m_quietClock.begin(), m_quietClock.end(), posFrame,
	                           [](const std::pair<int64_t, double>& e, int64_t f) { return e.first < f; });
	if(it == m_quietClock.end())
		it = m_quietClock.begin();
	return m_quietSumMs - it->second;
}

// ---- issue 4783 (W33 #8801): late combat results -------------------------------------------------------------------------
void AnimFeed::lateResults(const std::vector<SrvFeed::LateCombatResult>& v)
{
	if(!m_started)
		return;
	m_late.insert(m_late.end(), v.begin(), v.end());
	m_c.lateResults += v.size();
}

// Before the clock's frame: a record taken since the last close (not yet added) is completed in place, as SetCombatResult
// would have done had the batch still been pending; otherwise the clock's fight of that seq takes the id.
void AnimFeed::applyLate()
{
	for(const SrvFeed::LateCombatResult& l : m_late)
	{
		bool inRecord = false;
		for(CombatIn& c : m_combats)
			if(c.rec.seq == l.seq)
			{
				c.rec.returned = l.returned;
				c.rec.flags = (uint16_t)(c.rec.flags | SrvFeed::kCombatReturnedKnown);
				inRecord = true;
				break;
			}
		// ticket 5066 (a): a combat waiting behind a walk takes its late result into its kept record. Ticket 5219 (the second
		// cause): holdBehindWalks ran before this in the close and copied a record that waits from now on, so the m_combats
		// entry found above may be a copy this close drops; the waiting copy takes the id too (off: as before, skipped)
		auto wc = (inRecord && !m_lateEveryCopy) ? m_afterWalkCombats.end() : m_afterWalkCombats.find(l.seq);
		if(wc != m_afterWalkCombats.end())
		{
			wc->second.rec.returned = l.returned;
			wc->second.rec.flags = (uint16_t)(wc->second.rec.flags | SrvFeed::kCombatReturnedKnown);
			inRecord = true;
		}
		if(inRecord)
		{
			m_c.lateToRecord++;
			continue;
		}
		if(m_clock && m_clock->setOwner(l.seq, l.returned) == FightClock::OwnerSet::Applied)
			m_c.lateToFight++;
		else
			m_c.lateNoFight++;
	}
	m_late.clear();
}

// ---- ticket 5794: the fights the shell let go (header; route-s-outer-bound.md 12) ------------------------------------------
static std::string GivenUpHead(uint32_t id)
{
	return "units: fight given up by the shell (5794): event " + std::to_string(id);
}

void AnimFeed::giveUpFights(const std::vector<uint32_t>& eventIds)
{
	if(!m_started || !m_clock)
		return;
	for(uint32_t id : eventIds)
	{
		if(id == 0)
			continue;
		bool kept = false;
		for(const auto& g : m_givenUp)
			kept = kept || g.first == id;
		if(kept)
			continue;
		m_givenUp.push_back(std::make_pair(id, false));
		m_c.givenUp++;
	}
}

void AnimFeed::forgetGivenUp(const char* why)
{
	for(const auto& g : m_givenUp)
	{
		m_c.givenUpDropped++;
		m_endLines.push_back(GivenUpHead(g.first) + ": " + why);
	}
	m_givenUp.clear();
}

// A combat behind a walk: it leaves the walk's queue, the rest of the queue is given back in feed order (as at the walk's end)
// and holdBehindWalks decides for each op again (the walk is still open: another combat or a work order waits once more).
void AnimFeed::givenUpWaiting()
{
	for(size_t g = 0; g < m_givenUp.size() && !m_afterWalkCombats.empty();)
	{
		const uint32_t id = m_givenUp[g].first;
		auto c = m_afterWalkCombats.begin();
		while(c != m_afterWalkCombats.end() &&
		      !((c->second.rec.flags & SrvFeed::kCombatReturnedKnown) && c->second.rec.returned == id))
			++c;
		if(c == m_afterWalkCombats.end())
		{
			++g;
			continue;
		}
		const uint32_t seq = c->first;
		m_afterWalkCombats.erase(c);
		for(auto q = m_afterWalkOps.begin(); q != m_afterWalkOps.end(); ++q)
		{
			std::vector<Op>& ops = q->second;
			auto at = std::find_if(ops.begin(), ops.end(), [seq](const Op& o) { return o.combat == -2 && o.seq == seq; });
			if(at == ops.end())
				continue;
			const int64_t wk = q->first;
			ops.erase(at);
			std::vector<Op> back;
			back.swap(ops);
			m_afterWalkOps.erase(q);
			untaint(wk);
			m_c.givenUpWalk++;
			m_endLines.push_back(GivenUpHead(id) + " (seq " + std::to_string(seq) + ") waited behind the walk of " +
			                     std::to_string((int32_t)(wk >> 32)) + "/" + std::to_string((int32_t)(uint32_t)wk) +
			                     ": dropped, " + std::to_string(back.size()) + " held ops examined again");
			const auto bySeq = [](const Op& x, const Op& y) { return x.seq < y.seq; };
			const bool inOrder = std::is_sorted(m_ops.begin(), m_ops.end(), bySeq);
			giveBackAfterWalk(back);
			if(inOrder)   // an op of the same unit given back by another walk at the last close may be older
				std::stable_sort(m_ops.begin(), m_ops.end(), bySeq);
			break;
		}
		m_givenUp.erase(m_givenUp.begin() + (std::ptrdiff_t)g);
	}
}

// The clock's fights, before its frame (a fight behind a given-up one starts in this frame). A playing one leaves its figures
// in the middle of a request (a combat stance, a run): they go idle first, then the DLL's ops are applied.
void AnimFeed::givenUpInClock(std::vector<OwnerEnd>& ends, ca::TimelineFrame& out)
{
	for(size_t g = 0; g < m_givenUp.size();)
	{
		const uint32_t id = m_givenUp[g].first;
		Fight was;
		const FightClock::GivenUp r = m_clock->giveUp(id, ends, &was);
		if(r == FightClock::GivenUp::None)
		{
			if(!m_givenUp[g].second)
			{
				m_givenUp[g].second = true;
				m_endLines.push_back(GivenUpHead(id) + ": no fight here has it (ended already, or not known yet): nothing changed");
			}
			++g;
			continue;
		}
		const bool playing = r == FightClock::GivenUp::Playing;
		(playing ? m_c.givenUpPlaying : m_c.givenUpQueued)++;
		char at[64] = "";
		if(playing)
			snprintf(at, sizeof(at), " after %.3f s", was.elapsed);
		m_endLines.push_back(GivenUpHead(id) + " (seq " + std::to_string(was.seq) + ") was " + (playing ? "playing" : "queued") +
		                     ": ended now" + at + ", its units go as the game has them");
		if(playing)
		{
			std::vector<std::pair<int32_t, int32_t>> units;
			fightersOf(was.rec, was.members, units);
			for(const auto& u : units)   // (a damage member may be a side of another fight that plays: that one's figures)
				if(m_held.count(UnitKeyOf(u.first, u.second)) && !m_clock->inPlayingFight(u.first, u.second))
				{
					ca::TimelineEvent e;
					e.kind = ca::EventKind::Action;
					e.action = ca::ActionKind::Idle;
					e.player = u.first;
					e.id = u.second;
					out.events.push_back(e);
					m_c.events++;
				}
		}
		m_givenUp.erase(m_givenUp.begin() + (std::ptrdiff_t)g);
	}
	while(m_givenUp.size() > kGivenUpKept)
	{
		m_c.givenUpDropped++;
		m_endLines.push_back(GivenUpHead(m_givenUp.front().first) + ": forgotten, " + std::to_string(kGivenUpKept) +
		                     " newer ones are kept");
		m_givenUp.erase(m_givenUp.begin());
	}
}

// ---- issue 4774: the fights and the per-unit hold (header; unit-combat-server.md 6) -------------------------------------
void AnimFeed::setRunner(AnimRunner* r)
{
	m_runner = r;
	setFightPlayer(r ? &r->fightPlayer() : nullptr);
	if(r)
		r->attachFeed(this);
}

void AnimFeed::setFightPlayer(AnimFightPlayer* p)
{
	m_player = p;
	m_clock.reset(p ? new FightClock(*p) : nullptr);
	if(m_clock)
		m_clock->setAirCap(m_airCap);   // ticket 4988 (0: none)
	m_hold.clear();
	m_view.clear();
	m_returning.clear();   // issue 4724
	m_preFrozen.clear();   // ticket 5066 (a)
	m_freezeNow.clear();
	m_fightHeldMoves.clear();
	m_fightHeldDest.clear();   // ticket 0987
	m_fightNotes.clear();      // ticket 5117 (1): the old clock's fights are gone with it
	m_givenUp.clear();         // ticket 5794
}

void AnimFeed::setAirCap(double seconds)
{
	if(!std::isfinite(seconds) || seconds < 0)
		seconds = 0;   // ticket 4988: a bad value is no cap
	m_airCap = seconds;
	if(m_clock)
		m_clock->setAirCap(seconds);
}

HeldOp AnimFeed::heldOf(const Op& o)
{
	HeldOp h;
	h.kind = o.swap ? kHoldSwap : o.kind;   // ticket 5470: the marked swap waits in the fights' hold
	h.owner = o.owner;
	h.id = o.id;
	h.a2 = o.a2;
	h.a3 = o.a3;
	h.pathLen = o.pathLen;
	h.dest = o.dest;
	h.seq = o.seq;
	return h;
}

AnimFeed::Op AnimFeed::opOf(const HeldOp& h)
{
	Op o;
	o.kind = h.kind;
	if(h.kind == kHoldSwap)
	{
		o.kind = SrvFeed::kUnitCreated;   // ticket 5470: the marked swap given back
		o.swap = true;
	}
	o.owner = h.owner;
	o.id = h.id;
	o.a2 = h.a2;
	o.a3 = h.a3;
	o.pathLen = h.pathLen;
	o.dest = h.dest;
	o.seq = h.seq;
	o.released = true;
	return o;
}

// The fights' ends of this frame: each gives its units' held ops back (in order), and a unit no fight names any more is
// drawn from the table again.
void AnimFeed::endFights(const std::vector<OwnerEnd>& ends, const UnitsCore& core, int64_t frameId, uint64_t frameSeq,
                         std::vector<Op>& released)
{
	for(const OwnerEnd& e : ends)
	{
		if(e.figure >= 0)
		{
			m_lastClipEnds.push_back(e);   // issue 4722: a clip instance's end goes to the trigger stream, nothing held
			continue;
		}
		std::vector<HeldOp> back;
		if(e.why != FightEnd::Reset)
			m_hold.end(e.seq, back);   // a Reset comes with a load, which cleared the hold first
		// the DLL's order across the fight's units (each unit's own order is already its seq order; an arrive carries the
		// seq of the event taken before it, so it stays behind that one)
		std::stable_sort(back.begin(), back.end(), [](const HeldOp& x, const HeldOp& y) { return x.seq < y.seq; });
		// ticket 5098: the fight's attacker and the combat's plot (its note), for the advance it walked
		const FightNote* adv = nullptr;
		if(m_advanceAfterRunStop && (e.why == FightEnd::Natural || e.why == FightEnd::Limit))
		{
			auto an = m_fightNotes.find(e.seq);
			if(an != m_fightNotes.end() && an->second.au >= 0 && an->second.plot >= 0)
				adv = &an->second;
		}
		for(const HeldOp& h : back)
		{
			SrvFeed::UnitRecord r;
			const int facing = core.record(h.owner, h.id, r) ? r.facing : -1;
			if(!(m_posExe && h.kind == SrvFeed::kUnitMoved))   // mode exe: the core's walk places the unit, not the path's end
				m_view.apply(h, core.width(), facing);
			if(h.kind == SrvFeed::kUnitMoved)
				m_fightHeldMoves.erase(UnitKeyOf(h.owner, h.id));   // ticket 5066 (a): its walk opens now
			if(h.kind == SrvFeed::kUnitMoved || h.kind == SrvFeed::kUnitTeleported || h.kind == SrvFeed::kUnitRebased)
				m_fightHeldDest.erase(UnitKeyOf(h.owner, h.id));    // ticket 0987
			released.push_back(opOf(h));
			// ticket 5098: the attacker's teleport or rebase into the combat's plot after the combat (the advance the core
			// walked as the attacker's end home, 0987) waits for its run stop (holdBehindRunStops)
			if(adv && h.owner == adv->ao && h.id == adv->au && h.seq > e.seq &&
			   ((h.kind == SrvFeed::kUnitTeleported && h.a2 == adv->plot) || (h.kind == SrvFeed::kUnitRebased && h.a3 == adv->plot)))
				released.back().afterStop = true;
		}
		FightEndRecord fr;
		fr.end = e;
		fr.exeFrame = frameId;
		fr.frameSeq = frameSeq;
		fr.released = back.size();
		m_lastEnds.push_back(fr);
		if(m_keepEnds)
			m_allEnds.push_back(fr);
		m_c.ownerEnds++;
		if(e.owner == 0 && e.why != FightEnd::Reset)
		{
			// issue 4783: the EXE's event id never reached this fight (no result, or one later than the end): the shell
			// cannot pass this OwnerEnd to its hold, which ends by its watchdog or outer bound instead
			m_c.ownerZeroEnds++;
			m_loud.push_back("fight seq " + std::to_string(e.seq) + " ends (OwnerEnd " + fightEndName(e.why) +
			                 ") with no EXE event id (owner 0: the forwarded combat's result has not come): the shell "
			                 "cannot pass this end to its hold");
		}
		if(e.why == FightEnd::Refused)
			m_loud.push_back("fight seq " + std::to_string(e.seq) + " (event id " + std::to_string(e.owner) +
			                 ") refused by the choreography: " + e.text +
			                 ": it ends at once (OwnerEnd Refused), its held ops come back now, its figures stay idle");
		// ticket 5117 (1): the fight's end line, every fight (the note taken at its add; none: a fight of a clock before it)
		auto ni = m_fightNotes.find(e.seq);
		FightNote n;
		if(ni != m_fightNotes.end())
		{
			n = ni->second;
			m_fightNotes.erase(ni);
		}
		char head[200];
		snprintf(head, sizeof(head), "units: fight end (5117): seq %u event %u %s after %.3f s (frames %lld-%lld)", e.seq, e.owner,
		         fightEndName(e.why), e.elapsed, (long long)n.addFrame, (long long)frameId);
		std::string line = head;
		if(!n.behind.empty())
			line += ", queued behind a fight of its " + n.behind;
		line += ": " + (n.kind.empty() ? std::string("kind ?") : n.kind) + "; attacker " +
		        (n.attacker.empty() ? std::string("?") : n.attacker) + heldText(n.ao, n.au) + "; defender " +
		        (n.defender.empty() ? std::string("?") : n.defender) + heldText(n.dob, n.du);
		if(e.why == FightEnd::Refused)
			line += "; refused: " + e.text;
		m_endLines.push_back(line);
	}
}

// Ticket 5117 (1): "owner/unit TYPE" (the controller's input first, then the table's record), or "city owner/city".
std::string AnimFeed::sideText(const UnitsCore& core, int32_t owner, int32_t unit, int32_t city) const
{
	if(unit < 0)
		return city >= 0 ? "city " + std::to_string(owner) + "/" + std::to_string(city) : std::string("none");
	std::string type;
	const cu::UnitInput* in = m_runner ? m_runner->controller().unitInput(owner, unit) : nullptr;
	if(in)
		type = in->unit_type;
	SrvFeed::UnitRecord r;
	if(type.empty() && core.record(owner, unit, r))
	{
		const auto t = core.lookups().units.find(r.unitType);
		type = t != core.lookups().units.end() ? t->second : "type " + std::to_string(r.unitType);
	}
	return std::to_string(owner) + "/" + std::to_string(unit) + " " + (type.empty() ? std::string("(no record)") : type);
}

// Ticket 5117 (1): the controller's hold of a unit side at the fight's end: "" when held and well (or no runner, a city)
std::string AnimFeed::heldText(int32_t owner, int32_t unit) const
{
	if(!m_runner || unit < 0)
		return "";
	const ca::AnimStatus* st = m_runner->controller().status(owner, unit);
	if(!st)
		return " (not held by the controller)";
	if(!st->ok())
		return std::string(" (failed in the controller: ") + ca::name(st->code) + ")";
	return "";
}

void AnimFeed::noteFight(const UnitsCore& core, const SrvFeed::CombatRecord& rec, bool attackerBehind, bool defenderBehind)
{
	FightNote n;
	n.kind = "kind " + std::to_string(rec.kind) + ((rec.flags & SrvFeed::kCombatRanged) ? " ranged" : " melee");
	if(rec.flags & SrvFeed::kCombatBombing)
		n.kind += " bombing";
	if(rec.flags & SrvFeed::kCombatAirSweep)
		n.kind += " air-sweep";
	if(rec.nuclearLevel > 0)
		n.kind += " nuclear " + std::to_string((int)rec.nuclearLevel);
	if((rec.flags & SrvFeed::kCombatGameRead) && !(rec.flags & SrvFeed::kCombatActiveTurn))
		n.kind += " ai-turn";   // the clock's barrier while the human watches (0321 3.3)
	n.attacker = sideText(core, rec.attackerOwner, rec.attackerUnit, rec.attackerCity);
	n.defender = sideText(core, rec.defenderOwner, rec.defenderUnit, rec.defenderCity);
	n.ao = rec.attackerOwner;
	n.au = rec.attackerCity >= 0 ? -1 : rec.attackerUnit;
	n.dob = rec.defenderOwner;
	n.du = rec.defenderCity >= 0 ? -1 : rec.defenderUnit;
	n.plot = rec.plot;   // ticket 5098
	n.behind = attackerBehind && defenderBehind ? "attacker and defender" : attackerBehind ? "attacker" : defenderBehind ? "defender" : "";
	n.addFrame = m_frameId;
	m_fightNotes[rec.seq] = n;
}

void AnimFeed::fightsFrame(const UnitsCore& core, ca::TimelineFrame& out)
{
	m_lastEnds.clear();
	m_lastClipEnds.clear();   // issue 4722
	m_view.beginFrame();      // (m_loud is cleared at the top of close(): issue 4739, the start's refused creates are said)
	// ticket 5066 (a): the units of a combat put behind a walk in this close keep the frame before's view (as a fight's begin)
	for(const auto& f : m_freezeNow)
		if(!m_view.freeze(f.first, f.second))
			m_preFrozen.erase(f);
	m_freezeNow.clear();
	if(!m_clock)
	{
		// no player: the combat records are counted (take) and dropped; nothing is held
		std::vector<Op> keep;
		for(const Op& o : m_ops)
			if(o.combat < 0)
				keep.push_back(o);
		m_ops.swap(keep);
		m_combats.clear();
		m_late.clear();   // issue 4783: nothing is held, nothing to complete
		return;
	}
	applyLate();   // issue 4783: before the frame, so a fight starting in it starts with its event id
	// (1) the clock's frame: fights added in earlier frames start (the controller has applied their units' creates), the
	// playing ones advance; their events go into this frame before anything the hold gives back
	std::set<std::pair<int32_t, int32_t>> named;
	m_hold.namedUnits(named);
	std::vector<FigureInstance> figs;
	m_player->figures(named, figs);
	std::vector<OwnerEnd> ends;
	if(!m_givenUp.empty())
		givenUpInClock(ends, out);   // ticket 5794
	std::string why;
	if(!m_stand && !m_clock->frame(out.seq, m_gap, &figs, ends, why))   // ticket 5819: not behind a leader's screen
	{
		m_c.clockRefusals++;
		m_loud.push_back("the fight clock refused frame " + std::to_string(out.seq) + ": " + why);
	}
	const size_t before = out.events.size();
	m_player->takeEvents(out.events);
	m_player->takeLoud(m_loud);
	m_c.fightEvents += out.events.size() - before;
	m_c.events += out.events.size() - before;
	std::vector<Op> work;
	endFights(ends, core, m_frameId, out.seq, work);
	// issue 4724: a unit whose fight ended here and whose figures walk back keeps its view (the ops given back are in it)
	if(m_runner)
		for(const auto& k : named)
			if(!m_hold.named(k.first, k.second) && m_runner->returning(k.first, k.second))
				m_returning.insert(k);
	// ticket 5066 (b): in mode exe a kind 12 the hold gave back here (the winner's advance, a withdrawal) is walked by the EXE
	// from now on, as one that passes while the unit returns (below), but its figures keep their walk back: only the kept
	// view goes, so the placement follows the core's root (the plot left, then the EXE's positions) and the figures walk
	// from where they stand into those slots instead of gliding back to the fight's plot and snapping at the return's end
	if(m_fightAfterWalk && m_posExe)
		for(const Op& w : work)
			if(w.released && w.kind == SrvFeed::kUnitMoved && !m_hold.named(w.owner, w.id) &&
			   m_returning.erase(std::make_pair(w.owner, w.id)))
				m_c.returnsFreed++;
	// (2) this frame's ops in seq order through the hold: a combat adds its fight (its units are held from it on), a waiting
	// op of a held unit waits, an overflow gives the unit's queue back first; a load ends every fight and drops the held ops
	for(const Op& o : m_ops)
	{
		if(o.combat >= 0)
		{
			if((size_t)o.combat >= m_combats.size())
				continue;
			const CombatIn& c = m_combats[(size_t)o.combat];
			const uint64_t fightsBefore = m_clock->counters().fights;
			// ticket 5117 (1): whether an earlier fight (playing or queued) names one of its units, before it is added
			const bool aBehind = c.rec.attackerUnit >= 0 && m_clock->inFight(c.rec.attackerOwner, c.rec.attackerUnit);
			const bool dBehind = c.rec.defenderUnit >= 0 && m_clock->inFight(c.rec.defenderOwner, c.rec.defenderUnit);
			std::string aw;
			if(!m_clock->add(c.rec, c.members.empty() ? nullptr : c.members.data(), (uint32_t)c.members.size(), aw, c.cityPlot,
			                 c.resumed))   // ticket 0742
			{
				m_c.combatsRefused++;
				m_loud.push_back("the fight clock refused a combat record: " + aw);
				continue;
			}
			if(m_clock->counters().fights == fightsBefore)
				continue;   // Quick Combat or not visualised: no fight, nothing held (0321 4.1, 7)
			noteFight(core, c.rec, aBehind, dBehind);   // ticket 5117 (1)
			// issue 4726: the attacker, the defender, the interceptor and the damage members that are units (their damage
			// and deaths are the fight's area hits: in the EXE they wait as children of the combat, 0321 3.2's parent rule)
			std::vector<std::pair<int32_t, int32_t>> fighters;
			fighters.push_back(std::make_pair(c.rec.attackerOwner, c.rec.attackerUnit));
			fighters.push_back(std::make_pair(c.rec.defenderOwner, c.rec.defenderUnit));
			for(const SrvFeed::CombatMember& m : c.members)
				if(!(m.flags & 1u))
					fighters.push_back(std::make_pair(m.player, m.id));
			for(size_t fi = 0; fi < fighters.size(); ++fi)
			{
				const int32_t ow = fighters[fi].first;
				const int32_t id = fighters[fi].second;
				if(id < 0)
					continue;   // a city
				bool dup = false;
				for(size_t fj = 0; fj < fi; ++fj)
					dup = dup || fighters[fj] == fighters[fi];
				if(dup)
					continue;   // the defender may be the interceptor too (CvUnitCombat.cpp)
				const bool wasNamed = m_hold.named(ow, id);
				m_hold.begin(ow, id, c.rec.seq);
				if(!wasNamed)
				{
					m_view.freeze(ow, id);
					// what of this unit passed earlier in this frame (before the combat) is in the view too
					for(const Op& p : work)
						if(p.owner == ow && p.id == id && !p.released && !(m_posExe && p.kind == SrvFeed::kUnitMoved))
						{
							SrvFeed::UnitRecord r;
							m_view.apply(heldOf(p), core.width(), core.record(ow, id, r) ? r.facing : -1);
						}
				}
			}
			continue;
		}
		if(o.kind == SrvFeed::kLoadBegin)
		{
			std::vector<OwnerEnd> lends;
			m_clock->reset(lends);
			m_hold.clear();   // first: nothing comes back, the ops of the old game are dropped (counted droppedLoad)
			m_view.clear();
			m_returning.clear();   // issue 4724 (the runner drops the motions of a Reset)
			m_preFrozen.clear();   // ticket 5066 (a)
			m_fightHeldMoves.clear();
			m_fightHeldDest.clear();   // ticket 0987
			forgetGivenUp("forgotten at the load");   // ticket 5794: the old game's fights
			std::vector<Op> none;
			endFights(lends, core, m_frameId, out.seq, none);
			work.push_back(o);
			continue;
		}
		std::vector<HeldOp> flushed;
		const UnitHold::Result r = m_hold.take(heldOf(o), flushed, why);
		if(r == UnitHold::Held)
		{
			if(o.swap)
				m_c.swapsHeldFight++;   // ticket 5470
			if(o.kind == SrvFeed::kUnitMoved)
				m_fightHeldMoves.insert(UnitKeyOf(o.owner, o.id));   // ticket 5066 (a): a walk to come at the fight's end
			// ticket 0987: the advance's plot (live, a melee ship's advance comes as a teleport, kind 13 [L 18.67])
			if(o.kind == SrvFeed::kUnitMoved || o.kind == SrvFeed::kUnitTeleported || o.kind == SrvFeed::kUnitRebased)
				m_fightHeldDest[UnitKeyOf(o.owner, o.id)] = std::make_pair(
				    o.kind == SrvFeed::kUnitMoved ? o.dest : o.kind == SrvFeed::kUnitTeleported ? o.a2 : o.a3, o.seq);
			continue;
		}
		if(r == UnitHold::Overflow)
		{
			m_loud.push_back("the per-unit hold: " + why);
			for(const HeldOp& h : flushed)
			{
				if(h.kind == SrvFeed::kUnitMoved)
					m_fightHeldMoves.erase(UnitKeyOf(h.owner, h.id));
				work.push_back(opOf(h));
			}
		}
		// a removal that passes (a broken hold) while a fight names the unit: the clock ends its fights (0321 4.2: a model
		// gone ends the simulation)
		if(o.kind == SrvFeed::kUnitDestroyed && m_clock->inFight(o.owner, o.id))
		{
			std::vector<OwnerEnd> gends;
			m_clock->unitGone(o.owner, o.id, gends);
			m_c.gone += gends.size();
			std::vector<Op> back;
			endFights(gends, core, m_frameId, out.seq, back);
			for(const Op& b : back)
				work.push_back(b);
		}
		// issue 4724: an op that passes for a unit walking back goes into its kept view; a removal, or a move in mode exe
		// (the EXE walks it now), ends the walk back and the view
		const std::pair<int32_t, int32_t> ok(o.owner, o.id);
		if(m_returning.count(ok) && !m_hold.named(o.owner, o.id))
		{
			if(o.kind == SrvFeed::kUnitDestroyed || (m_posExe && o.kind == SrvFeed::kUnitMoved))
			{
				if(m_runner)
					m_runner->stopReturn(o.owner, o.id);
				m_view.release(o.owner, o.id);
				m_returning.erase(ok);
			}
			else
			{
				SrvFeed::UnitRecord ur;
				m_view.apply(heldOf(o), core.width(), core.record(o.owner, o.id, ur) ? ur.facing : -1);
			}
		}
		work.push_back(o);
	}
	m_ops.swap(work);
	m_combats.clear();
	preFrozenFrame();   // ticket 5066 (a)
	// (3) the views of units no fight names any more are dropped (the table is drawn for them again); issue 4724: a unit
	// walking back keeps its view until its figures are in their slots, or a fight names it again (a held view then);
	// ticket 5066 (a): a unit a waiting combat names keeps its view
	std::set<std::pair<int32_t, int32_t>> still;
	m_hold.namedUnits(still);
	for(const auto& k : named)
		if(!still.count(k) && !m_returning.count(k) && !m_preFrozen.count(k))
			m_view.release(k.first, k.second);
	for(auto it = m_returning.begin(); it != m_returning.end();)
	{
		if(still.count(*it))
			it = m_returning.erase(it);
		else if(!(m_runner && m_runner->returning(it->first, it->second)))
		{
			if(!m_preFrozen.count(*it))
				m_view.release(it->first, it->second);
			it = m_returning.erase(it);
		}
		else
			++it;
	}
}

void AnimFeed::endWalk(int64_t key)
{
	// ticket 5065: the ops behind the walk go back in their order (close() gives them after the op that ended the walk)
	auto aw = m_afterWalkOps.find(key);
	if(aw != m_afterWalkOps.end())
	{
		m_c.afterWalkReleased += aw->second.size();
		m_afterWalkBack.insert(m_afterWalkBack.end(), aw->second.begin(), aw->second.end());
		m_afterWalkOps.erase(aw);
		untaint(key);   // ticket 5066 (a): the units of the combats that waited here pass again
	}
	auto it = m_walks.find(key);
	if(it == m_walks.end())
		return;
	m_c.movesDropped += it->second.heldMoves.size();   // ticket 5176: the walk ended with no EXE position
	if(!it->second.headed)
		m_c.walksNoHeading++;
	m_walks.erase(it);
}

std::string AnimFeed::workArgument(int32_t build) const
{
	// 0439: a build index with no Builds row gets the EXE's tool for an unknown build (the hammer) through a Type no row has
	auto it = m_builds.find(build);
	return it != m_builds.end() ? it->second : "BUILD_UNKNOWN_INDEX_" + std::to_string(build);
}

// Ticket 5222 (unit-controller.md 21): a worker on Route To gets its work once, at the mission's start; the DLL builds
// each later plot without a kind 18, and the arrive asks 1000. While the unit's kind 12s carry kEventHeadRoute and no
// stop came, its build is given again after each arrive, as the EXE's own worker digs there (its shovel's dust) [L,
// stock, 21.4]. With Quick Movement the steps come as kind 13 (a Place); a marked one gives the build again after it.
void AnimFeed::routeWorkAfterArrive(int32_t owner, int32_t id, ca::TimelineFrame& out)
{
	const int64_t key = UnitKeyOf(owner, id);
	auto it = m_routeBuild.find(key);
	if(it == m_routeBuild.end() || !m_routeWalk.count(key))
		return;
	ca::TimelineEvent ev;
	ev.kind = ca::EventKind::Action;
	ev.action = ca::ActionKind::Work;
	ev.player = owner;
	ev.id = id;
	ev.argument = workArgument(it->second);
	out.events.push_back(ev);
	m_c.events++;
	m_c.routeWorkAgain++;
}

// Issue 4772: per open walk, the step from its last sample to the unit's newest position record (header: the rule).
void AnimFeed::walkHeadings(const UnitsCore& core, ca::TimelineFrame& out)
{
	for(auto& kv : m_walks)
	{
		const int32_t owner = (int32_t)(kv.first >> 32), id = (int32_t)(uint32_t)kv.first;
		Walk& w = kv.second;
		// 4774 + 4772 merge: a unit a fight names is drawn from its frozen view and its walk's arrive waits in the hold, so
		// its walk gives nothing while held (no sample, no turn); the first step after the hold, from the sample before it,
		// gives the turn to the newest heading, after the ops the hold gives back
		if(m_hold.named(owner, id))
			continue;
		float x, y, z;
		if(!core.rootOf(owner, id, x, y, z))
			continue;   // no position yet (the plot it left), or snapped by its arrival
		if(!w.haveLast)
		{
			w.haveLast = true;
			w.lastX = x;
			w.lastY = y;
			continue;
		}
		const float dx = x - w.lastX, dy = y - w.lastY;
		const float len = std::sqrt(dx * dx + dy * dy);
		if(!(len >= kWalkMinStep))
			continue;   // too short to give a heading: the step accumulates from the same sample
		w.lastX = x;
		w.lastY = y;
		if(len > kWalkMaxStep)
		{
			m_c.walkJumps++;
			continue;
		}
		m_c.walkSamples++;
		w.headed = true;
		auto fi = m_face.find(kv.first);
		// issue 4739: a facing that names no direction (7, 6, -1: a create of a unit a Lua InitUnit made) turns at the first step
		const int cur = fi == m_face.end() || fi->second < 0 || fi->second > 5 ? -1 : fi->second;
		const float off = WalkOffsetDeg(cur, dx, dy);
		if(cur >= 0 && std::fabs(off) <= kWalkTurnDeg)
			continue;
		const int d = WalkDirection(dx, dy);
		if(d < 0 || d == cur)
			continue;
		ca::TimelineEvent t;
		t.kind = ca::EventKind::Turn;
		t.player = owner;
		t.id = id;
		t.a = d;
		t.b = (cur >= 0 && off < 0) ? 1 : 0;   // right = clockwise (the heading falls); exactly 180 degrees: left
		out.events.push_back(t);
		m_c.events++;
		m_c.turns++;
		m_c.turnsRight += t.b ? 1 : 0;
		m_face[kv.first] = (int8_t)d;
	}
}

void AnimFeed::push(ca::TimelineFrame& out, ca::EventKind k, int32_t owner, int32_t id)
{
	ca::TimelineEvent ev;
	ev.kind = k;
	ev.player = owner;
	ev.id = id;
	out.events.push_back(ev);
	m_c.events++;
}

bool AnimFeed::createOf(const UnitsCore& core, int32_t owner, int32_t id, ca::TimelineEvent& ev, std::string* why)
{
	SrvFeed::UnitRecord r;
	if(!core.record(owner, id, r))
	{
		if(why)
			*why = "no table record";
		return false;
	}
	cu::UnitInput u;
	const bool formed = core.inputOf(r, u);
	// issue 4739: the facings the scene lists and the module draws (-1..7, 4464: 6, 7 and -1 at the EXE's 1 rad), not only
	// 0..5. A unit a Lua InitUnit made carries 7 (NO_DIRECTION, CvLuaPlayer's setFacingDirection) until its first move, and an
	// embark is posted before the move (CvUnit::move -> embark(pOldPlot)), so kind 21 carried 7 into the record: the create
	// of the embark's model swap was refused while the scene drew the embarked unit ('no pose program ... figure 0')
	if(!formed || u.facing < -1 || u.facing > 7)
	{
		if(why)
		{
			// issue 4739: the first of inputOf's tests that refused (its order), else the facing
			const PlayerArt pa = core.playerArt(r.owner);
			std::string row, ew;
			char b[200];
			if(formed)
			{
				snprintf(b, sizeof(b), "facing %d outside -1..7 (record flags 0x%x, plot %d, seq %u)", (int)u.facing, (unsigned)r.flags,
				         r.plot, r.seq);
				*why = b;
			}
			else if(!pa.have || !pa.colourOk || !pa.artOk)
				*why = "the owner's player art is not known";
			else if(!core.lookups().units.count(r.unitType))
				*why = "unit type " + std::to_string(r.unitType) + " has no Units row";
			else if(r.plot < 0 || !core.width())
				*why = "plot " + std::to_string(r.plot) + " outside the grid";
			else if((r.flags & cu::kFlagEmbarked) && !core.embarkedRowOf(r, row, ew))
				*why = "embarked, no embarked row: " + ew;
			else
				*why = "plot " + std::to_string(r.plot) + " outside the grid";
		}
		return false;
	}
	ev = ca::TimelineEvent();
	ev.kind = ca::EventKind::Create;
	ev.player = owner;
	ev.id = id;
	ev.unit = u;
	return true;
}

// Ticket 5118 (acceptance 4): a held unit's bound art before a remove + create, and the swap line after it.
AnimFeed::ArtBefore AnimFeed::artBefore(int64_t key) const
{
	ArtBefore b;
	auto he = m_heldEmbarked.find(key);
	auto hr = m_heldRow.find(key);
	if(he == m_heldEmbarked.end() || hr == m_heldRow.end())
		return b;
	b.have = true;
	b.embarked = he->second;
	b.row = hr->second;
	return b;
}

void AnimFeed::swapLine(const UnitsCore& core, int32_t owner, int32_t id, const ArtBefore& b, const char* why)
{
	const int64_t key = UnitKeyOf(owner, id);
	auto he = m_heldEmbarked.find(key);
	auto hr = m_heldRow.find(key);
	if(!b.have || he == m_heldEmbarked.end() || hr == m_heldRow.end() || (he->second == b.embarked && hr->second == b.row))
		return;
	std::string type = "(no record)";
	SrvFeed::UnitRecord r;
	if(core.record(owner, id, r))
	{
		auto t = core.lookups().units.find(r.unitType);
		type = t != core.lookups().units.end() ? t->second : "unit type " + std::to_string(r.unitType);
	}
	const char* w = why ? why : (he->second != b.embarked ? "the Embark's model swap" : "a creation of a held key");
	char line[512];
	snprintf(line, sizeof(line), "units: art swap (5118): unit %d/%d %s: %s -> %s (embarked %d -> %d; %s, frame %lld)", owner, id,
	         type.c_str(), b.row.empty() ? "the land row" : b.row.c_str(), hr->second.empty() ? "the land row" : hr->second.c_str(),
	         b.embarked ? 1 : 0, he->second ? 1 : 0, w, (long long)m_frameId);
	m_endLines.push_back(line);
	m_artSwaps++;
}

void AnimFeed::close(const UnitsCore& core, double tMs, int64_t frameId, ca::TimelineFrame& out, std::vector<cu::PlayerInput>& players)
{
	out = ca::TimelineFrame();
	players.clear();
	m_loud.clear();   // issue 4739: before the start's creates (was in fightsFrame, after them)
	m_endLines.clear();   // ticket 5117 (1)
	// the clock (decision 6): the step between two drawn frames of the scene's frame clock; the first frame steps 0
	double dt = m_haveFrame ? (tMs - m_lastMs) / 1000.0 : 0.0;
	if(!std::isfinite(dt) || dt < 0)
		dt = 0;   // the frame clock is monotonic (QPC, frames.bin's nowMs); a step back cannot happen and takes no time
	m_haveFrame = true;
	m_lastMs = tMs;
	m_gap = dt;                // ticket 5798: the fight clock's (the air cap counts real seconds)
	out.dt = cappedStep(dt);   // ... everything else takes at most 0.2 s of a frame, as the EXE's world does
	out.has_present = true;
	out.present_time = tMs / 1000.0;
	out.has_exe_frame = frameId >= 0;
	out.exe_frame = frameId >= 0 ? (uint64_t)frameId : 0;
	if(m_c.frames && frameId <= m_lastFrameId)
		m_c.redraws++;   // the scene drew this frame id again (its feed changed before the next EXE frame) or a new composite
	m_lastFrameId = frameId;
	m_c.frames++;
	out.seq = m_c.frames;   // strictly increasing whatever the frame ids do (0374's reader refuses a seq that does not)
	std::set<int32_t> owners;   // the players the frame's creates and held units need
	std::set<int64_t> touched;   // issue 4739: the units this frame's ops named (followed against the table at the end)
	auto doCreate = [&](int32_t owner, int32_t id) -> bool {
		ca::TimelineEvent ev;
		std::string why;
		const int64_t key = UnitKeyOf(owner, id);
		touched.insert(key);
		if(!createOf(core, owner, id, ev, &why))
		{
			m_c.createsNotFormed++;
			// issue 4739: the record's seq it was refused at (no record: nothing to try again); LOUD with the reason
			SrvFeed::UnitRecord r;
			if(core.record(owner, id, r))
			{
				m_unformed[key] = r.seq;
				m_loud.push_back("issue 4739: the create of unit (" + std::to_string(owner) + ", " + std::to_string(id) +
				                 ") was not formed: " + why + ": not drawn until its record changes");
			}
			else
				m_unformed.erase(key);
			return false;
		}
		out.events.push_back(ev);
		m_c.events++;
		m_c.creates++;
		m_held.insert(key);
		m_unformed.erase(key);
		m_heldEmbarked[key] = (ev.unit.flags & cu::kFlagEmbarked) != 0;
		m_heldRow[key] = ev.unit.art_row;   // ticket 5118
		owners.insert(owner);
		m_face[key] = ev.unit.facing;   // issue 4772
		m_routeBuild.erase(key);        // ticket 5222
		m_routeWalk.erase(key);
		endWalk(key);
		if(m_flying.erase(key) && !m_flightWant.count(key))
			m_flightWant[key] = true;   // ticket 5196: the create parks it (1000); still flying: the move again after it
		return true;
	};
	// Ticket 5461 F1 (civilian-work-pose.md 3): a create from the table (the start after a load, a resync, 4739's table
	// follow) gives the unit's kept work right after the create, as stock's worker keeps working over a load (the DLL's
	// setupGraphical posted it before the controller started). The route's keeping (5222) takes the build as a kind 18 would.
	auto createFromTable = [&](int32_t owner, int32_t id) -> bool {
		if(!doCreate(owner, id))
			return false;
		const int64_t key = UnitKeyOf(owner, id);
		auto wk = m_workKept.find(key);
		if(wk != m_workKept.end())
		{
			ca::TimelineEvent ev;
			ev.kind = ca::EventKind::Action;
			ev.action = ca::ActionKind::Work;
			ev.player = owner;
			ev.id = id;
			ev.argument = workArgument(wk->second);
			out.events.push_back(ev);
			m_c.events++;
			m_c.workRestored++;
			m_routeBuild[key] = wk->second;
		}
		return true;
	};
	auto doRemove = [&](int32_t owner, int32_t id) {
		const int64_t key = UnitKeyOf(owner, id);
		touched.insert(key);
		if(m_held.erase(key))
		{
			push(out, ca::EventKind::Remove, owner, id);
			m_c.removes++;
		}
		m_heldEmbarked.erase(key);
		m_heldRow.erase(key);   // ticket 5118
		m_face.erase(key);   // issue 4772
		m_routeBuild.erase(key);   // ticket 5222
		m_routeWalk.erase(key);
		endWalk(key);
		// ticket 5196: a removed unit flies no more (no event); a create in this close (an embark swap, the table follow)
		// gets its move again: the want is dropped at the close's end when the controller does not hold the unit then
		// (counted flightForgot, lead-0042 #35749 point 2)
		if(m_flying.erase(key))
		{
			m_flightGone.insert(key);
			if(!m_flightWant.count(key))
				m_flightWant[key] = true;
		}
	};
	const bool startNow = m_startPending;   // ticket 5802
	if(m_startPending)
	{
		m_startPending = false;
		for(const SrvFeed::UnitRecord& r : core.table())
			createFromTable(r.owner, r.id);   // ticket 5461 F1: with the load's kept work
	}
	m_frameId = frameId;
	if(m_posExe && m_corelessQuietByTime)
		noteQuietClock(tMs, frameId);   // ticket 5506: every close, also one with no walk open (the clock has no gaps)
	if(m_posExe && !m_walks.empty())
		endCorelessWalks(core, frameId);   // ticket 5219: before the walk holds see this close's ops (its arrive goes with them)
	givenUpWaiting();         // ticket 5794: before the walk holds, which then examine the ops behind a given-up combat again
	holdBehindWalks();        // ticket 5065: before any routing (the fights' hold included), as the EXE's queue holds them
	std::set<int64_t> movedNow;     // units given a move in this frame
	if(startNow)
		startWalks(core, out, movedNow);   // ticket 5802: the walks the core holds open, after the creates (feed order)
	if(m_posExe && !m_walks.empty())
		giveHeldMoves(core, out, movedNow);   // ticket 5176: before the fights' step and the frame's ops (feed order)
	fightsFrame(core, out);   // issue 4774: the fights step; m_ops becomes what passes the hold (released ops first)
	holdBehindRunStops(tMs);    // ticket 5098: a fight's walked advance waits for the attacker's run stop
	holdBehindActivates(tMs);   // ticket 5465 F2: a unit's ops wait behind its activate clip (the spread's reset)
	std::vector<Op> carry;          // issue 4755: arrives whose unit's move is in this frame wait for the next one
	for(const Op& o : m_ops)
	{
		const int64_t key = UnitKeyOf(o.owner, o.id);
		const bool held = m_held.count(key) != 0;
		if(o.kind != SrvFeed::kLoadBegin)
			touched.insert(key);   // issue 4739
		if(o.kind == kOpArrive)
		{
			if(!held)
			{
				m_c.droppedNotHeld++;
				continue;
			}
			// 4774 + 4772 merge: an arrive the hold gave back is not deferred: the EXE's arrival already happened (it waited
			// for the fight), and a deferred one would go through the hold again next frame and wait for the unit's next fight
			if(movedNow.count(key) && !o.released)
			{
				carry.push_back(o);
				m_c.arrivesDeferred++;
				continue;
			}
			SrvFeed::UnitRecord r;
			const bool haveRec = core.record(o.owner, o.id, r);
			const int facing = haveRec && r.facing >= 0 && r.facing <= 5 ? r.facing : -1;
			// ticket 5237: the walk stood at its root's stop with this facing: its arrive event was given then
			auto sw = m_walks.find(key);
			const int stoodFacing = sw != m_walks.end() && sw->second.stood ? sw->second.stoodFacing : -2;
			if(facing < 0)
			{
				// no record: the unit left the table (its removal or a load is in this batch and takes its figures)
				if(!m_moveEndStands || !haveRec)
				{
					m_c.droppedNotHeld++;   // the rule before 5165: the figures stay on the move's 1400, the walk open
					continue;
				}
				// ticket 5165: the move's run still ends: the arrive with the facing the timeline last gave the unit, or
				// Idle (the same 1000) without one; the walk ends as at any arrive
				auto fc = m_face.find(key);
				const int last = fc != m_face.end() && fc->second >= 0 && fc->second <= 5 ? fc->second : -1;
				if(last >= 0 && last == stoodFacing)
				{
					m_c.arrivesNoFacing++;
					m_c.arrivesStood++;
					endWalk(key);
					routeWorkAfterArrive(o.owner, o.id, out);
					continue;
				}
				ca::TimelineEvent st;
				st.player = o.owner;
				st.id = o.id;
				if(last >= 0)
				{
					st.kind = ca::EventKind::Arrive;
					st.a = last;
				}
				else
				{
					st.kind = ca::EventKind::Action;
					st.action = ca::ActionKind::Idle;
				}
				out.events.push_back(st);
				m_c.events++;
				m_c.arrivesNoFacing++;
				endWalk(key);
				routeWorkAfterArrive(o.owner, o.id, out);   // ticket 5222
				continue;
			}
			if(facing == stoodFacing)
				m_c.arrivesStood++;   // ticket 5237: the stand gave this arrive event already (1000, this facing)
			else
			{
				ca::TimelineEvent ar;
				ar.kind = ca::EventKind::Arrive;
				ar.player = o.owner;
				ar.id = o.id;
				ar.a = facing;
				out.events.push_back(ar);
				m_c.events++;
			}
			m_c.arrives++;
			m_face[key] = (int8_t)facing;   // issue 4772: the end facing rule; the walk ends
			endWalk(key);
			routeWorkAfterArrive(o.owner, o.id, out);   // ticket 5222: a route's work again after its walk
			continue;
		}
		if(o.kind == SrvFeed::kLoadBegin)
		{
			std::vector<int64_t> all(m_held.begin(), m_held.end());
			for(int64_t k : all)
				doRemove((int32_t)(k >> 32), (int32_t)(uint32_t)k);
			m_swapWaiting.clear();   // ticket 5470: the load dropped the waiting swaps with the holds' ops
			continue;
		}
		if(o.kind == SrvFeed::kUnitCreated || (o.kind == SrvFeed::kUnitEmbark && !held))
		{
			if(o.swap)
			{
				// ticket 5470: the marked swap, after its walk and its fight
				auto sw = m_swapWaiting.find(key);
				if(sw != m_swapWaiting.end())
				{
					if(--sw->second == 0)
						m_swapWaiting.erase(sw);
					m_c.swapsApplied++;
				}
			}
			const ArtBefore before = artBefore(key);   // ticket 5118: the swap line
			if(held)
				doRemove(o.owner, o.id);   // a creation of a held key: remove + create (era change, S3)
			if(doCreate(o.owner, o.id) && held)
				swapLine(core, o.owner, o.id, before, nullptr);   // an Embark's model swap (S3) or an era change
			continue;
		}
		const bool mapped = o.kind == SrvFeed::kUnitMoved || o.kind == SrvFeed::kUnitTeleported || o.kind == SrvFeed::kUnitRebased ||
		                    o.kind == SrvFeed::kUnitDestroyed || o.kind == SrvFeed::kUnitDestroyedInCombat ||
		                    o.kind == SrvFeed::kUnitSetDamage || o.kind == SrvFeed::kUnitFortify || o.kind == SrvFeed::kUnitWork ||
		                    o.kind == SrvFeed::kUnitParadrop || o.kind == SrvFeed::kUnitActivate || o.kind == SrvFeed::kUnitEmbark ||
		                    o.kind == SrvFeed::kUnitGarrison || o.kind == SrvFeed::kUnitVisibility ||
		                    o.kind == SrvFeed::kUnitResetAnimationState;
		if(!mapped)
			continue;   // 23, 25, 28, 29, 33: no event (unit-controller.md 3)
		if(!held)
		{
			m_c.droppedNotHeld++;
			continue;
		}
		// ticket 5222 (unit-controller.md 21): the route's build. A kind 18 with a build sets it, the stop (-1) and a fortify
		// erase it, a kind 12 keeps it only when the unit's head mission was the route at its push (kEventHeadRoute)
		// and the walk's arrive gives it again only when that walk's kind 12 was marked (m_routeWalk): a kind 18 that comes
		// after a plain kind 12 (an order after a move, 5065's afterwalk_worker_host) is not a route's work. A kind 13 (a
		// teleport: Quick Movement shows each step so, live 2026-12-05, 21.5) counts as a kind 12 here; its Place is
		// followed by the route's work at once (below), as the EXE's worker digs after it
		const bool step = o.kind == SrvFeed::kUnitMoved || o.kind == SrvFeed::kUnitTeleported;
		if(o.kind == SrvFeed::kUnitWork)
		{
			if(o.a2 >= 0)
				m_routeBuild[key] = o.a2;
			else
				m_routeBuild.erase(key);
		}
		else if(o.kind == SrvFeed::kUnitFortify || (step && !(o.flags & SrvFeed::kEventHeadRoute)))
		{
			m_routeBuild.erase(key);
			m_routeWalk.erase(key);
		}
		if(step && (o.flags & SrvFeed::kEventHeadRoute))
			m_routeWalk.insert(key);
		if(o.kind == SrvFeed::kUnitDestroyed)
		{
			doRemove(o.owner, o.id);
			if(m_swapWaiting.erase(key))
				m_c.swapsDropped++;   // ticket 5470: the unit is gone; its swap, given later, only tries a create as on main
			continue;
		}
		// facing of move / arrive / place: the record's at the frame's end (the events carry none)
		SrvFeed::UnitRecord r;
		const bool haveRec = core.record(o.owner, o.id, r);
		const int facing = haveRec && r.facing >= 0 && r.facing <= 5 ? r.facing : -1;
		ca::TimelineEvent ev;
		ev.player = o.owner;
		ev.id = o.id;
		switch(o.kind)
		{
		case SrvFeed::kUnitMoved:
		case SrvFeed::kUnitTeleported:
		case SrvFeed::kUnitRebased:
		{
			if(facing < 0)
			{
				m_c.droppedNotHeld++;
				continue;
			}
			if(o.kind == SrvFeed::kUnitMoved)
			{
				ev.kind = ca::EventKind::Move;
				ev.a = facing;
				ev.b = o.pathLen > 0 ? o.pathLen : 0;
				if(m_posExe && m_moveWaitsFirstPos && !o.released && core.walking(o.owner, o.id) && !core.walkHasPos(o.owner, o.id))
				{
					// ticket 5176: the EXE has not started this walk: the move waits in the walk for its first position
					m_walks[key].heldMoves.push_back(ev);
					m_walks[key].moveSeq = o.seq;   // ticket 5515: the walk's newest kind 12, kept or given
					m_c.movesHeld++;
					continue;
				}
				if(m_posExe)
				{
					auto sw = m_walks.find(key);
					if(sw != m_walks.end() && sw->second.stood && !o.released)
					{
						// ticket 5237: the walk's root stands (a second order given while it stood): the move waits for
						// the root to move (giveHeldMoves / walkStops give it), so the figures do not run in place
						sw->second.heldMoves.push_back(ev);
						sw->second.moveSeq = o.seq;   // ticket 5515: the walk's newest kind 12, kept or given
						m_c.movesWhileStood++;
						continue;
					}
				}
				out.events.push_back(ev);
				m_c.events++;
				movedNow.insert(key);
				if(m_posExe)
				{
					Walk& nw = m_walks[key];   // issue 4772: a walk opens (a kind 12 of a walking unit continues it, its samples kept)
					nw.moveSeq = o.seq;        // ticket 5515: the walk's newest kind 12 (fightBehindSince)
					if(m_corelessWalkEnds && !core.walking(o.owner, o.id) && !nw.coreless)
					{
						nw.coreless = true;   // ticket 5219: the core's walk has ended (or never opened): no arrive will come from it
						m_c.corelessWalks++;
					}
					continue;       // issue 4755: mode exe: the arrive comes with the EXE's arrival (arrive())
				}
				ca::TimelineEvent ar;   // mode own: the destination at once (header) [I]
				ar.kind = ca::EventKind::Arrive;
				ar.player = o.owner;
				ar.id = o.id;
				ar.a = facing;
				out.events.push_back(ar);
				m_c.events++;
				routeWorkAfterArrive(o.owner, o.id, out);   // ticket 5222 (mode own: after the arrive the move carries)
				continue;
			}
			const int32_t plot = o.kind == SrvFeed::kUnitTeleported ? o.a2 : o.a3;
			const uint32_t w = core.width();
			if(plot < 0 || !w)
			{
				m_c.droppedNotHeld++;
				continue;
			}
			ev.kind = ca::EventKind::Place;
			ev.a = plot % (int32_t)w;
			ev.b = plot / (int32_t)w;
			ev.c = facing;
			m_face[key] = (int8_t)facing;   // issue 4772: a teleport or a rebase ends the walk
			endWalk(key);
			break;
		}
		case SrvFeed::kUnitDestroyedInCombat:
			ev.kind = ca::EventKind::Destroyed;
			ev.a = 1;
			break;
		case SrvFeed::kUnitSetDamage:
			ev.kind = ca::EventKind::Damage;
			ev.a = o.a2;
			ev.b = o.a3;
			break;
		case SrvFeed::kUnitFortify:
			ev.kind = ca::EventKind::Fortify;
			ev.a = o.a2 ? 1 : 0;
			break;
		case SrvFeed::kUnitEmbark:
			ev.kind = ca::EventKind::Embark;
			ev.a = o.a2 ? 1 : 0;
			m_heldEmbarked[key] = ev.a != 0;   // issue 4739: the controller's embark event flips its input's bit
			break;
		case SrvFeed::kUnitGarrison:
			ev.kind = ca::EventKind::Garrison;
			ev.a = o.a2 ? 1 : 0;
			break;
		case SrvFeed::kUnitVisibility:
		{
			float sec = 0;
			memcpy(&sec, &o.a3, sizeof(sec));
			ev.kind = ca::EventKind::Visibility;
			ev.a = o.a2 & 1;
			ev.blend_time = std::isfinite(sec) && sec > 0 ? sec : 0.0f;
			break;
		}
		case SrvFeed::kUnitResetAnimationState: ev.kind = ca::EventKind::Reset; break;
		case SrvFeed::kUnitParadrop:
			ev.kind = ca::EventKind::Action;
			ev.action = ca::ActionKind::Paradrop;
			break;
		case SrvFeed::kUnitActivate:
			ev.kind = ca::EventKind::Action;
			ev.action = ca::ActionKind::Activate;
			break;
		case SrvFeed::kUnitWork:
		{
			// 0439: the stop (a[2] -1) is `action work -` (the EXE posts IDLE, unit-controller.md 14.1); a build index with
			// no Builds row gets the EXE's tool for an unknown build (the hammer) through a Type no row has
			ev.kind = ca::EventKind::Action;
			ev.action = ca::ActionKind::Work;
			if(o.a2 < 0)
			{
				m_c.workStops++;
				break;
			}
			if(!m_builds.count(o.a2))
				m_c.workUnknown++;
			ev.argument = workArgument(o.a2);
			break;
		}
		default: continue;
		}
		auto hw = m_walks.find(key);
		if(hw != m_walks.end() && !hw->second.heldMoves.empty())
		{
			// ticket 5176: a later event of the unit that reaches the controller (one no hold keeps: a damage, a visibility,
			// an action; 5065 off: its work or fortify) gives the kept moves first, so the controller sees main's order
			for(const ca::TimelineEvent& mv : hw->second.heldMoves)
			{
				out.events.push_back(mv);
				m_c.events++;
			}
			m_c.movesByOrder += hw->second.heldMoves.size();
			hw->second.heldMoves.clear();
			movedNow.insert(key);
		}
		out.events.push_back(ev);
		m_c.events++;
		if(o.kind == SrvFeed::kUnitTeleported && (o.flags & SrvFeed::kEventHeadRoute))
			routeWorkAfterArrive(o.owner, o.id, out);   // ticket 5222: a route step shown as a teleport (Quick Movement)
	}
	m_ops.swap(carry);   // issue 4755: the deferred arrives (none in mode own)
	if(m_resync)
	{
		m_resync = false;
		m_c.resyncs++;
		std::set<int64_t> inTable;
		for(const SrvFeed::UnitRecord& r : core.table())
			inTable.insert(UnitKeyOf(r.owner, r.id));
		std::vector<int64_t> gone;
		for(int64_t k : m_held)
			if(!inTable.count(k))
				gone.push_back(k);
		for(int64_t k : gone)
			doRemove((int32_t)(k >> 32), (int32_t)(uint32_t)k);
		for(const SrvFeed::UnitRecord& r : core.table())
			if(!m_held.count(UnitKeyOf(r.owner, r.id)))
				createFromTable(r.owner, r.id);   // ticket 5461 F1: with the kept work (a dropped kind 18 included)
	}
	// issue 4739 (MC #9402): the controller follows the table for the units this frame touched and for those whose create
	// was not formed: a unit the table lists and the controller does not hold is created again (a create refused at the
	// frame of an embark's model swap left the embarked unit undrawn at sea, 'no pose program ... figure 0'); a held unit
	// whose embarked bit differs from the table's is removed and created again (its art follows the table); a unit whose
	// record is gone is never created (no ghost: its removal stands). A unit a fight names or that walks back after its fight
	// is the hold's (its view is drawn, its ops wait): not followed here. A create refused at a record waits until the
	// record changes (its seq), so a refusal is not tried again every frame.
	for(const auto& kv : m_unformed)
		touched.insert(kv.first);
	for(int64_t key : touched)
	{
		const int32_t owner = (int32_t)(key >> 32), id = (int32_t)(uint32_t)key;
		if(m_hold.named(owner, id) || m_returning.count(std::make_pair(owner, id)))
			continue;
		SrvFeed::UnitRecord r;
		if(!core.record(owner, id, r))
		{
			m_unformed.erase(key);
			continue;
		}
		if(!m_held.count(key))
		{
			auto uf = m_unformed.find(key);
			if(uf != m_unformed.end() && uf->second == r.seq)
			{
				m_c.retriesWaiting++;
				continue;
			}
			if(createFromTable(owner, id))   // ticket 5461 F1: with the kept work
				m_c.recreated++;
			continue;
		}
		auto he = m_heldEmbarked.find(key);
		const bool tableEmbarked = (r.flags & cu::kFlagEmbarked) != 0;
		if(he != m_heldEmbarked.end() && he->second != tableEmbarked)
		{
			auto sw = m_swapWaiting.find(key);
			if(sw != m_swapWaiting.end())
			{
				// ticket 5470: its marked swap waits behind its walk (a fight's hold is skipped above): the swap does it. An
				// entry whose op no queue holds any more (cannot happen: every queue gives its ops back or a load clears
				// both) is dropped here, so it never keeps the follow from a unit (counted swapsStale)
				if(swapQueued(key))
				{
					m_c.swapFollowSkipped++;
					continue;
				}
				m_swapWaiting.erase(sw);
				m_c.swapsStale++;
			}
			const ArtBefore before = artBefore(key);   // ticket 5118: the swap line
			doRemove(owner, id);
			if(doCreate(owner, id))
			{
				m_c.rereads++;
				swapLine(core, owner, id, before, "the table follow (4739)");
			}
		}
	}
	if(!m_flightWant.empty())
		flights(core, out);        // ticket 5196 (H3): the flight clip's starts and ends, after the frame's creates
	if(m_posExe && !m_walks.empty())
		walkStops(core, out);      // ticket 5237: the roots' stops and moves on, before the turns
	if(m_posExe && !m_walks.empty())
		walkHeadings(core, out);   // issue 4772: after the frame's moves, arrives and places
	// ticket 5065: a unit whose ops wait while no walk of it is open (its kind 12 opened none: dropped, or no facing) and no
	// fight names it gets them back too; then every op given back this close goes first at the next close, in feed order,
	// before the arrives carried there (holdBehindWalks sees them again: a walk opened since holds them once more)
	for(auto it = m_afterWalkOps.begin(); it != m_afterWalkOps.end();)
	{
		const int32_t owner = (int32_t)(it->first >> 32), id = (int32_t)(uint32_t)it->first;
		if(m_walks.count(it->first) || m_hold.named(owner, id))
		{
			++it;
			continue;
		}
		m_c.afterWalkReleased += it->second.size();
		m_c.afterWalkNoWalk += it->second.size();
		m_afterWalkBack.insert(m_afterWalkBack.end(), it->second.begin(), it->second.end());
		untaint(it->first);   // ticket 5066 (a)
		it = m_afterWalkOps.erase(it);
	}
	if(!m_afterWalkBack.empty())
		giveBackAfterWalk(m_afterWalkBack);   // ticket 5066 (a): with the waiting combats' records
	// the players the frame's held units need, given when first seen or changed (an era change: the controller's art)
	for(int64_t k : m_held)
		owners.insert((int32_t)(k >> 32));
	for(int32_t p : owners)
	{
		const PlayerArt pa = core.playerArt(p);
		if(!pa.have || !pa.colourOk || !pa.artOk)
			continue;
		const std::string key = pa.in.colour + "|" + pa.in.art_style + "|" + pa.in.era;
		auto it = m_playerKey.find(p);
		if(it != m_playerKey.end() && it->second == key)
			continue;
		if(it != m_playerKey.end())
			m_c.playerChanges++;
		m_playerKey[p] = key;
		players.push_back(pa.in);
	}
}

// ---- AnimRunner -----------------------------------------------------------------------------------------------------
AnimRunner::AnimRunner() {}
AnimRunner::~AnimRunner() { m_fightPlayer.reset(); }   // issue 4774: its runs refer to the controller

bool AnimRunner::open(const c5r::gamefs::GameFiles& files, c5m::TableSource& db, cu::ArtResolver& art, std::string& why)
{
	m_open = false;
	m_provider.reset(new cu::GameFilesProvider(files));
	m_strings.reset(new c5m::StringDatabase());
	const cu::UnitStatus ss = cu::loadStringDatabases(files.names(), *m_provider, *m_strings);
	if(!ss.ok())
	{
		why = "the unit string databases: " + ss.str();
		return false;
	}
	const ca::AnimStatus bs = ca::loadBridgeTables(db, m_tables);
	if(!bs.ok())
	{
		why = "the controller's bridge tables: " + bs.text;
		return false;
	}
	m_builds.clear();
	{
		std::vector<c5m::DbRow> rows;
		c5m::Error e;
		if(!db.rows("Builds", {"ID", "Type"}, rows, &e))
		{
			why = "table Builds (ID, Type): " + e.what;
			return false;
		}
		for(const c5m::DbRow& r : rows)
			if(r.size() == 2 && !r[0].null && !r[1].null)
				m_builds[(int32_t)strtol(r[0].text.c_str(), nullptr, 10)] = r[1].text;
	}
	// issue 4774: the fights' tables; when they cannot be read every fight is refused with the text (never a default)
	m_combatTables.clear();
	m_fightDurs.clear();
	m_combatOk = ca::loadCombatTables(db, m_combatTables, m_combatWhy, &m_combatInfo);   // 4783: and the strike rule
	m_combatTablesLoaded = m_combatTables;   // ticket 5731
	if(m_combatOk)
		m_combatWhy.clear();
	else
		m_combatWhy = "the combat tables: " + m_combatWhy;
	// 0685: the walk's turn over time (unit-server-scene.md 19.6); C5_RENDER_UNITS_WALK_TURN=0: the facing snaps (4772)
	m_walkRates.clear();
	{
		char v[8] = {};
		const DWORD n = GetEnvironmentVariableA("C5_RENDER_UNITS_WALK_TURN", v, (DWORD)sizeof(v));
		m_walkFacings.setTurnOn(!(n > 0 && n < sizeof(v) && v[0] == '0'));
	}
	{   // 0783: the walk's yaw along its curved root path; C5_RENDER_UNITS_WALK_CURVE=0: 0685's frames
		char v[8] = {};
		const DWORD n = GetEnvironmentVariableA("C5_RENDER_UNITS_WALK_CURVE", v, (DWORD)sizeof(v));
		m_walkFacings.setCurveOn(!(n > 0 && n < sizeof(v) && v[0] == '0'));
	}
	{   // 0685 (diagnostic): C5_RENDER_UNITS_WALK_LOG=1 logs the walks' facing events and turns (takeWalkLines)
		char v[8] = {};
		const DWORD n = GetEnvironmentVariableA("C5_RENDER_UNITS_WALK_LOG", v, (DWORD)sizeof(v));
		m_walkLog = n > 0 && n < sizeof(v) && v[0] == '1';
		m_walkLines.clear();
	}
	{   // ticket 5079 (diagnostic): C5_RENDER_UNITS_LIST_TRACE=1 keeps each unit's place in the drawn sets (ListTrace)
		char v[8] = {};
		const DWORD n = GetEnvironmentVariableA("C5_RENDER_UNITS_LIST_TRACE", v, (DWORD)sizeof(v));
		m_listTraceOn = n > 0 && n < sizeof(v) && v[0] == '1';
		m_listTrace.clear();
		m_lastDrawn.clear();
	}
	// ticket 5062: each era's city projectile (Eras.CityBombardEffectTag by ID, as CvCity::GetCityBombardEffectTag reads
	// it); a database without the table or the column leaves the list empty and a city's strike unnamed, as before 5062
	m_cityTags.clear();
	{
		std::vector<c5m::DbRow> rows;
		c5m::Error e;
		if(db.rows("Eras", {"ID", "CityBombardEffectTag"}, rows, &e))
			for(const c5m::DbRow& r : rows)
			{
				if(r.size() != 2 || r[0].null)
					continue;
				const long id = strtol(r[0].text.c_str(), nullptr, 10);
				if(id < 0 || id > 255)
					continue;
				if((size_t)id >= m_cityTags.size())
					m_cityTags.resize((size_t)id + 1);
				m_cityTags[(size_t)id] = r[1].null ? std::string() : r[1].text;
			}
	}
	m_module.reset(new cu::ModulePose(*m_provider, m_strings.get()));
	m_pose.reset(new ca::ControllerPose(*m_module));
	m_art.reset(new ca::ResolverArtSource(art));
	m_graphs.reset(new ca::ClipGraphFactory(cu::clipLoaderFromProvider(*m_provider, m_strings.get())));
	m_graphs->options.hold_from_continue = true;   // the driver's default (MC #2117)
	m_bridge.reset(new ca::ActionBridge(m_tables));
	m_bridge->remove_fallen = true;                // MC #2147 (premise change 5)
	ca::ControllerOptions co;                      // clock continuous (MC #2089), no cross-fade rules, no skips
	co.seed = 0;
	co.forced = false;
	co.bridge = m_bridge.get();
	co.revive_dead = m_bridge->remove_fallen;      // 4736: a heal replaces a fight's dead figures below the living count
	co.strings = m_strings.get();
	m_ctl.open(*m_provider, *m_art, *m_graphs, co);
	m_open = true;
	return true;
}

cu::PoseSource* AnimRunner::pose() { return m_pose.get(); }

const std::string& AnimRunner::cityBombardTag(int32_t era) const
{
	static const std::string none;
	return era >= 0 && (size_t)era < m_cityTags.size() ? m_cityTags[(size_t)era] : none;
}

bool AnimRunner::apply(const ca::TimelineFrame& f, const std::vector<cu::PlayerInput>& players, UnitsCore& core, std::string& why)
{
	return apply(f, players, core, nullptr, why);
}

bool AnimRunner::apply(const ca::TimelineFrame& f, const std::vector<cu::PlayerInput>& players, UnitsCore& core,
                       const std::set<ca::Controller::UnitKey>* drawn, std::string& why)
{
	if(!m_open)
	{
		why = "the controller is not open";
		return false;
	}
	using ApplyClock = std::chrono::steady_clock;   // ticket 5347: ApplyTimes
	using ApplyMs = std::chrono::duration<double, std::milli>;
	const ApplyClock::time_point q0 = ApplyClock::now();
	if(!players.empty())
		m_ctl.addPlayers(players);
	for(const cu::PlayerInput& p : players)   // ticket 5079: the player rows as the controller has them (tableInput's art)
	{
		auto it = std::find_if(m_lastPlayers.begin(), m_lastPlayers.end(),
		                       [&p](const cu::PlayerInput& q) { return q.player == p.player; });
		if(it == m_lastPlayers.end())
			m_lastPlayers.push_back(p);
		else
			*it = p;
	}
	m_walkFacings.follow(f);   // issue 4772: the walk facings fillFigures draws
	if(m_feed)
	{
		std::vector<int64_t> heldWalks;
		m_feed->heldWalkUnits(heldWalks);
		if(!heldWalks.empty())
			m_walkFacings.holdWalks(heldWalks);   // ticket 5176: a walk whose move waits keeps its facing
	}
	// 0783: each walking unit's root (the one buildList draws this frame) gives its walk's tangent; ticket 5502: with an
	// extra's root and its last heading (TrackWalkRoots)
	TrackWalkRoots(m_walkFacings, core);
	// 0685: the drawn yaws turn by this frame's step, at each unit's first member's TurnFacingRate (read once per unit)
	m_walkFacings.advance(f.dt, [this](int64_t key) -> float {
		auto it = m_walkRates.find(key);
		if(it != m_walkRates.end())
			return it->second;
		float rate = kWalkTurnRateDefault;
		ca::CombatUnitFigures cf;
		const int32_t player = (int32_t)(key >> 32), id = (int32_t)(uint32_t)key;
		if(m_combatOk && m_ctl.unitInput(player, id) && m_ctl.combatFigures(player, id, m_combatTables, cf).ok() &&
		   !cf.members.empty())
			rate = WalkTurnRate(cf.members[0].motion.turn_facing_rate_min, cf.members[0].motion.turn_facing_rate_max);
		m_walkRates[key] = rate;
		return rate;
	});
	if(m_walkLog)   // 0685 (diagnostic): the walks' facing events of this frame, then every unit still turning
	{
		for(const ca::TimelineEvent& e : f.events)
		{
			if(e.kind != ca::EventKind::Move && e.kind != ca::EventKind::Turn && e.kind != ca::EventKind::Arrive &&
			   e.kind != ca::EventKind::Place && e.kind != ca::EventKind::Remove)
				continue;
			char line[320];
			snprintf(line, sizeof(line), "units: walk (0685): %s unit %d:%d a %d b %d c %d dt %.4f | %s", ca::eventKindName(e.kind),
			         (int)e.player, (int)e.id, (int)e.a, (int)e.b, (int)e.c, f.dt,
			         m_walkFacings.describe(UnitKeyOf(e.player, e.id)).c_str());
			m_walkLines.push_back(line);
		}
		for(const auto& kv : m_walkFacings.turnYaws())
		{
			char line[320];
			snprintf(line, sizeof(line), "units: walk (0685): turning unit %d:%d dt %.4f | %s", (int)(kv.first >> 32),
			         (int)(uint32_t)kv.first, f.dt, m_walkFacings.describe(kv.first).c_str());
			m_walkLines.push_back(line);
		}
	}
	// issue 4774: every unit a fight names is stepped, drawn or not (its fight waits on its clips), and carries the scene's
	// 'held in a fight' field; the feed's LOUD texts of this frame go to the log
	std::set<ca::Controller::UnitKey> named, withFighters;
	if(m_listTraceOn)   // ticket 5079 (diagnostic): the build's drawn set of this frame, before the fighters are added
	{
		m_listCore = &core;
		std::set<int64_t> now;
		if(drawn)
			for(const auto& k : *drawn)
			{
				const int64_t key = UnitKeyOf(k.first, k.second);
				now.insert(key);
				m_listTrace[key].drawnSeq = f.seq;
			}
		for(int64_t k : m_lastDrawn)
			if(!now.count(k))
			{
				ListTrace& t = m_listTrace[k];
				t.lostSeq = f.seq;
				t.lostWhy = listState(k);
			}
		m_lastDrawn.swap(now);
	}
	if(m_feed)
	{
		m_feed->hold().namedUnits(named);
		// issue 4729: a unit walking back after its fight (4724) keeps its view, and HoldView::applyTo relists it after
		// the build when the build did not list it (hidden by a Visibility the DLL sent during the fight, culled): it is
		// drawn, so it is stepped and given programs (r1's bomber: UnitRefused "no pose program" without this)
		const std::set<std::pair<int32_t, int32_t>>& back = m_feed->returningUnits();
		// ticket 5066 (a): a unit a waiting combat names keeps its view, relisted the same way (a defender killed in the
		// move-and-attack's drain stays drawn until its fight)
		const std::set<std::pair<int32_t, int32_t>>& kept = m_feed->waitingFightUnits();
		if(drawn && (!named.empty() || !back.empty() || !kept.empty()))
		{
			withFighters = *drawn;
			withFighters.insert(named.begin(), named.end());
			withFighters.insert(back.begin(), back.end());
			withFighters.insert(kept.begin(), kept.end());
			drawn = &withFighters;
		}
		std::set<int64_t> flags;
		for(const auto& k : named)
			flags.insert(UnitKeyOf(k.first, k.second));
		for(int64_t k : m_fightFlags)
			if(!flags.count(k))
				core.setHeldInFight((int32_t)(k >> 32), (int32_t)(uint32_t)k, false);
		for(int64_t k : flags)
			if(!m_fightFlags.count(k))
			{
				core.setHeldInFight((int32_t)(k >> 32), (int32_t)(uint32_t)k, true);
				if(m_listTraceOn)
					m_listTrace[k].namedSeq = f.seq;   // ticket 5079 (diagnostic)
			}
		m_fightFlags.swap(flags);
		for(const std::string& l : m_feed->lastLoud())
		{
			// ticket 5256: an owner-0 end ('fight seq N ends ... with no EXE event id', 4783) is said once per fight with a
			// once key outside the per-status limit (the first 20, then every 100th), which other AnimFailed lines (the
			// embarked art's) may have used up; the key also carries the owner-0 end count, so a seq seen again after a
			// load is said too. Every other line as before.
			std::string key;
			if(l.compare(0, 10, "fight seq ") == 0 && l.find(" with no EXE event id") != std::string::npos)
				key = "owner0|" + l.substr(10, l.find(' ', 10) - 10) + "|" + std::to_string(m_feed->counters().ownerZeroEnds);
			core.note(Status::kAnimFailed, key, "issue 4774: %s", l.c_str());
		}
	}
	// issue 4724: the walks back that are over (as returning() told the feed in this frame's close) end; the others step
	// by the frame's dt; every motion goes to the placement for this frame's prepare
	for(const std::string& l : m_motionLoud)
		core.note(Status::kAnimFailed, "", "issue 4724: %s", l.c_str());
	m_motionLoud.clear();
	for(auto it = m_motions.begin(); it != m_motions.end();)
	{
		Motion& m = it->second;
		if(m.ended && !returningKey(it->first))
		{
			if(m.settled)
				m_mc.settled++;
			else if(m.placedSeq != m_seq)
				m_mc.notDrawn++;
			else
				m_mc.returnLimit++;
			if(m.walked)
				m_mc.residualWalks++;   // ticket 4742
			if(m_fightPlace)
				m_fightPlace->clear((int32_t)(it->first >> 32), (int32_t)(uint32_t)it->first);
			it = m_motions.erase(it);
			continue;
		}
		if(m.ended && m.tSeq != f.seq)
		{
			m.t += f.dt;
			m.tSeq = f.seq;
		}
		if(m_fightPlace)
			m_fightPlace->set((int32_t)(it->first >> 32), (int32_t)(uint32_t)it->first, m.motion, m.t);
		++it;
	}
	m_seq = f.seq;
	m_width = core.width();
	for(auto it = m_placeIn.begin(); it != m_placeIn.end();)
		it = m_fightFlags.count(it->first) ? std::next(it) : m_placeIn.erase(it);   // only fighters' inputs are kept
	if(m_quick.on())   // ticket 0796: the fighters' clip clocks at their fight's rate of this frame (the clock stepped it)
	{
		m_ctl.clearRates();
		if(m_feed && m_feed->fights())
			for(int64_t k : m_fightFlags)
			{
				const int32_t p = (int32_t)(k >> 32), id = (int32_t)(uint32_t)k;
				m_ctl.setRate(ca::Controller::UnitKey(p, id), m_feed->fights()->unitRate(p, id));
			}
	}
	const ApplyClock::time_point q1 = ApplyClock::now();
	const ca::AnimStatus st = m_ctl.apply(f, drawn);
	const ApplyClock::time_point q2 = ApplyClock::now();
	m_times.pre_ms = ApplyMs(q1 - q0).count();
	m_times.ctl_ms = ApplyMs(q2 - q1).count();
	m_times.post_ms = 0;
	if(!st.ok())
	{
		why = std::string(ca::name(st.code)) + ": " + st.text;
		return false;
	}
	if(m_tap && m_feed)   // issue 4722: frame F's trigger records (the fighters' crossed triggers, the fights' ends)
	{
		std::string tw;
		if(!m_tap->frame(m_feed->lastFrameId(), f.dt, m_ctl, m_feed->lastFightEnds(), m_feed->lastClipEnds(), tw))
			core.note(Status::kAnimFailed, "", "issue 4722: the trigger stream refused frame %lld: %s", (long long)m_feed->lastFrameId(), tw.c_str());
	}
	m_pose->clearPrograms();
	m_blends = 0;
	for(const ca::FigureProgram& p : m_ctl.programs())
	{
		m_blends += p.program.single() ? 0 : 1;
		m_pose->setProgram(p.player, p.id, p.figure, p.program);
	}
	std::set<int64_t> failedNow;
	for(const ca::UnitAnimStatus& s : m_ctl.statuses())
	{
		if(s.status.ok())
			continue;
		const int64_t key = UnitKeyOf(s.player, s.id);
		failedNow.insert(key);
		if(m_failed.count(key))
			continue;
		const cu::UnitInput* in = m_ctl.unitInput(s.player, s.id);
		const std::string type = in ? in->unit_type : std::string("?");
		core.note(Status::kAnimFailed, type + "|" + ca::name(s.status.code), "unit (%d, %d) %s: the controller: %s: %s: not drawn (logged once per type and code)",
		          s.player, s.id, type.c_str(), ca::name(s.status.code), s.status.text.c_str());
	}
	m_failed.swap(failedNow);
	m_times.post_ms = ApplyMs(ApplyClock::now() - q2).count();   // ticket 5347
	return true;
}

void AnimRunner::figuresOf(int32_t player, int32_t id, std::vector<cu::FigureInput>& out) const
{
	out.clear();
	for(const ca::FigureProgram& p : m_ctl.programs())
		if(p.player == player && p.id == id && p.program.single())
		{
			cu::FigureInput f;
			f.figure = (uint16_t)p.figure;
			f.clip = p.program.nodes[0].clip;
			f.t = p.program.nodes[0].t;
			out.push_back(f);
		}
}

// Issue 4772: AnimFeed's facing rule followed from the frame's events (the same events in the same order, so the facing
// drawn here is the one AnimFeed measured its turns from).
void WalkFacings::follow(const ca::TimelineFrame& f)
{
	for(const ca::TimelineEvent& e : f.events)
	{
		const int64_t key = UnitKeyOf(e.player, e.id);
		switch(e.kind)
		{
		case ca::EventKind::Create:
		{
			Heading h;
			h.facing = e.unit.facing;
			if(h.facing >= 0 && h.facing <= 5)   // 0685: a create sets the drawn yaw at once
			{
				h.hasYaw = true;
				h.yaw = cu::facingYaw(h.facing);
			}
			m_h[key] = h;
			break;
		}
		case ca::EventKind::Remove: m_h.erase(key); break;
		case ca::EventKind::Move:
		{
			auto it = m_h.find(key);
			if(it != m_h.end())
			{
				if(!it->second.walking)   // 0783: a new walk samples its root from scratch (a kind 12 continuing it keeps it)
				{
					it->second.hasSample = false;
					it->second.hasTan = false;
					it->second.xHold = false;   // 5502
				}
				it->second.walking = true;
				it->second.kept = false;   // 5508: the walk starts from the kept facing (h.facing) and takes over
			}
			break;
		}
		case ca::EventKind::Turn:
		{
			auto it = m_h.find(key);
			if(it != m_h.end())
			{
				it->second.kept = false;   // 5508
				it->second.facing = (int8_t)e.a;
				it->second.side = e.b ? -1 : 1;   // 0685: right = clockwise, the yaw falls
			}
			break;
		}
		case ca::EventKind::Arrive:
		case ca::EventKind::Place:
		{
			auto it = m_h.find(key);
			if(it != m_h.end())
			{
				Heading& h = it->second;
				h.kept = false;   // 5508
				h.facing = (int8_t)(e.kind == ca::EventKind::Arrive ? e.a : e.c);
				h.walking = false;
				h.hasSample = false;   // 0783: the walk's tangent ends with it
				h.hasTan = false;
				h.xHold = false;       // 5502: so does a kept extra heading
				h.side = 0;   // 0685: an arrival turns the short way
				if(e.kind == ca::EventKind::Place && h.facing >= 0 && h.facing <= 5)
				{
					h.hasYaw = true;   // 0685: a teleport sets the drawn yaw at once
					h.yaw = cu::facingYaw(h.facing);
					h.turning = false;
				}
			}
			break;
		}
		default: break;
		}
	}
}

// Ticket 5176 (header): a unit whose walk's move is kept is drawn as walking, its facing kept (a new walk samples from
// scratch, as at a move)
void WalkFacings::holdWalks(const std::vector<int64_t>& keys)
{
	for(int64_t key : keys)
	{
		auto it = m_h.find(key);
		if(it == m_h.end() || it->second.walking)
			continue;
		it->second.walking = true;
		it->second.hasSample = false;
		it->second.hasTan = false;
	}
}

bool WalkFacings::facing(int32_t player, int32_t id, int& facing) const
{
	auto it = m_h.find(UnitKeyOf(player, id));
	if(it == m_h.end() || !it->second.walking || it->second.facing < 0 || it->second.facing > 5)
		return false;
	facing = it->second.facing;
	return true;
}

size_t WalkFacings::walking() const
{
	size_t n = 0;
	for(const auto& kv : m_h)
		n += kv.second.walking ? 1 : 0;
	return n;
}

bool WalkFacings::keepTurned(int64_t key, float yaw)
{
	auto it = m_h.find(key);
	if(it == m_h.end() || !std::isfinite(yaw))
		return false;
	int best = -1;
	double bd = 0;
	for(int f = 0; f <= 5; ++f)
	{
		const double d = std::fabs(std::remainder((double)cu::facingYaw(f) - (double)yaw, 2.0 * 3.14159265358979323846));
		if(best < 0 || d < bd)
		{
			best = f;
			bd = d;
		}
	}
	Heading& h = it->second;
	h.facing = (int8_t)best;
	h.kept = true;
	// 5591: within rounding (0.03 units at the edge of a formation) it is the facing itself, as before
	h.keptYaw = bd <= 0.001 ? cu::facingYaw(best) : (float)std::remainder((double)yaw, 2.0 * 3.14159265358979323846);
	h.walking = false;
	h.hasYaw = true;   // drawn at once: its figures already stand on the turned slots (no 0685 turn)
	h.yaw = h.keptYaw;
	h.turning = false;
	h.side = 0;
	h.hasSample = false;
	h.hasTan = false;
	h.xHold = false;
	return true;
}

bool WalkFacings::kept(int64_t key, int& facing) const
{
	auto it = m_h.find(key);
	if(it == m_h.end() || !it->second.kept || it->second.walking || it->second.facing < 0 || it->second.facing > 5)
		return false;
	facing = it->second.facing;
	return true;
}

bool WalkFacings::keptYaw(int64_t key, float& yaw) const
{
	int fc = -1;
	if(!kept(key, fc) || m_h.at(key).keptYaw == cu::facingYaw(fc))
		return false;
	yaw = m_h.at(key).keptYaw;
	return true;
}

void WalkFacings::apply(cu::UnitScene& sc) const
{
	if(m_h.empty())
		return;
	for(cu::UnitInput& u : sc.units)
	{
		int fc;
		if(facing(u.player, u.id, fc))
			u.facing = (int8_t)fc;
	}
	applyKept(sc);
}

void WalkFacings::applyKept(cu::UnitScene& sc) const
{
	for(cu::UnitInput& u : sc.units)
	{
		const int64_t key = UnitKeyOf(u.player, u.id);
		int fc;
		if(kept(key, fc))   // 5508: a kept fight facing
			u.facing = (int8_t)fc;
		u.has_yaw = keptYaw(key, u.yaw);
	}
}

// ---- 0685: the walk's turn over time (header) ----------------------------------------------------------------------------
float WalkTurnRate(float facingRateMin, float facingRateMax)
{
	const float r = (facingRateMin + 0.5f * ((std::max)(facingRateMax, facingRateMin) - facingRateMin)) / 6.28318530717958647692f;
	return std::isfinite(r) && r > 0.0f ? r : kWalkTurnRateDefault;
}

void WalkFacings::setTurnOn(bool on)
{
	m_turnOn = on;
	if(!on)
	{
		m_turnYaws.clear();
		for(auto& kv : m_h)
			kv.second.turning = false;
	}
}

bool WalkFacings::target(int64_t key, int& facing) const
{
	auto it = m_h.find(key);
	if(it == m_h.end() || it->second.facing < 0 || it->second.facing > 5)
		return false;
	facing = it->second.facing;
	return true;
}

void WalkFacings::advance(double dt, const std::function<float(int64_t)>& rateOf)
{
	m_turnYaws.clear();
	if(!m_turnOn)
		return;
	const double pi = 3.14159265358979323846;
	const double step = std::isfinite(dt) ? (std::min)((std::max)(dt, 0.0), kWalkTurnMaxDt) : 0.0;
	for(auto& kv : m_h)
	{
		Heading& h = kv.second;
		if(h.facing < 0 || h.facing > 5)
			continue;
		const float facingGoal = h.kept ? h.keptYaw : cu::facingYaw(h.facing);   // 5591: a kept heading stays
		// the yaw its placement is laid at (applyKept; a held walk, holdWalks, is laid at the facing)
		const float laid = h.kept && !h.walking ? h.keptYaw : cu::facingYaw(h.facing);
		// 0783: a walking unit with a tangent turns towards it (stock's arc), any other towards its facing (0685)
		const bool onTan = m_curveOn && h.walking && h.hasTan;
		// 5502: a walking unit that took its extra's last heading keeps it until its first tangent
		const float goal = onTan ? h.tanYaw : h.walking && h.xHold && h.hasYaw ? h.yaw : facingGoal;
		if(!h.hasYaw)
		{
			h.hasYaw = true;
			h.yaw = goal;
		}
		double diff = std::remainder((double)goal - (double)h.yaw, 2.0 * pi);   // [-pi, pi]
		bool reached = std::fabs(diff) <= 1e-5;
		if(!reached)
		{
			if(std::fabs(diff) >= pi - 1e-4 && h.side != 0)   // exactly opposite: the turn event's side
				diff = h.side > 0 ? pi : -pi;
			float rate = rateOf ? rateOf(kv.first) : kWalkTurnRateDefault;
			if(!std::isfinite(rate) || rate <= 0.0f)
				rate = kWalkTurnRateDefault;
			const double move = 2.0 * pi * (double)rate * step;
			// a turn is counted from its first frame (0685); the tangent's small steps along a curve only when the rate
			// limits them (0783)
			if(!h.turning && ((!onTan && std::fabs(diff) > 0.01) || move < std::fabs(diff)))
			{
				h.turning = true;
				h.turnMs = 0;
				m_tc.turns++;
			}
			if(move >= std::fabs(diff))
				reached = true;   // within this frame's turn: on the goal (on a curve every frame, 0783)
			else
			{
				h.turnMs += step * 1000.0;
				h.yaw = (float)std::remainder((double)h.yaw + (diff > 0 ? move : -move), 2.0 * pi);
				m_tc.turnFrames++;
			}
		}
		if(reached)
		{
			h.yaw = goal;
			if(h.turning)
			{
				h.turning = false;
				h.turnMs += step * 1000.0;
				m_tc.turnMsMax = (std::max)(m_tc.turnMsMax, h.turnMs);
			}
		}
		if(onTan && reached)
			m_tc.tanFrames++;
		if(std::fabs(std::remainder((double)h.yaw - (double)laid, 2.0 * pi)) > 1e-5)
			m_turnYaws[kv.first] = h.yaw;   // drawn at a yaw other than its placement's this frame
	}
}

void WalkFacings::track(const std::function<bool(int64_t, float&, float&)>& rootOf)
{
	if(!rootOf)
		return;
	const float halfPi = 1.57079632679489661923f;
	for(auto& kv : m_h)
	{
		Heading& h = kv.second;
		if(!h.walking)
			continue;
		float x = 0, y = 0;
		if(!rootOf(kv.first, x, y) || !std::isfinite(x) || !std::isfinite(y))
			continue;
		if(!h.hasSample)
		{
			h.hasSample = true;
			h.sx = x;
			h.sy = y;
			continue;
		}
		const float dx = x - h.sx, dy = y - h.sy;
		const float len = std::sqrt(dx * dx + dy * dy);
		if(len < kWalkMinStep)
			continue;   // shorter steps accumulate (4772's rule)
		h.sx = x;
		h.sy = y;
		if(len > kWalkMaxStep)
			continue;   // a jump (the wrap seam, a dropped stretch): the sample starts again, the tangent is kept
		h.tanYaw = (float)std::remainder((double)std::atan2(dy, dx) + (double)halfPi, 2.0 * 3.14159265358979323846);
		h.hasTan = true;
		h.xHold = false;   // 5502: the kept extra heading turns to the tangent from here (curve on; off: to the facing)
		m_tc.tanSamples++;
	}
}

// Ticket 5502 (header)
void TrackWalkRoots(WalkFacings& wf, const UnitsCore& core)
{
	const bool xTrack = core.extraRootTrack();
	if(xTrack)
		wf.extraHeadings(
		    [&core](int64_t key, float& yaw) -> bool { return core.extraYawOf((int32_t)(key >> 32), (int32_t)(uint32_t)key, yaw); },
		    [&core](int64_t key) -> bool {
			    float x = 0, y = 0, z = 0;
			    return core.rootOf((int32_t)(key >> 32), (int32_t)(uint32_t)key, x, y, z);
		    });
	wf.track([&core, xTrack](int64_t key, float& x, float& y) -> bool {
		float z = 0;
		if(xTrack && core.trackRootOf((int32_t)(key >> 32), (int32_t)(uint32_t)key, x, y))
			return true;   // the root an extra draws the walking unit at
		return core.rootOf((int32_t)(key >> 32), (int32_t)(uint32_t)key, x, y, z);
	});
}

void WalkFacings::extraHeadings(const std::function<bool(int64_t, float&)>& extraYawOf, const std::function<bool(int64_t)>& walkRoot)
{
	if(!extraYawOf)
		return;
	for(auto& kv : m_h)
	{
		Heading& h = kv.second;
		float yaw = 0;
		if(extraYawOf(kv.first, yaw) && std::isfinite(yaw))
		{
			h.xHad = true;   // drawn with the extra's heading this frame (MergeWalkTurns composes it): nothing to take yet
			h.xYaw = yaw;
			continue;
		}
		if(h.xHad && h.walking && walkRoot && walkRoot(kv.first))
		{
			h.hasYaw = true;
			h.yaw = (float)std::remainder((double)h.xYaw, 2.0 * 3.14159265358979323846);
			h.xHold = true;
			h.turning = false;
			m_tc.handOvers++;
		}
		h.xHad = false;   // only the frame just before counts
	}
}

bool WalkFacings::drawnYaw(int64_t key, int& facing, float& yaw) const
{
	auto it = m_turnYaws.find(key);
	if(it == m_turnYaws.end() || !target(key, facing))
		return false;
	yaw = it->second;
	return true;
}

std::string WalkFacings::describe(int64_t key) const
{
	auto it = m_h.find(key);
	if(it == m_h.end())
		return "not followed";
	const Heading& h = it->second;
	const double deg = 57.29577951308232;
	char s[240];
	snprintf(s, sizeof(s), "facing %d side %d walking %d yaw %.1f goal %.1f turning %d tan %.1f", (int)h.facing, (int)h.side,
	         h.walking ? 1 : 0, h.hasYaw ? h.yaw * deg : -999.0, h.facing >= 0 && h.facing <= 5 ? cu::facingYaw(h.facing) * deg : -999.0,
	         h.turning ? 1 : 0, h.hasTan ? h.tanYaw * deg : -999.0);
	std::string out = s;
	if(h.hasSample)   // 0783: the walk's last root sample (the server's root on the EXE's path), world units
	{
		snprintf(s, sizeof(s), " root %.2f,%.2f", h.sx, h.sy);
		out += s;
	}
	return out;
}

size_t MergeWalkTurns(const WalkFacings& walkFacings, BuiltFrame& b) { return MergeWalkTurns(walkFacings, b, false); }

size_t MergeWalkTurns(const WalkFacings& walkFacings, BuiltFrame& b, bool placedYaw)
{
	const std::map<int64_t, float>& yaws = walkFacings.turnYaws();
	if(yaws.empty())
		return 0;
	size_t n = 0;
	std::set<int64_t> done;
	for(const cu::UnitScene& sc : b.copies)
		for(const cu::UnitInput& u : sc.units)
		{
			const int64_t key = UnitKeyOf(u.player, u.id);
			auto it = yaws.find(key);
			if(it == yaws.end() || !done.insert(key).second)
				continue;
			int fc;
			if(!walkFacings.target(key, fc) || fc != u.facing)
				continue;   // drawn at another facing than the turn's target: as placed
			if(placedYaw)
			{
				// 0783: the placement laid the figures at the drawn yaw; an extra's heading still composes (ApplyUnitXforms
				// turns by x.yaw - placement.yaw, the placement's yaw being the drawn one)
				auto xi = b.xforms.find(key);
				if(xi == b.xforms.end() || !xi->second.heading)
					continue;
				xi->second.yaw += it->second - cu::facingYaw(fc);
				n++;
				continue;
			}
			UnitXform& x = b.xforms[key];
			if(x.heading)
				x.yaw += it->second - cu::facingYaw(fc);
			else
			{
				x.heading = true;
				x.yaw = it->second;
			}
			n++;
		}
	return n;
}

// Ticket 5079 (diagnostic, C5_RENDER_UNITS_LIST_TRACE=1): the table's word on a unit now, for 5063's line: not in the
// table, or its flags (visible, dead, garrisoned, embarked, invisible to the active team), plot, seed and whether the
// module's input can be made (owner, art, type, plot known); a unit with all of these that is not drawn was culled (or
// fogged: another team's). Plus whether the hold drew it from a view (HoldView::frozen).
std::string AnimRunner::listState(int64_t key) const
{
	const int32_t owner = (int32_t)(key >> 32), id = (int32_t)(uint32_t)key;
	std::string s;
	if(!m_listCore)
		return "no core";
	SrvFeed::UnitRecord r;
	if(!m_listCore->record(owner, id, r))
		s = "not in the table";
	else
	{
		uint32_t seed = 0;
		cu::UnitInput ui;
		s = std::string((r.flags & SrvFeed::kUnitFlagVisible) ? "visible" : "HIDDEN") +
		    ((r.flags & SrvFeed::kUnitFlagDead) ? " dead" : "") + ((r.flags & SrvFeed::kUnitFlagGarrisoned) ? " garrisoned" : "") +
		    ((r.flags & SrvFeed::kUnitFlagEmbarked) ? " embarked" : "") + ((r.flags & SrvFeed::kUnitFlagInvisible) ? " invisible" : "") +
		    " plot " + std::to_string(r.plot) + " seq " + std::to_string(r.seq) +
		    (m_listCore->seedOf((int8_t)owner, id, seed) ? " seed" : " NO-SEED") + (m_listCore->inputOf(r, ui) ? " input" : " NO-INPUT");
	}
	if(m_feed)
		s += m_feed->view().frozen(owner, id) ? " view" : " no-view";
	return s;
}

// Ticket 5079 (unit-combat-server.md 18.56): the placement input MotionPlacement would have recorded for a unit had the
// renderer placed it, made from what the runner holds without a draw: the controller's input of the unit (its plot,
// facing, formation seed, damage, maximum and flags as the events have updated them; a unit culled in the frame the hold
// named it has no view and no drawn input) and its art resolved as the controller resolves it (the formation and each
// figure's ZOffset in member order). The water level is the frame's grid's, as the scene's (UnitsCore::buildList). No root:
// the plot's centre, as the position source own draws a unit at rest.
bool AnimRunner::tableInput(int32_t owner, int32_t id, cu::PlacementInput& in, std::string& why)
{
	const cu::UnitInput* u = m_ctl.unitInput(owner, id);
	if(!u)
	{
		why = "the controller does not hold it";
		return false;
	}
	if(!m_art || !m_grid)
	{
		why = !m_art ? "no art source" : "no height grid";
		return false;
	}
	const cu::PlayerInput* pl = nullptr;
	for(const cu::PlayerInput& p : m_lastPlayers)
		if(p.player == owner)
			pl = &p;
	cu::UnitArt art;
	const ca::AnimStatus as = m_art->resolve(*u, pl, art);
	if(!as.ok())
	{
		why = std::string("its art: ") + ca::name(as.code) + ": " + as.text;
		return false;
	}
	in = cu::PlacementInput();
	in.formation = art.formation;
	for(const cu::MemberArt& m : art.members)
		for(int k = 0; k < m.count; ++k)
			in.zOffset.push_back(m.zoffset);
	in.plotX = u->plot_x;
	in.plotY = u->plot_y;
	in.hasRoot = u->has_root;
	in.rootX = u->root_x;
	in.rootY = u->root_y;
	in.facing = u->facing;
	// 5591: the controller's input has the record's facing; a heading kept from the last fight is drawn over it (apply)
	int keptFacing = -1;
	if(m_walkFacings.kept(UnitKeyOf(owner, id), keptFacing))
		in.facing = keptFacing;
	in.hasYaw = m_walkFacings.keptYaw(UnitKeyOf(owner, id), in.yaw);
	in.seed = u->formation_seed;
	in.damage = u->damage;
	in.maxHp = u->max_hp;
	in.alive = u->alive;
	in.waterLevel = m_grid->waterZ;
	return true;
}

void AnimRunner::fillFigures(cu::UnitScene& sc) const
{
	m_walkFacings.apply(sc);   // issue 4772: a walking unit's facing (header)
	// programs() is in unit order then figure order (the controller's map by (player, id)); index it once
	std::map<int64_t, std::vector<cu::FigureInput>> by;
	for(const ca::FigureProgram& p : m_ctl.programs())
		if(p.program.single())
		{
			cu::FigureInput f;
			f.figure = (uint16_t)p.figure;
			f.clip = p.program.nodes[0].clip;
			f.t = p.program.nodes[0].t;
			by[UnitKeyOf(p.player, p.id)].push_back(f);
		}
	// issue 4774: a held unit is drawn from its view (the host and unitfeed call this for copies 0, 1, 2 after apply)
	const int copy = m_feed ? m_feed->view().nextCopy() : -1;
	if(m_feed)
		m_feed->view().applyTo(sc, copy);
	m_walkFacings.applyKept(sc);   // 5591 (header)
	for(cu::UnitInput& u : sc.units)
	{
		auto it = by.find(UnitKeyOf(u.player, u.id));
		u.figures = it == by.end() ? std::vector<cu::FigureInput>() : it->second;
		if(m_followBound)
			followBound(u);   // ticket 5118: after the view, before the view remembers it
	}
	if(m_feed)
		m_feed->view().remember(sc, copy);   // issue 4774: the base of a view taken next frame
}

// Ticket 5118 (header: setDrawnArtFollowsBound): a unit the controller holds is drawn with the art row and the embarked bit
// of the input it bound at its last create, when the scene's differ (the figures are of that art).
void AnimRunner::followBound(cu::UnitInput& u) const
{
	const int64_t key = UnitKeyOf(u.player, u.id);
	const cu::UnitInput* b = m_ctl.unitInput(u.player, u.id);
	const uint8_t be = b ? (uint8_t)(b->flags & cu::kFlagEmbarked) : 0, de = (uint8_t)(u.flags & cu::kFlagEmbarked);
	if(!b || (b->art_row == u.art_row && be == de))
	{
		m_following.erase(key);   // the episode (if any) ends: the two agree again, or the controller does not hold it
		return;
	}
	if(m_following.insert(key).second)
	{
		char line[512];
		snprintf(line, sizeof(line),
		         "units: drawn art follows the controller (5118): unit %d/%d %s drawn with %s (embarked %d), the controller's "
		         "figures' art; the scene had %s (embarked %d)",
		         (int)u.player, (int)u.id, u.unit_type.c_str(), b->art_row.empty() ? "the land row" : b->art_row.c_str(), be ? 1 : 0,
		         u.art_row.empty() ? "the land row" : u.art_row.c_str(), de ? 1 : 0);
		m_followLines.push_back(line);
	}
	u.art_row = b->art_row;
	u.flags = (uint8_t)((u.flags & ~cu::kFlagEmbarked) | be);
	m_followCount++;
}

// ---- issue 4774: the fight player on the runner's controller (4782's FightPlayer, 4775's CombatRun) -----------------------
// start: the record and its members as the core's CombatInput (the flag bits are the same), each unit side's figures as the
// controller holds them (combatFigures), the clip timings from the controller's art (combatClips, durations read once per
// clip with the runner's loader), a CombatRun with the controller's feedback; a refusal (the core's or the controller's)
// names its code and text. advance: the run's events of the step are kept for AnimFeed (takeEvents). The air flag of the
// plan: a member of either side with the domain Air (the core refuses air fights until 4777, so it is the 20 s limit then).
class ControllerFightPlayer : public AnimFightPlayer
{
public:
	explicit ControllerFightPlayer(AnimRunner& r) : r_(r), fb_(r.m_ctl) {}

	void ownerKnown(const Fight& f) override
	{
		if(r_.m_tap)
			r_.m_tap->fightOwner(f);   // issue 4783: the trigger stream's records of this fight carry its event id from now on
	}

	FightPlan start(const Fight& f) override
	{
		if(r_.m_tap)
			r_.m_tap->fightStarted(f);   // issue 4722: the fight's units are the trigger stream's from now on
		FightPlan p;
		if(!r_.m_open)
		{
			p.why = "the controller is not open";
			return p;
		}
		if(!r_.m_combatOk)
		{
			p.why = r_.m_combatWhy;
			return p;
		}
		ca::CombatInput in;
		in.seq = f.rec.seq;
		in.kind = f.rec.kind;
		in.flags = f.rec.flags;
		in.plot = f.rec.plot;
		in.nuclear_level = f.rec.nuclearLevel;
		auto side = [&](ca::CombatSide& s, int32_t owner, int32_t unit, int32_t city, int32_t finalDamage) {
			s.owner = owner;
			s.unit = city >= 0 ? -1 : unit;
			s.city = city;
			s.final_damage = finalDamage < 0 ? 0 : finalDamage;
			const cu::UnitInput* u = unit >= 0 ? r_.m_ctl.unitInput(owner, unit) : nullptr;
			s.max_hp = u && u->max_hp > 0 ? u->max_hp : 100;   // a city's maximum is not in the record [I: 100]
			// issue 4726 (found live on c5h-b, unit-combat-server.md 12.7): the DLL's final damage is not clamped
			// (GenerateMeleeCombatInfo: the damage dealt plus the damage before, 152 for a frigate a destroyer sank), and a
			// VP city's damage goes above 100; the core refused such a record (BadInput) and the fight showed nothing. A
			// unit side is killed at its maximum; a city side is never killed by damage (a city is captured) [I]
			if(city >= 0)
				s.max_hp = (std::max)(s.max_hp, s.final_damage + 1);
			else if(s.final_damage > s.max_hp)
				s.final_damage = s.max_hp;
		};
		side(in.attacker, f.rec.attackerOwner, f.rec.attackerUnit, f.rec.attackerCity, f.rec.finalDamage[0]);
		side(in.defender, f.rec.defenderOwner, f.rec.defenderUnit, f.rec.defenderCity, f.rec.finalDamage[1]);
		// issue 4726: the damage each side takes in this combat, as the feed carries it (-1: not known, the retaliate byte
		// decides 0321 13.4's air opening)
		in.attacker.damage = SrvFeed::CombatDamage(f.rec, 0);
		in.defender.damage = SrvFeed::CombatDamage(f.rec, 1);
		for(const SrvFeed::CombatMember& m : f.members)
		{
			if(m.flags & SrvFeed::kCombatMemberInterceptor)
			{
				// issue 4726: participant 2; its damage is what it deals (known with kCombatDamageKnown)
				in.interceptor.owner = m.player;
				in.interceptor.unit = m.id;
				in.interceptor.max_hp = m.maxHP > 0 ? m.maxHP : 100;
				in.interceptor.final_damage = (std::min)((int32_t)(m.finalDamage < 0 ? 0 : m.finalDamage), in.interceptor.max_hp);
				in.interceptor.damage = (f.rec.flags & SrvFeed::kCombatDamageKnown) ? m.damage : -1;
				continue;
			}
			ca::CombatMemberIn mi;
			mi.player = m.player;
			mi.id = m.id;
			mi.flags = m.flags;
			mi.damage = m.damage;
			mi.final_damage = m.finalDamage;
			mi.max_hp = m.maxHP;
			in.members.push_back(mi);
		}
		std::unique_ptr<Run> run(new Run());
		if(r_.m_tap) r_.m_tap->fightArt(f, r_.m_ctl, *r_.m_art, r_.m_combatTables);   // issue 4728: art, projectile speeds
		for(int s = 0; s < 2; ++s)
		{
			const ca::CombatSide& cs = s ? in.defender : in.attacker;
			if(cs.city >= 0 || cs.unit < 0)
				continue;
			const ca::AnimStatus as = r_.m_ctl.combatFigures(cs.owner, cs.unit, r_.m_combatTables, s ? run->def : run->att);
			if(!as.ok())
			{
				p.why = std::string(s ? "the defender" : "the attacker") + " (" + std::to_string(cs.owner) + ", " +
				        std::to_string(cs.unit) + "): " + ca::name(as.code) + ": " + as.text;
				return p;
			}
			for(const ca::CombatMemberArt& m : (s ? run->def : run->att).members)
				p.air = p.air || m.domain == "Air";
		}
		// issue 4726: the other participants' figures by (player, id): the interceptor, then each damage member that is a
		// unit the controller holds; one the controller does not hold (or refuses) takes part without figures (the core
		// names it in a "Members:" note)
		std::vector<std::pair<int32_t, int32_t>> otherIds;
		if(in.interceptor.unit >= 0)
			otherIds.push_back(std::make_pair(in.interceptor.owner, in.interceptor.unit));
		for(const ca::CombatMemberIn& m : in.members)
			if(!(m.flags & 1u) && m.id >= 0)
				otherIds.push_back(std::make_pair(m.player, m.id));
		for(const auto& k : otherIds)
		{
			bool dup = (k.first == in.attacker.owner && k.second == in.attacker.unit) ||
			           (k.first == in.defender.owner && k.second == in.defender.unit);
			for(const ca::CombatUnitFigures& o : run->others)
				dup = dup || (o.player == k.first && o.id == k.second);
			if(dup)
				continue;   // the defender may also be the interceptor (CvUnitCombat.cpp): its figures are the defender's
			ca::CombatUnitFigures u;
			if(!r_.m_ctl.unitInput(k.first, k.second) || !r_.m_ctl.combatFigures(k.first, k.second, r_.m_combatTables, u).ok() ||
			   u.standing.empty())
			{
				r_.m_mc.othersWithout++;
				continue;
			}
			for(const ca::CombatMemberArt& m : u.members)
				p.air = p.air || m.domain == "Air";   // 4777 8.6: the plan's air flag looks at the interceptor too
			run->others.push_back(u);
			r_.m_mc.othersWith++;
		}
		// an interceptor that is also the defender (CvUnitCombat.cpp: "The defender may be the same unit as the
		// interceptor!") plays as the defender only: one unit's figures in one participant [I]
		if((in.interceptor.owner == in.defender.owner && in.interceptor.unit == in.defender.unit) ||
		   (in.interceptor.owner == in.attacker.owner && in.interceptor.unit == in.attacker.unit))
			in.interceptor = ca::CombatSide();
		run->positioned = positions(f, in, *run);   // issue 4724: the core then times each approach by its distance
		// ticket 0987 (CombatParams::ship_stock_melee): the attacker's end home, the centre of the combat's plot when the
		// fights' hold keeps the attacker's kind 12 / 13 / 30 behind this combat to that plot (its advance); else none (it stays)
		if(r_.m_feed && r_.m_grid && r_.m_width && in.attacker.unit >= 0 && in.plot >= 0 &&
		   r_.m_feed->heldMoveDest(in.attacker.owner, in.attacker.unit, f.rec.seq) == in.plot)
			in.has_attacker_end_home = cu::plotCentre(*r_.m_grid, in.plot % (int32_t)r_.m_width, in.plot / (int32_t)r_.m_width,
			                                          in.attacker_end_x, in.attacker_end_y).ok();
		if(in.has_attacker_end_home && r_.m_fightAcrossSeam && run->att.has_centre)   // ticket 5978: that plot over the seam
			in.attacker_end_x += SeamShift(in.attacker_end_x, run->att.centre_x, SeamPeriod(*r_.m_grid), r_.m_grid->wrapX);
		AnimRunner& r = r_;
		run->clips = r_.m_ctl.combatClips([&r](const std::string& clip) -> float {
			const std::string k = c5m::basename_lower(clip);
			auto it = r.m_fightDurs.find(k);
			if(it == r.m_fightDurs.end())
			{
				ca::ClipGraphFactory::readDurations(cu::clipLoaderFromProvider(*r.m_provider, r.m_strings.get()), {clip},
				                                    r.m_fightDurs);
				it = r.m_fightDurs.find(k);
			}
			return it == r.m_fightDurs.end() ? 0.0f : it->second.first;
		});
		ca::CombatParams params;   // seed 0 (the scene's), step 1/30, the 12 s / 20 s limits, defaults of 4775
		params.charge_any = r_.m_chargeAny;   // ticket 4737 (rule A): the host's or the bundle's choice
		params.striker_own_target = r_.m_strikerOwnTarget;   // ticket 5596: the library's default; false only in a test
		params.turn_first = r_.m_turnFirst;   // ticket 4735 (rule A): the host's or the bundle's choice
		params.fight_drawn_figures = r_.m_fightDrawn;   // ticket 4744 (rule A): the host's or the bundle's choice
		params.reform_first = r_.m_reformFirst;         // tickets 4745 + 4747 (rule A): the host's or the bundle's choice
		params.walk_home = r_.m_walkHome;               // ticket 4742 (rule A): the host's or the bundle's choice
		params.city_in_place = r_.m_cityInPlace;        // ticket 4748 (rule A): the host's or the bundle's choice
		params.ready_after_move = r_.m_readyAfterMove;  // ticket 4746 (rule A): the host's or the bundle's choice
		params.defend_from_stance = r_.m_defendFromStance;   // ticket 4750 (rule A): the host's or the bundle's choice
		params.reform_ends_at_arrival = r_.m_reformEndsAtArrival;   // ticket 5050 (rule A): the host's or the bundle's choice
		params.attack_from_stance = r_.m_attackFromStance;   // ticket 5050 (rule A): the host's or the bundle's choice
		params.rush_ride_through = r_.m_rushRideThrough;   // ticket 5057 (rule A): the host's or the bundle's choice
		params.defender_waits_first_landing = r_.m_defenderWaitsFirstLanding;   // ticket 5057 (rule A)
		params.death_by_variant = r_.m_deathByVariant;   // ticket 5053 (rule A): the host's or the bundle's choice
		params.end_after_dying = r_.m_endAfterDying;     // ticket 5053 (rule A): the host's or the bundle's choice
		params.melee_reach = r_.m_meleeReach;   // ticket 0743 (rule A): the host's or the bundle's choice
		params.defender_step = r_.m_defenderStep;   // ticket 5061 (rule A): the host's or the bundle's choice
		params.victory_needs_word = r_.m_victoryNeedsWord;   // ticket 5059 (rule A): the host's or the bundle's choice
		params.type2_phase2 = r_.m_type2Phase2;   // ticket 5067 S1 (rule A): the host's or the bundle's choice
		params.walk_home_nearest = r_.m_walkHomeNearest;   // ticket 5069 (rule A): the host's or the bundle's choice
		params.type2_foot_end_after_dying = r_.m_type2FootEndAfterDying;   // ticket 0849 (rule A): the host's or the bundle's
		params.rush_defender_makes_way = r_.m_rushDefenderMakesWay;   // ticket 5073 (rule A): the host's or the bundle's
		params.rider_stand_by_shuffle = r_.m_riderStandByShuffle;   // ticket 5077 (rule A): the host's or the bundle's
		params.hitless_city_strike_lands = r_.m_hitlessCityStrike;   // ticket 5159 (rule A): the host's or the bundle's
		// ticket 5062 (rule A): a city's own strike flies its owner era's projectile VisEffect, as stock (research
		// unit-combat-server.md 18.37); off, or the era or its tag not known: no name, the rule before 5062
		if(r_.m_cityShot && f.rec.attackerCity >= 0)
		{
			int32_t era = -1;
			if(r_.m_eraCore && f.rec.attackerOwner >= 0)
			{
				const std::vector<SrvFeed::PlayerRecord>& ps = r_.m_eraCore->players();
				const size_t o = (size_t)f.rec.attackerOwner;
				if(o < ps.size() && ps[o].player == f.rec.attackerOwner)
					era = ps[o].era;
			}
			params.city_effect = r_.cityBombardTag(era);
			if(params.city_effect.empty())
				r_.m_cityShotsUnnamed++;
			else
			{
				r_.m_cityShotsNamed++;
				r_.m_lastCityShot = params.city_effect;
			}
		}
		// ticket 5063 (rule A): a city DEFENDER answers a melee attack with its owner era's volley, as stock (research
		// unit-combat-server.md 18.38, 18.51); a ranged attack gets none; off, or the era or its tag not known: no name,
		// the rule before 5063 (the core checks the attack again)
		else if(r_.m_cityAnswer && f.rec.defenderCity >= 0 && f.rec.attackerCity < 0 &&
		        (f.rec.flags & SrvFeed::kCombatRanged) == 0)
		{
			int32_t era = -1;
			if(r_.m_eraCore && f.rec.defenderOwner >= 0)
			{
				const std::vector<SrvFeed::PlayerRecord>& ps = r_.m_eraCore->players();
				const size_t o = (size_t)f.rec.defenderOwner;
				if(o < ps.size() && ps[o].player == f.rec.defenderOwner)
					era = ps[o].era;
			}
			params.city_effect = r_.cityBombardTag(era);
			const uint64_t n = params.city_effect.empty() ? ++r_.m_cityAnswersUnnamed : ++r_.m_cityAnswersNamed;
			if(n <= 10)   // the first ten of each, then counted only (plain lines: the scene says them)
				r_.m_cityLines.push_back("units: city answer (5063): fight seq " + std::to_string(f.seq) + ": city " +
				                         std::to_string(f.rec.defenderOwner) + "/" + std::to_string(f.rec.defenderCity) +
				                         " era " + std::to_string(era) + ": " +
				                         (params.city_effect.empty() ? std::string("no name (the rule before 5063)")
				                                                     : params.city_effect));
			// W190 (research 18.51.3): a named answer whose fight has no start positions (live: the attacker was not
			// placed in the frame before) still flies, from the city's plot centre at the attacker's root (its plot centre
			// when the EXE gave no root); its figures keep their slots, as every fight without positions. One plain line
			// for the first ten; neither found (no grid, no plot, no unit input): not flown, the rule before W190
			if(!run->positioned && !params.city_effect.empty())
			{
				std::string aim;
				const bool aimed = answerAim(in, *run, aim);
				if(aimed)
					r_.m_cityAnswersAimed++;
				else
					r_.m_cityAnswersNoPositions++;
				if(r_.m_cityAnswersAimed + r_.m_cityAnswersNoPositions <= 10)
					r_.m_cityLines.push_back("units: city answer (5063): fight seq " + std::to_string(f.seq) + ": no start positions (" +
					                         (run->noPositions.empty() ? std::string("not known") : run->noPositions) + "): " +
					                         (aimed ? "its volley flies from the city's centre at the attacker's " + aim
					                                : "its volley is not flown (" + aim + ")"));
			}
		}
		params.city_answer = r_.m_cityAnswer;   // ticket 5063 (rule A): the host's or the bundle's choice
		params.attacker_step = r_.m_attackerStep;   // ticket 5068 (rule A): the host's or the bundle's choice
		params.attacker_step_hold = r_.m_attackerStepHold;   // ticket 0883 (rule A): the host's or the bundle's choice
		params.answerer_holds = r_.m_answererHolds;   // ticket 0886 (rule A): the host's or the bundle's choice
		const ca::CombatStatus cs = run->run.start(in, run->att, run->def, run->others, *run->clips, params, &fb_);
		if(!cs.ok())
		{
			p.why = std::string(ca::combatCodeName(cs.code)) + ": " + cs.text;
			return p;
		}
		runs_[f.seq] = std::move(run);
		p.ok = true;
		return p;
	}

	// Ticket 0796: the step's playback rate by quick_combat.h's rule on the run's result so far (off: 1)
	double rate(const Fight& f) override
	{
		if(!r_.m_quick.on())
			return 1.0;
		auto it = runs_.find(f.seq);
		if(it == runs_.end())
			return 1.0;
		// a ranged fight's first strike starts at its first projectile's release: a Transfer trigger the attacker's figures
		// crossed in the last apply (the controller's triggers of that frame)
		const bool ranged = (f.rec.flags & SrvFeed::kCombatRanged) != 0;
		if(ranged && !it->second->released)
			for(const ca::TriggerEvent& t : r_.m_ctl.triggers())
				if(t.type == c5m::TriggerType::Transfer && t.player == f.attacker.owner && t.id == f.attacker.unit)
					it->second->released = true;
		return ca::QuickCombatRate(it->second->run.result(), f.elapsed, r_.m_quick, ranged, it->second->released);
	}

	bool advance(const Fight& f, double dt) override
	{
		auto it = runs_.find(f.seq);
		if(it == runs_.end())
			return true;   // nothing to play (cannot happen: start kept it)
		std::vector<ca::TimedEvent> evs;
		const bool done = it->second->run.advance(dt, evs, f.rate);   // dt has the rate in it (5798)
		for(const ca::TimedEvent& te : evs)
			carry_[std::make_pair(te.ev.player, te.ev.id)].push_back(te.ev);   // issue 4729: delivered by takeEvents
		motion(f, *it->second, false);   // issue 4724: the figures' poses at f.elapsed
		if(r_.m_tap && r_.m_quick.on())
			r_.m_tap->fightClock(f.seq, f.wall, f.elapsed, f.rate);   // ticket 0796: the core's times to the real clock
		if(r_.m_tap) r_.m_tap->fightRun(f.seq, it->second->run.result(), it->second->motion, f.elapsed);   // issue 4793/4728
		return done;
	}

	void end(const Fight& f, FightEnd why) override
	{
		auto it = runs_.find(f.seq);
		if(it == runs_.end())
			return;
		const ca::CombatResult& res = it->second->run.result();
		const std::string head = "fight seq " + std::to_string(f.seq) + " (event id " + std::to_string(f.owner) + ")";
		// ticket 4988: an air fight ended by the player's cap (AirAnimationMaxSeconds, Fight::capped) did not run to its limit:
		// no LOUD line; the clock counts it (FightCounters::airCapped, the fights' totals line)
		if((why == FightEnd::Limit && !f.capped) || res.at_limit)
		{
			auto side = [](const ca::SideOutcome& o) {
				return "standing " + std::to_string(o.standing) + " deaths " + std::to_string(o.died) + " of " + std::to_string(o.planned) +
				       ", owed hits paid " + std::to_string(o.paid) + " of " + std::to_string(o.owed);
			};
			// issue 4733 (diagnostic, no behaviour change): both units' types and each figure's first state and its last one
			// before the limit's forced end ("wait>ready f3,4": figures 3 and 4 began waiting and were ready at the limit)
			auto who = [this](const ca::SideOutcome& o) {
				const cu::UnitInput* u = o.id >= 0 ? r_.m_ctl.unitInput(o.player, o.id) : nullptr;
				return std::to_string(o.player) + "/" + std::to_string(o.id) + " " + (u ? u->unit_type : std::string(o.city ? "city" : "?"));
			};
			auto states = [&res](const ca::SideOutcome& o) {
				std::map<uint16_t, std::pair<std::string, std::string>> fs;   // figure -> (first, last before the limit)
				for(const ca::FigureStep& s : res.steps)
				{
					if(s.player != o.player || s.id != o.id)
						continue;
					auto& p = fs[s.figure];
					if(p.first.empty())
						p.first = p.second = ca::figStateName(s.state);
					else if(s.time < res.limit - 1e-6)
						p.second = ca::figStateName(s.state);
				}
				std::map<std::string, std::string> groups;   // "first>last" -> its figures (the line stays under the 1024 cap)
				for(const auto& kv : fs)
				{
					std::string& g = groups[kv.second.first + ">" + kv.second.second];
					g += (g.empty() ? "" : ",") + std::to_string(kv.first);
				}
				std::string t;
				for(const auto& kv : groups)
					t += " " + kv.first + " f" + kv.second;
				return t;
			};
			loud_.push_back(head + " ran to its limit (" + std::to_string((int)f.limit) +
			                " s): the choreography did not end by itself: attacker " + side(res.attacker) + "; defender " +
			                side(res.defender) + "; " + std::to_string(res.hits.size()) + " hits, " + std::to_string(res.steps.size()) +
			                " figure steps; attacker " + who(res.attacker) + ":" + states(res.attacker) + "; defender " +
			                who(res.defender) + ":" + states(res.defender));
		}
		for(const ca::CombatNote& n : res.notes)
			if(n.text.compare(0, 5, "Naval") != 0)
				loud_.push_back(head + ": the choreography's note at " + std::to_string(n.time) + " s: " + n.text);
		// issue 4729: the fight's requests still waiting for a frame go out now, in order (its end frame: every figure takes
		// its end state, as the EXE forces at the limit); a load drops them with the old game's units
		for(const ca::CombatUnitFigures* u : participants(*it->second))
		{
			auto c = carry_.find(std::make_pair(u->player, u->id));
			if(c == carry_.end())
				continue;
			if(why != FightEnd::Reset && !f.givenUp)   // ticket 5794: a given-up fight asks nothing more of its figures
				pending_.insert(pending_.end(), c->second.begin(), c->second.end());
			carry_.erase(c);
		}
		if(why == FightEnd::Reset)
			carry_.clear();
		// issue 4724: the final motion from the run's result before the run is dropped: its clock runs on for the walk
		// back; a load (Reset) or a unit gone ends the motion with the fight
		if(why == FightEnd::Reset || why == FightEnd::Gone)
		{
			for(const ca::CombatUnitFigures* u : participants(*it->second))   // issue 4726: the other participants too
				if(u->id >= 0)
					r_.dropMotion(u->player, u->id);
		}
		else
			motion(f, *it->second, true);
		runs_.erase(it);
	}

	void takeLoud(std::vector<std::string>& out) override
	{
		out.insert(out.end(), loud_.begin(), loud_.end());
		loud_.clear();
	}

	// Issue 4729 (unit-combat-server.md 12.9): path 4 is a level the controller reads once per frame, so of two requests
	// to one figure in one frame only the last is seen. CombatRun steps the caller's dt in 1/30 s steps, so one long frame
	// (r1: 6.08 s) gave the Nuclear Missile run (1400), combat ready (1600) and attack (1100) at once; its idle machine
	// reads 1400 only, kept 1100 unread and never played the strike (the fight held to its 20 s limit). Here every unit's
	// request events (Action, Kill) go out at most one per figure per frame, in the core's order, each unit's later events
	// behind them (the EXE's simulation posts its figure requests from one state-machine pass per frame, 0321 4.2 [I]).
	// CombatRun's live wait (the strike's clock starts when the attack clip plays) absorbs the frames of delay.
	void takeEvents(std::vector<ca::TimelineEvent>& out) override
	{
		out.insert(out.end(), pending_.begin(), pending_.end());
		pending_.clear();
		for(auto it = carry_.begin(); it != carry_.end();)
		{
			std::deque<ca::TimelineEvent>& q = it->second;
			bool all = false;
			std::set<uint16_t> used;
			while(!q.empty())
			{
				const ca::TimelineEvent& e = q.front();
				const bool request = e.kind == ca::EventKind::Action || e.kind == ca::EventKind::Kill;
				if(request)
				{
					bool clash = all || (e.figures.all && !used.empty());
					for(size_t k = 0; !clash && !e.figures.all && k < e.figures.figures.size(); ++k)
						clash = used.count(e.figures.figures[k]) != 0;
					if(clash)
					{
						++deferred_;
						break;   // this figure's next request waits for the next frame, the unit's later events with it
					}
					if(e.figures.all)
						all = true;
					else
						used.insert(e.figures.figures.begin(), e.figures.figures.end());
				}
				out.push_back(e);
				q.pop_front();
			}
			it = q.empty() ? carry_.erase(it) : std::next(it);
		}
	}
	uint64_t eventsDeferred() const { return deferred_; }   // issue 4729: frames a request waited (counted per wait)

	void figures(const std::set<std::pair<int32_t, int32_t>>& units, std::vector<FigureInstance>& out) override
	{
		out.clear();
		for(const ca::FigureProgram& p : r_.m_ctl.programs())
			if(units.count(std::make_pair(p.player, p.id)))
			{
				FigureInstance g;
				g.player = p.player;
				g.unit = p.id;
				g.figure = (int32_t)p.figure;
				g.instance = p.instance;
				out.push_back(g);
			}
	}

private:
	struct Run
	{
		ca::CombatUnitFigures att, def;
		std::vector<ca::CombatUnitFigures> others;            // issue 4726: the interceptor's and the unit members' figures
		std::unique_ptr<ca::CombatClips> clips;
		ca::CombatRun run;
		// issue 4724
		bool positioned = false;                              // start positions for every side
		bool motionFailed = false;                            // a build was refused: no more tries (one LOUD line)
		size_t builtMoves = 0, builtSteps = 0;                // the result's size at the last build
		std::shared_ptr<const ca::FightMotion> motion;
		bool released = false;                                // ticket 0796: an attacker's Transfer trigger seen (rate)
		std::string noPositions;                              // ticket 5063 (W190): why a fight started without positions
	};

	// Ticket 5063 (W190, research 18.51.3): the centres a city's answer needs when the fight has no start positions: the
	// defending city at the combat's plot centre, the attacking unit at its root (has_root) or else its plot's centre. Both
	// or neither (why); the figures get no positions, so the core's motion rules see an unplaced fight as before.
	bool answerAim(const ca::CombatInput& in, Run& run, std::string& why)
	{
		if(!r_.m_grid || !r_.m_width)
		{
			why = "no height grid or map width";
			return false;
		}
		float cx = 0, cy = 0;
		const c5r::Status cs = in.plot >= 0 ? cu::plotCentre(*r_.m_grid, in.plot % (int32_t)r_.m_width, in.plot / (int32_t)r_.m_width, cx, cy)
		                                    : c5r::Status::fail(c5r::Err::BadLayout, "the combat has no plot");
		if(!cs.ok())
		{
			why = "the defending city: " + cs.str();
			return false;
		}
		const cu::UnitInput* u = r_.m_ctl.unitInput(in.attacker.owner, in.attacker.unit);
		if(!u)
		{
			why = "the attacker's unit input is not known";
			return false;
		}
		float ax = 0, ay = 0;
		if(u->has_root && std::isfinite(u->root_x) && std::isfinite(u->root_y))
		{
			ax = u->root_x;
			ay = u->root_y;
			why = "root";
		}
		else
		{
			const c5r::Status as = cu::plotCentre(*r_.m_grid, u->plot_x, u->plot_y, ax, ay);
			if(!as.ok())
			{
				why = "the attacker's plot: " + as.str();
				return false;
			}
			why = "plot centre";
		}
		run.def.has_centre = true;
		run.def.centre_x = cx;
		run.def.centre_y = cy;
		run.att.has_centre = true;
		run.att.centre_x = ax;
		run.att.centre_y = ay;
		if(r_.m_fightAcrossSeam && SeamBring(run.def, ax, SeamPeriod(*r_.m_grid), r_.m_grid->wrapX) != 0.0f)   // ticket 5978
			r_.m_fightsAcrossSeam++;
		return true;
	}

	// Issue 4724: start positions of both sides: a unit side from its last drawn placement input (the frozen view, as the
	// frame before the start placed it) through combatPositions on this frame's grid; a city defender at its plot centre.
	// All or nothing: a side without positions leaves both without (the core's fixed approach, no motion).
	bool positions(const Fight& f, const ca::CombatInput& in, Run& run)
	{
		bool ok = r_.m_grid && r_.m_motionPlace && r_.m_width;
		bool failed = false;
		std::string why;
		// ticket 5978: a participant's places, computed in the attacker's copy of the map (the attacker comes first)
		int across = 0;
		auto placesOf = [&](const cu::PlacementInput& pi, ca::CombatUnitFigures& u) {
			if(r_.m_fightAcrossSeam && r_.m_grid->wrapX && &u != &run.att && run.att.has_centre)
			{
				cu::PlacementInput there = pi;
				if(SeamBringInput(there, *r_.m_grid, run.att.centre_x) != 0.0f)
				{
					across++;
					return ca::combatPositions(r_.m_formations, *r_.m_grid, there, u);
				}
			}
			return ca::combatPositions(r_.m_formations, *r_.m_grid, pi, u);
		};
		// ticket 5063 (W190): the quiet reasons too, for the city answer's plain line (no other use; nothing changes)
		if(!ok)
			run.noPositions = !r_.m_grid ? "no height grid this frame"
			                  : !r_.m_motionPlace ? "no fight placement (" + r_.m_motionWhy + ")"
			                                      : "no map width";
		for(int s = 0; s < 2 && ok; ++s)
		{
			const ca::CombatSide& cs = s ? in.defender : in.attacker;
			ca::CombatUnitFigures& u = s ? run.def : run.att;
			if(cs.city >= 0 || cs.unit < 0)
			{
				// a city defends on the combat's plot; issue 4726: so does the nuke's plot target (neither unit nor city).
				// A city attacker: before 5062 no centre (the defender's figures keep their placement's heading [I] and the
				// volley has no origin, so the routes fly nothing); ticket 5062 (W107), switch on: its plot's centre from
				// kind 28's a[3] (the DLL thread's ICvCity1::GetX / GetY), not known or refused: no centre, one plain line
				if(!s)
				{
					if(r_.m_cityShot && cs.city >= 0)
					{
						float ax = 0, ay = 0;
						const int32_t cp = f.attackerCityPlot;
						const c5r::Status as = cp >= 0 ? cu::plotCentre(*r_.m_grid, cp % (int32_t)r_.m_width, cp / (int32_t)r_.m_width, ax, ay)
						                               : c5r::Status::fail(c5r::Err::NotFound, "the feed gave no plot for it");
						if(as.ok())
						{
							u.has_centre = true;
							u.centre_x = ax;
							u.centre_y = ay;
							r_.m_cityCentres++;
						}
						else
						{
							r_.m_cityNoCentre++;
							if(r_.m_cityNoCentre <= 10)   // the first ten, then counted only
								r_.m_cityLines.push_back("units: city shot (5062): fight seq " + std::to_string(f.seq) + ": city " +
								                         std::to_string(cs.owner) + "/" + std::to_string(cs.city) + " (plot " +
								                         std::to_string(cp) + ") has no centre: " + as.str() +
								                         ": its volley is not flown (the rule before 5062)");
						}
					}
					continue;
				}
				float cx = 0, cy = 0;
				const c5r::Status ps = in.plot >= 0
				                           ? cu::plotCentre(*r_.m_grid, in.plot % (int32_t)r_.m_width, in.plot / (int32_t)r_.m_width, cx, cy)
				                           : c5r::Status::fail(c5r::Err::BadLayout, "the combat has no plot");
				if(!ps.ok())
				{
					ok = false;
					failed = true;
					why = std::string(s ? "the defending city" : "the attacking city") + " (plot " + std::to_string(in.plot) + "): " + ps.str();
					run.noPositions = why;
					break;
				}
				u.has_centre = true;
				u.centre_x = cx;
				u.centre_y = cy;
				continue;
			}
			auto pi = r_.m_placeIn.find(UnitKeyOf(cs.owner, cs.unit));
			// ticket 5079 (18.56): a side the renderer did not place in the frame before (culled in the frame the hold named
			// it: no view, so not relisted) takes the input a placement would have recorded from the controller's input
			// and its art (unplaced_from_table, on); off, or that input not made: no positions, as before 5079
			cu::PlacementInput tin;
			const cu::PlacementInput* pin = pi != r_.m_placeIn.end() ? &pi->second : nullptr;
			std::string tableWhy;
			if(!pin && r_.m_unplacedFromTable)
			{
				if(r_.tableInput(cs.owner, cs.unit, tin, tableWhy))
				{
					pin = &tin;
					r_.m_mc.sidesFromTable++;
					if(r_.m_mc.sidesFromTable <= 10)   // the first ten, then counted only
						r_.m_cityLines.push_back("units: ticket 5079: fight seq " + std::to_string(f.seq) + ": " +
						                         (s ? "the defender" : "the attacker") + " (" + std::to_string(cs.owner) + ", " +
						                         std::to_string(cs.unit) + ") was not placed in the frame before (frame " +
						                         std::to_string(r_.m_seq) + "): its start positions from its table input");
				}
				else
					r_.m_mc.sidesFromTableFailed++;
			}
			if(!pin)
			{
				ok = false;   // not placed in the frame before (culled, fogged, not drawn): no positions, not an error
				run.noPositions = std::string(s ? "the defender" : "the attacker") + " (" + std::to_string(cs.owner) + ", " +
				                  std::to_string(cs.unit) + ") was not placed in the frame before";
				if(!tableWhy.empty())
					run.noPositions += " (its table input: " + tableWhy + ")";   // ticket 5079
				// ticket 5063 (W191, research 18.51.4): its last placement request, for the follow-up's trigger data
				auto tr = r_.m_placeTrace.find(UnitKeyOf(cs.owner, cs.unit));
				run.noPositions += "; frame " + std::to_string(r_.m_seq) + ", named now " +
				                   (r_.m_fightFlags.count(UnitKeyOf(cs.owner, cs.unit)) ? "yes" : "no") + ", last request " +
				                   (tr == r_.m_placeTrace.end()
				                        ? std::string("none")
				                        : "frame " + std::to_string(tr->second.seq) + " (named " + (tr->second.named ? "yes" : "no") +
				                              ", art " + (tr->second.art ? "yes" : "no") + ")");
				if(r_.m_listTraceOn)   // ticket 5079 (diagnostic): its place in the drawn sets, and the table's word on it now
				{
					auto lt = r_.m_listTrace.find(UnitKeyOf(cs.owner, cs.unit));
					run.noPositions += "; list trace: ";
					if(lt == r_.m_listTrace.end())
						run.noPositions += "never drawn, never named";
					else
						run.noPositions += "drawn last frame " + std::to_string(lt->second.drawnSeq) + ", left frame " +
						                   std::to_string(lt->second.lostSeq) + " (" + lt->second.lostWhy + "), named frame " +
						                   std::to_string(lt->second.namedSeq);
					run.noPositions += "; now " + r_.listState(UnitKeyOf(cs.owner, cs.unit));
				}
				break;
			}
			const c5r::Status ps = placesOf(*pin, u);
			if(!ps.ok())
			{
				ok = false;
				failed = true;
				why = "unit (" + std::to_string(cs.owner) + ", " + std::to_string(cs.unit) + "): " + ps.str();
				run.noPositions = why;
			}
		}
		// issue 4726: the other participants from their placement inputs too; one not placed the frame before (culled,
		// fogged) or refused takes part without figures (its damage shows when the hold gives it back), so that every
		// participant with figures has positions (FightMotion needs them all)
		for(size_t i = 0; ok && i < run.others.size();)
		{
			ca::CombatUnitFigures& u = run.others[i];
			auto pi = r_.m_placeIn.find(UnitKeyOf(u.player, u.id));
			// ticket 5079: a participant culled in the frame before takes its table input too (unplaced_from_table), else
			// the core's "Members: ... take part without figures" note (LOUD) follows every positioned fight it is in
			cu::PlacementInput tin;
			const cu::PlacementInput* pin = pi != r_.m_placeIn.end() ? &pi->second : nullptr;
			std::string tableWhy;
			if(!pin && r_.m_unplacedFromTable)
			{
				if(r_.tableInput(u.player, u.id, tin, tableWhy))
				{
					pin = &tin;
					r_.m_mc.othersFromTable++;
				}
				else
					r_.m_mc.sidesFromTableFailed++;
			}
			c5r::Status ps = !pin ? c5r::Status::fail(c5r::Err::NotFound, "not placed")
			                      : placesOf(*pin, u);
			if(!ps.ok())
			{
				if(pin)
					r_.m_motionLoud.push_back("fight seq " + std::to_string(f.seq) + ": participant (" +
					                          std::to_string(u.player) + ", " + std::to_string(u.id) +
					                          ") has no start positions: " + ps.str() + ": it takes part without figures");
				r_.m_mc.othersUnplaced++;
				run.others.erase(run.others.begin() + (std::ptrdiff_t)i);
				continue;
			}
			++i;
		}
		if(!ok)
		{
			for(ca::CombatUnitFigures* u : {&run.att, &run.def})
			{
				u->x.clear();
				u->y.clear();
				u->has_centre = false;
			}
			for(ca::CombatUnitFigures& u : run.others)
			{
				u.x.clear();
				u.y.clear();
				u.has_centre = false;
			}
			r_.m_mc.noPositions++;
			if(failed)
			{
				r_.m_mc.positionFails++;
				r_.m_motionLoud.push_back("fight seq " + std::to_string(f.seq) + ": no start positions: " + why +
				                          ": the fight runs with the core's fixed approach, its figures stay in their slots");
			}
			return false;
		}
		// ticket 5978: a city's centre too (the units' places are there already)
		if(r_.m_fightAcrossSeam)
			across += SeamBringFight(run.att, run.def, run.others, SeamPeriod(*r_.m_grid), r_.m_grid->wrapX);
		if(across)
			r_.m_fightsAcrossSeam++;
		r_.m_mc.positioned++;
		return true;
	}

	// Issue 4724: the run's FightMotion: while it plays, rebuilt when its result grew (moves and steps so far, its end
	// taken as the fight's limit so that every pose up to now is the fight's); at its end the final one (the walk back
	// after CombatResult::end). Set on every unit side with the fight's clock (f.elapsed).
	void motion(const Fight& f, Run& run, bool final)
	{
		if(!run.positioned || run.motionFailed)
			return;
		const ca::CombatResult& res = run.run.result();
		if(final || !run.motion || res.moves.size() != run.builtMoves || res.steps.size() != run.builtSteps)
		{
			std::shared_ptr<ca::FightMotion> m(new ca::FightMotion());
			c5r::Status st;
			if(final)
				st = m->build(res, run.att, run.def, run.others);   // issue 4726: with the other participants
			else
			{
				ca::CombatResult part = res;
				part.end = (std::max)(f.limit, f.elapsed);   // (std::max): windows.h's macro
				st = m->build(part, run.att, run.def, run.others);
			}
			r_.m_mc.builds++;
			if(!st.ok())
			{
				run.motionFailed = true;
				r_.m_mc.buildFails++;
				r_.m_motionLoud.push_back("fight seq " + std::to_string(f.seq) + ": its figure motion refused: " + st.str() +
				                          ": its figures stay in their slots");
				for(const ca::CombatUnitFigures* u : participants(run))
					if(u->id >= 0)
						r_.dropMotion(u->player, u->id);
				return;
			}
			run.motion = m;
			run.builtMoves = res.moves.size();
			run.builtSteps = res.steps.size();
		}
		for(const ca::CombatUnitFigures* u : participants(run))
			if(u->id >= 0)
			{
				r_.setMotion(u->player, u->id, run.motion, f.elapsed, final,
				             r_.m_fightAcrossSeam && run.att.has_centre ? run.att.centre_x : NAN);
				r_.m_mc.returns += final ? 1 : 0;
				// ticket 5508 (CombatParams::walk_home_turned): a unit whose survivors walked home turned keeps that heading
				// after the fight (stock's [L W348]); the module then lays its slots turned, where the survivors stand
				float yaw = 0, turn = 0;
				if(final && run.motion->homeTurn(u->player, u->id, yaw, turn))
					r_.m_walkFacings.keepTurned(UnitKeyOf(u->player, u->id), yaw);
			}
	}
	// Issue 4726: every participant with figures (the two sides, then the interceptor and the unit members)
	static std::vector<const ca::CombatUnitFigures*> participants(const Run& run)
	{
		std::vector<const ca::CombatUnitFigures*> v = {&run.att, &run.def};
		for(const ca::CombatUnitFigures& o : run.others)
			v.push_back(&o);
		return v;
	}
	AnimRunner& r_;
	ca::ControllerFeedback fb_;
	std::map<uint32_t, std::unique_ptr<Run>> runs_;
	std::vector<ca::TimelineEvent> pending_;
	std::map<std::pair<int32_t, int32_t>, std::deque<ca::TimelineEvent>> carry_;   // issue 4729: per unit, not yet given
	uint64_t deferred_ = 0;                                                          // issue 4729
	std::vector<std::string> loud_;
};

AnimFightPlayer& AnimRunner::fightPlayer()
{
	if(!m_fightPlayer)
		m_fightPlayer.reset(new ControllerFightPlayer(*this));
	return *m_fightPlayer;
}

// ---- issue 4724: the fights' figure motion on the drawing renderer's placement ------------------------------------------
// The renderer's placement source: it keeps the placement input of every unit a fight names (the drawn input after the
// held view, with its art's formation and ZOffsets: the start positions of its next fight), places through 4776's
// FightPlacement over the module's own placement, and marks a walking-back unit placed (and settled when FightPlacement
// found every figure in its slot).
class MotionPlacement : public cu::PlacementSource
{
public:
	explicit MotionPlacement(AnimRunner& r) : r_(r) {}
	cu::UnitStatus place(const cu::PlacementRequest& q, cu::UnitPlacement& out) override
	{
		if(!q.unit)
			return r_.m_fightPlace->place(q, out);
		const int64_t key = UnitKeyOf(q.unit->player, q.unit->id);
		{
			// ticket 5063 (W191, research 18.51.4): the unit's last request, read only by the line of a named answer
			// whose fight has no start positions (the first ten), to show why its attacker was not recorded
			AnimRunner::PlaceTrace& tr = r_.m_placeTrace[key];
			tr.seq = r_.m_seq;
			tr.named = r_.m_fightFlags.count(key) != 0;
			tr.art = q.art != nullptr;
		}
		if(q.art && r_.m_fightFlags.count(key))
		{
			// as the module's placement forms its input (render/src/units/draw_steps.cpp)
			cu::PlacementInput in;
			in.formation = q.art->formation;
			for(const cu::MemberArt& m : q.art->members)
				for(int k = 0; k < m.count; ++k)
					in.zOffset.push_back(m.zoffset);
			in.plotX = q.unit->plot_x;
			in.plotY = q.unit->plot_y;
			in.hasRoot = q.unit->has_root;
			in.rootX = q.unit->root_x;
			in.rootY = q.unit->root_y;
			in.facing = q.unit->facing;
			in.hasYaw = q.unit->has_yaw;   // 5591
			in.yaw = q.unit->yaw;
			in.seed = q.unit->formation_seed;
			in.damage = q.unit->damage;
			in.maxHp = q.unit->max_hp;
			in.alive = q.unit->alive;
			in.waterLevel = q.water_level;
			r_.m_placeIn[key] = in;
		}
		const uint64_t settledBefore = r_.m_fightPlace->settled();
		const uint64_t movedBefore = r_.m_fightPlace->moved();   // ticket 4742
		auto mit = r_.m_motions.find(key);
		const cu::UnitStatus st = placeInFight(q, mit != r_.m_motions.end() ? mit->second.seamX : NAN, out);
		if(mit != r_.m_motions.end() && st.ok())
		{
			mit->second.placedSeq = r_.m_seq;
			if(mit->second.ended && r_.m_fightPlace->settled() != settledBefore)
				mit->second.settled = true;
			if(mit->second.ended && r_.m_fightPlace->moved() != movedBefore)
				mit->second.walked = true;   // ticket 4742: a figure still off its slot after the fight's end
		}
		if(st.ok())
			walkYaw(q, key, out);
		return st;
	}

	// Ticket 5978: a unit whose fight is played in another copy of the map than its own root's (seamX: the attacker's centre;
	// NAN: no such rule) is placed at its root's copy there, so that the fight's places, the walk home after its end and the
	// slots are all in one period, and then taken back whole to its own root: the renderer draws a unit from its root, and one
	// left a period off is not seen. Its heights are read again at its own places (a grid sample is cut towards zero, so the
	// two copies' samples can lie one apart).
	cu::UnitStatus placeInFight(const cu::PlacementRequest& q, float seamX, cu::UnitPlacement& out)
	{
		float x = q.unit->root_x, y = q.unit->root_y;
		if(!std::isfinite(seamX) || !q.grid || !q.grid->wrapX ||
		   (!q.unit->has_root && !cu::plotCentre(*q.grid, q.unit->plot_x, q.unit->plot_y, x, y).ok()))
			return r_.m_fightPlace->place(q, out);
		const float d = SeamShift(x, seamX, SeamPeriod(*q.grid), true);
		if(d == 0.0f)
			return r_.m_fightPlace->place(q, out);
		cu::UnitInput u = *q.unit;
		u.has_root = true;
		u.root_x = x + d;
		u.root_y = y;
		cu::PlacementRequest there = q;
		there.unit = &u;
		const cu::UnitStatus st = r_.m_fightPlace->place(there, out);
		if(!st.ok())
			return st;
		out.rootX = x;
		for(cu::FigurePlacement& f : out.placed)
		{
			const float was = (std::max)(cu::heightAtWorld(*q.grid, f.x, f.y), q.water_level);
			f.x -= d;
			f.z += (std::max)(cu::heightAtWorld(*q.grid, f.x, f.y), q.water_level) - was;
		}
		return st;
	}

	// 0783 (unit-server-scene.md 19.13): a unit the walk facings draw at a yaw other than its facing's (0685's turn, the
	// walk's tangent) has its placed figures turned about the root by the difference, each figure's height taken again
	// at its new spot (applyFigureOffsets, as a fight's offsets), so the formation follows the curve with its feet on the
	// ground. A unit a fight names or moves is left as placed, as is one drawn at another facing than the yaw's.
	void walkYaw(const cu::PlacementRequest& q, int64_t key, cu::UnitPlacement& out)
	{
		int fc = -1;
		float yaw = 0;
		if(!q.grid || out.placed.empty() || !r_.m_walkFacings.drawnYaw(key, fc, yaw) || fc != q.unit->facing ||
		   r_.m_fightFlags.count(key) || r_.m_motions.count(key))
			return;
		const float d = (float)std::remainder((double)yaw - (double)out.yaw, 2.0 * 3.14159265358979323846);
		if(!std::isfinite(d) || std::fabs(d) <= 1e-6f)
			return;
		const float c = std::cos(d), s = std::sin(d);
		const float cu0 = std::cos(-out.yaw), su0 = std::sin(-out.yaw);   // the world delta into the unit's frame
		std::vector<cu::FigureOffset> offs;
		offs.reserve(out.placed.size());
		for(const cu::FigurePlacement& f : out.placed)
		{
			const float rx = f.x - out.rootX, ry = f.y - out.rootY;
			const float wx = c * rx - s * ry - rx, wy = s * rx + c * ry - ry;   // R(d) r - r
			cu::FigureOffset o;
			o.figure = f.figure;
			o.dx = cu0 * wx - su0 * wy;
			o.dy = su0 * wx + cu0 * wy;
			o.hasYaw = true;
			o.yaw = (float)std::remainder((double)f.yaw + (double)d, 2.0 * 3.14159265358979323846);
			offs.push_back(o);
		}
		if(cu::applyFigureOffsets(*q.grid, q.water_level, offs, out).ok())
		{
			out.yaw = yaw;
			r_.m_walkYawPlaced++;
		}
	}

private:
	AnimRunner& r_;
};

cu::PlacementSource* AnimRunner::fightPlacement(const c5r::gamefs::GameFiles& files, const std::wstring& installRoot)
{
	if(m_motionTried)
		return m_motionPlace.get();
	m_motionTried = true;
	c5r::Status st;
	m_modulePlace = cu::makeModulePlacement(files, installRoot, &st);
	if(!m_modulePlace || !st.ok())
	{
		m_motionWhy = "the module's placement (UnitFormations.xml): " + st.str();
		m_modulePlace.reset();
		return nullptr;
	}
	const c5r::Status fs = m_formations.load(files, installRoot);
	if(!fs.ok())
	{
		m_motionWhy = "the formation table: " + fs.str();
		m_modulePlace.reset();
		return nullptr;
	}
	m_fightPlace.reset(new ca::FightPlacement(m_modulePlace.get()));
	m_motionPlace.reset(new MotionPlacement(*this));
	return m_motionPlace.get();
}

void AnimRunner::setMotion(int32_t player, int32_t id, std::shared_ptr<const ca::FightMotion> m, double t, bool ended, float seamX)
{
	Motion& mo = m_motions[UnitKeyOf(player, id)];
	if(mo.ended && !ended)
		m_mc.stopped++;   // the unit's next fight begins while it walks back
	mo.motion = std::move(m);
	mo.t = t;
	mo.ended = ended;
	mo.settled = false;
	mo.seamX = seamX;
	mo.tSeq = m_seq + 1;   // set in a close: the frame being closed has this step already
}

void AnimRunner::dropMotion(int32_t player, int32_t id)
{
	m_motions.erase(UnitKeyOf(player, id));
	if(m_fightPlace)
		m_fightPlace->clear(player, id);
}

bool AnimRunner::returningKey(int64_t key) const
{
	auto it = m_motions.find(key);
	if(it == m_motions.end() || !it->second.ended || it->second.settled)
		return false;
	const Motion& m = it->second;
	return m.placedSeq != 0 && m.placedSeq == m_seq && m.motion && m.t <= m.motion->end() + kReturnLimit;
}

bool AnimRunner::returning(int32_t player, int32_t id) const { return returningKey(UnitKeyOf(player, id)); }

void AnimRunner::stopReturn(int32_t player, int32_t id)
{
	auto it = m_motions.find(UnitKeyOf(player, id));
	if(it == m_motions.end() || !it->second.ended)
		return;
	m_mc.stopped++;
	if(it->second.walked)
		m_mc.residualWalks++;   // ticket 4742
	dropMotion(player, id);
}

bool AnimRunner::motionOf(int32_t player, int32_t id, double& t, bool& ended) const
{
	auto it = m_motions.find(UnitKeyOf(player, id));
	if(it == m_motions.end())
		return false;
	t = it->second.t;
	ended = it->second.ended;
	return true;
}

// ---- AnimRecord -----------------------------------------------------------------------------------------------------
void AnimRecord::add(const ca::TimelineFrame& f, const std::vector<cu::PlayerInput>& players)
{
	for(const cu::PlayerInput& p : players)
		if(m_players.insert(p.player).second)
			m_tl.players.push_back(p);   // the file form has one record per player: later changes are counted by AnimFeed
	m_tl.frames.push_back(f);
	m_dirty = true;
}

bool AnimRecord::write(const std::wstring& path, std::string& why)
{
	const std::wstring tmp = path + L".tmp";
	const ca::TimelineStatus s = ca::writeTimelineFile(tmp, m_tl, nullptr);
	if(!s.ok())
	{
		why = s.str();
		DeleteFileW(tmp.c_str());
		return false;
	}
	if(!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING))
	{
		why = "cannot replace the file";
		return false;
	}
	m_dirty = false;
	return true;
}

}  // namespace srvunits
