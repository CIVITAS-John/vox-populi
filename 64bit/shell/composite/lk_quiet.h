// lk_quiet.h - when shell_composite.dll says LOUD that the server's world or its fog mask is missing (ticket 5947).
//
// Two moments are harmless and come at every load or redraw; the same two are a fault when they last or come at another
// time. The rules here tell them apart, and where they cannot, the answer is LOUD:
//   Hold     the server holds frames for EXE inputs (ticket 0691). Harmless: the hold belongs to a load whose first server
//            frame has not been drawn yet, and it ends within its bound: kFieldHoldMs when the server waits for the new
//            map's height field, kFogHoldMs for the fog's install and any other reason. LOUD: a longer one, and any hold in play.
//   MaskOut  the server let go of the fog mask it hands to the EXE's models. Harmless: a mask is back within kMaskBackMs
//            (a redraw), or within kMaskLoadMs when a map load is under way. LOUD, once: none is back by then. A lost
//            device looks the same from here and is judged the same way: by whether the mask comes back.
// Clocks: running time of shown map frames only. The caller gives the time of each step between two such frames; a step
// counts at most lkhung::kFreezeGapMs (the rule of ipc/src/run_clock.h and ticket 0997), so a system sleep, a minimised
// game and the main menu are no fault.
// Header-only and free of Windows types so that shell/tests/lk_quiet_test.cpp can test it alone.
#pragma once
#include <stdint.h>
#include "lk_hung.h"
#include "log_lines.h"

namespace lkquiet
{
// The bounds, all in one place, each with what it was measured against (about 700 composite logs of 2026-11-23 to 12-22,
// research/06-tooling-and-workflows/live-options.md 6.18) and the margin over it.
// A load's holds, added up, for the new map's height field. Measured: Tiny at most 2.6 s (42 loads), 128x80 to 180x94 at
// most 5.6 s (120 loads; the 5.6 s on the slowest test machine). Margin 1.8.
const double kFieldHoldMs = 10000.0;
// The same for the fog's install and any other reason. Measured: at most 0.7 s (over 400 starts), margin 4; and 9 to 10.5 s
// in the four games it failed in (forks #14 and #69, test 5788 arm3), after which the server gives up: LOUD 6 s before that.
const double kFogHoldMs = 3000.0;
// A hold that is LOUD says so at once, then at most this often (it was once a frame: 30 to 110 lines a second).
const double kLoudEveryMs = 1000.0;
// No mask back after a stop. Measured: a redraw on Tiny at most 129 ms (88 redraws), on Huge 13 to 22 ms (16 redraws of
// 4.0 to 5.4 s: the game's frame waits for the server's, so its mask is away for one map frame). Kept at 3 s on purpose
// though 1 s would do for these: a mask that is truly stuck stays away for good and is caught by either number, and a slow
// machine or a disk that holds the server up can pass 1 s without a fault.
const double kMaskBackMs = 3000.0;
// The same while a map load is under way. Measured: 5.2 to 7.7 s by the wall clock (4 loads, 128x80 and 140x88), margin 1.9;
// 3.1 and 3.4 s counted (Huge, 2 loads, live with these rules).
const double kMaskLoadMs = 15000.0;
// And never before this many map frames were shown without it: a redraw's own standstill (10 to 19 s in one or two frames)
// counts 1 s a frame. At 30 frames a second these are 0.3 s.
const uint32_t kMaskBackFrames = 10;
// A mask that comes and goes: each stop ends in time, but they do not end. LOUD once per map load at the kSlowStops-th stop
// that lasted kMaskSlowMs (a redraw's longest is 0.13 s), or at kManyStops stops within kManyStopsMs, however short. The
// fastest redraws measured, a driver clicking option after option, came 21 s apart, so at most 3 in that time.
const double kMaskSlowMs = 1000.0;
const uint32_t kSlowStops = 3;
const uint32_t kManyStops = 10;
const double kManyStopsMs = 60000.0;

// How many LOUD lines the holds can write: the first 60 as they come (a hold that ends the game at lockstep_hung_ms = 30 s
// writes 30), then one a minute. Moved to log_lines.h by ticket 5949; the mask's lines count with fow_models.cpp's others.
using vplines::Lines;

// The holds of one process. `load` is the camera block's grid seq: it moves at every map load (0: not known).
struct Hold
{
	uint32_t drawn;       // the load of the last frame drawn exactly from the server
	uint32_t load;        // the load `loadMs` belongs to
	double loadMs;        // the counted time of that load's holds
	double sinceLoudMs;   // counted time since the last LOUD line of this run
	bool field;           // the height field was among that load's reasons
	bool running, loud;   // a run of held frames goes on; it was LOUD (it stays so to its end)

	void Drawn(uint32_t seq) { drawn = seq; }
	bool OfLoad(uint32_t seq) const { return seq != 0 && seq != drawn; }

	double Bound() const { return field ? kFieldHoldMs : kFogHoldMs; }

	// One held frame, stepMs of counted time after the run's last one (0 at its first); noField: the height field is among
	// its reasons (VPHOLD_NO_FIELD). True: write the LOUD line.
	bool Frame(uint32_t seq, double stepMs, bool noField)
	{
		const bool first = !running;
		if (first) { running = true; loud = false; sinceLoudMs = 0; }
		if (seq != load) { load = seq; loadMs = 0; field = false; }   // a new load, also in the middle of a run: its own time
		else loadMs += stepMs;
		field = field || noField;
		if (loud) sinceLoudMs += stepMs;
		else if (OfLoad(seq) && loadMs <= Bound()) return false;
		if (loud && sinceLoudMs < kLoudEveryMs) return false;
		loud = true;
		sinceLoudMs = 0;
		return true;
	}
	// The run ended (or was forgotten: a new target, a new config). True when it stayed quiet: a load's ordinary hold.
	bool End()
	{
		const bool quiet = running && !loud;
		running = loud = false;
		return quiet;
	}
};

// The fog mask between the server's stop and the next mask copied.
struct MaskOut
{
	bool out, load, loud;
	double ms, lastMs;    // the counted time without it; the clock at the last map frame
	uint32_t frames;      // map frames shown without it
	uint32_t stops, slow; // stops since the last map load; those of them that lasted kMaskSlowMs
	bool restless;        // the LOUD line of a mask that comes and goes was written for this load
	double at[kManyStops];   // the clock at the last stops, a ring

	// The stop, seen at map frame time nowMs. loading: a load's first mask has not come yet. True once per load: write the
	// LOUD line of the many stops.
	bool Stop(double nowMs, bool loading)
	{
		Begin(nowMs, loading);
		const double before = at[stops % kManyStops];
		at[stops % kManyStops] = nowMs;
		stops++;
		return stops >= kManyStops && nowMs - before <= kManyStopsMs && Restless();
	}
	// A map load: the count of stops begins again, and so does the time of a mask that is away, with the load's bound (never
	// quiet again once LOUD). hadMask: the load took a mask away that was in place, a missing one from now on without a stop.
	void Load(double nowMs, bool hadMask)
	{
		stops = slow = 0;
		restless = false;
		if (out ? !loud : hadMask) Begin(nowMs, true);
	}
	double Bound() const { return load ? kMaskLoadMs : kMaskBackMs; }
	// A map frame without the mask; boxMs: time of an EXE box in the step, not counted. True once: write the LOUD line.
	bool Frame(double nowMs, double boxMs)
	{
		if (!out) return false;
		const double step = nowMs > lastMs ? nowMs - lastMs : 0.0;
		lastMs = nowMs;
		ms += lkhung::HeldStepMs(step > boxMs ? step - boxMs : 0.0);
		frames++;
		if (loud || ms <= Bound() || frames < kMaskBackFrames) return false;
		loud = true;
		return true;
	}
	// A mask was copied. True once per load: write the LOUD line of the slow stops.
	bool Back()
	{
		const bool wasSlow = out && !load && !loud && ms >= kMaskSlowMs;
		out = false;
		return wasSlow && ++slow >= kSlowStops && Restless();
	}

private:
	void Begin(double nowMs, bool loading) { out = true; load = loading; loud = false; ms = 0; lastMs = nowMs; frames = 0; }
	bool Restless() { const bool first = !restless; restless = true; return first; }
};
}  // namespace lkquiet
