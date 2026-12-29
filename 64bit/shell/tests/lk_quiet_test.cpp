// lk_quiet_test.cpp - the unit test of shell/composite/lk_quiet.h (ticket 5947): which hold and which missing fog mask is
// LOUD; and of log_lines.h (ticket 5949): how many lines a module writes. Built by shell\build.cmd, run by shell/tests/test_lk_quiet.py. Test program only. Own code (GPL-3.0-or-later).
#include "lk_quiet.h"
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

static int g_checks, g_bad;
#define CHECK(c) do { g_checks++; if (!(c)) { g_bad++; printf("FAILED line %d: %s\n", __LINE__, #c); } } while (0)
using namespace lkquiet;

// n held frames of `ms` each in load `seq`, for the height field or for another reason; the LOUD lines written
static int Held(Hold& h, uint32_t seq, int n, double ms, bool field = true)
{
	int loud = 0;
	for (int i = 0; i < n; ++i) loud += h.Frame(seq, h.running ? ms : 0.0, field) ? 1 : 0;
	return loud;
}
// n map frames of `ms` each without the mask
static int Away(MaskOut& m, double& now, int n, double ms, double box = 0.0)
{
	int loud = 0;
	for (int i = 0; i < n; ++i) { now += ms; loud += m.Frame(now, box) ? 1 : 0; }
	return loud;
}

static void Holds()
{
	{ Hold h = {}; CHECK(Held(h, 3, 3, 350, false) == 0); CHECK(h.End()); }              // the start's fog hold: quiet
	{ Hold h = {}; h.Drawn(3); CHECK(Held(h, 5, 51, 88) == 0); CHECK(h.End()); }        // a reload's hold, Huge's longest
	{ Hold h = {}; h.Drawn(5); CHECK(Held(h, 5, 1, 33) == 1); CHECK(!h.End()); }        // in play: LOUD at its first frame
	{ Hold h = {}; h.Drawn(5); const int n = Held(h, 5, 300, 33); CHECK(n >= 9 && n <= 11); }   // 10 s of it: once a second
	{   // the load is not known, before and after a server frame: in play, so LOUD at once
		Hold h = {}; CHECK(Held(h, 0, 1, 33) == 1); h.End(); h.Drawn(3); CHECK(Held(h, 0, 1, 33) == 1);
	}
	{   // the fog holds that were real faults: LOUD from 3 s on, once a second to the end. Frames and length from the logs of
		// three player reports (forks #14, #14, #69; the server gave up after each) and of test 5788 arm3
		static const struct { int frames; double ms; int loud; } kFaults[] = { { 997, 9086, 7 }, { 1406, 9725, 7 }, { 1154, 10183, 8 }, { 302, 10455, 8 } };
		for (const auto& f : kFaults)
		{
			Hold h = {};
			const int n = Held(h, 3, f.frames, f.ms / (f.frames - 1), false);
			CHECK(n == f.loud);
			CHECK(!h.End());
		}
	}
	{   // the field first, then the fog, in one load: the longer bound
		Hold h = {}; h.Drawn(3);
		CHECK(Held(h, 5, 50, 100) == 0 && Held(h, 5, 10, 100, false) == 0);
	}
	{   // a load that never gets its first server frame: LOUD past the bound, then once a second
		Hold h = {}; h.Drawn(3);
		CHECK(Held(h, 5, 101, 100) == 0);                                              // 10.0 s
		CHECK(Held(h, 5, 1, 100) == 1);
		CHECK(Held(h, 5, 50, 100) == 5);
		CHECK(!h.End());
	}
	{   // the same in short runs that end without a server frame: the load's time adds up
		Hold h = {}; h.Drawn(3);
		int loud = 0;
		for (int i = 0; i < 12; ++i) { loud += Held(h, 5, 11, 100); h.End(); }
		CHECK(loud == 3);                                                              // runs 11 (once) and 12 (at its start and 1 s on)
	}
	{   // a second load during the hold: its own 10 s
		Hold h = {}; h.Drawn(3);
		CHECK(Held(h, 5, 80, 100) == 0);
		CHECK(Held(h, 7, 80, 100) == 0);
		CHECK(Held(h, 7, 30, 100) >= 1);
		CHECK(Held(h, 9, 11, 100) >= 1);                                               // LOUD stays LOUD through a new load
	}
	{ Hold h = {}; Held(h, 3, 5, 100); h.End(); h.Drawn(3); CHECK(Held(h, 3, 1, 33) == 1); }   // a hold after the load's first frame
	{ Hold h = {}; CHECK(!h.End()); }                                                    // no run: nothing to sum up
}

static void Masks()
{
	{ MaskOut m = {}; double t = 1000; CHECK(Away(m, t, 1000, 33) == 0); CHECK(!m.Back() && m.ms == 0); }   // never stopped
	{ MaskOut m = {}; double t = 1000; m.Stop(t, false); CHECK(Away(m, t, 1, 12) == 0); CHECK(!m.Back() && !m.out && !m.loud); }   // a redraw
	{ MaskOut m = {}; double t = 1000; m.Stop(t, false); CHECK(Away(m, t, 4, 15000) == 0); }   // frames of 15 s each: a redraw's own stall
	{   // never back: once, just past the bound, however long it lasts
		MaskOut m = {}; double t = 1000; m.Stop(t, false);
		CHECK(Away(m, t, 30, 100) == 0);
		CHECK(Away(m, t, 1, 100) == 1);
		CHECK(Away(m, t, 5000, 100) == 0);
		CHECK(m.ms > 500000 && m.loud && !m.Back() && !m.out);
		m.Stop(t, false); CHECK(Away(m, t, 31, 100) == 1);                             // the next stop has its own line
	}
	{ MaskOut m = {}; double t = 1000; m.Stop(t, false); CHECK(Away(m, t, 1, 8.0 * 3600e3) == 0); CHECK(m.ms <= 1000.0); }   // a night's sleep
	{ MaskOut m = {}; double t = 1000; m.Stop(t, false); CHECK(Away(m, t, 9, 5000) == 0); CHECK(Away(m, t, 1, 5000) == 1); }   // a slow machine: 10 frames
	{ MaskOut m = {}; double t = 1000; m.Stop(t, false); CHECK(Away(m, t, 100, 500, 500) == 0); }   // an EXE box is open
	{ MaskOut m = {}; double t = 1000; m.Stop(t, true); CHECK(Away(m, t, 75, 100) == 0); CHECK(Away(m, t, 80, 100) == 1); }   // with a load
	{   // a load while it is away: the load's time, from the load on; after the LOUD line no second one
		MaskOut m = {}; double t = 1000; m.Stop(t, false);
		CHECK(Away(m, t, 25, 100) == 0); m.Load(t, false);
		CHECK(Away(m, t, 150, 100) == 0 && Away(m, t, 1, 100) == 1);
		m.Load(t, false); CHECK(Away(m, t, 500, 100) == 0);
	}
	{ MaskOut m = {}; m.Load(5, false); CHECK(!m.out); }                                 // a load before any mask was in place
	{   // a load that takes the mask away without a stop: quiet when the new map's comes, LOUD once when it never does
		MaskOut m = {}; double t = 1000; m.Load(t, true);
		CHECK(m.out && Away(m, t, 77, 100) == 0 && !m.Back() && !m.out);
		m.Load(t, true); CHECK(Away(m, t, 150, 100) == 0 && Away(m, t, 1, 100) == 1 && Away(m, t, 5000, 100) == 0);
	}
	{   // gone for 2 s, back for 30 s, again and again: LOUD once, at the third
		MaskOut m = {}; double t = 1000; int loud = 0, at = 0;
		for (int i = 1; i <= 50; ++i)
		{
			loud += m.Stop(t, false) ? 1 : 0; CHECK(Away(m, t, 20, 100) == 0);
			if (m.Back()) { loud++; at = i; }
			t += 30000;
		}
		CHECK(loud == 1 && at == 3);
		m.Load(t, true); m.Back();                                                      // a new map: counted again
		for (int i = 1; i <= 3; ++i) { m.Stop(t, false); Away(m, t, 20, 100); loud += m.Back() ? 1 : 0; t += 30000; }
		CHECK(loud == 2);
	}
	{   // gone for one frame every 5 s: LOUD once, at the tenth
		MaskOut m = {}; double t = 1000; int loud = 0, at = 0;
		for (int i = 1; i <= 50; ++i) { if (m.Stop(t, false)) { loud++; at = i; } Away(m, t, 1, 12); CHECK(!m.Back()); t += 5000; }
		CHECK(loud == 1 && at == 10);
	}
	{   // a driver's option after option, 21 s apart, 100 of them: quiet
		MaskOut m = {}; double t = 1000; int loud = 0;
		for (int i = 0; i < 100; ++i) { loud += m.Stop(t, false) ? 1 : 0; Away(m, t, 1, 130); loud += m.Back() ? 1 : 0; t += 21000; }
		CHECK(loud == 0);
	}
}

static void Bounded()
{
	Lines l = {}; int n = 0; uint32_t most = 0;
	for (int s = 0; s < 36000; ++s) { if (l.Take(1000.0 * s)) n++; if (l.skipped > most) most = l.skipped; }   // ten hours, one due a second
	CHECK(n >= 650 && n <= 660 && most == 59);
}

// ticket 5949: a module's three kinds of line
static std::vector<std::string> g_log;
static void Log(const char* fmt, ...)
{
	char b[2200]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof(b), fmt, a); va_end(a);
	g_log.push_back(b);
}
static int Count(const char* s) { int n = 0; for (const std::string& l : g_log) n += l.find(s) != std::string::npos ? 1 : 0; return n; }
#define MOD(...) do { if (m.Ordinary(Log)) Log(__VA_ARGS__); } while (0)

static void Module()
{
	{   // the ticket's case: the ordinary limit reached, then a fault: written, whole, and nothing is said of lines left out before it
		vplines::ModuleLog m = { "mod", 2000 };
		g_log.clear();
		for (int i = 0; i < 2000; ++i) MOD("mod: line %d", i);
		CHECK(g_log.size() == 2000);                                  // the limit itself is written, and not yet spoken of
		m.Loud(Log, 5.0, "mod: LOUD: a fault %d", 7);
		CHECK(g_log.size() == 2001 && g_log.back() == "mod: LOUD: a fault 7");
		for (int i = 0; i < 500; ++i) MOD("mod: line %d", i);
		CHECK(g_log.size() == 2002 && Count("2000 ordinary lines written in this process, the limit") == 1);   // said once
		m.Loud(Log, 6.0, "mod: LOUD: %s", "a second");
		CHECK(g_log.back() == "mod: LOUD: a second");
		m.End(Log);
		CHECK(Count("left out of this log by its limits: 500 ordinary lines, 0 fault lines") == 1);
		const size_t n = g_log.size(); m.End(Log); CHECK(g_log.size() == n);   // nothing new left out: no line
	}
	{   // a fault in each of 35,990 seconds: 60 lines, one that says so, one a minute with the number left out; End has the rest
		vplines::ModuleLog m = { "mod", 10 };
		g_log.clear();
		for (int s = 0; s < 35990; ++s) m.Loud(Log, 1000.0 * s, "mod: LOUD: %d", s);
		CHECK(Count("LOUD:") >= 650 && Count("LOUD:") <= 660 && Count("from now on at most one in 60 s") == 1);
		CHECK(Count("[59 fault lines of mod left out before this one]") == Count("LOUD:") - 60);
		const size_t n = g_log.size(); m.End(Log); CHECK(g_log.size() == n + 1);
		MOD("mod: an ordinary one"); CHECK(g_log.back() == "mod: an ordinary one");   // the faults do not count against it
		m.Loud(Log, 1000.0 * 36100, "mod: LOUD: later"); CHECK(g_log.back() == "mod: LOUD: later");   // End said it: not again
	}
	{   // the bound reached: a fault is left out and the caller told so; the line that the module is off for good is written at once
		vplines::ModuleLog m = { "mod", 10 };
		g_log.clear();
		for (int i = 0; i < 60; ++i) CHECK(m.Loud(Log, 1000.0 + i, "mod: LOUD: %d", i));
		CHECK(!m.Loud(Log, 1100.0, "mod: LOUD: lost") && !m.Loud(Log, 1101.0, "mod: LOUD: lost") && Count("lost") == 0);
		m.OffForGood();
		CHECK(m.Loud(Log, 1102.0, "mod: FAILED: off") && g_log.back() == "mod: FAILED: off [2 fault lines of mod left out before this one]");
		CHECK(!m.Loud(Log, 1103.0, "mod: LOUD: lost"));   // for that one line only; the minute still runs from the 60th
		CHECK(m.Loud(Log, 61059.0, "mod: LOUD: later") && g_log.back() == "mod: LOUD: later [1 fault lines of mod left out before this one]");
		CHECK(Count("from now on at most one in 60 s") == 1);
	}
	{   // reports: the first when it comes, then one a minute, outside both counts
		vplines::ModuleLog m = { "mod", 1 };
		int n = 0;
		for (int s = 10; s <= 3600; s += 10) n += m.Periodic(1000.0 * s) ? 1 : 0;
		CHECK(n == 60 && m.ordinary == 0 && m.loud.written == 0);
	}
	{   // no log: nothing is counted; a text longer than a log line is cut, not lost
		vplines::ModuleLog m = { "mod", 1 };
		CHECK(!m.Ordinary(nullptr)); m.Loud(nullptr, 1.0, "x"); m.End(nullptr);
		CHECK(m.ordinary == 0 && m.loud.written == 0);
		g_log.clear(); m.Loud(Log, 1.0, "%s", std::string(5000, 'x').c_str());
		CHECK(g_log.size() == 1 && g_log[0].size() == 2047);
	}
}

// Ticket 5961: ticks of 1 s; bad(i): tick i had trouble. The open interval holds what was not written yet.
struct Player { vplines::Interval v; double now, open; bool pending; };
struct Writes { int n, period, early, most; };
static Writes Play(Player& p, int ticks, double periodMs, bool (*bad)(int))
{
	Writes w = {};
	for (int i = 0; i < ticks; ++i)
	{
		p.now += 1000.0; p.open += 1000.0; p.pending |= bad(i);
		const char* why = p.v.Due(p.now, p.open, periodMs, p.pending ? "frame" : nullptr, false);
		if (!why) continue;
		w.n++; (strcmp(why, "period") ? w.early : w.period)++;
		if (p.open > w.most) w.most = (int)p.open;
		p.open = 0.0; p.pending = false; p.v.refused = 0;
	}
	return w;
}

static void Intervals()
{
	const auto never = [](int) { return false; };
	const auto always = [](int) { return true; };
	{ Player p = {}; const Writes w = Play(p, 100, 0, always); CHECK(w.n == 100 && w.period == 100); }   // 0: every tick, as before 5961
	{   // a quiet hour of a player: 60 writes, each of the whole minute
		Player p = {}; const Writes w = Play(p, 3600, vplines::kIntervalLogMs, never);
		CHECK(w.n == 60 && w.period == 60 && w.most == 60000 && p.open == 0.0);
	}
	{   // one long frame in a quiet stretch is written at its own tick, and the next minute counts from there
		Player p = {}; const Writes w = Play(p, 90, vplines::kIntervalLogMs, [](int i) { return i == 20; });
		CHECK(w.early == 1 && w.period == 1 && p.open == 9000.0);
	}
	{   // trouble in every second of an hour: about 60 at once, then one in 30 s; the refused ticks are counted for the next line
		Player p = {};
		CHECK(Play(p, 60, vplines::kIntervalLogMs, always).early == 60);
		const Writes w = Play(p, 3540, vplines::kIntervalLogMs, always);
		CHECK(w.n >= 116 && w.n <= 122 && w.most <= 31000);
		int refused = 0;
		while (!p.v.Due(p.now += 1000.0, p.open += 1000.0, vplines::kIntervalLogMs, "frame", false)) {}
		p.open = 0.0; p.v.refused = 0;
		while (!p.v.Due(p.now += 1000.0, p.open += 1000.0, vplines::kIntervalLogMs, "frame", false)) refused++;
		CHECK(refused > 0 && p.v.refused == (uint32_t)refused);
		p.open = 0.0; p.v.refused = 0;
		Play(p, 1800, vplines::kIntervalLogMs, never);   // a quiet half hour gives all of them back
		CHECK(Play(p, 60, 1e9, always).early == 60);
	}
	{   // a full sample buffer is written whatever the bound says
		vplines::Interval v = {}; v.used = 60.0;
		const char* w = v.Due(1000.0, 5000.0, vplines::kIntervalLogMs, nullptr, true);
		CHECK(w && !strcmp(w, "full"));
	}
}

int main()
{
	Intervals();
	Bounded();
	Module();
	Holds();
	Masks();
	if (g_bad) { printf("lk_quiet_test: %d of %d checks FAILED\n", g_bad, g_checks); return 1; }
	printf("lk_quiet_test: OK %d checks\n", g_checks);
	return 0;
}
