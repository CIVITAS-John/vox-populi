// combat_hold_stall_test.cpp - offline tests of the combat hold's stalled-queue bound (ticket 5257, fork #49's 88 s hold),
// linked with proxy/src/proxy_combat_hold.cpp (built with VP_COMBAT_HOLD_OFFLINE: no proxy runtime). Built and run by
// test_combat_hold_stall.py with the proxy's toolchain (clang-cl -m32, VC9 headers) and once under MSVC
// /fsanitize=address (x86). Hand-written 2026-12-05. SPDX-License-Identifier: GPL-3.0-or-later
//
// A new file beside proxy/tests/combat_hold/combat_hold_test.cpp (ticket 5257's touches): the fake queue B below is that
// file's (combat-choreography.md 3.2-3.5, written from that description; nothing of the EXE is read), reduced.
//
// Cases (research/05-graphics-composition/unit-combat-server.md 16.8 and the 5257 section):
//   - fork #49's shape: five takes in one frame, the first three started and ended one after another by about 3 s, the
//     4th and 5th never started. Before 5257 the 4th waited to its outer bound, (1 + 3) x 22 s = 88 s; now the stalled-queue
//     bound drops it 22 s after the 3rd's end (25 s after the take), LOUD and named, the watchdog sink told (the bound sink
//     with kBoundStalled and 22000 ms; the plain sink with started = false); the clock wrapping in the middle;
//   - honest queues unaffected: the burst of 9 played 4.5 s apart (0 watchdog drops); a 20 s (and a 21.9 s) air fight
//     ahead with the one behind it started after it (no early drop); a started fight whose OwnerEnd is lost with two
//     unstarted holds behind it (only its own bound at 22 s from its start; no stalled-queue drop in that frame);
//   - a hold at queue position 0 keeps its 22 s outer bound, also after a long quiet time (no instant drop on a stale last
//     progress); a burst that never starts at all ends by the outer bounds as before;
//   - a fight the server skipped (a later one started) keeps its outer bound; the queue's head behind it is the one the
//     stalled-queue bound watches;
//   - 5238's gate: a hold released "not taken" never reaches the rule.
// Built with /DVP5257_OLD_API (test_combat_hold_stall.py --old-api, the failing-first run against the sources before
// 5257) the checks that name 5257's new functions are left out: the timing checks stay and fail there.
// Ticket 5778 (a standstill of the game's main thread): a step between two frames counts at most kStandstillMs against any
// bound, the waiting messages are read before a bound is judged; the same cases through the trigger stream and route S are in
// route_s_stall_test.cpp. Built with /DVP5778_OLD_API (--before-5778, the failing-first run against the sources before 5778)
// the checks and calls naming 5778's new functions are left out.
// Ticket 5798 (the server's fight clock takes at most 0.2 s a frame, proxy_fight_bounds.h): the cases above run against a server
// that draws no more (its fight clock stands): their times stay those of before 5798. New: a server that plays on slowly, one
// that has lost a fight at 60 to 0.3 frames a second, the strategic view, a load, a server that does not tell its clock, and
// the clocks alone. Built with /DVP5798_OLD_API (--before-5798, the failing-first run) what names 5798's functions is left out.
// Ticket 5819 (a leader's screen): the clocks while the server says that its fights stand, and the composite's rule for such a
// frame. /DVP5819_OLD_API (--before-5819): left out.
// Exit code 0 when every check passes, 1 otherwise; "--expect-fail" adds one check that must fail.
#ifndef VP5819_OLD_API
#include "shell_shared.h"   // ticket 5819: VPCamNoWorld
#endif
#include "proxy_combat_hold.h"
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

namespace CH = ProxyCombatHold;

namespace
{
int g_pass = 0, g_fail = 0;
bool g_verbose = false;
void Check(bool ok, const char* name, int line)
{
	if (ok)
		++g_pass;
	else
	{
		++g_fail;
		printf("FAIL line %d: %s\n", line, name);
	}
}
#define CHECK(x) Check((x), #x, __LINE__)
#ifdef VP5257_OLD_API
#define CHECK_NEW(x) ((void)0)
#else
#define CHECK_NEW(x) CHECK(x)
#endif

#ifdef VP5778_OLD_API
#define CHECK_5778(x) ((void)0)
#else
#define CHECK_5778(x) CHECK(x)
#endif

// ---- sinks -----------------------------------------------------------------------------------------------------------
std::string g_log;
int g_loud = 0;
int g_reports = 0;
void LogSink(const char* line, bool loud)
{
	g_log += line;
	g_log += "\n";
	if (loud) ++g_loud;
	if (g_verbose) printf("    log%s: %s\n", loud ? " LOUD" : "", line);
}
void ReportSink(const char*, const char*) { ++g_reports; }
bool LogHas(const char* s) { return g_log.find(s) != std::string::npos; }

int g_wdCalls = 0;
uint32_t g_wdId = 0;
DWORD g_wdAfter = 0;
bool g_wdStarted = false;
void WdSink(uint32_t id, DWORD after, bool started)
{
	++g_wdCalls;
	g_wdId = id;
	g_wdAfter = after;
	g_wdStarted = started;
}
#ifndef VP5257_OLD_API
int g_wdbCalls = 0;
uint32_t g_wdbId = 0;
DWORD g_wdbAfter = 0, g_wdbStall = 0;
int g_wdbBound = -1;
void WdBoundSink(uint32_t id, DWORD after, int bound, DWORD stalledMs)
{
	++g_wdbCalls;
	g_wdbId = id;
	g_wdbAfter = after;
	g_wdbBound = bound;
	g_wdbStall = stalledMs;
}
#endif

volatile LONG g_now = 1000;
DWORD Clock() { return (DWORD)g_now; }

// 5798: the server's fight clock as the trigger section tells it: kDead stands, kPlays takes min(gap, 0.2 s) of each frame,
// kSilent is not told (an older server).
enum { kDead, kPlays, kSilent };
int g_server = kDead;
int64_t g_us = 5000000;
int64_t FightUs() { return g_server == kSilent ? -1 : g_us; }
void Frame(DWORD ms)
{
	InterlockedExchangeAdd(&g_now, (LONG)ms);
	if (g_server == kPlays) g_us += (int64_t)(ms < 200 ? ms : 200) * 1000;
	CH::OnFrame();
}

// ---- the fake queue B (combat_hold_test.cpp's, reduced) -------------------------------------------------------------
const DWORD kHalfBytes = 1u << 20;
BYTE* g_page = NULL;   // the index at +0, the control blocks at +0x100
BYTE* g_halves[2] = {NULL, NULL};
LONG* IndexWord() { return reinterpret_cast<LONG*>(g_page); }
BYTE* Buffers() { return g_page + 0x100; }
BYTE* Q() { return Buffers() + CH::kQbStride * 1; }
CRITICAL_SECTION* QCs() { return reinterpret_cast<CRITICAL_SECTION*>(Q() + CH::kQbOffCs); }
LONG& Flip() { return *reinterpret_cast<LONG*>(Q() + CH::kQbOffFlip); }
BYTE* Half(bool write) { return Q() + (((write ? Flip() : Flip() - 1) & 1) * 0x10); }
DWORD& Begin(bool write) { return *reinterpret_cast<DWORD*>(Half(write) + CH::kHalfOffBegin); }
DWORD& End(bool write) { return *reinterpret_cast<DWORD*>(Half(write) + CH::kHalfOffEnd); }

void SetUpQueue()
{
	if (!g_halves[0])
	{
		g_halves[0] = static_cast<BYTE*>(VirtualAlloc(NULL, kHalfBytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
		g_halves[1] = static_cast<BYTE*>(VirtualAlloc(NULL, kHalfBytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
	}
	// a new page each time: a critical section is never re-initialised in place
	g_page = static_cast<BYTE*>(VirtualAlloc(NULL, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
	*IndexWord() = 1;
	InitializeCriticalSection(QCs());
	Flip() = 1;   // the write half at +0x10, the dispatch half at +0
	BYTE* w = Q() + 0x10;
	BYTE* d = Q();
	*reinterpret_cast<DWORD*>(w + 4) = *reinterpret_cast<DWORD*>(w + 8) = (DWORD)(ULONG_PTR)g_halves[1];
	*reinterpret_cast<DWORD*>(d + 4) = *reinterpret_cast<DWORD*>(d + 8) = (DWORD)(ULONG_PTR)g_halves[0];
}

CH::Target GoodTarget()
{
	CH::Target t;
	memset(&t, 0, sizeof(t));
	t.build = kVpExeBuild4390913;
	t.qbIndex = (ULONG_PTR)IndexWord();
	t.qbBuf = (ULONG_PTR)Buffers();
	return t;
}

// Appends a record to the write half under the queue's critical section (as the EXE's posters).
void Post(DWORD type, uint32_t id, DWORD unit)
{
	const DWORD size = CH::kRecSizeRun;
	EnterCriticalSection(QCs());
	BYTE* r = reinterpret_cast<BYTE*>((ULONG_PTR)End(true));
	memset(r, 0, size);
	*reinterpret_cast<DWORD*>(r) = size;
	*reinterpret_cast<DWORD*>(r + 4) = type;
	const DWORD keys[10] = {100 + unit, 200 + unit, 0, unit, 1, unit + 1, 0xFFFFFFFFu, 0, 0xFFFFFFFFu, 0};
	memcpy(r + CH::kRecOffKeys, keys, sizeof(keys));
	*reinterpret_cast<DWORD*>(r + 0x40) = 0x11;
	*reinterpret_cast<DWORD*>(r + CH::kRecOffId) = id;
	r[CH::kRecOffVisualise] = 1;
	End(true) = End(true) + size;
	LeaveCriticalSection(QCs());
}

// The fake pump (main thread): the collection keeps records whose counter is not 0, then the move.
void Pump()
{
	BYTE* d = reinterpret_cast<BYTE*>((ULONG_PTR)Begin(false));
	BYTE* end = reinterpret_cast<BYTE*>((ULONG_PTR)End(false));
	BYTE* out = d;
	for (BYTE* r = d; r < end;)
	{
		const DWORD size = *reinterpret_cast<DWORD*>(r);
		if (*reinterpret_cast<volatile LONG*>(r + CH::kRecOffHold) != 0)
		{
			if (out != r) memmove(out, r, size);
			out += size;
		}
		r += size;
	}
	End(false) = (DWORD)(ULONG_PTR)out;
	EnterCriticalSection(QCs());
	const DWORD n = End(true) - Begin(true);
	memcpy(out, reinterpret_cast<BYTE*>((ULONG_PTR)Begin(true)), n);
	End(false) = (DWORD)(ULONG_PTR)(out + n);
	End(true) = Begin(true);
	LeaveCriticalSection(QCs());
}

// The counter of id's RunCombatSim record in either half, -999 when none.
LONG CounterOf(uint32_t id)
{
	for (int h = 0; h < 2; ++h)
	{
		BYTE* lo = reinterpret_cast<BYTE*>((ULONG_PTR)Begin(h == 1));
		BYTE* hi = reinterpret_cast<BYTE*>((ULONG_PTR)End(h == 1));
		for (BYTE* r = lo; r + 8 <= hi;)
		{
			const DWORD size = *reinterpret_cast<DWORD*>(r);
			if (size < CH::kRecMin || size > (DWORD)(hi - r)) break;
			if (*reinterpret_cast<DWORD*>(r + 4) == CH::kRecTypeRun && *reinterpret_cast<uint32_t*>(r + CH::kRecOffId) == id)
				return *reinterpret_cast<volatile LONG*>(r + CH::kRecOffHold);
			r += size;
		}
	}
	return -999;
}

void Fresh(LONG now = 1000)
{
	CH::Test::Reset();
	CH::SetSinks(LogSink, ReportSink);
	CH::Test::SetClock(Clock);
	CH::SetWatchdogSink(WdSink);
	g_server = kDead;
	g_us = 5000000;
#ifndef VP5798_OLD_API
	CH::SetFightTime(FightUs);
#endif
#ifndef VP5257_OLD_API
	CH::SetWatchdogBoundSink(WdBoundSink);
	g_wdbCalls = 0;
	g_wdbId = 0;
	g_wdbAfter = g_wdbStall = 0;
	g_wdbBound = -1;
#endif
	g_wdCalls = 0;
	g_wdId = 0;
	g_wdAfter = 0;
	g_wdStarted = false;
	g_log.clear();
	g_loud = 0;
	g_reports = 0;
	g_now = now;
	SetUpQueue();
	CHECK(CH::Arm(GoodTarget()));
}

// A visualised fight posted as the EXE's handler does (0x59, then 0x5A with the next id) and the take.
void Fight(uint32_t id, DWORD unit)
{
	Post(CH::kRecTypeRun, id, unit);
	Post(0x5A, id + 1, unit);
	CH::AfterCombatCall(id);
}

// Frames of 100 ms until `ms` has passed.
void Run(DWORD ms)
{
	for (DWORD t = 0; t < ms; t += 100) Frame(100);
}
// Frames of 100 ms until the watchdog has dropped `drops` holds or `limit` ms have passed; the time it took.
DWORD RunUntilWatchdog(long drops, DWORD limit)
{
	const DWORD t0 = (DWORD)g_now;
	while (CH::Test::DropsWatchdog() < drops && (DWORD)g_now - t0 < limit) Frame(100);
	return (DWORD)g_now - t0;
}
// The server plays fight id: its start now, its OwnerEnd playMs later (frames of 100 ms), the drop in the next frame.
void Play(uint32_t id, DWORD playMs)
{
	CH::FightStarted(id);
	Run(playMs);
	CH::OwnerEnd(id, true);
	CH::OnFrame();
}

const DWORD kBound = CH::kLimitAirMs + CH::kGraceMs;   // 22 s

// ---- the cases -------------------------------------------------------------------------------------------------------
// Fork #49 (0.1b6h2, an AI turn): five visualised combats in 4 ms (146633, 146647, 146666, 146681, 146717: queue positions
// 0-4); the server played the first three one after another; 146681 never reached its fight clock. Before 5257 the hold
// dropped it after 88,000 ms by the outer bound ((1 + 3) x 22 s); with 5257, 22 s after 146666's end.
void ForkShape(LONG start)
{
	Fresh(start);
	const uint32_t ids[5] = {146633, 146647, 146666, 146681, 146717};
	for (int k = 0; k < 5; ++k) Fight(ids[k], 10 + k);
	Pump();
	CHECK(CH::Test::Held() == 5 && LogHas("queue position 3 (bound 88000 ms until the server starts it)"));
	const DWORD t0 = (DWORD)g_now;
	for (int k = 0; k < 3; ++k) Play(ids[k], 1000);   // about 1 s each: the third's end at t0 + 3 s
	CHECK(CH::Test::DropsEnd() == 3 && CH::Test::Held() == 2 && (DWORD)g_now - t0 == 3000);
	const DWORD waited = RunUntilWatchdog(1, 120000);
	const DWORD afterTake = (DWORD)g_now - t0;
	if (g_verbose) printf("    fork shape: 146681 dropped %lu ms after the 3rd end, %lu ms after its take\n",
	                      (unsigned long)waited, (unsigned long)afterTake);
	// main: 88,000 ms after the take (85 s after the end); 5257: 22 s after the end, 25 s after the take
	CHECK(waited == kBound && afterTake == 3000 + kBound);
	CHECK(CounterOf(146681) == 0 && CounterOf(146717) == 1 && CH::Test::DropsWatchdog() == 1);
	CHECK(CH::Test::DropsOuter() == 0 && g_loud == 1);
	CHECK_NEW(g_wdCalls == 0);   // the bound sink is set: the plain one is not called
	CHECK(LogHas("LOUD: combat hold: drop id 146681 by the stalled-queue bound (never started by the server; no hold "
	             "started or ended for 22000 ms) after 25000 ms (queue position 3)"));
	CHECK_NEW(CH::Test::DropsStalled() == 1);
#ifndef VP5257_OLD_API
	CHECK(g_wdbCalls == 1 && g_wdbId == 146681 && g_wdbAfter == 25000 && g_wdbBound == CH::kBoundStalled &&
	      g_wdbStall == 22000);
#endif
	// the hold alone (no route S to release the rest): the 5th is the head now, 22 s after the 4th's drop (47 s after its
	// take), well before its own outer bound (110 s)
	const DWORD waited2 = RunUntilWatchdog(2, 120000);
	CHECK(waited2 == kBound && CounterOf(146717) == 0 && CH::Test::Held() == 0 && CH::Test::DropsOuter() == 0);
	CHECK(LogHas("drop id 146717 by the stalled-queue bound (never started by the server; no hold started or ended for "
	             "22000 ms) after 47000 ms (queue position 4)"));
	CHECK_NEW(CH::Test::DropsStalled() == 2);
	char line[800];
	CH::CountersLine(line, sizeof(line));
	CHECK_NEW(strstr(line, "outer-bound drops 0, stalled-queue drops 2, not held before route S") != NULL);
	CHECK(strstr(line, "drops 5 (OwnerEnd 3, watchdog 2,") != NULL);
	CHECK(g_reports == 0 && CH::CurrentState() == CH::kActive);
}

void CaseForkShape()
{
	ForkShape(1000);
	ForkShape((LONG)0xFFFFE000u);   // the clock wraps 8 s after the takes (GetTickCount after 49.7 days)
}

// Only the plain sink (a caller that never set the bound sink): told as a fight never started.
void CasePlainSinkOnly()
{
	Fresh();
#ifndef VP5257_OLD_API
	CH::SetWatchdogBoundSink(NULL);
#endif
	Fight(901, 1);
	Fight(903, 2);
	Fight(905, 3);
	Pump();
	Play(901, 2000);
	const DWORD waited = RunUntilWatchdog(1, 60000);
	CHECK(waited == kBound && g_wdCalls == 1 && g_wdId == 903 && !g_wdStarted && g_wdAfter == 2000 + kBound);
}

// The burst of 9 (combat_hold_test.cpp CaseBurst's first part): played 4.5 s apart, nothing dropped by any bound.
void CaseHonestBurst()
{
	Fresh();
	for (uint32_t k = 0; k < 9; ++k) Fight(1001 + 2 * k, 60 + k);
	Pump();
	for (uint32_t k = 0; k < 9; ++k) Play(1001 + 2 * k, 4500);
	CHECK(CH::Test::DropsEnd() == 9 && CH::Test::DropsWatchdog() == 0 && CH::Test::Held() == 0 && g_loud == 0);
	CHECK_NEW(CH::Test::DropsStalled() == 0);
	// with a gap of 20 s between two fights of the queue (the server's own pause): still no drop
	Fresh();
	for (uint32_t k = 0; k < 3; ++k) Fight(1101 + 2 * k, 70 + k);
	Pump();
	Play(1101, 4500);
	Run(20000);   // nothing starts or ends for 20 s (under the 22 s)
	Play(1103, 4500);
	Play(1105, 4500);
	CHECK(CH::Test::DropsEnd() == 3 && CH::Test::DropsWatchdog() == 0 && g_wdCalls == 0);
}

// A 20 s air fight ahead: the one behind waits all of it and starts after its end; no early drop. Also at 21.9 s, just
// under the air fight's own bound.
void CaseAirFightAhead()
{
	const DWORD plays[2] = {20000, 21900};
	for (int p = 0; p < 2; ++p)
	{
		Fresh();
		Fight(1201, 80);
		Fight(1203, 81);
		Pump();
		Play(1201, plays[p]);
		Run(500);
		Play(1203, 4000);
		CHECK(CH::Test::DropsEnd() == 2 && CH::Test::DropsWatchdog() == 0 && CH::Test::Held() == 0 && g_wdCalls == 0);
		CHECK_NEW(CH::Test::DropsStalled() == 0);
	}
	// the one behind never starts after the air fight's end: 22 s after that end (the queue stalled), not at the take's
	// 44 s outer bound
	Fresh();
	Fight(1301, 82);
	Fight(1303, 83);
	Pump();
	Play(1301, 20000);
	const DWORD waited = RunUntilWatchdog(1, 60000);
	// 1303's outer bound is 44 s from the take; its stalled-queue bound 20 + 22 = 42 s: the stalled one, 2 s earlier
	CHECK(waited == kBound && CH::Test::DropsWatchdog() == 1 && CH::Test::Held() == 0);
	CHECK(LogHas("drop id 1303 by the stalled-queue bound (never started by the server; no hold started or ended for "
	             "22000 ms) after 42000 ms (queue position 1)"));
}

// A started fight whose OwnerEnd is lost, two unstarted holds behind it: only its own bound fires (22 s after its start);
// nothing behind it is dropped by the stalled-queue bound while it plays or in the frame its bound fires.
void CaseStartedLostAhead()
{
	Fresh();
	Fight(1401, 90);
	Fight(1403, 91);
	Fight(1405, 92);
	Pump();
	const DWORD t0 = (DWORD)g_now;
	Run(10000);
	CH::FightStarted(1401);   // started 10 s after the take; its OwnerEnd never comes
	const DWORD waited = RunUntilWatchdog(1, 60000);
	CHECK(waited == kBound && (DWORD)g_now - t0 == 10000 + kBound);
	CHECK(CH::Test::DropsWatchdog() == 1 && CH::Test::DropsOuter() == 0 && CH::Test::Held() == 2);
	CHECK(LogHas("drop id 1401 by the watchdog (started by the server, no OwnerEnd within the fight's bound) after 32000 ms"));
	CHECK(!LogHas("stalled-queue bound"));
	CHECK_NEW(CH::Test::DropsStalled() == 0);
#ifndef VP5257_OLD_API
	CHECK(g_wdbCalls == 1 && g_wdbBound == CH::kBoundStarted && g_wdbStall == 0);
#endif
	// the hold alone goes on: 1403's outer bound (44 s from the take) comes before its stalled-queue bound (32 + 22 s)
	RunUntilWatchdog(2, 60000);
	CHECK((DWORD)g_now - t0 == 2 * kBound && CH::Test::DropsOuter() == 1);
	CHECK(LogHas("drop id 1403 by the outer bound (never started by the server) after 44000 ms (queue position 1)"));
}

// Queue position 0 keeps its 22 s outer bound, also after a long quiet time since the last progress (no instant drop);
// a burst that never starts at all ends by the outer bounds as before 5257.
void CasePositionZeroAndQuiet()
{
	Fresh();
	Fight(1501, 1);
	Pump();
	Play(1501, 3000);
	Run(600000);   // ten quiet minutes
	Fight(1503, 2);
	Pump();
	const DWORD waited = RunUntilWatchdog(1, 60000);
	CHECK(waited == kBound && CH::Test::DropsOuter() == 1);
	CHECK(LogHas("drop id 1503 by the outer bound (never started by the server) after 22000 ms (queue position 0)"));
	CHECK_NEW(CH::Test::DropsStalled() == 0);
#ifndef VP5257_OLD_API
	CHECK(g_wdbCalls == 1 && g_wdbBound == CH::kBoundOuter && g_wdbStall == 0);
#endif
	// three takes, none ever started: 22 s, then 44 s (the 2nd's outer bound equals its stalled-queue bound after the
	// 1st's drop: the outer one is named), then 66 s
	Fresh();
	Fight(1601, 1);
	Fight(1603, 2);
	Fight(1605, 3);
	Pump();
	const DWORD t0 = (DWORD)g_now;
	RunUntilWatchdog(1, 60000);
	CHECK((DWORD)g_now - t0 == kBound);
	RunUntilWatchdog(2, 60000);
	CHECK((DWORD)g_now - t0 == 2 * kBound);
	RunUntilWatchdog(3, 60000);
	CHECK((DWORD)g_now - t0 == 3 * kBound && CH::Test::DropsOuter() == 3);
	CHECK_NEW(CH::Test::DropsStalled() == 0);
}

// A fight the server skipped (a later one started) keeps its outer bound, also once the queue is quiet: the server passed
// it (combat_hold_test.cpp CaseBurst's second part and route_s_test.cpp CaseBurstMiddleNeverStarted keep 110 s). The
// queue's head behind it (taken after the last started fight, never started) is the one the stalled-queue bound watches.
void CaseSkippedKeepsOuter()
{
	Fresh();
	for (uint32_t k = 0; k < 9; ++k) Fight(2001 + 2 * k, 70 + k);
	Pump();
	const DWORD t0 = (DWORD)g_now;
	for (uint32_t k = 0; k < 9; ++k)
		if (k != 4) Play(2001 + 2 * k, 4500);
	CHECK(CH::Test::DropsEnd() == 8 && CH::Test::Held() == 1);
	RunUntilWatchdog(1, 200000);
	CHECK((DWORD)g_now - t0 == 5 * kBound && CH::Test::DropsOuter() == 1);
	CHECK(LogHas("drop id 2009 by the outer bound (never started by the server) after 110000 ms (queue position 4)"));
	CHECK_NEW(CH::Test::DropsStalled() == 0);
	// four takes: the 1st played, the 2nd skipped, the 3rd played, the 4th never started
	Fresh();
	for (uint32_t k = 0; k < 4; ++k) Fight(2101 + 2 * k, 80 + k);
	Pump();
	const DWORD t1 = (DWORD)g_now;
	Play(2101, 2000);
	Play(2105, 2000);   // the 3rd: passes the 2nd
	const DWORD tEnd = (DWORD)g_now;
	CHECK(tEnd - t1 == 4000);
	RunUntilWatchdog(1, 120000);
	// the 4th (2107): 22 s after the 3rd's end (26 s after its take; its outer bound would be 88 s)
	CHECK((DWORD)g_now - tEnd == kBound && CounterOf(2107) == 0 && CounterOf(2103) == 1);
	CHECK(LogHas("drop id 2107 by the stalled-queue bound (never started by the server; no hold started or ended for "
	             "22000 ms) after 26000 ms (queue position 3)"));
	// the skipped 2nd (2103): its outer bound, 44 s after its take
	RunUntilWatchdog(2, 120000);
	CHECK((DWORD)g_now - t1 == 2 * kBound && CounterOf(2103) == 0 && CH::Test::DropsOuter() == 1);
	CHECK_NEW(CH::Test::DropsStalled() == 1);
}

// 5238's gate: a hold released "not taken" (the gate closed) is never a drop by any bound; one taken under the next
// opening is the head and its stalled-queue bound runs from the later of its take and the last progress.
void CaseGateUnchanged()
{
	Fresh();
	Fight(2201, 1);
	Fight(2203, 2);
	Pump();
	Play(2201, 2000);
	CH::SetTakeGate(false);   // a new generation, not taken yet: 2203 released, not by a bound
	CH::OnFrame();
	CHECK(CounterOf(2203) == 0 && CH::Test::ReleasedNotTaken() == 1 && CH::Test::DropsWatchdog() == 0 && g_wdCalls == 0);
	Run(30000);
	CHECK(CH::Test::DropsWatchdog() == 0 && g_wdCalls == 0);
#ifndef VP5257_OLD_API
	CHECK(g_wdbCalls == 0);
#endif
	CH::SetTakeGate(true);
	Fight(2205, 3);
	Fight(2207, 4);
	Pump();
	const DWORD t0 = (DWORD)g_now;
	Play(2205, 2000);
	RunUntilWatchdog(1, 60000);
	CHECK((DWORD)g_now - t0 == 2000 + kBound && CounterOf(2207) == 0);
	CHECK(LogHas("drop id 2207 by the stalled-queue bound (never started by the server; no hold started or ended for "
	             "22000 ms) after 24000 ms (queue position 1)"));
}

// ---- ticket 5778: a standstill of the main thread --------------------------------------------------------------------
// No frame for `ms`, then one.
void Standstill(DWORD ms)
{
	Frame(ms);
}

// A queue of three, the first one playing, 100 s without a frame: no bound (started 22 s, outer 22/44/66 s, stalled 22 s)
// fires on it, the server plays on and every fight ends by its end. Also when the clock wraps in the standstill.
void CaseStandstillBurst(LONG start)
{
	Fresh(start);
	for (uint32_t k = 0; k < 3; ++k) Fight(3001 + 2 * k, 10 + k);
	Pump();
	Run(500);
	CH::FightStarted(3001);
	Run(500);
	Standstill(100000);
	CHECK(CH::Test::Held() == 3 && CH::Test::DropsWatchdog() == 0);
	CHECK_5778(CH::Test::Standstills() == 1);
	CHECK_5778(LogHas("no frame for 100000 ms while 3 fight(s) were held"));
	Run(200);
	CH::OwnerEnd(3001, true);
	CH::OnFrame();
	Standstill(60000);   // between two fights: nothing plays, two wait
	CHECK(CH::Test::Held() == 2 && CH::Test::DropsWatchdog() == 0);
	Play(3003, 4500);
	Play(3005, 4500);
	CHECK(CH::Test::DropsEnd() == 3 && CH::Test::DropsWatchdog() == 0 && g_wdCalls == 0 && g_loud == 0);
}

// After a standstill every bound still ends a fight that is really stuck: its time goes on from the restart, the standstill
// counted as 1 s.
void CaseStandstillThenStuck()
{
	const DWORD counted = 1000;
	// started, no end: 2 s before the standstill, 1 s of it, 19 s after the restart
	Fresh();
	Fight(3101, 20);
	Pump();
	Run(500);
	CH::FightStarted(3101);
	Run(2000);
	Standstill(30000);
	DWORD waited = RunUntilWatchdog(1, 60000);
	CHECK(waited == kBound - 2000 - counted && CounterOf(3101) == 0 && CH::Test::DropsOuter() == 0);
	CHECK(LogHas("by the watchdog (started by the server, no OwnerEnd within the fight's bound) after 51500 ms"));
	CHECK_5778(LogHas(" (29000 ms of it a standstill of the main thread, not counted)"));
	// never started, position 0: the outer bound
	Fresh();
	Fight(3111, 21);
	Pump();
	Run(3000);
	Standstill(30000);
	waited = RunUntilWatchdog(1, 60000);
	CHECK(waited == kBound - 3000 - counted && CH::Test::DropsOuter() == 1);
	// never started, behind one that ended: the stalled-queue bound (22 s counted after that end)
	Fresh();
	Fight(3121, 22);
	Fight(3123, 23);
	Fight(3125, 24);
	Pump();
	Play(3121, 1000);
	Run(4000);
	Standstill(30000);
	waited = RunUntilWatchdog(1, 60000);
	CHECK(waited == kBound - 4000 - counted && CH::Test::DropsOuter() == 0 && CounterOf(3123) == 0);
	CHECK(LogHas("drop id 3123 by the stalled-queue bound (never started by the server; no hold started or ended for "
	             "22000 ms)"));
	// a standstill before the take, and one the take falls into (the game's other thread orders the fight): only the time
	// after the take can count, at most 1 s of it (5798: none of the standstill itself, so up to 1 s later than before)
	Fresh();
	Run(1000);
	Standstill(50000);
	Fight(3131, 25);
	Pump();
	waited = RunUntilWatchdog(1, 60000);
	CHECK(waited == kBound);
	Fresh();
	Run(1000);
	InterlockedExchangeAdd(&g_now, 40000);
	Fight(3141, 26);
	Standstill(300);
	waited = RunUntilWatchdog(1, 60000);
#ifdef VP5798_OLD_API
	CHECK(waited == kBound - 300);
#else
	CHECK(waited == kBound);
#endif
	Fresh();
	Run(1000);
	InterlockedExchangeAdd(&g_now, 40000);
	Fight(3151, 27);
	Standstill(30000);
	CHECK(CH::Test::Held() == 1);
	waited = RunUntilWatchdog(1, 60000);
#ifdef VP5798_OLD_API
	CHECK(waited == kBound - counted);
#else
	CHECK(waited == kBound);
#endif
}

// Slow frames are not a standstill: at 1 s a frame the bound takes its 22 s; slower ones count 1 s each, so the hold still ends.
void CaseSlowFrames()
{
	const DWORD step[2] = {1000, 3000};
	for (int p = 0; p < 2; ++p)
	{
		Fresh();
		Run(100);
		Fight(3201, 30);
		Pump();
		CH::FightStarted(3201);
		int frames = 0;
		while (CH::Test::DropsWatchdog() == 0 && frames < 1000)
		{
			Standstill(step[p]);
			++frames;
		}
		CHECK(CH::Test::DropsWatchdog() == 1);
		if (p == 0) CHECK(frames == 22);
		CHECK_5778(frames == 22);
		// a healthy server on such a machine: two fights of 20 frames each (at 3 s a frame 60 s by the wall clock) play to
		// their ends, the second one's start waiting for the first one's end
		Fresh();
		Run(100);
		Fight(3211, 31);
		Fight(3213, 32);
		Pump();
		for (uint32_t id = 3211; id <= 3213; id += 2)
		{
			CH::FightStarted(id);
			for (int f = 0; f < 20; ++f) Standstill(step[p]);
			CH::OwnerEnd(id, true);
			CH::OnFrame();
		}
		CHECK(CH::Test::DropsEnd() == 2 && CH::Test::DropsWatchdog() == 0 && g_loud == 0);
	}
}

#ifndef VP5778_OLD_API
// The reader of the waiting messages: called only in a frame where a bound is due, before it is judged, without the table's
// lock; an end or a start it brings is taken into account at once.
int g_reads = 0;
uint32_t g_readEnd = 0, g_readStart = 0;
void Reader()
{
	++g_reads;
	if (g_readStart) CH::FightStarted(g_readStart);
	if (g_readEnd) CH::OwnerEnd(g_readEnd, true);
}
void CaseReadBeforeJudged()
{
	Fresh();
	CH::SetEndsReader(Reader);
	g_reads = 0;
	g_readStart = 0;
	g_readEnd = 3301;
	Fight(3301, 40);
	Pump();
	CH::FightStarted(3301);
	Run(kBound - 100);
	CHECK(g_reads == 0 && CH::Test::Held() == 1);
	Run(100);   // due in this frame: the waiting end is read first
	CHECK(g_reads == 1 && CH::Test::Held() == 0 && CH::Test::DropsEnd() == 1 && CH::Test::DropsWatchdog() == 0 && g_wdbCalls == 0);
	// a waiting start: the fight's own bound from now, no drop by the outer one
	g_readEnd = 0;
	g_readStart = 3303;
	Fight(3303, 41);
	Pump();
	Run(kBound);
	CHECK(g_reads == 2 && CH::Test::Held() == 1 && CH::Test::DropsWatchdog() == 0);
	// nothing waits: the drop in the frame in which it is due, as without a reader
	g_readStart = 0;
	const DWORD waited = RunUntilWatchdog(1, 60000);
	CHECK(waited == kBound && g_reads == 3 && CH::Test::Held() == 0 && g_wdbCalls == 1);
	CH::SetEndsReader(NULL);
}
#endif

// ---- ticket 5798: the server's fight clock takes at most 0.2 s a frame ------------------------------------------------
// The time (ms) and the frames until the watchdog drops a started fight that never ends, `gap` ms a frame.
DWORD UntilDropped(int server, DWORD gap, int* frames)
{
	Fresh();
	g_server = server;
	Run(100);
	Fight(3401, 50);
	Pump();
	CH::FightStarted(3401);
	const DWORD t0 = (DWORD)g_now;
	*frames = 0;
	while (CH::Test::DropsWatchdog() == 0 && *frames < 5000)
	{
		Frame(gap);
		++*frames;
	}
	CHECK(CH::Test::DropsWatchdog() == 1 && CounterOf(3401) == 0);
	return (DWORD)g_now - t0;
}

// A healthy server on a slow machine: every fight ends by its own end. `secs` of the fight's own time each, `n` queued.
void CaseSlowHealthy(DWORD gap, double secs, int n)
{
	Fresh();
	g_server = kPlays;
	Run(100);
	for (int k = 0; k < n; ++k) Fight(3501 + 2 * k, 51 + k);
	Pump();
	const int frames = (int)(secs * 1000 / (gap < 200 ? gap : 200) + 0.5);
	for (int k = 0; k < n; ++k)
	{
		CH::FightStarted(3501 + 2 * k);
		for (int f = 0; f < frames; ++f) Frame(gap);
		CHECK(CH::Test::Held() == n - k);
		CH::OwnerEnd(3501 + 2 * k, true);
		Frame(gap);
	}
	CHECK(CH::Test::DropsEnd() == n && CH::Test::DropsWatchdog() == 0 && CH::Test::Held() == 0 && g_wdCalls == 0);
}

void CaseSlowServer()
{
	CaseSlowHealthy(1000, 5.0, 1);    // 1 frame a second: 25 s on the wall
	CaseSlowHealthy(1000, 12.0, 1);   // ... the 12 s limit: 60 s
	CaseSlowHealthy(1000, 5.0, 3);    // ... three in a queue: the last one starts 52 s after its take
	CaseSlowHealthy(500, 20.0, 1);    // 2 frames a second, an air fight's limit: 50 s
	CaseSlowHealthy(3000, 5.0, 2);    // 3 s a frame
	CaseSlowHealthy(17, 20.0, 1);
	// a server that plays on but has lost the fight (frames a second: 60, 5, 3, 2, 1, 0.33)
	const DWORD gap[6] = {17, 200, 333, 500, 1000, 3000};
	const DWORD live[6] = {22000, 22000, 36600, 55000, 70000, 210000};
	const DWORD dead[6] = {22000, 22000, 22000, 22000, 22000, 66000};   // one that draws no more: as before 5798
	for (int i = 0; i < 6; ++i)
	{
		int nl = 0, nd = 0;
		const DWORD l = UntilDropped(kPlays, gap[i], &nl), d = UntilDropped(kDead, gap[i], &nd);
		printf("5798: a frame of %lu ms: a lost fight is let go after %lu ms (%d frames), a dead server's after %lu ms (%d)\n",
		       (unsigned long)gap[i], (unsigned long)l, nl, (unsigned long)d, nd);
		CHECK(l >= live[i] && l < live[i] + 2 * gap[i]);
		CHECK(d >= dead[i] && d < dead[i] + 2 * gap[i]);
	}
}

// The EXE's frames pass and the server's clock stands: the strategic view with a server from before 5806, or one that hangs
// there (5806's server closes the view's frames and plays on: route_s_stall_test.cpp, CaseStrategicView). As before 5798:
// 22 s, one that waits behind another 22 s after the last sign of life.
void CaseHiddenMap()
{
	Fresh();
	g_server = kPlays;
	Run(200);   // its clock is known
	Fight(3601, 52);
	Fight(3603, 53);
	Pump();
	CH::FightStarted(3601);
	Run(5000);
	g_server = kDead;   // 60 s without a server frame
	Run(16900);
	CHECK(CH::Test::Held() == 2);
	Run(100);
	CHECK(CH::Test::Held() == 1 && CH::Test::DropsWatchdog() == 1 && CounterOf(3601) == 0);
	Run(21900);
	CHECK(CH::Test::Held() == 1);
	Run(100);
	CHECK(CH::Test::Held() == 0 && CH::Test::DropsWatchdog() == 2);
	// one that waits behind a fight that ended
	Fresh();
	g_server = kPlays;
	Fight(3611, 54);
	Fight(3613, 55);
	Pump();
	Play(3611, 2000);
	g_server = kDead;
	Run(21900);
	CHECK(CH::Test::Held() == 1);
	Run(100);
	CHECK(CH::Test::Held() == 0 && CH::Test::DropsWatchdog() == 1 && LogHas("drop id 3613 by the stalled-queue bound"));
#ifndef VP5798_OLD_API
	// 10 s, then back on the map: 19 s of the fight still fit
	Fresh();
	g_server = kPlays;
	Fight(3621, 56);
	Pump();
	CH::FightStarted(3621);
	Run(1000);
	g_server = kDead;
	Run(10000);
	g_server = kPlays;
	Run(19000);
	CHECK(CH::Test::Held() == 1);
	CH::OwnerEnd(3621, true);
	Frame(100);
	CHECK(CH::Test::DropsEnd() == 1 && CH::Test::DropsWatchdog() == 0);
#endif
}

// A server that does not tell its clock (an older one): min(gap, 0.2 s) of our own frames, 70 s at the latest.
void CaseSilentServer()
{
	int n = 0;
	const DWORD fast = UntilDropped(kSilent, 100, &n), slow = UntilDropped(kSilent, 1000, &n);
	CHECK(fast == 22000 && slow == 70000);
}

#ifndef VP5798_OLD_API
// The clocks alone: the wrap of the milliseconds, a load (the server's clock starts again at 0), a mark inside a gap.
void CaseClocks()
{
	ProxyFightBounds::Clocks c;
	c.Reset();
	c.run = c.moved = 0xFFFFF000u;
	c.fight = 0xFFFFFF00u;
	DWORD now = 0xFFFFE000u;
	int64_t us = 7;
	c.Tick(now, us);
	const ProxyFightBounds::Mark m = c.At(now);
	for (int i = 0; i < 219; ++i) c.Tick(now += 100, us += 100000);
	CHECK(c.FightSince(m) == 21900 && c.RunSince(m) == 21900 && c.StillSince(m) == 0 && !c.Past(m));
	c.Tick(now += 100, us += 100000);
	CHECK(c.Past(m) && !c.Past(m, 2));
	// a load: 41 frames without the server, its clock from 0 again; nothing jumps, and the count goes on from the new one
	const DWORD fight = c.fight;
	for (int i = 0; i < 41; ++i) c.Tick(now += 16, i < 20 ? us : -1);
	const ProxyFightBounds::Mark k = c.At(now);
	c.Tick(now += 16, 0);
	CHECK(c.told && c.StillSince(k) <= 16 && c.fight - fight <= 22 * 16);
	c.Tick(now += 16, 16000);
	CHECK(c.StillSince(k) == 0 && c.FightSince(k) == 16);
	// a lower value without a silent frame between
	c.Tick(now += 16, 5);
	CHECK(c.FightSince(k) == 16 && c.StillSince(k) <= 16);
	// less than a millisecond a frame adds up
	const ProxyFightBounds::Mark p = c.At(now);
	for (int i = 1; i <= 100; ++i) c.Tick(now += 1, 5 + i * 250);
	CHECK(c.FightSince(p) == 25);
	// a mark 30 s into a gap of 40 s is charged nothing of it
	const ProxyFightBounds::Mark q = c.At(now + 30000);
	c.Tick(now += 40000, 5 + 100 * 250);
	CHECK(c.RunSince(q) == 0 && c.FightSince(q) == 0);
}
#endif

#ifndef VP5819_OLD_API
// Ticket 5819: the clocks while the server says that its fights stand, over the wrap of the milliseconds.
void CaseClocksStand()
{
	ProxyFightBounds::Clocks c;
	c.Reset();
	DWORD now = 0xFFFFF000u;
	int64_t us = 1000, stood = 500000;   // a stand of before the first Tick says nothing about now
	c.Tick(now, us, stood);
	const ProxyFightBounds::Mark m = c.At(now);
	for (int i = 0; i < 10; ++i) c.Tick(now += 100, us, stood);
	CHECK(c.StillSince(m) == 1000 && c.RunSince(m) == 1000);
	for (int i = 0; i < 6000; ++i) c.Tick(now += 100, us, stood += 100000);   // 10 min
	CHECK(c.StillSince(m) == 0 && c.RunSince(m) == 1000 && c.FightSince(m) == 0 && !c.Past(m));
	// a frame in which the word does not move yet (the server's frame was late), then the word stops for good
	for (int i = 0; i < 9; ++i) c.Tick(now += 100, us, stood);
	CHECK(c.RunSince(m) == 1000);
	for (int i = 0; i < 221; ++i) c.Tick(now += 100, us, stood);
	CHECK(c.Past(m) && c.StillSince(m) == 22100);
	// the fight moves in the same frame as the word, and right after a stand: counted
	ProxyFightBounds::Clocks d;
	d.Reset();
	d.Tick(now, us, stood);
	const ProxyFightBounds::Mark k = d.At(now);
	d.Tick(now += 100, us += 100000, stood += 100000);
	CHECK(d.FightSince(k) == 100 && d.RunSince(k) == 100);
	d.Tick(now += 100, us, stood += 100000);
	d.Tick(now += 100, us += 100000, stood);
	CHECK(d.FightSince(k) == 200 && d.RunSince(k) == 200);
	// a new generation: both start again at 0
	d.Tick(now += 100, us, stood += 100000);
	d.Tick(now += 100, 0, 0);
	const ProxyFightBounds::Mark n = d.At(now);
	for (int i = 0; i < 20; ++i) d.Tick(now += 100, 0, 0);
	CHECK(d.StillSince(n) >= 1000 && d.StillSince(n) <= 2000);
	for (int i = 0; i < 20; ++i) d.Tick(now += 100, 0, 0);
	CHECK(d.StillSince(n) >= 3000);
}

// VPCamNoWorld, the composite's rule, for every combination: only the map's own camera, the hook on since the Present before,
// and not one world update. A minimised or covered window presents without a camera (not OK), a refused hook is never on.
void CaseNoWorld()
{
	int yes = 0;
	for (uint32_t st = 0; st < 16; ++st)
		for (int k = 0; k < 8; ++k) yes += VPCamNoWorld(st, (k & 1) != 0, (k & 2) != 0, 41 + (k >> 2), 41) ? 1 : 0;
	CHECK(yes == 1 && VPCamNoWorld(VPCAM_OK, true, true, 41, 41));
	CHECK(!VPCamNoWorld(VPCAM_NOT_MAP, true, true, 41, 41) && !VPCamNoWorld(VPCAM_OK, false, true, 41, 41));
}
#endif
}  // namespace

int main(int argc, char** argv)
{
	bool expectFail = false;
	for (int i = 1; i < argc; ++i)
	{
		if (strcmp(argv[i], "-v") == 0) g_verbose = true;
		if (strcmp(argv[i], "--expect-fail") == 0) expectFail = true;
	}
	setvbuf(stdout, NULL, _IONBF, 0);
	CaseForkShape();
	CasePlainSinkOnly();
	CaseHonestBurst();
	CaseAirFightAhead();
	CaseStartedLostAhead();
	CasePositionZeroAndQuiet();
	CaseSkippedKeepsOuter();
	CaseGateUnchanged();
	CaseStandstillBurst(1000);
	CaseStandstillBurst((LONG)0xFFFF0000u);   // the clock wraps in the standstill
	CaseStandstillThenStuck();
	CaseSlowFrames();
#ifndef VP5778_OLD_API
	CaseReadBeforeJudged();
#endif
	CaseSlowServer();   // ticket 5798
	CaseHiddenMap();
	CaseSilentServer();
#ifndef VP5798_OLD_API
	CaseClocks();
#endif
#ifndef VP5819_OLD_API
	CaseClocksStand();
	CaseNoWorld();
#endif
	if (expectFail) CHECK(!"the runner's negative test: this check must fail");
	printf("combat_hold_stall_test: %d/%d checks passed\n", g_pass, g_pass + g_fail);
	return g_fail ? 1 : 0;
}
