// log_lines.h - how many lines one module of shell_composite.dll may write into the log (ticket 5949).
//
// Until 5949 most modules had one count for every line they wrote, and were silent at its end: in a player's game of 3 h
// (report VP64-114) overlay_tap and shadow_tap stopped after 1.5 h and fow_models after 1.9 h, a fault's line included.
// Now three kinds, each with a bound of its own:
//   Ordinary  events (a load, a resolved texture): `limit` lines a process, then one line that says so, then none.
//   Loud      a fault: every line that says LOUD, FAILED or REFUSED. Never counted as an ordinary one. Lines: the first
//             kFirstLines as they come, one line that says so, then one in kThenEveryMs with the number left out.
//             The line that says the module is off for good (OffForGood before it) is written whatever the bound.
//   Periodic  a report of running totals: at most one in kPeriodicMs, not counted.
// The worst case of one module: `limit` + 1 ordinary lines and 61 fault lines, and 60 fault lines and 60 reports an hour.
// The caller gives the time (any running clock in ms). Free of Windows types: shell/tests/lk_quiet_test.cpp tests it alone.
#pragma once
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>

namespace vplines
{
const uint32_t kFirstLines = 60;
const double kThenEveryMs = 60000.0;
const double kPeriodicMs = 60000.0;
// The interval lines ("stats", "unitfilter 1s", "lockstep 1s", ...; ticket 5961): their period for a player, and the bound of
// the ones written before it because something went wrong
const int kIntervalLogMs = 60000;
const double kLongFrameMs = 100.0;    // a frame this long is trouble
const double kEarlyLines = 60.0;      // early writes at once ...
const double kEarlyEveryMs = 30000.0; // ... then one in this time

// The bound of LOUD lines (ticket 5947's, from lk_quiet.h). A fault of ten hours: 660 lines.
struct Lines
{
	uint32_t written, skipped;   // skipped: since the last line written
	double lastMs;
	// A LOUD line is due at nowMs (a running clock): true to write it
	bool Take(double nowMs)
	{
		if (written >= kFirstLines && nowMs - lastMs < kThenEveryMs) { skipped++; return false; }
		written++;
		skipped = 0;
		lastMs = nowMs;
		return true;
	}
};

// Ticket 5961: asked at every stats tick (stats_ms) whether the open interval is written now. An interval that is not written
// goes on, so nothing in it is lost. The worst hour: 60 periods and 180 early writes. A trouble the bound refuses stays in the
// open interval: it asks again at the next tick.
struct Interval
{
	double used;        // early writes taken from the bucket (0: none lately)
	double lastMs;      // the last tick
	uint32_t refused;   // ticks since the last write whose trouble the bound refused (the next line says it; the writer sets 0)
	// Why the interval is written now, one word, or null: not now. trouble: the word of what went wrong in it, or null
	const char* Due(double nowMs, double elMs, double periodMs, const char* trouble, bool full)
	{
		if (lastMs > 0 && nowMs > lastMs) { used -= (nowMs - lastMs) / kEarlyEveryMs; if (used < 0) used = 0; }
		lastMs = nowMs;
		if (elMs >= periodMs) return "period";   // 0: every tick
		if (full) return "full";                 // a sample buffer has no room for another tick
		if (!trouble) return nullptr;
		if (used > kEarlyLines - 1.0) { refused++; return nullptr; }
		used += 1.0;
		return trouble;
	}
};

typedef void (*LogFn)(const char* fmt, ...);

struct ModuleLog
{
	const char* name;     // the word its lines begin with
	uint32_t limit;       // ordinary lines a process
	uint32_t ordinary;    // written
	uint32_t left;        // ordinary lines left out since End last said so
	Lines loud;
	bool loudEnd;         // the end of the first kFirstLines was said
	bool reported;        // a periodic report was written, at reportMs
	double reportMs;
	bool offForGood;      // the next fault line is written beyond the bound

	// An ordinary line is due: true to write it
	bool Ordinary(LogFn log)
	{
		if (!log) return false;
		if (ordinary < limit) { ordinary++; return true; }
		if (ordinary == limit)
		{
			ordinary++;
			log("%s: %u ordinary lines written in this process, the limit: no more of them; faults and the periodic reports go on "
				"(ticket 5949)", name, limit);
		}
		left++;
		return false;
	}
	// The next fault line says that the module is off for the life of the process: it comes once, and no bound may lose it
	void OffForGood() { offForGood = true; }
	// Writes a fault's line, within its bound. False: left out (a caller that drops repeats of its last text must then forget
	// that text, or the fault stays unsaid when the minute is over)
	bool Loud(LogFn log, double nowMs, const char* fmt, ...)
	{
		if (!log) return false;
		const uint32_t before = loud.skipped;
		if (offForGood) { offForGood = false; loud.skipped = 0; }
		else if (!loud.Take(nowMs))
		{
			if (!loudEnd)
				log("%s: %u fault lines written in this process: from now on at most one in %.0f s, with the number left out (ticket "
					"5949)", name, kFirstLines, kThenEveryMs / 1000.0);
			loudEnd = true;
			return false;
		}
		char b[2048];   // as long as a line of the composite's log
		va_list a; va_start(a, fmt); const int n = vsnprintf(b, sizeof(b), fmt, a); va_end(a);
		if (n < 0) return false;
		if (before) log("%s [%u fault lines of %s left out before this one]", b, before, name);
		else log("%s", b);
		return true;
	}
	// A periodic report is due: true to write it
	bool Periodic(double nowMs)
	{
		if (reported && nowMs - reportMs < kPeriodicMs) return false;
		reported = true;
		reportMs = nowMs;
		return true;
	}
	// At the module's end line (a release, the process's end): what the bounds left out, if anything
	void End(LogFn log)
	{
		if (!log || (!left && !loud.skipped)) return;
		log("%s: left out of this log by its limits: %u ordinary lines, %u fault lines since the last one above (ticket 5949)", name, left,
			loud.skipped);
		left = loud.skipped = 0;
	}
};
}  // namespace vplines
