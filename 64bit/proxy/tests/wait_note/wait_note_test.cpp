// wait_note_test.cpp - ticket 5792: the wait note (proxy/include/vp_wait_note.h) and the report's lines
// (proxy/src/proxy_server_state.cpp). Built twice by test_wait_note.py: with the server's flags (x64) as the writer and
// with the proxy's (x86) as the reader and the unit test. SPDX-License-Identifier: GPL-3.0-or-later
//   wait_note_test unit [--expect-fail]
//   wait_note_test writer <section> <ms>     writes raises and saves as fast as it can, then ends
//   wait_note_test reader <section> <pid>    reads until the writer ends: every reading whole or "unknown", never a mix
//   wait_note_test cost                      nanoseconds per raise (information)
#include "vp_wait_note.h"
#ifdef WAIT_NOTE_LINES
#include "proxy_server_state.h"
#endif
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>

static int g_pass = 0, g_all = 0;
static void Check(const char* name, bool ok, const std::string& detail = std::string())
{
	++g_all;
	if (ok)
		++g_pass;
	else
		printf("FAIL line: %s  [%s]\n", name, detail.c_str());
}

// Names of different lengths and letters; the levels lent and the depth follow from the index, so a reading made of two
// writes is seen.
static const char* const kNames[] = {"A", "BBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB", "CcCcCcCcCcCcCcCc",
                                     "GameSave", "EEEEEEEEEEEEEEEEEEEEEEEEEEEEEEEE", "PlayerDoTurn_F", "G7"};
static const uint32_t kNamesN = sizeof(kNames) / sizeof(kNames[0]);

static void* Map(const char* name, bool create)
{
	HANDLE h = create ? CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, vpwn::kPageBytes, name)
	                  : OpenFileMappingA(FILE_MAP_READ | FILE_MAP_WRITE, FALSE, name);
	return h ? MapViewOfFile(h, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, vpwn::kPageBytes) : NULL;
}
static vpwn::Page* PageOf(void* base) { return reinterpret_cast<vpwn::Page*>(static_cast<char*>(base) + vpwn::kPageOffset); }

static int Writer(const char* section, DWORD ms)
{
	void* base = Map(section, false);
	if (!base) return 2;
	vpwn::Page* p = PageOf(base);
	vpwn::InitPage(p, GetCurrentProcessId());
	vpwn::Slot* s = &p->slot[1];
	vpwn::Thread t = {};
	unsigned long long n = 0;
	for (DWORD t0 = GetTickCount(); GetTickCount() - t0 < ms;)
		for (uint32_t k = 0; k < 5000; ++k, ++n)
		{
			const uint32_t a = (uint32_t)(n % kNamesN), b = (a + 3) % kNamesN;
			vpwn::Raise o1, o2;
			vpwn::BeginRaise(s, t, kNames[a], a + 1, a, &o1);
			vpwn::BeginRaise(s, t, kNames[b], b + 1, b, &o2);
			vpwn::Answered(s);
			vpwn::EndRaise(s, t, o2);
			vpwn::EndRaise(s, t, o1);
		}
	printf("writer: %llu nested pairs of raises in %lu ms\n", n, (unsigned long)ms);
	return 0;
}

static int Reader(const char* section, DWORD pid)
{
	void* base = Map(section, false);
	HANDLE w = OpenProcess(SYNCHRONIZE, FALSE, pid);
	if (!base || !w) return 2;
	const vpwn::Page* p = PageOf(base);
	unsigned long long whole = 0, idle = 0, unknown = 0, bad = 0;
	std::string why;
	while (WaitForSingleObject(w, 0) == WAIT_TIMEOUT)
		for (int k = 0; k < 20000; ++k)
		{
			const vpwn::Seen r = vpwn::Read(p, pid, 1);
			if (r.unknown)
			{
				++unknown;
				if (strcmp(r.unknown, "the note was being written") != 0 && strcmp(r.unknown, "this server writes no note") != 0 &&
				    strcmp(r.unknown, "the note of another server process") != 0)
				{
					++bad;
					why = r.unknown;
				}
				continue;
			}
			if (r.state == vpwn::kIdle)
			{
				++idle;
				continue;
			}
			++whole;
			const uint32_t i = r.lent - 1;
			if (i >= kNamesN || strcmp(kNames[i], r.name) != 0 || r.since != i || r.depth < 1 || r.depth > 2)
			{
				++bad;
				why = std::string("a mix: ") + r.name;
			}
		}
	printf("reader: %llu whole, %llu idle, %llu unknown, %llu wrong %s\n", whole, idle, unknown, bad, why.c_str());
	return bad || whole < 1000 ? 1 : 0;
}

static int Cost()
{
	static __declspec(align(64)) char mem[vpwn::kPageBytes];
	vpwn::Page* p = PageOf(mem);
	vpwn::InitPage(p, 7);
	vpwn::Thread t = {};
	LARGE_INTEGER f, a, b;
	QueryPerformanceFrequency(&f);
	const int n = 5000000;
	double best = 1e9;
	for (int r = 0; r < 5; ++r)
	{
		QueryPerformanceCounter(&a);
		for (int i = 0; i < n; ++i)
		{
			vpwn::Raise o;
			vpwn::BeginRaise(&p->slot[1], t, "PlayerPreAIUnitUpdate", 2, GetTickCount(), &o);  // 21 letters
			vpwn::Answered(&p->slot[1]);
			vpwn::EndRaise(&p->slot[1], t, o);
		}
		QueryPerformanceCounter(&b);
		const double ns = (double)(b.QuadPart - a.QuadPart) * 1e9 / (double)f.QuadPart / n;
		if (ns < best) best = ns;
	}
	printf("cost: %.1f ns per raise (begin, answered, end; the best of 5 runs of %d)\n", best, n);
	return 0;
}

static std::string Text(const vpwn::Seen& s)
{
	char b[300];
	_snprintf_s(b, sizeof(b), _TRUNCATE, "unknown=%s state=%u depth=%u lent=%u since=%u saving=%u name=%s", s.unknown ? s.unknown : "-",
	            s.state, s.depth, s.lent, s.since, s.saving, s.name);
	return b;
}
static bool Is(const vpwn::Seen& s, const char* unknown) { return s.unknown && strcmp(s.unknown, unknown) == 0; }

static int Unit(bool expectFail)
{
	static __declspec(align(64)) char mem[vpwn::kPageBytes];
	vpwn::Page* p = PageOf(mem);
	vpwn::Slot* s = &p->slot[1];
	Check("no memory", Is(vpwn::Read(NULL, 7, 1), "no shared memory"));
	Check("an older server: zeros", Is(vpwn::Read(p, 7, 1), "this server writes no note"));
	// half made: the pid is written last
	p->magic = vpwn::kMagic;
	p->version = vpwn::kVersion;
	Check("a page without its server's pid", Is(vpwn::Read(p, 7, 1), "the note of another server process"));
	memset(s, 0xAB, sizeof(*s));
	vpwn::InitPage(p, 7);
	vpwn::Seen r = vpwn::Read(p, 7, 1);
	Check("a new page is idle, an earlier server's slot wiped", !r.unknown && r.state == vpwn::kIdle && !r.saving && !r.name[0], Text(r));
	Check("another server's page", Is(vpwn::Read(p, 8, 1), "the note of another server process"));
	Check("pid 0 never fits", Is(vpwn::Read(p, 0, 1), "the note of another server process"));
	Check("no such channel", Is(vpwn::Read(p, 7, 3), "a channel without a note"));
	p->version = 2;
	Check("another version", Is(vpwn::Read(p, 7, 1), "another version of the note"));
	p->version = vpwn::kVersion;

	vpwn::Thread t = {};
	vpwn::Raise o1, o2, o3;
	vpwn::SetSaving(s, true);
	vpwn::BeginRaise(s, t, "GameSave", 2, 1000, &o1);
	r = vpwn::Read(p, 7, 1);
	Check("a raise inside a save", !r.unknown && r.state == vpwn::kRaising && r.depth == 1 && r.lent == 2 && r.since == 1000 &&
	                                   r.saving == 1 && !strcmp(r.name, "GameSave"), Text(r));
	Check("the other channels stay idle", vpwn::Read(p, 7, 0).state == vpwn::kIdle && vpwn::Read(p, 7, 2).state == vpwn::kIdle);
	vpwn::BeginRaise(s, t, "CityCanBuyPlot", 3, 2000, &o2);
	r = vpwn::Read(p, 7, 1);
	Check("a raise inside a raise shows the inner one", !r.unknown && r.depth == 2 && r.lent == 3 && r.since == 2000 &&
	                                                        !strcmp(r.name, "CityCanBuyPlot"), Text(r));
	vpwn::Answered(s);
	r = vpwn::Read(p, 7, 1);
	Check("answered: the lock is being taken back", !r.unknown && r.state == vpwn::kTakingBack && !strcmp(r.name, "CityCanBuyPlot"), Text(r));
	vpwn::EndRaise(s, t, o2);
	r = vpwn::Read(p, 7, 1);
	Check("the outer raise is back whole", !r.unknown && r.state == vpwn::kRaising && r.depth == 1 && r.lent == 2 && r.since == 1000 &&
	                                           !strcmp(r.name, "GameSave"), Text(r));
	vpwn::SetSaving(s, false);
	r = vpwn::Read(p, 7, 1);
	Check("the save's end leaves the raise", !r.unknown && r.state == vpwn::kRaising && !r.saving, Text(r));
	vpwn::EndRaise(s, t, o1);
	r = vpwn::Read(p, 7, 1);
	Check("the last raise's end is idle, without its name", !r.unknown && r.state == vpwn::kIdle && r.depth == 0 && !r.name[0], Text(r));

	// names
	const std::string longName(200, 'x');
	vpwn::BeginRaise(s, t, longName.c_str(), 0, 5, &o3);
	r = vpwn::Read(p, 7, 1);
	Check("a long name is cut to 63", !r.unknown && std::string(r.name) == std::string(63, 'x'), Text(r));
	vpwn::EndRaise(s, t, o3);
	vpwn::BeginRaise(s, t, NULL, 0, 5, &o3);
	Check("no name", !strcmp(vpwn::Read(p, 7, 1).name, "unnamed"));
	vpwn::EndRaise(s, t, o3);
	vpwn::BeginRaise(s, t, "bad name\n[hashes]", 0, 5, &o3);
	Check("a name with other characters is not shown", Is(vpwn::Read(p, 7, 1), "the note's name is not an event's name"));
	vpwn::EndRaise(s, t, o3);
	vpwn::BeginRaise(s, t, "GameSave", 1, 5, &o3);
	for (uint32_t i = 0; i < vpwn::kNameBytes; ++i) s->name[i] = 'n';
	Check("a name without an end", Is(vpwn::Read(p, 7, 1), "the note's name is not an event's name"));
	s->name[0] = 0;
	Check("a raise with an empty name", Is(vpwn::Read(p, 7, 1), "the note's name is not an event's name"));
	s->name[0] = 'G';
	s->name[1] = 0;

	// torn and out of range
	s->seq = s->seq + 1;
	Check("a writer that stopped in the middle", Is(vpwn::Read(p, 7, 1), "the note was being written"));
	s->seq = s->seq + 1;
	struct Case { const char* name; volatile uint32_t* w; uint32_t v; };
	const Case cs[] = {{"state 3", &s->state, 3}, {"depth 1001", &s->depth, 1001}, {"depth 0 in a raise", &s->depth, 0},
	                   {"lent 1001", &s->lent, 1001}, {"saving 2", &s->saving, 2}, {"idle with a depth", &s->state, 0}};
	for (size_t i = 0; i < sizeof(cs) / sizeof(cs[0]); ++i)
	{
		const uint32_t old = *cs[i].w;
		*cs[i].w = cs[i].v;
		Check(cs[i].name, Is(vpwn::Read(p, 7, 1), "the note holds a value out of range"));
		*cs[i].w = old;
	}
	// no slot: nothing is written, the thread's own record still balances
	vpwn::Thread t2 = {};
	vpwn::BeginRaise(NULL, t2, "X", 0, 1, &o3);
	vpwn::Answered(NULL);
	vpwn::EndRaise(NULL, t2, o3);
	vpwn::SetSaving(NULL, true);
	Check("a thread without a slot", t2.depth == 0);

#ifdef WAIT_NOTE_LINES
	using namespace ProxyServerState;
	memset(mem, 0, sizeof(mem));
	vpwn::InitPage(p, 7);
	vpwn::Thread u = {};
	vpwn::SetSaving(s, true);
	vpwn::BeginRaise(s, u, "GameSave", 2, 10000, &o1);
	Facts f;
	f.pid = 7;
	f.limitMs = 600000;
	f.channel = 0;
	f.heart = kHeartRuns;
	f.now = 10000 + 603000;
	for (uint32_t i = 0; i < vpwn::kSlots; ++i) f.note[i] = vpwn::Read(p, 7, i);
	f.haveMessages = true;
	f.server[1].kind = 1;
	f.server[1].method = "rtE:LuaRaise";
	f.game[1].kind = 1;
	f.game[1].method = "ICvGame1::Write";
	std::vector<std::string> l = Lines(f);
	std::string all;
	for (size_t i = 0; i < l.size(); ++i) all += l[i] + "\n";
	const char* const want =
	    "the wait: no message from the server for the limit of 600 s (channel ui)\n"
	    "server state: alive, no answer (pid 7; heartbeat runs)\n"
	    "server channel ui: no raise; no save\n"
	    "server channel core: raising GameEvents.GameSave for 603 s; a save was being written; 2 lock level(s) lent\n"
	    "server channel aux: no raise; no save\n"
	    "channel core: last message of the server: the call rtE:LuaRaise; of the game: the call ICvGame1::Write\n"
	    "note: these lines say where each side waited, not which side is at fault\n";
	Check("the autosave of fork #116, line for line", all == want, all);
	Check("a save was being written", Saving(f) == 1);
	f.now = 10000 + 9000000;
	l = Lines(f);
	Check("a raise much older than the limit is said to be wall time",
	      l[3].find("for 9000 s by the clock, a sleep of the computer included;") != std::string::npos, l[3]);
	f.now = 9000;
	Check("a raise from the future", Lines(f)[3].find("for an unknown time;") != std::string::npos, Lines(f)[3]);
	f.now = 5000;
	f.note[1].since = 0xFFFFF000u;  // GetTickCount turned over
	Check("the tick count's turn", Lines(f)[3].find("for 9 s;") != std::string::npos, Lines(f)[3]);
	vpwn::Answered(s);
	f.now = 11000;
	f.note[1] = vpwn::Read(p, 7, 1);
	Check("taking the lock back is not called a raise",
	      Lines(f)[3] == "server channel core: GameEvents.GameSave (raised 1 s ago) was answered, the game-core lock is being taken "
	                     "again; a save was being written; 2 lock level(s) lent", Lines(f)[3]);
	Facts old;
	old.pid = 7;
	old.heart = kHeartStill;
	for (uint32_t i = 0; i < vpwn::kSlots; ++i) old.note[i] = vpwn::Read(p, 99, i);
	l = Lines(old);
	Check("a server without a note: one line, unknown; no wait line without a limit; the heartbeat still",
	      l.size() == 3 && l[0] == "server state: alive, no answer (pid 7; heartbeat stands still)" &&
	          l[1] == "server channels: unknown (the note of another server process)", l.size() > 1 ? l[1] : "");
	Check("unknown whether a save was being written", Saving(old) == -1);
	old.note[0] = vpwn::Unknown("a");
	old.note[1] = vpwn::Seen();
	old.note[2] = vpwn::Seen();
	Check("one channel unknown: still unknown", Saving(old) == -1);
	old.note[0] = vpwn::Seen();
	Check("every channel says no", Saving(old) == 0);
	Check("spans", Span(600000) == "10 minutes" && Span(3000) == "3 seconds" && Span(90000) == "90 seconds" &&
	                   Span(60000) == "60 seconds" && Span(1000) == "1 second" && Span(200) == "1 second" && Span(120000) == "2 minutes",
	      Span(600000) + " " + Span(90000));
	Check("the player's words in a save",
	      Advice(600000, 1) == "It gave no answer for 10 minutes. The game was writing a save at that moment, so that file may be "
	                           "incomplete. To go on, load the save before it.", Advice(600000, 1));
	const std::string other = "It gave no answer for 10 minutes. To go on, load your newest save; if it does not load, take the one "
	                          "before it.";
	Check("the player's words without one, or not known", Advice(600000, 0) == other && Advice(600000, -1) == other, Advice(600000, 0));
#endif
	if (expectFail) Check("a check that must fail", false);
	printf("wait_note_test: %d/%d checks passed\n", g_pass, g_all);
	return g_pass == g_all ? 0 : 1;
}

int main(int argc, char** argv)
{
	const std::string m = argc > 1 ? argv[1] : "";
	if (m == "unit") return Unit(argc > 2 && !strcmp(argv[2], "--expect-fail"));
	if (m == "writer" && argc > 3) return Writer(argv[2], strtoul(argv[3], NULL, 10));
	if (m == "reader" && argc > 3) return Reader(argv[2], strtoul(argv[3], NULL, 10));
	if (m == "cost") return Cost();
	if (m == "pair" && argc > 3)
	{
		// the section's owner (the proxy's part): makes it, starts the writer (argv[3]) and reads beside it
		char name[64];
		_snprintf_s(name, sizeof(name), _TRUNCATE, "Local\\VpWaitNoteTest_%lu", GetCurrentProcessId());
		if (!Map(name, true)) return 2;
		std::string cmd = std::string("\"") + argv[3] + "\" writer " + name + " " + argv[2];
		STARTUPINFOA si = {sizeof(si)};
		PROCESS_INFORMATION pi = {};
		if (!CreateProcessA(NULL, &cmd[0], NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) return 3;
		const int rc = Reader(name, pi.dwProcessId);
		DWORD wc = 9;
		WaitForSingleObject(pi.hProcess, 5000);
		GetExitCodeProcess(pi.hProcess, &wc);
		return rc ? rc : (int)wc;
	}
	printf("usage: see the top of wait_note_test.cpp\n");
	return 2;
}
