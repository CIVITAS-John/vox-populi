// proxy_fight_bounds.h - the time in which a fight of the server counts as lost (ticket 5798,
// research/05-graphics-composition/route-s-outer-bound.md 13). Hand-written for this repository (GPL-3.0-or-later). C++03,
// header only; used by the combat hold, the sound executor and the effect player, which had a 22 s of their own each.
//
// The server's fight clock takes at most 0.2 s of a frame, as the EXE's own world timer does, and nothing in a frame that the
// server neither draws nor closes without a picture (a hold of its own). So a healthy fight can last far longer
// than its 12 / 20 s on the wall, and no bound on it may count the wall clock alone. Three clocks, each of one thread (the
// EXE's main thread, once per frame):
//   fight  what the server's fight clock took (vp_trigger.h R11); not told (an older server, or before its first frame):
//          min(gap, 0.2 s) of each frame here.
//   run    at most 1 s of each gap between two frames (5778: a standstill of the main thread is not the server's delay).
//   still  `run` since the server's fight clock last moved: a server that draws nothing while the EXE's frames pass.
// and two bounds; the first one reached since the fight's Mark lets the fight go:
//   fight + still, 22 s: the longest fight (20 s, an air figure) plus 2 s. While the server draws, `still` is one frame at
//          most, so a healthy fight never reaches it. With a server that draws nothing the sum is the running time, as
//          before 5798. In the strategic view the server draws nothing either, but closes its fights' frames (5806,
//          vp_trigger.h R12), so its clock runs there and a server that hangs is noticed as on the map.
//   run, 70 s: so that a server that plays on but has lost this fight does not go unnoticed for minutes at a low frame rate.
//          At 1 frame a second 70 s are 14 s of fight time, the EXE's 12 s limit plus 2 s. The price: below about 1.6
//          frames a second an air fight longer than 14 s is let go.
// Behind a leader's screen (5819) the server's fights stand on purpose, as the EXE's do, and it says so (vp_trigger.h R13): no
// clock counts while that word moves, whatever the screen's length. A server that dies or hangs there moves it no more:
// after 1 s the clocks count on.
// When a lost fight is let go (frames a second: seconds). A server that draws no more: 22 at 1 and more, below that after 22
// frames. A server that plays on but lost the fight: 60: 22, 5: 22, 3: 37, 2: 55, 1: 70, below 1: after 70 frames.
#pragma once
#include <windows.h>
#include <stdint.h>

namespace ProxyFightBounds
{
const DWORD kFrameStepMs = 200;      // of one gap, for `fight` when the server does not tell its own (the EXE's 0.2 s)
const DWORD kStandstillMs = 1000;    // of one gap, for `run` and `still` (5778; the value of lk_hung.h's kFreezeGapMs, 0997)
const DWORD kStandFreshMs = 1000;    // the server's word that its fights stand holds this long after it last moved (5819)
const DWORD kLostFightMs = 22000;    // `fight` + `still`: the 20 s limit of a fight with an air figure plus 2 s
const DWORD kLostRunMs = 70000;      // `run`: the 12 s limit plus 2 s at 1 frame a second (0.2 s of a fight each)
const DWORD kLastingFightMs = 25000; // a lasting effect's longest life: 20 s plus 5 s of fight time
const DWORD kLastingRunMs = 85000;   // ... and 12 s plus 5 s of it at 1 frame a second

struct Mark
{
	DWORD fight, run;
};

struct Clocks
{
	bool seen;        // Tick has run
	DWORD last;       // the clock of the last Tick
	DWORD fight, run; // ms; both wrap, only differences are used
	DWORD moved;      // `run` when the server's fight clock last moved
	bool told;        // the server tells its fight clock
	int64_t us;       // its last value
	int64_t part;     // microseconds of it not in `fight` yet (below 1 ms)
	int64_t stand;    // the time the server's fights stood, its last value (5819)
	DWORD stoodAt;    // the clock when it last grew
	bool stood;       // ... and it has grown since Reset

	void Reset()
	{
		seen = told = stood = false;
		last = fight = run = moved = 0;
		us = part = stand = 0;
		stoodAt = 0;
	}

	// Once per frame. now: ms (GetTickCount, wraps); fightUs: VPTrigFightTime of the section, -1 = not told; standUs:
	// VPTrigStandTime.
	void Tick(DWORD now, int64_t fightUs, int64_t standUs = 0)
	{
		const DWORD gap = seen && (LONG)(now - last) > 0 ? now - last : 0;
		if (seen && standUs > stand)   // not the first Tick: a stand of before says nothing about now
		{
			stood = true;
			stoodAt = now;
		}
		stand = standUs;
		if (stood && now - stoodAt >= kStandFreshMs) stood = false;
		if (stood && (fightUs < 0 || (told && fightUs == us)))   // a fight that moves again counts at once
		{
			last = now;
			moved = run;
			return;
		}
		seen = true;
		last = now;
		const DWORD before = run;
		run += gap < kStandstillMs ? gap : kStandstillMs;
		if (fightUs < 0)
		{
			told = false;
			fight += gap < kFrameStepMs ? gap : kFrameStepMs;
			moved = run;
			return;
		}
		// the first value, or a lower one (a new generation, a load): the count starts from it, with this frame as still
		if (!told || fightUs < us)
		{
			told = true;
			us = fightUs;
			part = 0;
			moved = before;
			return;
		}
		if (fightUs == us) return;
		part += fightUs - us;
		us = fightUs;
		moved = run;
		fight += (DWORD)(part / 1000);
		part %= 1000;
	}

	// The time of something that happens at `now`, inside or between two Ticks: what the next Tick counts of the part of its
	// gap before `now` is not charged to it (a fight taken in the middle of a standstill).
	Mark At(DWORD now)
	{
		if (!seen)   // before the first Tick: the clocks start here
		{
			seen = true;
			last = now;
		}
		const DWORD gap = (LONG)(now - last) > 0 ? now - last : 0;
		Mark m;
		m.run = run + (gap < kStandstillMs ? gap : kStandstillMs);
		m.fight = fight + (told ? 0 : gap < kFrameStepMs ? gap : kFrameStepMs);
		return m;
	}

	DWORD RunSince(const Mark& m) const { return (LONG)(run - m.run) > 0 ? run - m.run : 0; }
	DWORD FightSince(const Mark& m) const { return (LONG)(fight - m.fight) > 0 ? fight - m.fight : 0; }
	DWORD StillSince(const Mark& m) const
	{
		const DWORD since = (LONG)(moved - m.run) > 0 ? moved : m.run;
		return told && (LONG)(run - since) > 0 ? run - since : 0;
	}

	// One of the two bounds is reached, n times over (the hold's outer bound: 1 + the queue position).
	bool Past(const Mark& m, DWORD n = 1, DWORD fightMs = kLostFightMs, DWORD runMs = kLostRunMs) const
	{
		return FightSince(m) + StillSince(m) >= fightMs * n || RunSince(m) >= runMs * n;
	}
};

// b is later than a (both of the same Clocks).
inline bool Later(const Mark& a, const Mark& b)
{
	return (LONG)(b.run - a.run) > 0 || (b.run == a.run && (LONG)(b.fight - a.fight) > 0);
}
}  // namespace ProxyFightBounds
