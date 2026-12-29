// core_wake_test.cpp - proxy_core_wake.cpp (ticket 5811, K86) against a stand-in of the EXE's game-core thread.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The stand-in (struct Core) is written from the description in research/02-exe-internals/game-core-thread.md sections 1
// and 7: one thread, a step semaphore, a "suspend requested" byte under a critical section, a pending count; the request on
// the main thread; the order of the step's end. Two gates can hold the thread inside the two windows:
//   gate 1  after "pending" was taken back, before the byte is set   (a lost request leaves pending 1, byte 1)
//   gate 2  after the byte was read, before SuspendThread            (a lost request leaves pending 1, byte 0)
//
//   core_wake_test [-v] [--expect-fail]   the checks
//   core_wake_test --no-watch             the same two forced windows without the watch: exit 7 when the game stands in both
//   core_wake_test --random SECONDS       both windows at random; requests made = steps run, never more
//   core_wake_test --window               the length of the window, with and without a delay in the release
//   core_wake_test --stand SECONDS        the stuck state, left standing (for a look with a debugger)
//   core_wake_test --no-end-watch         the EXE's stop at a game's end (ticket 5937) without the watch: exit 8 when the
//                                         stand-in's main thread waits for ever in all three ways
//   core_wake_test --unload DLL LOADS     proxy_core_wake.cpp in a DLL of its own (this file with CW_DLL), freed with
//                                         FreeLibrary while the watch of the game's end is at every point of its work
//
// The EXE's stop (struct EndCore) is a second stand-in, with the fields where the EXE's object has them, because the watch
// reads them; written from section 8.4. Every run ends by itself: after its time limit with a FAIL line and exit 9.
#include "proxy_core_wake.h"
#include <process.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <tlhelp32.h>
#include <algorithm>
#include <string>
#include <vector>

#ifndef CW_DLL
namespace
{
DWORD g_tls = TLS_OUT_OF_INDEXES;  // the slot in which the EXE's thread keeps its object
// No run stands for ever, whatever goes wrong.
DWORD WINAPI TimeLimit(LPVOID seconds)
{
	Sleep(static_cast<DWORD>(reinterpret_cast<ULONG_PTR>(seconds)) * 1000);
	printf("FAIL line: time limit of %u s: a hang\n", static_cast<unsigned>(reinterpret_cast<ULONG_PTR>(seconds)));
	fflush(stdout);
	TerminateProcess(GetCurrentProcess(), 9);
	return 0;
}

bool g_verbose = false, g_expectFail = false;
int g_checks = 0, g_passed = 0;

void Check(bool ok, const char* what)
{
	++g_checks;
	if (ok) ++g_passed;
	if (!ok) printf("FAIL line: %s\n", what);
	else if (g_verbose) printf("  ok: %s\n", what);
	fflush(stdout);
}

double Ms()
{
	LARGE_INTEGER f, q;
	QueryPerformanceFrequency(&f);
	QueryPerformanceCounter(&q);
	return q.QuadPart * 1000.0 / f.QuadPart;
}

void Spin(double us)
{
	const double end = Ms() + us / 1000.0;
	while (Ms() < end) {}
}

struct Core
{
	// the object's fields
	volatile bool stop, running;
	CRITICAL_SECTION cs;
	volatile BYTE suspend;
	HANDLE thread, sem;
	volatile LONG pending;
	// the stand-in's own
	volatile LONG hold;            // the update hold
	volatile LONG steps, updates;  // steps run, Updates called
	volatile LONG unasked;         // steps that found nothing pending
	volatile LONG made;            // requests that were accepted
	volatile LONG atSuspend;       // times the thread came to its SuspendThread
	HANDLE inGate[3], openGate[3];
	volatile LONG gate[3];         // 1: the next pass stops there
	volatile LONG updateMs;
	bool hooks;                    // the proxy's hooks around an Update
	// random delays, in microseconds at most, one pass in `odds`
	volatile LONG randomUs, odds;
	unsigned seed;
	// the window's length
	std::vector<double>* window;
	double windowFrom;
	LONG releaseUs;
	CRITICAL_SECTION game;         // what the release gives back
	BYTE exeObject[0x44];          // what the proxy looks for in the thread's TLS slots (ticket 5937): idle, never stopped

	void Maybe()
	{
		if (!randomUs) return;
		seed = seed * 1103515245u + 12345u;
		const unsigned r = seed >> 8;
		if (r % static_cast<unsigned>(odds)) return;
		const unsigned us = (r / 97u) % static_cast<unsigned>(randomUs);
		if (us > 1500u) Sleep(us / 1000u);
		else Spin(us);
	}
	void Gate(int i)
	{
		if (InterlockedCompareExchange(&gate[i], 0, 1) != 1) return;
		SetEvent(inGate[i]);
		WaitForSingleObject(openGate[i], INFINITE);
	}
	void Step()
	{
		WaitForSingleObject(sem, INFINITE);
		EnterCriticalSection(&game);
		if (InterlockedCompareExchange(&pending, 1, 0) == 0) InterlockedIncrement(&unasked);
		if (!hold)
		{
			if (hooks) ProxyCoreWake::OnUpdateBegin();
			if (updateMs) Sleep(updateMs);
			InterlockedIncrement(&updates);
			if (hooks) ProxyCoreWake::OnUpdateEnd();
		}
		InterlockedIncrement(&steps);
		InterlockedDecrement(&pending);
		if (window) windowFrom = Ms();
		Gate(1);
		Maybe();
		if (releaseUs) Spin(releaseUs);  // the proxy's round trip, as a stand-in
		LeaveCriticalSection(&game);
		EnterCriticalSection(&cs);
		suspend = 1;
		LeaveCriticalSection(&cs);
		ReleaseSemaphore(sem, 1, NULL);
	}
	void Run()
	{
		while (running)
		{
			EnterCriticalSection(&cs);
			const BYTE s = suspend;
			LeaveCriticalSection(&cs);
			if (s)
			{
				Gate(2);
				Maybe();
				if (window) window->push_back((Ms() - windowFrom) * 1000.0);
				InterlockedIncrement(&atSuspend);
				SuspendThread(thread);
			}
			if (stop) break;
			Step();
		}
	}
	static unsigned __stdcall Main(void* p)
	{
		Core* c = static_cast<Core*>(p);
		*reinterpret_cast<DWORD*>(c->exeObject + 0x30) = GetCurrentThreadId();
		*reinterpret_cast<HANDLE*>(c->exeObject + 0x38) = c->thread;
		c->exeObject[0x04] = 1;
		TlsSetValue(g_tls, c->exeObject);
		c->Run();
		return 0;
	}
	Core()
	{
		stop = false;
		running = true;
		suspend = 0;
		pending = hold = steps = updates = unasked = made = atSuspend = updateMs = randomUs = 0;
		odds = 1;
		seed = 1;
		hooks = true;
		window = NULL;
		windowFrom = 0;
		releaseUs = 0;
		InitializeCriticalSection(&cs);
		InitializeCriticalSection(&game);
		sem = CreateSemaphoreA(NULL, 1, 1000000, NULL);
		for (int i = 0; i < 3; ++i)
		{
			gate[i] = 0;
			inGate[i] = CreateEventA(NULL, FALSE, FALSE, NULL);
			openGate[i] = CreateEventA(NULL, FALSE, FALSE, NULL);
		}
		thread = reinterpret_cast<HANDLE>(_beginthreadex(NULL, 0, &Main, this, CREATE_SUSPENDED, NULL));
		started = false;
		memset(exeObject, 0, sizeof(exeObject));
	}
	bool started;
	// The main thread's request. True: it was accepted (nothing was pending).
	bool Request()
	{
		if (pending > 0) return false;
		InterlockedCompareExchange(&pending, 1, 0);
		++made;
		if (!started)
		{
			started = true;
			ResumeThread(thread);
			return true;
		}
		EnterCriticalSection(&cs);
		suspend = 0;
		ResumeThread(thread);
		LeaveCriticalSection(&cs);
		return true;
	}
	~Core()
	{
		// The stand-in's end, not the EXE's: resumed until it is gone.
		running = false;
		stop = true;
		while (WaitForSingleObject(thread, 1) != WAIT_OBJECT_0) ResumeThread(thread);
		CloseHandle(thread);
		CloseHandle(sem);
		for (int i = 0; i < 3; ++i)
		{
			CloseHandle(inGate[i]);
			CloseHandle(openGate[i]);
		}
		DeleteCriticalSection(&cs);
		DeleteCriticalSection(&game);
	}
};

// ---- the watch's environment ----------------------------------------------------------------------------------------
Core* g_core = NULL;
DWORD g_clock = 0;  // the watch's clock: each frame adds its time
std::vector<std::string> g_log, g_loud;
LONG g_resumes = 0;
const char* g_refuse = NULL;

bool Pending() { return g_core && g_core->pending > 0; }
DWORD Now() { return g_clock; }
int g_otherThreads = 0;  // lines written by a thread other than the test's own: the watch of the end writes none
DWORD g_testTid = 0;
void Log(const char* line, bool loud)
{
	if (GetCurrentThreadId() != g_testTid && strstr(line, "a game's end")) ++g_otherThreads;
	(loud ? g_loud : g_log).push_back(line);
	if (g_verbose) printf("    | %s\n", line);
}
const char* Refuse() { return g_refuse; }
DWORD WINAPI Resume(HANDLE h)
{
	InterlockedIncrement(&g_resumes);
	return ResumeThread(h);
}

void Fresh(DWORD clock = 1000)
{
	ProxyCoreWake::Test::Reset();
	const ProxyCoreWake::Env e = {Pending, Now, Log, Refuse, Resume};
	ProxyCoreWake::SetEnv(e);
	g_clock = clock;
	g_log.clear();
	g_loud.clear();
	g_resumes = 0;
	g_refuse = NULL;
}
void Frame(DWORD ms)
{
	g_clock += ms;
	ProxyCoreWake::OnFrame();
}
bool Until(volatile LONG* what, LONG value, DWORD ms = 5000)
{
	const double end = Ms() + ms;
	while (*what != value && Ms() < end) Sleep(0);
	return *what == value;
}
// The thread has suspended itself: asked as a debugger would, without changing it.
bool Suspended(HANDLE t, DWORD ms = 2000)
{
	const double end = Ms() + ms;
	for (;;)
	{
		const DWORD n = SuspendThread(t);
		ResumeThread(t);
		if (n > 0 && n != static_cast<DWORD>(-1)) return true;
		if (Ms() > end) return false;
		Sleep(1);
	}
}
// One request served in order; the thread back in its own suspend.
bool Serve(Core& c)
{
	const LONG u = c.steps;
	return c.Request() && Until(&c.steps, u + 1) && Until(&c.pending, 0) && Suspended(c.thread);
}
// A request lost in window 1 or 2.
void Lose(Core& c, int gate)
{
	c.gate[gate] = 1;
	c.Request();
	WaitForSingleObject(c.inGate[gate], 5000);
	c.Request();  // falls into the window: accepted, its resume does nothing
	SetEvent(c.openGate[gate]);
	Suspended(c.thread);
}

void StatusHas(const char* what, const char* name)
{
	char s[400];
	ProxyCoreWake::StatusLine(s, sizeof(s));
	if (g_verbose) printf("    | %s\n", s);
	Check(strstr(s, what) != NULL, name);
}

void Forced(int gate)
{
	char n[200];
	Fresh();
	Core c;
	g_core = &c;
	Check(Serve(c), "a request in order is served");
	Lose(c, gate);
	const LONG steps = c.steps, made = c.made;
	_snprintf_s(n, sizeof(n), _TRUNCATE, "window %d: the state of the dump: pending 1, the byte %d, the thread suspended", gate,
	            gate == 1 ? 1 : 0);
	Check(c.pending == 1 && c.suspend == (gate == 1 ? 1 : 0) && Suspended(c.thread), n);
	int refused = 0;
	for (int i = 0; i < 100; ++i) refused += !c.Request();
	Check(refused == 100 && c.steps == steps, "every later request returns at once and nothing runs");
	int frames = 0;
	while (!ProxyCoreWake::Wakes() && frames < 100)
	{
		Frame(16);
		++frames;
	}
	_snprintf_s(n, sizeof(n), _TRUNCATE, "window %d: the watch woke the thread after 250 ms of frames (17 to 18 at 16 ms), once", gate);
	Check(ProxyCoreWake::Wakes() == 1 && frames >= 17 && frames <= 18 && g_loud.size() == 1, n);
	Check(Until(&c.steps, steps + 1) && Until(&c.pending, 0) && c.steps == made && c.unasked == 0,
	      "the one request that stood is served, once");
	Check(Suspended(c.thread), "the thread is back in its own suspend");
	for (int i = 0; i < 100; ++i) Frame(16);
	Check(c.steps == made && g_resumes == 1, "100 quiet frames: no further look, no further step");
	Check(Serve(c) && Serve(c) && c.steps == c.made && c.unasked == 0, "the next requests are served in order");
	Check(!g_loud.empty() && g_loud[0].find("LOUD: lost wake-up number 1 ") != std::string::npos, "the LOUD line has the count");
	StatusHas("lost wake-ups repaired 1 ", "the report's line has the count");
	g_core = NULL;
}

void LongUpdate()
{
	Fresh();
	Core c;
	g_core = &c;
	Serve(c);
	c.updateMs = 400;
	c.Request();
	Sleep(50);
	for (int i = 0; i < 200; ++i) Frame(16);
	Check(g_resumes == 0 && c.updates == 1, "a long Update (3.2 s of frames): the thread is not looked at");
	StatusHas("began and runs since", "the report says that an Update runs");
	Check(Until(&c.steps, 2) && Until(&c.pending, 0) && c.steps == c.made && g_loud.empty(), "it ends by itself, nothing said");
	g_core = NULL;
}

void NotSuspended()
{
	// Held outside an Update and not suspended (waiting for a lock, not scheduled yet): looked at again and again, no effect.
	Fresh();
	Core c;
	g_core = &c;
	Serve(c);
	c.gate[2] = 1;
	c.Request();
	WaitForSingleObject(c.inGate[2], 5000);
	c.Request();
	for (int i = 0; i < 160; ++i) Frame(16);
	Check(g_resumes >= 8 && g_loud.empty() && ProxyCoreWake::Wakes() == 0,
	      "a thread that stands just before its own suspend: tried again every 250 ms, without a limit, nothing said");
	SetEvent(c.openGate[2]);
	Suspended(c.thread);
	for (int i = 0; i < 20; ++i) Frame(16);
	Check(ProxyCoreWake::Wakes() == 1 && Until(&c.steps, 3) && c.steps == c.made, "once it is suspended the next try wakes it");
	g_core = NULL;
}

void Frames()
{
	Fresh();
	Core c;
	g_core = &c;
	Serve(c);
	Lose(c, 1);
	Frame(16);
	Frame(30000);
	Frame(30000);
	Frame(30000);
	Frame(30000);
	Check(g_resumes == 0, "four frames of 30 s after the first: not yet (each counts 50 ms at most)");
	Frame(30000);
	Check(g_resumes == 1 && ProxyCoreWake::Wakes() == 1, "the fifth is enough");
	Until(&c.pending, 0);
	g_core = NULL;

	Fresh(0xFFFFFF80u);
	Core d;
	g_core = &d;
	Serve(d);
	Lose(d, 1);
	for (int i = 0; i < 18; ++i) Frame(16);
	Check(ProxyCoreWake::Wakes() == 1, "the clock's wrap changes nothing");
	Until(&d.pending, 0);
	g_core = NULL;
}

void Held()
{
	Fresh();
	Core c;
	g_core = &c;
	Serve(c);
	c.hold = 1;
	for (int i = 0; i < 20; ++i)
	{
		Serve(c);
		for (int k = 0; k < 7; ++k) Frame(16);
	}
	Check(g_resumes == 0 && c.updates == 1 && c.steps == 21, "a leader's screen (20 held requests): the watch does nothing");
	Lose(c, 1);
	for (int i = 0; i < 18; ++i) Frame(16);
	Check(ProxyCoreWake::Wakes() == 1 && Until(&c.pending, 0) && c.updates == 1 && c.steps == c.made,
	      "a request lost under the hold: woken, and the step still skips the Update");
	c.hold = 0;
	Check(Suspended(c.thread) && Serve(c) && c.updates == 2, "after the hold the game goes on");
	g_core = NULL;
}

void Count2()
{
	Fresh();
	Core c;
	g_core = &c;
	Serve(c);
	Lose(c, 1);
	SuspendThread(c.thread);  // a second party (a debugger) holds it too
	for (int i = 0; i < 18; ++i) Frame(16);
	Check(ProxyCoreWake::Wakes() == 1 && c.pending == 1 && Suspended(c.thread), "a count of 2: one less, the thread still stands");
	ResumeThread(c.thread);  // the second party lets go
	Check(Until(&c.pending, 0) && c.steps == c.made, "and goes on when the other lets go");
	g_core = NULL;
}

void Games()
{
	Fresh();
	{
		Core c;
		g_core = &c;
		Serve(c);
		Lose(c, 2);
		for (int i = 0; i < 18; ++i) Frame(16);
		Until(&c.pending, 0);
		g_core = NULL;
		for (int i = 0; i < 50; ++i) Frame(16);  // no game
	}
	{
		Core d;
		g_core = &d;
		Serve(d);
		Check(g_log.size() == 2 && g_log[1].find("the game before has ended") != std::string::npos &&
		          g_log[1].find("ran 3 Updates; lost wake-ups repaired 1;") != std::string::npos,
		      "the second game's first Update closes the first game's account");
		Lose(d, 1);
		for (int i = 0; i < 18; ++i) Frame(16);
		Check(ProxyCoreWake::Wakes() == 2 && Until(&d.pending, 0) && d.steps == d.made, "a second game in the same process: its own thread is woken");
		Suspended(d.thread);
		g_core = NULL;
	}
	{
		// A third game whose thread has made no Update yet: the handle in use is the ended thread's.
		Core e;
		e.hooks = false;
		g_core = &e;
		Serve(e);
		Lose(e, 1);
		for (int i = 0; i < 40; ++i) Frame(16);
		Check(ProxyCoreWake::Wakes() == 2 && e.pending == 1, "no Update of the new thread yet: nothing is done with the old handle");
		g_core = NULL;
	}
	{
		Core f;
		g_core = &f;
		Serve(f);
		Serve(f);
		ProxyCoreWake::Stop("shutdown");
		Check(!g_log.empty() && g_log.back().find("shutdown: ") != std::string::npos &&
		          g_log.back().find("ran 2 Updates; lost wake-ups repaired 0; watch on") != std::string::npos,
		      "the closing line is written with a count of 0 too");
		const size_t lines = g_log.size();
		const LONG resumes = g_resumes;
		Lose(f, 1);
		for (int i = 0; i < 100; ++i) Frame(16);
		ProxyCoreWake::Stop("detach");
		Check(g_resumes == resumes && f.pending == 1 && g_log.size() == lines, "after the stop nothing is woken or said again");
		g_core = NULL;
	}
}

void Off()
{
	Fresh();
	g_refuse = "not an EXE build the patch knows (a stand-in)";
	Core c;
	g_core = &c;
	Serve(c);
	Lose(c, 1);
	for (int i = 0; i < 100; ++i) Frame(16);
	Check(g_resumes == 0 && g_log.size() == 1 && g_log[0].find("core wake: off: not an EXE build") != std::string::npos && c.pending == 1,
	      "an unknown EXE: off, with one line");
	StatusHas("watch off", "and the report says so");
	g_core = NULL;
}

void Many()
{
	Fresh();
	Core c;
	g_core = &c;
	Serve(c);
	for (int i = 0; i < 230; ++i)
	{
		Lose(c, 1 + (i & 1));
		for (int k = 0; k < 18; ++k) Frame(16);
		if (!Until(&c.pending, 0)) break;
		Suspended(c.thread);
	}
	Check(ProxyCoreWake::Wakes() == 230 && c.steps == c.made && c.unasked == 0, "230 lost wake-ups, each repaired once");
	Check(g_loud.size() == 22, "their lines are bounded: 20, then every 100th");
	g_core = NULL;
}

// Both windows without the watch.
int NoWatch()
{
	int stands = 0;
	for (int gate = 1; gate <= 2; ++gate)
	{
		Core c;
		Serve(c);
		Lose(c, gate);
		const LONG steps = c.steps;
		int refused = 0;
		for (int i = 0; i < 300; ++i)
		{
			refused += !c.Request();
			Sleep(5);
		}
		const bool stuck = refused == 300 && c.steps == steps && c.pending == 1;
		printf("window %d without the watch: %s (%d of 300 requests over 1.5 s refused, %ld steps run meanwhile)\n", gate,
		       stuck ? "the game stands" : "the game goes on", refused, c.steps - steps);
		stands += stuck;
	}
	return stands == 2 ? 7 : 1;
}

// ---- the EXE's stop of the thread at a game's end (ticket 5937) --------------------------------------------------------
// The fields at the EXE's offsets (x86). The gates:
//   gate 1  after the byte was read, before SuspendThread   (Core's gate 2)
//   gate 2  after "stop requested" was read as 0, before the step takes the semaphore
struct ExeObject
{
	void* vftable;              // +0x00
	BYTE started, exited, b6;   // +0x04
	volatile BYTE stop;         // +0x07 stop requested
	BYTE suspends;              // +0x08 the loop looks at the byte while this is set
	CRITICAL_SECTION cs;        // +0x0C
	HANDLE waitFirst;           // +0x24
	HANDLE done;                // +0x28 released by the thread on its way out
	void* parent;               // +0x2C
	DWORD tid;                  // +0x30
	volatile BYTE suspend;      // +0x34 suspend requested
	HANDLE thread;              // +0x38
	HANDLE sem;                 // +0x3C
	volatile LONG pending;      // +0x40
};
typedef char ExeObjectLayout[offsetof(ExeObject, stop) == 0x07 && offsetof(ExeObject, cs) == 0x0C &&
                             offsetof(ExeObject, done) == 0x28 && offsetof(ExeObject, tid) == 0x30 &&
                             offsetof(ExeObject, suspend) == 0x34 && offsetof(ExeObject, thread) == 0x38 &&
                             offsetof(ExeObject, pending) == 0x40 && sizeof(ExeObject) == 0x44 ? 1 : -1];

typedef void (*Fn)();
Fn g_api[3] = {&ProxyCoreWake::OnUpdateBegin, &ProxyCoreWake::OnUpdateEnd, &ProxyCoreWake::OnFrame};  // or a DLL's

struct EndCore
{
	ExeObject* o;
	HANDLE handle;                 // the test's own, to look at the thread after the object has gone
	HANDLE inGate[3], openGate[3];
	volatile LONG gate[3];
	volatile LONG steps, updateMs;
	volatile LONG stopped;         // the EXE's stop has returned
	HANDLE mainThread;             // the stand-in's main thread while it is in the stop
	HANDLE inStop, openStop;       // gate of the stop: before "stop requested" is set
	volatile LONG stopGate;
	bool useTls;

	void Gate(int i)
	{
		if (InterlockedCompareExchange(&gate[i], 0, 1) != 1) return;
		SetEvent(inGate[i]);
		WaitForSingleObject(openGate[i], INFINITE);
	}
	void Step()
	{
		WaitForSingleObject(o->sem, INFINITE);
		InterlockedCompareExchange(&o->pending, 1, 0);
		if (g_api[0]) g_api[0]();
		if (updateMs) Sleep(updateMs);
		if (g_api[1]) g_api[1]();
		InterlockedIncrement(&steps);
		InterlockedDecrement(&o->pending);
		EnterCriticalSection(&o->cs);
		o->suspend = 1;
		LeaveCriticalSection(&o->cs);
		ReleaseSemaphore(o->sem, 1, NULL);
	}
	static unsigned __stdcall Main(void* p)
	{
		EndCore* c = static_cast<EndCore*>(p);
		ExeObject* o = c->o;
		if (c->useTls) TlsSetValue(g_tls, o);
		for (;;)
		{
			EnterCriticalSection(&o->cs);
			const BYTE s = o->suspend;
			LeaveCriticalSection(&o->cs);
			if (s)
			{
				c->Gate(1);
				SuspendThread(o->thread);
			}
			if (o->stop) break;
			c->Gate(2);
			c->Step();
		}
		o->started = 0;
		ReleaseSemaphore(o->done, 1, NULL);  // the object may be freed from here on
		return 0;
	}
	EndCore(bool tls = true)
	{
		useTls = tls;
		steps = updateMs = stopped = stopGate = 0;
		mainThread = NULL;
		o = static_cast<ExeObject*>(VirtualAlloc(NULL, sizeof(ExeObject), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
		o->suspends = 1;
		InitializeCriticalSection(&o->cs);
		o->done = CreateSemaphoreA(NULL, 0, 1000000, NULL);
		o->sem = CreateSemaphoreA(NULL, 1, 1000000, NULL);
		for (int i = 0; i < 3; ++i)
		{
			gate[i] = 0;
			inGate[i] = CreateEventA(NULL, FALSE, FALSE, NULL);
			openGate[i] = CreateEventA(NULL, FALSE, FALSE, NULL);
		}
		inStop = CreateEventA(NULL, FALSE, FALSE, NULL);
		openStop = CreateEventA(NULL, FALSE, FALSE, NULL);
		unsigned tid = 0;
		o->thread = reinterpret_cast<HANDLE>(_beginthreadex(NULL, 0, &Main, this, CREATE_SUSPENDED, &tid));
		o->tid = tid;
		DuplicateHandle(GetCurrentProcess(), o->thread, GetCurrentProcess(), &handle, 0, FALSE, DUPLICATE_SAME_ACCESS);
	}
	bool Request()
	{
		if (o->pending > 0) return false;
		InterlockedCompareExchange(&o->pending, 1, 0);
		if (!o->started)
		{
			o->started = 1;
			ResumeThread(o->thread);
			return true;
		}
		EnterCriticalSection(&o->cs);
		o->suspend = 0;
		ResumeThread(o->thread);
		LeaveCriticalSection(&o->cs);
		return true;
	}
	bool Serve()
	{
		const LONG n = steps;
		return Request() && Until(&steps, n + 1) && Suspended(handle);
	}
	static unsigned __stdcall StopMain(void* p)
	{
		EndCore* c = static_cast<EndCore*>(p);
		ExeObject* o = c->o;
		WaitForSingleObject(o->sem, INFINITE);  // the barrier: taken and given back
		ReleaseSemaphore(o->sem, 1, NULL);
		EnterCriticalSection(&o->cs);
		const BYTE s = o->suspend;
		LeaveCriticalSection(&o->cs);
		if (InterlockedCompareExchange(&c->stopGate, 0, 1) == 1)
		{
			SetEvent(c->inStop);
			WaitForSingleObject(c->openStop, INFINITE);
		}
		o->stop = 1;
		if (s)
		{
			EnterCriticalSection(&o->cs);
			o->suspend = 0;
			ResumeThread(o->thread);
			LeaveCriticalSection(&o->cs);
		}
		WaitForSingleObject(o->done, INFINITE);
		CloseHandle(o->thread);
		CloseHandle(o->sem);
		CloseHandle(o->done);
		DeleteCriticalSection(&o->cs);
		VirtualFree(o, 0, MEM_RELEASE);  // the page goes: a plain read of it would fault
		InterlockedExchange(&c->stopped, 1);
		return 0;
	}
	// The EXE's main thread enters the stop. The test's own thread goes on beside it, but makes no frame.
	void BeginStop()
	{
		mainThread = reinterpret_cast<HANDLE>(_beginthreadex(NULL, 0, &StopMain, this, 0, NULL));
	}
	~EndCore()
	{
		if (!mainThread) BeginStop();
		while (WaitForSingleObject(mainThread, 1) != WAIT_OBJECT_0) ResumeThread(handle);
		WaitForSingleObject(handle, INFINITE);
		CloseHandle(mainThread);
		CloseHandle(handle);
		for (int i = 0; i < 3; ++i)
		{
			CloseHandle(inGate[i]);
			CloseHandle(openGate[i]);
		}
		CloseHandle(inStop);
		CloseHandle(openStop);
	}
};

EndCore* g_end = NULL;
bool g_crash = false;
bool EndPending() { return g_end && !g_end->stopped && g_end->o->pending > 0; }
bool Busy() { return g_crash; }

void FreshEnd()
{
	Fresh();
	g_crash = false;
	const ProxyCoreWake::Env e = {EndPending, Now, Log, Refuse, Resume, Busy};
	ProxyCoreWake::SetEnv(e);
}
void EndFrame()
{
	g_clock += 16;
	g_api[2]();
}

const char* const kWay[4] = {"", "the last request lost, the stop resumes nothing", "the stop's own resume lost",
                             "a step begun just before the stop"};
// Brings the thread and the stop into one of the three ways the thread sleeps for ever. The game has had a frame.
void IntoStop(EndCore& c, int way)
{
	c.Serve();
	EndFrame();
	if (way == 1)
	{
		c.gate[1] = 1;
		c.Request();
		WaitForSingleObject(c.inGate[1], 5000);
		c.Request();  // its resume falls into the gap
		SetEvent(c.openGate[1]);
		Suspended(c.handle);
		c.BeginStop();
	}
	else if (way == 2)
	{
		c.gate[1] = 1;
		c.Request();
		WaitForSingleObject(c.inGate[1], 5000);
		c.BeginStop();
		while (!c.o->stop || c.o->suspend) Sleep(0);
		Sleep(5);
		SetEvent(c.openGate[1]);
	}
	else
	{
		c.gate[2] = 1;
		c.stopGate = 1;
		c.Request();
		WaitForSingleObject(c.inGate[2], 5000);
		c.BeginStop();
		WaitForSingleObject(c.inStop, 5000);
		SetEvent(c.openStop);
		while (!c.o->stop) Sleep(0);
		SetEvent(c.openGate[2]);
	}
}
size_t Loud() { return g_loud.size(); }

void EndForced(int way)
{
	char n[200];
	FreshEnd();
	EndCore c;
	g_end = &c;
	IntoStop(c, way);
	const double from = Ms();
	const bool ended = Until(&c.stopped, 1, 1000);
	_snprintf_s(n, sizeof(n), _TRUNCATE, "the stop at a game's end, way %d (%s): ends within 1 s", way, kWay[way]);
	Check(ended, n);
	if (g_verbose) printf("    | %.0f ms\n", Ms() - from);
	Check(c.steps == 2 && g_resumes == 1, "no step more than the EXE's own, one resume");
	StatusHas("at a game's end 1;", "the report's line has the count");
	WaitForSingleObject(c.handle, 1000);
	g_end = NULL;
	ProxyCoreWake::EndWatchDetach();
	_snprintf_s(n, sizeof(n), _TRUNCATE, "way %d:", way);
	Check(Loud() == 1 && g_otherThreads == 0 && g_loud[0].find("a lost wake-up at a game's end") != std::string::npos &&
	          g_loud[0].find(n) != std::string::npos && g_loud[0].find("the EXE went on") != std::string::npos,
	      "one LOUD line, with the way and that the EXE went on, written by the main thread");
}

void EndQuiet()
{
	FreshEnd();
	{
		EndCore c;
		g_end = &c;
		c.Serve();
		EndFrame();
		const LONG at = c.steps;
		Sleep(1200);  // a menu, a load, a message box: no frame, the thread idle in its suspend
		Check(g_resumes == 0 && c.steps == at && Suspended(c.handle), "an idle thread, 1.2 s without a frame: not touched");
		c.updateMs = 900;
		c.Request();
		Sleep(100);
		c.BeginStop();
		Check(Until(&c.stopped, 1, 3000) && Loud() == 0 && c.steps == at + 1, "a long step, then the stop in order: nothing said");
		Sleep(600);
		Check(Loud() == 0 && g_resumes == 0, "the object's memory given back: no read of it faults, nothing happens");
		g_end = NULL;
	}
	{
		EndCore d;
		g_end = &d;
		IntoStop(d, 1);
		Check(Until(&d.stopped, 1, 1000), "a second game in the same process is watched too");
		WaitForSingleObject(d.handle, 1000);
		Sleep(50);
		ProxyCoreWake::Stop("shutdown");
		Check(Loud() == 1, "and has its own LOUD line, in the shutdown that follows the stop at a DLL reload");
		g_end = NULL;
	}
	ProxyCoreWake::EndWatchDetach();
	Check(Loud() == 1, "which the detach does not repeat");

	FreshEnd();
	{
		EndCore e;
		g_end = &e;
		e.Serve();
		EndFrame();
		ProxyCoreWake::Stop("shutdown");
		IntoStop(e, 1);
		Check(Until(&e.stopped, 1, 1000), "the stop after the proxy's shutdown (exit to the desktop) is watched");
		g_end = NULL;
		ProxyCoreWake::EndWatchDetach();  // at once, as the EXE's FreeLibrary
		Check(Loud() == 1, "and the detach writes its LOUD line");
	}
}

void EndReport()
{
	for (int k = 0; k < 2; ++k)
	{
		FreshEnd();
		EndCore c;
		g_end = &c;
		{
			ProxyCoreWake::ReportScope* r = k ? NULL : new ProxyCoreWake::ReportScope;
			g_crash = k == 1;
			IntoStop(c, 1);
			Check(!Until(&c.stopped, 1, 1200) && g_resumes == 0 && Loud() == 0,
			      k ? "a crash is on record: no resume" : "an error report is being written: no resume");
			delete r;
			g_crash = false;
		}
		Check(Until(&c.stopped, 1, 1000) && g_resumes == 1, "after it: resumed at the next looks");
		g_end = NULL;
		ProxyCoreWake::EndWatchDetach();
	}
}

void EndOff()
{
	FreshEnd();
	{
		EndCore c;
		g_end = &c;
		c.Serve();
		EndFrame();
		ProxyCoreWake::EndWatchDetach();
		g_api[0] = g_api[1] = g_api[2] = NULL;
		c.BeginStop();
		Check(Until(&c.stopped, 1, 1000) && g_resumes == 0, "after the detach nothing is looked at or resumed");
		g_end = NULL;
		g_api[0] = &ProxyCoreWake::OnUpdateBegin;
		g_api[1] = &ProxyCoreWake::OnUpdateEnd;
		g_api[2] = &ProxyCoreWake::OnFrame;
	}
	FreshEnd();
	g_refuse = "not an EXE build the patch knows (a stand-in)";
	{
		EndCore c;
		g_end = &c;
		IntoStop(c, 1);
		Check(!Until(&c.stopped, 1, 1000) && g_resumes == 0 && g_log.size() == 1, "an unknown EXE: the stop is not watched, one line");
		g_end = NULL;
	}
	ProxyCoreWake::EndWatchDetach();
	FreshEnd();
	{
		EndCore c(false);
		g_end = &c;
		IntoStop(c, 1);
		int said = 0;
		for (size_t i = 0; i < g_log.size(); ++i) said += g_log[i].find("game's end is not watched") != std::string::npos;
		Check(!Until(&c.stopped, 1, 1000) && g_resumes == 0 && said == 1, "the thread's object not found: not watched, one line");
		g_end = NULL;
	}
	ProxyCoreWake::EndWatchDetach();
}

// The watch's thread cannot begin (another thread holds the loader lock): one wait of 1 s, one line, never again.
// Last of all: the process makes no watch after it.
HANDLE g_ldrHeld = NULL, g_ldrGo = NULL;
DWORD WINAPI HoldLoader(LPVOID)
{
	typedef LONG(NTAPI * LockFn)(ULONG, ULONG*, ULONG_PTR*);
	typedef LONG(NTAPI * UnlockFn)(ULONG, ULONG_PTR);
	const HMODULE nt = GetModuleHandleA("ntdll.dll");
	const LockFn lock = reinterpret_cast<LockFn>(GetProcAddress(nt, "LdrLockLoaderLock"));
	const UnlockFn unlock = reinterpret_cast<UnlockFn>(GetProcAddress(nt, "LdrUnlockLoaderLock"));
	ULONG_PTR cookie = 0;
	if (lock && unlock && lock(0, NULL, &cookie) == 0)
	{
		SetEvent(g_ldrHeld);
		WaitForSingleObject(g_ldrGo, 10000);
		unlock(0, cookie);
	}
	return 0;
}

void EndNoStart()
{
	FreshEnd();
	g_ldrHeld = CreateEventA(NULL, TRUE, FALSE, NULL);
	g_ldrGo = CreateEventA(NULL, TRUE, FALSE, NULL);
	{
		EndCore c;
		g_end = &c;
		c.Serve();
		const HANDLE t = CreateThread(NULL, 0, &HoldLoader, NULL, 0, NULL);
		const bool held = WaitForSingleObject(g_ldrHeld, 5000) == WAIT_OBJECT_0;
		double from = Ms();
		EndFrame();
		const double first = Ms() - from;
		from = Ms();
		EndFrame();
		const double second = Ms() - from;
		SetEvent(g_ldrGo);
		WaitForSingleObject(t, 5000);
		CloseHandle(t);
		if (g_verbose) printf("    | the first frame %.0f ms, the second %.0f ms\n", first, second);
		Check(held && first >= 900 && first < 2000 && second < 100, "the watch's thread cannot begin: one frame waits 1 s, the next does not");
		Sleep(100);
		c.BeginStop();
		Check(Until(&c.stopped, 1, 3000) && g_resumes == 0, "the thread begins later: it leaves without a look");
		g_end = NULL;
	}
	{
		EndCore d;
		g_end = &d;
		d.Serve();
		const double from = Ms();
		EndFrame();
		const double ms = Ms() - from;
		int said = 0;
		for (size_t i = 0; i < g_log.size(); ++i) said += g_log[i].find("is not watched in this process") != std::string::npos;
		Check(ms < 100 && said == 1 && Loud() == 0, "a second game: no wait, no watch, still the one line");
		g_end = NULL;
	}
	const double from = Ms();
	ProxyCoreWake::EndWatchDetach();
	Check(Ms() - from < 500 && Loud() == 0, "the detach finds the thread ended");
}

// The three ways without the watch.
int NoEndWatch()
{
	int stands = 0;
	for (int way = 1; way <= 3; ++way)
	{
		FreshEnd();
		g_refuse = "off for this run";
		EndCore c;
		g_end = &c;
		IntoStop(c, way);
		const bool stuck = !Until(&c.stopped, 1, 1500);
		printf("the stop, way %d (%s), without the watch: %s\n", way, kWay[way],
		       stuck ? "the main thread still waits after 1.5 s" : "ends");
		fflush(stdout);
		stands += stuck;
		g_end = NULL;
	}
	return stands == 3 ? 8 : 1;
}

// ---- the DLL freed at every point of the watch's work ------------------------------------------------------------------
HANDLE g_inCall = NULL;
volatile LONG g_slowResume = 0;
DWORD WINAPI SlowResume(HANDLE h)
{
	const DWORD n = Resume(h);
	if (g_slowResume)
	{
		SetEvent(g_inCall);
		Sleep(g_slowResume);
	}
	return n;
}
int Threads()
{
	DWORD n = 0;
	const HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
	THREADENTRY32 t;
	t.dwSize = sizeof(t);
	for (BOOL ok = Thread32First(s, &t); ok; ok = Thread32Next(s, &t)) n += t.th32OwnerProcessID == GetCurrentProcessId();
	CloseHandle(s);
	return static_cast<int>(n);
}

typedef void (*ApiFn)(ProxyCoreWake::Env*, Fn*);

// The watch's thread held inside its work for longer than the unload waits (2 s): the unload ends all the same, the thread
// is left suspended, and the lines of the unload and after it are written.
bool Held2s(const char* dll)
{
	Fresh();
	g_slowResume = 20000;
	ResetEvent(g_inCall);
	const HMODULE m = LoadLibraryA(dll);
	const ApiFn api = m ? reinterpret_cast<ApiFn>(GetProcAddress(m, "CwApi")) : NULL;
	if (!api) return false;
	ProxyCoreWake::Env e = {EndPending, Now, Log, Refuse, SlowResume, Busy};
	api(&e, g_api);
	EndCore c;
	g_end = &c;
	IntoStop(c, 1);
	const bool in = WaitForSingleObject(g_inCall, 1500) == WAIT_OBJECT_0 && Until(&c.stopped, 1, 1000);
	g_api[0] = g_api[1] = g_api[2] = NULL;
	const DWORD t0 = GetTickCount();
	FreeLibrary(m);
	const DWORD took = GetTickCount() - t0;
	g_end = NULL;
	g_slowResume = 0;
	int parked = 0;
	for (size_t i = 0; i < g_loud.size(); ++i)
	{
		parked += g_loud[i].find("LOUD: thread stop: the game's end watch thread") != std::string::npos;
		if (g_verbose) printf("    | %s\n", g_loud[i].c_str());
	}
	const bool ok = in && parked == 1 && took >= 1900 && took < 3000;
	printf("unload: the watch's thread held for 20 s: FreeLibrary %lu ms (the bound is 2000), left suspended: %d%s\n", took, parked,
	       ok ? "" : "  FAIL line");
	return ok;
}

// Points: 0 the stop repaired, freed as soon as it returns; 1 no stop, the watch in its wait; 2 inside ResumeThread;
// 3 between its two looks; 4 freed at once after the watch's start; 5 at a random moment of a repair.
int Unload(const char* dll, int loads)
{
	const char* const kPoint[6] = {"right after the EXE's stop", "in its wait", "inside ResumeThread", "between its two looks",
	                               "at its start", "at random"};
	g_inCall = CreateEventA(NULL, FALSE, FALSE, NULL);
	int bad = 0, at[6] = {0, 0, 0, 0, 0, 0};
	DWORD worst = 0;
	unsigned seed = 5937;
	int before = 0, notBegun = 0;  // notBegun: freed before the thread's first instruction: must not be
	for (int i = 0; i < loads; ++i)
	{
		const int point = i % 6;
		if (g_verbose)
		{
			printf("load %d, to be freed %s\n", i, kPoint[point]);
			fflush(stdout);
		}
		Fresh();
		g_slowResume = point == 2 ? 40 : 0;
		ResetEvent(g_inCall);
		const HMODULE m = LoadLibraryA(dll);
		const ApiFn api = m ? reinterpret_cast<ApiFn>(GetProcAddress(m, "CwApi")) : NULL;
		const Fn stop = m ? reinterpret_cast<Fn>(GetProcAddress(m, "CwStop")) : NULL;
		if (!api || !stop)
		{
			printf("FAIL line: %s not loaded (error %lu)\n", dll, GetLastError());
			return 1;
		}
		ProxyCoreWake::Env e = {EndPending, Now, Log, Refuse, SlowResume, Busy};
		api(&e, g_api);
		{
			EndCore c;
			g_end = &c;
			if (point == 1 || point == 4)
			{
				c.Serve();
				EndFrame();
				if (point == 1) Sleep(20);
			}
			else
			{
				IntoStop(c, 1 + (i / 6) % 3);
				stop();
				if (point == 0) bad += !Until(&c.stopped, 1, 1500);
				if (point == 2) bad += WaitForSingleObject(g_inCall, 1500) != WAIT_OBJECT_0;
				if (point == 3) Sleep(300);
				seed = seed * 1103515245u + 12345u;
				if (point == 5) Sleep((seed >> 8) % 700u);
			}
			g_api[0] = g_api[1] = g_api[2] = NULL;
			const DWORD t0 = GetTickCount();
			FreeLibrary(m);
			const DWORD took = GetTickCount() - t0;
			if (took > worst) worst = took;
			MEMORY_BASIC_INFORMATION mi;
			const bool gone = VirtualQuery(m, &mi, sizeof(mi)) && (mi.State == MEM_FREE || mi.AllocationBase != m);
			++at[point];
			if (!gone || took > 1500)
			{
				++bad;
				printf("FAIL line: load %d (freed %s): unmapped %d, %lu ms\n", i, kPoint[point], gone, took);
			}
			g_end = NULL;
		}
		for (size_t k = 0; k < g_loud.size(); ++k)
		{
			notBegun += g_loud[k].find("never reached its procedure") != std::string::npos;
			if (g_loud[k].find("LOUD: thread stop") != std::string::npos)
			{
				++bad;
				printf("FAIL line: load %d: %s\n", i, g_loud[k].c_str());
			}
		}
		if (i == 5) before = Threads() - notBegun;
	}
	Sleep(300);  // a thread that still ran the unmapped image would fault here
	const int after = Threads();
	bad += !Held2s(dll);
	for (int p = 0; p < 6; ++p) printf("unload: %d times %s\n", at[p], kPoint[p]);
	printf("unload: %d loads, the longest FreeLibrary %lu ms; threads after 6 loads %d, at the end %d; and %d left suspended before "
	       "their first instruction\n", loads, worst, before, after - notBegun, notBegun);
	const bool ok = !bad && !notBegun && after <= before;
	printf("core_wake_test unload: %s\n", ok ? "passed" : "FAIL line: not every load ended in order");
	return ok ? 0 : 1;
}

DWORD RealNow() { return GetTickCount(); }

int Random(int seconds)
{
	const ProxyCoreWake::Env e = {Pending, RealNow, Log, Refuse, Resume};
	Fresh();
	ProxyCoreWake::SetEnv(e);
	LONG made = 0, steps = 0, unasked = 0, games = 0, worst = 0;
	int bad = 0;
	const double end = Ms() + seconds * 1000.0;
	unsigned seed = 5811;
	while (Ms() < end)
	{
		Core c;
		c.seed = ++games * 7919;
		c.randomUs = 12000;
		c.odds = games % 3 == 1 ? 3 : games % 3 == 2 ? 12 : 60;
		g_core = &c;
		const double gameEnd = min(end, Ms() + 10000.0);
		double lastStep = Ms();
		LONG seen = 0;
		while (Ms() < gameEnd)
		{
			// a frame of 0 to 5 ms: three calls of the request, at random moments
			for (int k = 0; k < 3; ++k)
			{
				c.Request();
				seed = seed * 1103515245u + 12345u;
				Spin((seed >> 8) % 600u);
				if (c.steps > c.made) ++bad;
			}
			ProxyCoreWake::OnFrame();
			if (c.steps != seen)
			{
				seen = c.steps;
				lastStep = Ms();
			}
			const LONG still = static_cast<LONG>(Ms() - lastStep);
			if (still > worst) worst = still;
			Sleep((seed >> 20) % 3u);
		}
		for (int i = 0; i < 3000 && c.pending; ++i)
		{
			ProxyCoreWake::OnFrame();
			Sleep(1);
		}
		if (c.pending || c.steps != c.made || c.unasked) ++bad;
		made += c.made;
		steps += c.steps;
		unasked += c.unasked;
		g_core = NULL;
	}
	const LONG wakes = ProxyCoreWake::Wakes();
	printf("random: %d s, %ld games: requests made %ld, steps run %ld, steps nobody asked for %ld, lost wake-ups repaired %ld, "
	       "longest standstill %ld ms\n", seconds, games, made, steps, unasked, wakes, worst);
	const bool ok = !bad && made == steps && unasked == 0 && wakes > 0 && worst < 2000;
	printf("core_wake_test random: %s\n", ok ? "passed" : "FAIL line: the counts do not agree");
	return ok ? 0 : 1;
}

// One request, waited for; a lost one (nothing for 20 ms) is resumed by hand. Returns whether it was lost.
bool OneByHand(Core& c, bool inOrder)
{
	const LONG at = c.atSuspend;
	c.Request();
	const double from = Ms();
	bool lost = false;
	while (c.pending || (inOrder && c.atSuspend == at))
		if (Ms() - from > 20.0)
		{
			if (c.pending && !lost) lost = true;
			ResumeThread(c.thread);
			Sleep(1);
		}
	if (inOrder) Spin(20);  // into its SuspendThread
	return lost;
}

// The gap's length (requests in order), then the losses when each request comes as early as it can: at once after
// "pending" was taken back (the main thread of the game asks much later; this is the worst case, without the watch).
int Window()
{
	const LONG release[] = {0, 1, 3, 30};
	for (int i = 0; i < 4; ++i)
	{
		std::vector<double> s;
		s.reserve(40000);
		{
			Core c;
			c.hooks = false;
			c.releaseUs = release[i];
			c.window = &s;
			for (int k = 0; k < 20000; ++k) OneByHand(c, true);
			c.window = NULL;
		}
		std::sort(s.begin(), s.end());
		int lost = 0;
		{
			Core c;
			c.hooks = false;
			c.releaseUs = release[i];
			for (int k = 0; k < 500; ++k) lost += OneByHand(c, false);
		}
		const size_t n = s.size();
		printf("window, release + %2ld us: n %u, median %.2f us, p99 %.2f, p99.9 %.2f, max %.1f us; requests at once: %d of 500 lost\n",
		       release[i], static_cast<unsigned>(n), s[n / 2], s[n * 99 / 100], s[n * 999 / 1000], s[n - 1], lost);
		fflush(stdout);
	}
	return 0;
}

int Stand(int seconds)
{
	Core c;
	Serve(c);
	Lose(c, 1);
	printf("standing: pid %lu, the thread %lu, pending %ld, byte %d\n", GetCurrentProcessId(), GetThreadId(c.thread), c.pending,
	       c.suspend);
	fflush(stdout);
	Sleep(seconds * 1000);
	return 0;
}
}  // namespace

int main(int argc, char** argv)
{
	DWORD limit = 240;
	for (int i = 1; i + 1 < argc; ++i)
		if (!strcmp(argv[i], "--random") || !strcmp(argv[i], "--stand")) limit += atoi(argv[i + 1]);
	CloseHandle(CreateThread(NULL, 0, &TimeLimit, reinterpret_cast<LPVOID>(static_cast<ULONG_PTR>(limit)), 0, NULL));
	g_tls = TlsAlloc();
	g_testTid = GetCurrentThreadId();
	for (int i = 1; i < argc; ++i)
	{
		const std::string a = argv[i];
		if (a == "-v") g_verbose = true;
		else if (a == "--expect-fail") g_expectFail = true;
		else if (a == "--no-watch") return NoWatch();
		else if (a == "--no-end-watch") return NoEndWatch();
		else if (a == "--unload" && i + 2 < argc) return Unload(argv[i + 1], atoi(argv[i + 2]));
		else if (a == "--window") return Window();
		else if (a == "--random" && i + 1 < argc) return Random(atoi(argv[i + 1]));
		else if (a == "--stand" && i + 1 < argc) return Stand(atoi(argv[i + 1]));
		else
		{
			printf("unknown argument %s\n", argv[i]);
			return 2;
		}
	}
	Forced(1);
	Forced(2);
	LongUpdate();
	NotSuspended();
	Frames();
	Held();
	Count2();
	Games();
	Off();
	Many();
	EndForced(1);
	EndForced(2);
	EndForced(3);
	EndQuiet();
	EndReport();
	EndOff();
	EndNoStart();
	if (g_expectFail) Check(false, "--expect-fail: this line must fail");
	printf("core_wake_test: %d/%d checks passed\n", g_passed, g_checks);
	return g_passed == g_checks ? 0 : 1;
}
#else  // CW_DLL: the proxy's part of --unload
extern "C" __declspec(dllexport) void CwApi(ProxyCoreWake::Env* env, void (**f)())
{
	ProxyCoreWake::SetEnv(*env);
	f[0] = &ProxyCoreWake::OnUpdateBegin;
	f[1] = &ProxyCoreWake::OnUpdateEnd;
	f[2] = &ProxyCoreWake::OnFrame;
}
extern "C" __declspec(dllexport) void CwStop()
{
	ProxyCoreWake::Stop("shutdown");
}
BOOL APIENTRY DllMain(HMODULE, DWORD reason, LPVOID reserved)
{
	if (reason == DLL_PROCESS_DETACH && !reserved)
	{
		ProxyCoreWake::Stop("detach");
		ProxyCoreWake::EndWatchDetach();
	}
	return TRUE;
}
#endif
