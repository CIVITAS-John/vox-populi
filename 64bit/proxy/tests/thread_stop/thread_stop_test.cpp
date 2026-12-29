// Ticket 0812: offline test of proxy/src/proxy_thread_stop.h as the proxy uses it: a worker thread of a DLL that the
// host loads and frees with FreeLibrary, stopped before the loader lock (Stop(w, false, ...)) or in DLL_PROCESS_DETACH
// (Stop(w, true, ...)). One source, two programs: with TS_DLL it is the DLL, without it the host. The DLL reports
// through a named shared page (it survives the unload).
//
// Worker kinds (Start's argument):
//   0 normal  : a tick, then WaitStopOr(1 ms); ends by Leave (the proxy's form)
//   1 stuck   : its "tick" blocks on an event nobody sets (a thread held inside its work)
//   2 tight   : no wait at all between ticks, only StopAsked: the shortest path from the stop to Leave (the race)
//   3 returns : the old form's negative control: ends by returning from its procedure, never by Leave
//
// Ticket 5951: Start returns only when the thread runs (cases begun, unload, late). TS_OLD_HEADER: the header before it, for
// the red run.
//
// Host usage: thread_stop_host.exe <case> <dll path> [unloads]; prints "case <name>: ..." lines and "thread_stop_host: PASS" or
// "thread_stop_host: FAIL <why>"; exit code 0 = pass.
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct Shared
{
	volatile LONG attaches;
	volatile LONG detachResult;   // -1: the detach did not stop a thread
	volatile LONG detachMs;
	volatile LONG lines;
	volatile LONG ticks;
	char line[400];
};

static Shared* OpenShared()
{
	wchar_t name[64];
	_snwprintf_s(name, 64, _TRUNCATE, L"Local\\vp64_0812_ts_%lu", GetCurrentProcessId());
	HANDLE m = CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, sizeof(Shared), name);
	return m ? static_cast<Shared*>(MapViewOfFile(m, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Shared))) : NULL;
}

#ifdef TS_DLL
#include "proxy_thread_stop.h"

static ProxyThreadStop::Worker g_w;
static ProxyThreadStop::Worker g_second;  // the case late
// The proxy has thread variables too: ntdll copies this block in its start of every thread, before the procedure.
static __declspec(thread) char t_block[256 * 1024] = {1};
static HANDLE g_never;
static int g_kind;
static bool g_stopAtDetach;
static Shared* g_sh;

static void LineToShared(const char* line)
{
	if (!g_sh) return;
	InterlockedIncrement(&g_sh->lines);
	strncpy_s(g_sh->line, sizeof(g_sh->line), line, _TRUNCATE);
}

static DWORD WINAPI SecondWorker(LPVOID)
{
	ProxyThreadStop::WaitStopOr(g_second, NULL, INFINITE);
	ProxyThreadStop::Leave(g_second);
}

static DWORD WINAPI Worker(LPVOID)
{
	InterlockedExchangeAdd(&g_sh->ticks, t_block[0] - 1);  // uses the block
	for (;;)
	{
		if (g_kind != 1 && ProxyThreadStop::StopAsked(g_w)) break;
		InterlockedIncrement(&g_sh->ticks);
		if (g_kind == 1) WaitForSingleObject(g_never, INFINITE);  // held inside its work
		if (g_kind == 0 && ProxyThreadStop::WaitStopOr(g_w, NULL, 1)) break;
	}
	if (g_kind == 3) return 0;  // the negative control: the return path, no leaving flag
	ProxyThreadStop::Leave(g_w);
}

extern "C" __declspec(dllexport) int Start(int kind, int stopAtDetach)
{
	g_kind = kind;
	g_stopAtDetach = stopAtDetach != 0;
	g_never = CreateEventW(NULL, TRUE, FALSE, NULL);
	return ProxyThreadStop::Start(g_w, Worker, NULL) ? 1 : 0;
}

extern "C" __declspec(dllexport) int Begun()
{
	return g_w.started;
}

extern "C" __declspec(dllexport) int StartSecond()
{
	return ProxyThreadStop::Start(g_second, SecondWorker, NULL) ? 1 : 0;
}

extern "C" __declspec(dllexport) int StopSecond()
{
	return (int)ProxyThreadStop::Stop(g_second, false, 1000, "second worker", LineToShared, NULL);
}

// The line about a late thread, as proxy_rt.cpp asks for it: 1 when there was one, naming the first worker's thread.
extern "C" __declspec(dllexport) int LateLine()
{
#ifdef TS_OLD_HEADER
	return 0;
#else
	char line[400], tid[40];
	if (!ProxyThreadStop::LateLine(line, sizeof(line))) return 0;
	LineToShared(line);
	_snprintf_s(tid, sizeof(tid), _TRUNCATE, "thread %lu ", (unsigned long)g_w.tid);
	return strstr(line, tid) != NULL ? 1 : 2;
#endif
}

extern "C" __declspec(dllexport) int StopOrderly(DWORD timeoutMs, DWORD* ms)
{
	return (int)ProxyThreadStop::Stop(g_w, false, timeoutMs, "test worker", LineToShared, ms);
}

BOOL WINAPI DllMain(HMODULE, DWORD why, LPVOID reserved)
{
	if (why == DLL_PROCESS_ATTACH)
	{
		g_sh = OpenShared();
		if (g_sh) InterlockedIncrement(&g_sh->attaches);
	}
	if (why == DLL_PROCESS_DETACH && reserved == NULL && g_sh && g_stopAtDetach)
	{
		DWORD ms = 0;
		g_sh->detachResult = (LONG)ProxyThreadStop::Stop(g_w, true, 300, "test worker", LineToShared, &ms);
		g_sh->detachMs = (LONG)ms;
	}
	return TRUE;
}
#else
// The results as proxy_thread_stop.h numbers them.
enum
{
	kNoThread = 0,
	kJoined,
	kLeft,
	kPinned,
	kParked,
	kNotStarted
};

static const char* g_dll;
static Shared* g_sh;
static int g_fails;

static void Check(const char* name, bool ok, const char* detail)
{
	printf("%s %s%s%s\n", ok ? "ok  " : "FAIL", name, detail && *detail ? "  " : "", detail ? detail : "");
	if (!ok) ++g_fails;
	fflush(stdout);
}

typedef int (*StartFn)(int, int);
typedef int (*StopFn)(DWORD, DWORD*);
typedef int (*PlainFn)();

static double NowMs()
{
	LARGE_INTEGER f, c;
	QueryPerformanceFrequency(&f);
	QueryPerformanceCounter(&c);
	return 1000.0 * (double)c.QuadPart / (double)f.QuadPart;
}

// Another thread holds the loader lock for ms: no new thread reaches its procedure meanwhile.
static HANDLE g_held;
static DWORD WINAPI HoldLoader(LPVOID ms)
{
	typedef LONG(NTAPI * LockFn)(ULONG, ULONG*, ULONG_PTR*);
	typedef LONG(NTAPI * UnlockFn)(ULONG, ULONG_PTR);
	const HMODULE nt = GetModuleHandleA("ntdll.dll");
	const LockFn lock = reinterpret_cast<LockFn>(GetProcAddress(nt, "LdrLockLoaderLock"));
	const UnlockFn unlock = reinterpret_cast<UnlockFn>(GetProcAddress(nt, "LdrUnlockLoaderLock"));
	ULONG_PTR cookie = 0;
	if (lock && unlock && lock(0, NULL, &cookie) == 0)
	{
		SetEvent(g_held);
		Sleep((DWORD)(ULONG_PTR)ms);
		unlock(0, cookie);
	}
	return 0;
}

static HANDLE Hold(DWORD ms)
{
	if (!g_held) g_held = CreateEventA(NULL, FALSE, FALSE, NULL);
	HANDLE t = CreateThread(NULL, 0, HoldLoader, (LPVOID)(ULONG_PTR)ms, 0, NULL);
	if (WaitForSingleObject(g_held, 5000) != WAIT_OBJECT_0) printf("FAIL: the loader lock was not taken\n"), ++g_fails;
	return t;
}

static int ByValue(const void* a, const void* b)
{
	const double x = *(const double*)a, y = *(const double*)b;
	return x < y ? -1 : x > y;
}

static bool Mapped(HMODULE h)
{
	MEMORY_BASIC_INFORMATION mbi;
	return VirtualQuery(h, &mbi, sizeof(mbi)) && mbi.State == MEM_COMMIT;
}

static HMODULE LoadAndStart(int kind, int stopAtDetach)
{
	HMODULE h = LoadLibraryA(g_dll);
	if (!h) return NULL;
	StartFn start = reinterpret_cast<StartFn>(GetProcAddress(h, "Start"));
	if (!start || !start(kind, stopAtDetach)) return NULL;
	return h;
}

static void Reset()
{
	g_sh->detachResult = -1;
	g_sh->detachMs = 0;
	g_sh->lines = 0;
	g_sh->ticks = 0;
	g_sh->line[0] = 0;
}

static void WaitTicks(LONG n)
{
	for (int i = 0; i < 2000 && g_sh->ticks < n; ++i) Sleep(1);
}

int main(int argc, char** argv)
{
	if (argc < 3) return 2;
	const char* c = argv[1];
	g_dll = argv[2];
	g_sh = OpenShared();
	if (!g_sh) return 2;
	char d[500];

	if (!strcmp(c, "orderly"))
	{
		// Before the loader lock: joined on the handle, then the unload has nothing to stop.
		Reset();
		HMODULE h = LoadAndStart(0, 1);
		Check("orderly: loaded and started", h != NULL, "");
		if (!h) return 1;
		WaitTicks(5);
		DWORD ms = 0;
		const int r = reinterpret_cast<StopFn>(GetProcAddress(h, "StopOrderly"))(1000, &ms);
		_snprintf_s(d, sizeof(d), _TRUNCATE, "result %d in %lu ms", r, ms);
		Check("orderly: Stop before the loader lock joins the thread (kJoined, < 200 ms)", r == kJoined && ms < 200, d);
		FreeLibrary(h);
		_snprintf_s(d, sizeof(d), _TRUNCATE, "detach result %ld", g_sh->detachResult);
		Check("orderly: the detach finds no thread (kNoThread) and the image is unmapped", g_sh->detachResult == kNoThread && !Mapped(h), d);
		Check("orderly: no LOUD line", g_sh->lines == 0, g_sh->line);
	}
	else if (!strcmp(c, "detach"))
	{
		// Under the loader lock: the thread leaves by ExitThread, the detach sees it out of the image, nothing waits.
		Reset();
		HMODULE h = LoadAndStart(0, 1);
		Check("detach: loaded and started", h != NULL, "");
		if (!h) return 1;
		WaitTicks(5);
		const DWORD t0 = GetTickCount();
		FreeLibrary(h);
		const DWORD took = GetTickCount() - t0;
		_snprintf_s(d, sizeof(d), _TRUNCATE, "result %ld in %ld ms, FreeLibrary %lu ms", g_sh->detachResult, g_sh->detachMs, took);
		Check("detach: Stop under the loader lock: kLeft within 100 ms", g_sh->detachResult == kLeft && g_sh->detachMs < 100, d);
		Sleep(300);  // the thread finishes its exit after the image is gone
		Check("detach: image unmapped, the host alive 300 ms later, no LOUD line", !Mapped(h) && g_sh->lines == 0, g_sh->line);
	}
	else if (!strcmp(c, "race"))
	{
		// The shortest path from the stop to Leave, 300 load/unload cycles under the loader lock: never a crash.
		int left = 0, joined = 0, notStarted = 0, other = 0;
		DWORD maxMs = 0;
		for (int i = 0; i < 300; ++i)
		{
			Reset();
			HMODULE h = LoadAndStart(2, 1);
			if (!h)
			{
				++other;
				break;
			}
			if (i % 3 == 0) WaitTicks(1);  // mixes stops before the first tick and during the loop
			FreeLibrary(h);
			if (g_sh->detachResult == kLeft) ++left;
			else if (g_sh->detachResult == kJoined) ++joined;
			else if (g_sh->detachResult == kNotStarted) ++notStarted;
			else ++other;
			if ((DWORD)g_sh->detachMs > maxMs) maxMs = (DWORD)g_sh->detachMs;
			if (Mapped(h)) ++other;
		}
		Sleep(300);
		_snprintf_s(d, sizeof(d), _TRUNCATE, "%d left, %d joined, %d never started, %d other; longest stop %lu ms", left,
		            joined, notStarted, other, maxMs);
		// Every third cycle waits for a tick, so at least 100 threads were in their loop when stopped.
		Check("race: 300 cycles under the loader lock, each kLeft, kJoined or kNotStarted (no wait), each image unmapped, "
		      "the host alive",
		      other == 0 && left + joined + notStarted == 300 && left + joined >= 100 && maxMs < 100, d);
	}
	else if (!strcmp(c, "parked"))
	{
		// A thread held inside its work: under the loader lock it is left suspended with one LOUD line, never killed.
		Reset();
		HMODULE h = LoadAndStart(1, 1);
		Check("parked: loaded and started", h != NULL, "");
		if (!h) return 1;
		WaitTicks(1);
		FreeLibrary(h);
		_snprintf_s(d, sizeof(d), _TRUNCATE, "result %ld after %ld ms; line: %s", g_sh->detachResult, g_sh->detachMs, g_sh->line);
		Check("parked: kParked after the 300 ms bound, one LOUD line naming the thread", g_sh->detachResult == kParked &&
		      g_sh->detachMs >= 250 && g_sh->lines == 1 && strstr(g_sh->line, "LOUD: thread stop: the test worker") != NULL, d);
		Sleep(300);
		Check("parked: image unmapped, the host alive 300 ms later (the parked thread runs nothing)", !Mapped(h), "");
	}
	else if (!strcmp(c, "pinned"))
	{
		// A thread held inside its work, stopped before the loader lock: the image is pinned, one LOUD line; FreeLibrary
		// then leaves it mapped and a second LoadLibrary returns it without DLL_PROCESS_ATTACH.
		Reset();
		g_sh->attaches = 0;
		HMODULE h = LoadAndStart(1, 1);
		Check("pinned: loaded and started", h != NULL, "");
		if (!h) return 1;
		WaitTicks(1);
		DWORD ms = 0;
		const int r = reinterpret_cast<StopFn>(GetProcAddress(h, "StopOrderly"))(300, &ms);
		_snprintf_s(d, sizeof(d), _TRUNCATE, "result %d after %lu ms; line: %s", r, ms, g_sh->line);
		Check("pinned: kPinned after the 300 ms bound, one LOUD line saying pinned", r == kPinned && ms >= 250 &&
		      g_sh->lines == 1 && strstr(g_sh->line, "is pinned") != NULL, d);
		FreeLibrary(h);
		Check("pinned: FreeLibrary leaves the image mapped (no detach ran)", Mapped(h) && g_sh->detachResult == -1, "");
		HMODULE h2 = LoadLibraryA(g_dll);
		_snprintf_s(d, sizeof(d), _TRUNCATE, "first %p, second %p, attaches %ld", h, h2, g_sh->attaches);
		Check("pinned: a second LoadLibrary returns the same image without an attach", h2 == h && g_sh->attaches == 1, d);
	}
	else if (!strcmp(c, "returns"))
	{
		// Negative control: a thread that ends by returning sets no leaving flag; under the loader lock its handle never
		// signals, so the check must NOT call it out of the image: kParked (the old form cannot be stopped this way).
		Reset();
		HMODULE h = LoadAndStart(3, 1);
		Check("returns: loaded and started", h != NULL, "");
		if (!h) return 1;
		WaitTicks(5);
		FreeLibrary(h);
		_snprintf_s(d, sizeof(d), _TRUNCATE, "result %ld after %ld ms", g_sh->detachResult, g_sh->detachMs);
		Check("returns (negative): no leaving flag, the handle not signalled under the loader lock: kParked, not kLeft",
		      g_sh->detachResult == kParked, d);
	}
	else if (!strcmp(c, "begun"))
	{
		// Ticket 5951: the loader lock is held for 30 ms while Start is called: Start returns when the thread runs, not before.
		int begun = 0, left = 0;
		for (int i = 0; i < 10; ++i)
		{
			Reset();
			HMODULE h = LoadLibraryA(g_dll);
			if (!h) break;
			const StartFn start = reinterpret_cast<StartFn>(GetProcAddress(h, "Start"));
			const PlainFn is = reinterpret_cast<PlainFn>(GetProcAddress(h, "Begun"));
			const HANDLE t = Hold(30);
			start(0, 1);
			begun += is();
			WaitForSingleObject(t, 5000);
			CloseHandle(t);
			WaitTicks(1);
			FreeLibrary(h);
			left += g_sh->detachResult == kLeft;
		}
		_snprintf_s(d, sizeof(d), _TRUNCATE, "%d of 10 threads ran when Start returned, %d left in order", begun, left);
		Check("begun: Start returns when the thread is in its procedure, though the loader lock was held", begun == 10 && left == 10, d);
	}
	else if (!strcmp(c, "unload"))
	{
		// Ticket 5951: freed at once after Start. Before the ticket: threads suspended in ntdll's start of a thread, and now
		// and then a FreeLibrary that never returns (the caller's time limit finds it).
		const int n = argc > 3 && atoi(argv[3]) > 0 ? atoi(argv[3]) : 300;
		double* us = (double*)calloc(n, sizeof(double));
		int notStarted = 0, other = 0;
		double longest = 0;
		for (int i = 0; i < n; ++i)
		{
			Reset();
			HMODULE h = LoadLibraryA(g_dll);
			if (!h)
			{
				++other;
				break;
			}
			const StartFn start = reinterpret_cast<StartFn>(GetProcAddress(h, "Start"));
			double t0 = NowMs();
			start(i % 2 ? 2 : 0, 1);
			us[i] = 1000 * (NowMs() - t0);
			t0 = NowMs();
			FreeLibrary(h);
			if (NowMs() - t0 > longest) longest = NowMs() - t0;
			if (g_sh->detachResult == kNotStarted) ++notStarted;
			else if (g_sh->detachResult != kLeft && g_sh->detachResult != kJoined) ++other;
			else if (g_sh->lines) ++other;
			if (Mapped(h)) ++other;
			if (i % 100 == 99) printf("  %d unloads, %d threads never started\n", i + 1, notStarted), fflush(stdout);
		}
		Sleep(300);
		qsort(us, n, sizeof(double), ByValue);
		printf("  Start took: median %.0f us, 99th percentile %.0f us, longest %.0f us\n", us[n / 2], us[n * 99 / 100], us[n - 1]);
		_snprintf_s(d, sizeof(d), _TRUNCATE, "%d unloads, %d threads never started, %d other; longest FreeLibrary %.1f ms", n,
		            notStarted, other, longest);
		Check("unload: freed at once after Start: every thread had begun and left in order", !notStarted && !other, d);
	}
	else if (!strcmp(c, "late"))
	{
		// Ticket 5951: the thread cannot begin for 1.6 s: Start waits 1 s, no later Start waits, and one line tells it, once.
		Reset();
		HMODULE h = LoadLibraryA(g_dll);
		if (!h) return 1;
		const StartFn start = reinterpret_cast<StartFn>(GetProcAddress(h, "Start"));
		const PlainFn second = reinterpret_cast<PlainFn>(GetProcAddress(h, "StartSecond"));
		const PlainFn stopSecond = reinterpret_cast<PlainFn>(GetProcAddress(h, "StopSecond"));
		const PlainFn lateLine = reinterpret_cast<PlainFn>(GetProcAddress(h, "LateLine"));
		const int before = lateLine();
		const HANDLE t = Hold(1600);
		double t0 = NowMs();
		const int a = start(0, 1);
		const double first = NowMs() - t0;
		t0 = NowMs();
		const int b = second();
		const double then = NowMs() - t0;
		const int said = lateLine(), again = lateLine();
		_snprintf_s(d, sizeof(d), _TRUNCATE, "the first %.0f ms, the second %.0f ms", first, then);
		Check("late: Start gives up after 1 s; the next Start waits no more", a && b && first >= 900 && first < 1500 && then < 100, d);
		_snprintf_s(d, sizeof(d), _TRUNCATE, "before %d, then %d and %d: %s", before, said, again, g_sh->line);
		Check("late: one line, once, naming the thread", before == 0 && said == 1 && again == 0 && g_sh->lines == 1, d);
		WaitForSingleObject(t, 5000);
		WaitTicks(3);
		const int s2 = stopSecond();
		FreeLibrary(h);
		_snprintf_s(d, sizeof(d), _TRUNCATE, "ticks %ld, the second's stop %d, the detach %ld", g_sh->ticks, s2, g_sh->detachResult);
		Check("late: both threads work once the lock is free, and stop in order", g_sh->ticks >= 3 && s2 == kJoined &&
		      g_sh->detachResult == kLeft && !Mapped(h), d);
	}
	else
	{
		printf("thread_stop_host: unknown case %s\n", c);
		return 2;
	}
	printf("thread_stop_host: %s %s\n", g_fails ? "FAIL" : "PASS", c);
	return g_fails ? 1 : 0;
}
#endif
