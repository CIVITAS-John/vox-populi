// proxy_core_wake.cpp - the watches for a lost wake-up of the EXE's game-core thread (tickets 5811, 5937). See
// proxy_core_wake.h.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "proxy_core_wake.h"
#include "proxy_thread_stop.h"
#include <stdio.h>

namespace ProxyCoreWake
{
namespace
{
enum
{
	kUndecided = 0,
	kOn = 1,
	kOff = 2
};
Env g_env = {NULL, NULL, NULL, NULL, NULL, NULL};
volatile LONG g_state = kUndecided;  // decided by the first frame

// Written by the game-core thread.
volatile LONG g_begun = 0;   // Updates begun
volatile LONG g_ended = 0;   // Updates ended
volatile LONG g_running = 0;  // an Update runs (a flag, not begun - ended: an end missed once must not blind the watch)
volatile LONG g_tid = 0;     // the thread of the last Update
volatile LONG g_handleOf = 0;  // the thread whose handle was made (0: make one at the next Update)
LONG g_gameBegun = 0;        // g_begun and g_wakes when this game's thread began (the game-core thread; Stop reads them)
LONG g_gameWakes = 0;
LONG g_gamesSaid = 0;
volatile LONG g_lastAt = 0;  // the clock at the last begin or end
// A new handle on its way from the game-core thread to the main thread, which alone uses and closes the one in use.
HANDLE volatile g_handed = NULL;

// The main thread's own.
HANDLE g_thread = NULL;
bool g_standing = false;  // pending in every frame since g_first, with g_seen Updates begun and ended
DWORD g_stood = 0;        // the time that counts since then, or since the last attempt
DWORD g_before = 0;       // the frame before
DWORD g_first = 0;        // the frame the standstill was first seen
LONG g_seenBegun = 0, g_seenEnded = 0;
volatile LONG g_lookedAt = 0;     // attempts
volatile LONG g_wakes = 0;        // attempts that found the thread suspended
volatile LONG g_pendingSeen = 0;  // the last frame's answer, for the report
volatile LONG g_frameTid = 0;     // the thread of the frames
volatile LONG g_stopped = 0;      // Stop has run

void Say(bool loud, const char* line)
{
	if (g_env.log) g_env.log(line, loud);
}

HANDLE Take(HANDLE volatile* from)
{
	return InterlockedExchangePointer(reinterpret_cast<PVOID volatile*>(from), NULL);
}

// ---- the watch of the EXE's stop at a game's end (ticket 5937) --------------------------------------------------------
// The part of the EXE's thread object that is read (game-core-thread.md section 1; the same in both known builds).
const size_t kObjectSize = 0x44;
const size_t kStarted = 0x04, kStopRequested = 0x07, kTid = 0x30, kSuspend = 0x34, kThread = 0x38, kPending = 0x40;
const DWORD kDetachMs = 2000;  // the unload waits so long at most for the watch to leave the image

HANDLE volatile g_endHanded = NULL;   // the watch's own handle of a new game-core thread, on its way to the main thread
const BYTE* volatile g_endObject = NULL;  // that thread's object (set before g_endHanded), NULL: not found
volatile LONG g_reports = 0;          // error reports being written
volatile LONG g_endWakes = 0;
bool g_endGivenUp = false;            // a watch did not run in Start's time: this process makes no other (main thread)
struct EndWatch
{
	ProxyThreadStop::Worker worker;
	HANDLE thread;       // the game-core thread
	DWORD tid;
	const BYTE* object;
} g_end;                 // written by the main thread while no worker runs

DWORD Dw(const BYTE* o, size_t at)
{
	return *reinterpret_cast<const DWORD*>(o + at);
}

bool ReadObject(const BYTE* at, BYTE* out)
{
	SIZE_T n = 0;
	return ReadProcessMemory(GetCurrentProcess(), at, out, kObjectSize, &n) && n == kObjectSize;
}

// On the game-core thread: its object, the value of one of its TLS slots. Nothing else has its id and its handle there.
const BYTE* FindObject()
{
	const DWORD err = GetLastError(), tid = GetCurrentThreadId();
	const BYTE* found = NULL;
	for (DWORD i = 0; i < TLS_MINIMUM_AVAILABLE + 1024 && !found; ++i)
	{
		const BYTE* p = static_cast<const BYTE*>(TlsGetValue(i));
		__declspec(align(4)) BYTE o[kObjectSize];
		if (reinterpret_cast<ULONG_PTR>(p) < 0x10000 || (reinterpret_cast<ULONG_PTR>(p) & 3) || !ReadObject(p, o)) continue;
		if (Dw(o, kTid) == tid && o[kStarted] == 1 && o[kStopRequested] == 0 &&
		    GetThreadId(reinterpret_cast<HANDLE>(static_cast<ULONG_PTR>(Dw(o, kThread)))) == tid)
			found = p;
	}
	SetLastError(err);
	return found;
}

// The watch's thread. It writes no line and takes no lock of any kind (no log, no heap, no CRT): the unload may have to
// leave it suspended where it stands. What it did is in g_found; the main thread says it (EndSay).
struct Found
{
	DWORD before;           // the suspend count
	DWORD ms;               // from the resume to the thread's end
	LONG pending;
	BYTE suspend;
} g_found;
volatile LONG g_foundState = 0;  // 0 nothing, 1 resumed, 2 resumed and the thread has ended

DWORD WINAPI EndMain(LPVOID)
{
	EndWatch& e = g_end;
	const HANDLE wait[2] = {e.worker.stop, e.thread};
	bool seen = false;
	DWORD at = 0;
	for (;;)
	{
		const DWORD w = WaitForMultipleObjects(2, wait, FALSE, kStuckMs);
		if (w != WAIT_TIMEOUT)  // the unload, or the game-core thread has ended
		{
			if (w == WAIT_OBJECT_0 + 1 && g_foundState == 1)
			{
				g_found.ms = GetTickCount() - at;
				InterlockedExchange(&g_foundState, 2);
			}
			break;
		}
		__declspec(align(4)) BYTE o[kObjectSize];
		if (g_reports || (g_env.busy && g_env.busy()) || !ReadObject(e.object, o) || Dw(o, kTid) != e.tid || !o[kStopRequested])
		{
			seen = false;
			continue;
		}
		if (!seen)
		{
			seen = true;
			continue;
		}
		const DWORD t = GetTickCount();
		const DWORD before = g_env.resume(e.thread);
		if (before == 0 || before == static_cast<DWORD>(-1) || g_foundState) continue;
		at = t;
		g_found.before = before;
		g_found.pending = static_cast<LONG>(Dw(o, kPending));
		g_found.suspend = o[kSuspend];
		InterlockedIncrement(&g_endWakes);
		InterlockedExchange(&g_foundState, 1);
	}
	ProxyThreadStop::Leave(e.worker);
}

// The main thread, which is out of the EXE's stop when it comes here: one LOUD line for one stop.
void EndSay()
{
	const LONG state = g_foundState;
	if (!state) return;
	InterlockedExchange(&g_foundState, 0);
	// The three ways to sleep through the stop, as far as the bytes tell (section 8.4).
	const char* way = g_found.suspend ? "way 3: a step began just before the stop and the thread suspended itself after it"
	                  : g_found.pending > 0 ? "way 1: the game's last request had been lost, so the stop made no resume"
	                                        : "way 2: the stop's own resume came before the thread's suspend";
	char line[600], end[60] = "";
	if (state == 2) _snprintf_s(end, sizeof(end), _TRUNCATE, "it ended %lu ms later and ", g_found.ms);
	_snprintf_s(line, sizeof(line), _TRUNCATE, "core wake: LOUD: a lost wake-up at a game's end: the EXE waited for its "
	            "game-core thread %lu to end and the thread was suspended (count %lu, suspend byte %u, pending %ld; %s); it was "
	            "resumed, %sthe EXE went on (K86, a fault of the stock EXE; ticket 5937)", g_end.tid, g_found.before,
	            g_found.suspend, g_found.pending, way, end);
	Say(true, line);
}

void EndLine(const char* line)
{
	Say(true, line);
}

void EndStop(bool loaderLock)
{
	const ProxyThreadStop::Result r =
	    ProxyThreadStop::Stop(g_end.worker, loaderLock, kDetachMs, "game's end watch", &EndLine, NULL);
	// A thread left behind keeps its handle: it may still use it.
	if (g_end.thread && r != ProxyThreadStop::kPinned && r != ProxyThreadStop::kParked)
	{
		CloseHandle(g_end.thread);
		g_end.thread = NULL;
	}
	EndSay();
}

// The main thread, at the first frame after a new game-core thread's first Update.
void EndStart()
{
	const HANDLE h = Take(&g_endHanded);
	if (!h) return;
	if (g_endGivenUp)  // said once; no frame waits a second time
	{
		CloseHandle(h);
		return;
	}
	EndStop(false);  // the game before: its thread has ended and the watch with it
	const char* why = NULL;
	if (g_end.thread)
		why = "the watch of the game before still runs";
	else if (!g_endObject)
		why = "the EXE's thread object was not found";
	else
	{
		g_end.thread = h;
		g_end.tid = static_cast<DWORD>(g_handleOf);  // written before the handle was handed over
		g_end.object = g_endObject;
		if (ProxyThreadStop::Start(g_end.worker, &EndMain, NULL))
		{
			// Start has waited until the thread runs, 1 s at most (once per process, tickets 5937 and 5951).
			if (g_end.worker.started) return;
			// It leaves as soon as it runs, without a look (EndMain tests the stop first); its handle stays open for that.
			g_endGivenUp = true;
			SetEvent(g_end.worker.stop);
			Say(false, "core wake: the EXE's stop at a game's end is not watched in this process: the watch's thread did not run "
			           "in time after its start (ticket 5937)");
			return;
		}
		g_end.thread = NULL;
		why = "no thread could be made";
	}
	CloseHandle(h);
	char line[200];
	_snprintf_s(line, sizeof(line), _TRUNCATE, "core wake: the EXE's stop at the game's end is not watched: %s (ticket 5937)", why);
	Say(false, line);
}

void CloseHanded()
{
	if (const HANDLE h = Take(&g_handed)) CloseHandle(h);
	if (const HANDLE h = Take(&g_endHanded)) CloseHandle(h);
}

void Decide()
{
	const char* why = g_env.refuse ? g_env.refuse() : NULL;
	char line[400];
	if (why)
	{
		g_state = kOff;
		_snprintf_s(line, sizeof(line), _TRUNCATE, "core wake: off: %s; a lost wake-up of the EXE's game-core thread "
		            "(K86) stays as in the stock game", why);
	}
	else
	{
		g_state = kOn;
		_snprintf_s(line, sizeof(line), _TRUNCATE, "core wake: on: an update that stays pending for %lu ms while the EXE's "
		            "game-core thread is suspended is a lost wake-up (K86): the thread is resumed (ticket 5811)", kStuckMs);
	}
	Say(false, line);
}

// The closing line of one game: its thread, its Updates and the count, also when it is 0 (a live run shows the watch ran).
void SayGame(const char* why)
{
	if (!g_tid || ++g_gamesSaid > kSaidEach) return;
	char line[300];
	_snprintf_s(line, sizeof(line), _TRUNCATE, "core wake: %s: the EXE's game-core thread %ld ran %ld Updates; lost wake-ups "
	            "repaired %ld; watch %s", why, g_tid, g_begun - g_gameBegun, g_wakes - g_gameWakes,
	            g_state == kOn ? "on" : g_state == kOff ? "off" : "not started (no frame)");
	Say(false, line);
}

void Look(DWORD now)
{
	if (WaitForSingleObject(g_thread, 0) == WAIT_OBJECT_0)
	{
		// This thread has ended: its handle goes, and the next Update's thread makes a new one whatever its id.
		CloseHandle(g_thread);
		g_thread = NULL;
		InterlockedExchange(&g_handleOf, 0);
		return;
	}
	++g_lookedAt;
	const LONG begun = g_begun, ended = g_ended;  // before it runs on
	const DWORD before = g_env.resume(g_thread);
	if (before == 0 || before == static_cast<DWORD>(-1)) return;  // it runs: the call did nothing
	const LONG n = InterlockedIncrement(&g_wakes);
	if (n > kSaidEach && n % 100 != 0) return;
	char line[500];
	_snprintf_s(line, sizeof(line), _TRUNCATE, "core wake: LOUD: lost wake-up number %ld of the EXE's game-core thread %ld: "
	            "an update was pending for %lu ms and the thread was suspended (count %lu, Updates begun %ld, ended %ld); it "
	            "was resumed and the game goes on (K86, a fault of the stock EXE; ticket 5811)%s", n, g_tid, now - g_first,
	            before, begun, ended, n == kSaidEach ? "; further ones: every 100th has a line" : "");
	Say(true, line);
}
}  // namespace

void SetEnv(const Env& e)
{
	g_env = e;
}

void OnUpdateBegin()
{
	const LONG tid = static_cast<LONG>(GetCurrentThreadId());
	if (tid != g_handleOf && g_state != kOff && !g_stopped)
	{
		// The first Update of this thread (a load of the proxy, a new game): a handle for the main thread.
		HANDLE h = NULL;
		if (DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &h,
		                    THREAD_SUSPEND_RESUME | SYNCHRONIZE, FALSE, 0))
		{
			const HANDLE old = InterlockedExchangePointer(reinterpret_cast<PVOID volatile*>(&g_handed), h);
			if (old) CloseHandle(old);
			InterlockedExchange(&g_handleOf, tid);
			// The watch of the game's end has a handle of its own: this one goes with the shutdown.
			HANDLE own = NULL;
			if (DuplicateHandle(GetCurrentProcess(), h, GetCurrentProcess(), &own, 0, FALSE, DUPLICATE_SAME_ACCESS))
			{
				if (const HANDLE last = Take(&g_endHanded)) CloseHandle(last);
				g_endObject = FindObject();
				InterlockedExchangePointer(reinterpret_cast<PVOID volatile*>(&g_endHanded), own);
			}
		}
	}
	if (tid != g_tid)
	{
		if (g_state != kOff) SayGame("the game before has ended");
		g_tid = tid;
		g_gameBegun = g_begun;
		g_gameWakes = g_wakes;
	}
	if (g_env.now) g_lastAt = static_cast<LONG>(g_env.now());
	InterlockedExchange(&g_running, 1);
	InterlockedIncrement(&g_begun);
}

void OnUpdateEnd()
{
	if (g_env.now) g_lastAt = static_cast<LONG>(g_env.now());
	InterlockedIncrement(&g_ended);
	InterlockedExchange(&g_running, 0);
}

void OnFrame()
{
	if (g_state != kOn || g_stopped)
	{
		if (g_state == kOff || g_stopped || !g_env.pending || !g_env.now || !g_env.resume) return;
		g_frameTid = static_cast<LONG>(GetCurrentThreadId());
		Decide();
		if (g_state != kOn)
		{
			CloseHanded();
			return;
		}
	}
	if (g_endHanded) EndStart();
	if (!g_env.pending())
	{
		g_standing = false;
		g_pendingSeen = 0;
		return;
	}
	g_pendingSeen = 1;
	const LONG ended = g_ended, begun = g_begun;
	const DWORD now = g_env.now();
	if (!g_standing || begun != g_seenBegun || ended != g_seenEnded || g_running)
	{
		// The first frame of a standstill, or an Update runs or has run: from here again.
		g_standing = true;
		g_stood = 0;
		g_before = g_first = now;
		g_seenBegun = begun;
		g_seenEnded = ended;
		return;
	}
	const DWORD frame = now - g_before;
	g_before = now;
	g_stood += frame < kFrameMs ? frame : kFrameMs;
	if (g_stood < kStuckMs) return;
	g_stood = 0;
	if (const HANDLE h = Take(&g_handed))
	{
		if (g_thread) CloseHandle(g_thread);
		g_thread = h;
	}
	if (g_thread) Look(now);
}

LONG Wakes()
{
	return g_wakes;
}

void StatusLine(char* out, size_t cap)
{
	const LONG begun = g_begun, ended = g_ended;
	char last[80] = "none yet";
	if (begun && g_env.now)
		_snprintf_s(last, sizeof(last), _TRUNCATE, "the last one %s %.1f s ago", g_running ? "began and runs since" : "ended",
		            (g_env.now() - static_cast<DWORD>(g_lastAt)) / 1000.0);
	_snprintf_s(out, cap, _TRUNCATE, "EXE game-core thread %ld: Updates begun %ld, ended %ld, %s; at the last frame an update "
	            "was %s; lost wake-ups repaired %ld (looked at %ld times; at a game's end %ld; watch %s, K86)", g_tid, begun,
	            ended, last, g_pendingSeen ? "pending" : "not pending", g_wakes, g_lookedAt, g_endWakes,
	            g_state == kOn ? "on" : g_state == kOff ? "off" : "not started: no frame in a game yet");
}

void Stop(const char* why)
{
	if (InterlockedExchange(&g_stopped, 1)) return;
	SayGame(why);
	if (g_foundState == 2) EndSay();  // else the detach says it
	g_state = kOff;
	CloseHanded();
	// The handle in use belongs to the main thread, which calls this too (SetDLLIFace(NULL), FreeLibrary); on another
	// thread it is left to the process's end.
	if (g_thread && (!g_frameTid || g_frameTid == static_cast<LONG>(GetCurrentThreadId())))
	{
		CloseHandle(g_thread);
		g_thread = NULL;
	}
}

void EndWatchDetach()
{
	EndStop(true);
	CloseHanded();
}

ReportScope::ReportScope()
{
	InterlockedIncrement(&g_reports);
}

ReportScope::~ReportScope()
{
	InterlockedDecrement(&g_reports);
}

namespace Test
{
void Reset()
{
	EndStop(false);
	g_endWakes = g_reports = g_foundState = 0;
	g_state = kUndecided;
	CloseHanded();
	if (g_thread) CloseHandle(g_thread);
	g_thread = NULL;
	g_begun = g_ended = g_tid = g_handleOf = g_lastAt = g_gameBegun = g_gameWakes = g_wakes = g_lookedAt = g_pendingSeen = 0;
	g_running = g_gamesSaid = 0;
	g_frameTid = 0;
	g_standing = false;
	g_stopped = 0;
}
}  // namespace Test
}  // namespace ProxyCoreWake
