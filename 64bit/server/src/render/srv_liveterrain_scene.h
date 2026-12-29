// srv_liveterrain_scene.h - Scene::liveTerrainStep's choice of steps per poll (ticket 5895, research/03-dll-engine-boundary/
// server-host.md 22.7). Written 2026-12-20 by impl-5895 for this repository (GPL-3.0-or-later). Header only, no D3D and no
// feed: srv_liveterrain_scene.cpp passes in what it read, the tests (server/tests/render/liveterrain/scenehold/) do the same.
//
// The window it closes [L, 5891's live run]: a new game of the same size (Restart Game; Tiny then Tiny) or a save of
// another map at the same size publishes its plot table under the load screen (the feed's load snapshot at
// ICvPlayer1::SetupGraphical) about 2-3 s before the EXE hands over that load's field. Until then the scene still holds the
// previous load's field; a table of the same size fits it, so step 3 took the new game's table as a live change of the old
// load (a window under the load screen) and IceWavesPoll posted an ice request of the old map that the proxy answered with
// GRID MISMATCH. Now each field load takes the feed's load snapshot generation in force as its baseline, and while the feed
// has published a newer load snapshot the poll holds step 3 and the ice/waves request until the next field load.
// A snapshot that is not a load's (an Update's, an overflow's) does not move LoadSnapshotGen and is never held.
//
// Ticket 5898 (2026-12-21, impl-5898): the hold's bound. A load snapshot published AFTER its own load's field (never seen
// live: 5891's and 5895's 20 Tiny loads came 1.9-3.2 s before their fields, 5888's 66 x 42 new game on oldpc 3.6 s) would
// hold live terrain until the next load. A hold now also ends when it has waited kLoadSnapshotHoldBoundMs for a field since
// its load snapshot was first seen; the snapshot is then taken as this field's own (the baseline) and step 3 takes its
// table. PlanLiveStep asks the field load first, so the bound is consulted only on polls where no field has come: it ends
// a real hold early only if the EXE took over 120 s from the load snapshot to the field (Huge on the workstation: under
// 36.7 s, the snapshot to the load screen's dismissal), and then the cost is the window before 5895 (one ice request the
// proxy refuses with GRID MISMATCH, nothing written) until that field load, which resets the hold anyway. The reasons:
// server-host.md 22.7.
#pragma once
#include <stdint.h>

namespace srvrender {
namespace liveterrain {

// Ticket 5898: the most a hold waits for its field, from the first poll that saw its load snapshot (server-host.md 22.7)
static const uint64_t kLoadSnapshotHoldBoundMs = 120000;

class LoadSnapshotHold
{
public:
	// A field load (step 2) takes the feed's load snapshot generation in force as its baseline: the table that load starts
	// from. It ends a hold.
	void onFieldLoad(uint32_t loadSnapshotGen)
	{
		m_have = true;
		m_base = loadSnapshotGen;
		m_holding = false;
		m_heldSeen = false;   // ticket 5898
	}
	// Every poll after a field load: true while the feed has published a load snapshot other than the field's baseline (a
	// new game's or another save's table under the load screen, before the EXE hands that load's field over). *began is
	// true on the first poll of a hold (the caller's one log line). Before any field load: false (step 2 runs anyway).
	// LIVE_HOLD_TODAY (the failing-first build of the tests): never holds, as before the ticket.
	// Ticket 5898: nowMs is the poll's monotonic clock in ms. The bound counts from the first poll that saw the held load
	// snapshot (a newer load snapshot under the same screen starts it again); when it is reached the hold ends, the
	// snapshot becomes the baseline, *boundEnded is true (the caller's one LOUD line) and the result is false.
	// LIVE_HOLD_UNBOUNDED (the failing-first build of 5898's case): no bound, the hold of 5895.
	bool hold(uint32_t loadSnapshotGen, bool* began = nullptr, uint64_t nowMs = 0, bool* boundEnded = nullptr)
	{
		if(began)
			*began = false;
		if(boundEnded)
			*boundEnded = false;
#ifdef LIVE_HOLD_TODAY
		(void)loadSnapshotGen;
		(void)nowMs;
		(void)m_heldGen;   // 5898's bound state, unused in this build
		(void)m_sinceMs;
		return false;
#else
		if(!m_have || loadSnapshotGen == m_base)
			return false;
		if(!m_holding)
		{
			m_holding = true;
			++m_holds;
			if(began)
				*began = true;
		}
		if(!m_heldSeen || loadSnapshotGen != m_heldGen)
		{   // ticket 5898: the bound's start (the hold's first poll, or a newer load snapshot under the screen)
			m_heldSeen = true;
			m_heldGen = loadSnapshotGen;
			m_sinceMs = nowMs;
			m_pollsThisHold = 0;
		}
#ifndef LIVE_HOLD_UNBOUNDED
		if(nowMs >= m_sinceMs && nowMs - m_sinceMs >= kLoadSnapshotHoldBoundMs)
		{   // ticket 5898: no field came for it: the snapshot is this field's own
			m_waitedMs = nowMs - m_sinceMs;
			m_base = loadSnapshotGen;
			m_holding = false;
			m_heldSeen = false;
			++m_boundEnds;
			if(boundEnded)
				*boundEnded = true;
			return false;
		}
#endif
		++m_heldPolls;
		++m_pollsThisHold;
		return true;
#endif
	}
	bool have() const { return m_have; }
	uint32_t baseline() const { return m_base; }
	bool holding() const { return m_holding; }
	uint32_t holds() const { return m_holds; }
	uint64_t heldPolls() const { return m_heldPolls; }
	// ticket 5898: holds ended by the bound; the last such hold's wait (ms); the current or last hold's polls held
	uint32_t boundEnds() const { return m_boundEnds; }
	uint64_t waitedMs() const { return m_waitedMs; }
	uint64_t pollsThisHold() const { return m_pollsThisHold; }

private:
	bool m_have = false;
	uint32_t m_base = 0;
	bool m_holding = false;
	uint32_t m_holds = 0;
	uint64_t m_heldPolls = 0;
	// ticket 5898: the bound's state
	bool m_heldSeen = false;
	uint32_t m_heldGen = 0;
	uint64_t m_sinceMs = 0;
	uint64_t m_pollsThisHold = 0;
	uint64_t m_waitedMs = 0;
	uint32_t m_boundEnds = 0;
};

// What one poll of Scene::liveTerrainStep does with the table it read (steps 2 and 3 and the ice/waves request).
struct LiveStepIn
{
	bool haveLoad = false;          // m_liveHaveLoad
	uint32_t liveLoad = 0;          // m_liveLoad: the field load the hook took last
	uint32_t fieldLoadSeq = 0;      // m_fieldLoadSeq: the scene's field
	bool tableFits = false;         // the table is the field's size
	uint32_t tableGen = 0;          // the table's generation (the residency's copy of the feed's)
	uint32_t liveTableGen = 0;      // m_liveTableGen
	int64_t plotsChanged = 0;       // the residency's plotsChanged
	int64_t livePlotsSeen = 0;      // m_livePlotsSeen
	uint32_t loadSnapshotGen = 0;   // SrvFeed::LoadSnapshotGen(), read after the table
	uint64_t nowMs = 0;             // ticket 5898: the poll's monotonic clock (ms), for the hold's bound
};
struct LiveStepPlan
{
	bool waitTable = false;   // step 2 wanted, the table is not the field's size yet (wait)
	bool newLoad = false;     // step 2: the field load (onField, IceWavesLoad); the hold's baseline is taken
	bool takeTable = false;   // step 3: the table to LiveTerrain::onTable
	bool held = false;        // the hold: no step 3, no ice/waves request (an answer is still taken)
	bool holdBegan = false;   // the hold's first poll (one log line)
	bool holdBoundEnded = false;   // ticket 5898: the hold ended by its bound in this poll (one LOUD line); step 3 may run
	bool iceTableFits = false;   // IceWavesPoll's tableFits: false while held, so it posts nothing
};
inline LiveStepPlan PlanLiveStep(const LiveStepIn& in, LoadSnapshotHold& hold)
{
	LiveStepPlan p;
	if(in.liveLoad != in.fieldLoadSeq || !in.haveLoad)
	{
		if(!in.tableFits)
		{
			p.waitTable = true;
			return p;
		}
		p.newLoad = true;
		hold.onFieldLoad(in.loadSnapshotGen);
		p.iceTableFits = true;
		return p;
	}
	p.held = hold.hold(in.loadSnapshotGen, &p.holdBegan, in.nowMs, &p.holdBoundEnded);
	if(p.held)
		return p;
	p.takeTable = in.tableFits && (in.tableGen != in.liveTableGen || in.plotsChanged != in.livePlotsSeen);
	p.iceTableFits = in.tableFits;
	return p;
}

}  // namespace liveterrain
}  // namespace srvrender
