// Ticket 5785: offline test of proxy/src/proxy_log_queue.h (vpproxy.log's ring and writer thread) with a stand-in for the
// disk: a memory file whose writes can be held, cut in half or be slow. The case "fault" also links the real
// proxy_crash_filter.cpp, "exit" is a DLL whose DLL_PROCESS_DETACH writes the queued lines (LQ_DLL). No game.
//
// Usage: log_queue_test.exe <case> [path]; prints "FAIL ..." lines and "log_queue_test: PASS|FAIL <case>"; 0 = pass.
// SPDX-License-Identifier: GPL-3.0-or-later
#include <windows.h>
#include <share.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

#include "proxy_log_queue.h"
#ifndef LQ_DLL
#include "proxy_crash_filter.h"
#endif

namespace LQ = ProxyLogQueue;
static LQ::Queue g_q;
static LARGE_INTEGER g_f, g_t0;

static double Now()
{
	LARGE_INTEGER t;
	QueryPerformanceCounter(&t);
	return (double)(t.QuadPart - g_t0.QuadPart) / (double)g_f.QuadPart;
}

static HANDLE OpenLog(const char* path)
{
	return CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
}

static void Line(const char* what, int k, bool loud)
{
	char b[300];
	_snprintf_s(b, sizeof(b), _TRUNCATE, "[%10.6f] [%5u] %s%s %d\n", Now(), (unsigned)GetCurrentThreadId(), loud ? "LOUD: " : "",
	            what, k);
	LQ::Write(g_q, b, loud);
}

#ifdef LQ_DLL
// ------------------------------------------------------------------------------------------------ the DLL of case exit
static DWORD DeadDisk(HANDLE f, LONGLONG at, const char* p, DWORD n)
{
	if (GetCurrentThreadId() == g_q.worker.tid) Sleep(INFINITE);  // the writer is inside a write when the process ends
	return LQ::FileWrite(f, at, p, n);
}

extern "C" __declspec(dllexport) int Run(const char* path, int held)
{
	LQ::SetFile(g_q, OpenLog(path));
	Line("direct", 0, false);
	if (held) g_q.write = &DeadDisk;
	if (!LQ::Start(g_q)) return 1;
	for (int k = 1; k <= 100; ++k) Line("queued", k, k % 10 == 0);
	if (!held) return 0;  // the process ends right after its last (LOUD) line
	Sleep(200);
	return g_q.owner == (LONG)g_q.worker.tid ? 0 : 2;  // the dead holder
}

BOOL APIENTRY DllMain(HMODULE, DWORD reason, LPVOID reserved)
{
	if (reason == DLL_PROCESS_ATTACH)
	{
		QueryPerformanceFrequency(&g_f);
		QueryPerformanceCounter(&g_t0);
		LQ::Init(g_q, &Now);
	}
	else if (reason == DLL_PROCESS_DETACH && reserved != NULL)
		LQ::Exit(g_q);
	return TRUE;
}
#else
// ------------------------------------------------------------------------------------------------ the stand-in disk
static char g_mem[8 * 1024 * 1024];
static volatile LONG g_memLen;
static CRITICAL_SECTION g_disk;        // one write at a time, as on a file
static volatile LONG g_holdWriter;     // 1: the writer thread's next write is held until g_open
static volatile LONG g_held;           // writes held so far
static int g_part;                     // of a held write: 0 nothing, 1 half, 2 all is in the file before the hold
static HANDLE g_open;
static volatile LONG g_delayMs;
static int g_fails;

static void MemAdd(LONGLONG at, const char* p, DWORD n)
{
	EnterCriticalSection(&g_disk);
	if (at >= 0 && at <= g_memLen && at + n <= (LONGLONG)sizeof(g_mem))
	{
		memcpy(g_mem + at, p, n);
		if (at + n > g_memLen) g_memLen = (LONG)(at + n);
	}
	else
		printf("FAIL a write to a wrong place: %ld of %ld\n", (long)at, (long)g_memLen), ++g_fails;
	LeaveCriticalSection(&g_disk);
}

static DWORD MemWrite(HANDLE, LONGLONG at, const char* p, DWORD n)
{
	if (g_delayMs) Sleep((DWORD)g_delayMs);
	if (g_holdWriter && GetCurrentThreadId() == g_q.worker.tid)
	{
		InterlockedExchange(&g_holdWriter, 0);
		const DWORD now = g_part == 0 ? 0 : g_part == 1 ? n / 2 : n;
		MemAdd(at, p, now);
		InterlockedIncrement(&g_held);
		WaitForSingleObject(g_open, INFINITE);
		MemAdd(at + now, p + now, n - now);  // the rest arrives when the disk answers
		return n;
	}
	MemAdd(at, p, n);
	return n;
}

static void Check(bool ok, const char* what, long a = 0, long b = 0)
{
	if (ok) return;
	++g_fails;
	printf("FAIL %s (%ld, %ld)\n", what, a, b);
}

static std::vector<std::string> Lines(const char* p, size_t n)
{
	std::vector<std::string> v;
	size_t s = 0;
	for (size_t i = 0; i < n; ++i)
		if (p[i] == '\n')
		{
			v.push_back(std::string(p + s, i - s));
			s = i + 1;
		}
	Check(s == n, "the log ends with a whole line", (long)s, (long)n);
	return v;
}
static std::vector<std::string> MemLines() { return Lines(g_mem, (size_t)g_memLen); }

static int Count(const std::vector<std::string>& v, const char* w)
{
	int c = 0;
	for (size_t i = 0; i < v.size(); ++i) c += v[i].find(w) != std::string::npos;
	return c;
}
static int Index(const std::vector<std::string>& v, const char* w)
{
	for (size_t i = 0; i < v.size(); ++i)
		if (v[i].find(w) != std::string::npos) return (int)i;
	return -1;
}
// The numbers behind "<what> ", in the log's order: each once, rising by one from `from` to `to`
static void Exactly(const std::vector<std::string>& v, const char* what, int from, int to)
{
	const std::string key = std::string(" ") + what + " ";
	int want = from;
	for (size_t i = 0; i < v.size(); ++i)
	{
		const size_t at = v[i].find(key);
		if (at == std::string::npos) continue;
		const int k = atoi(v[i].c_str() + at + key.size());
		Check(k == want, "each line once and in order", k, want);
		want = k + 1;
	}
	Check(want == to + 1, "the last line is there", want - 1, to);
}

static bool Until(volatile LONG& v, LONG at, DWORD ms)
{
	const DWORD t0 = GetTickCount();
	while (v < at && GetTickCount() - t0 < ms) Sleep(1);
	return v >= at;
}
static void UntilEmpty(DWORD ms)
{
	const DWORD t0 = GetTickCount();
	while (g_q.tail != g_q.head && GetTickCount() - t0 < ms) Sleep(1);
	Sleep(30);
}

static void UseMem()
{
	g_q.write = &MemWrite;
	LQ::SetFile(g_q, (HANDLE)1);
}

// ------------------------------------------------------------------------------------------------ the cases
// proxy_rt.cpp's LogRaw before this ticket, with the stand-in for WriteFile
static CRITICAL_SECTION g_oldLock;
static void OldLogRaw(const char* text)
{
	EnterCriticalSection(&g_oldLock);
	DWORD w = 0;
	if (g_q.file == (HANDLE)1) MemWrite(g_q.file, g_memLen, text, (DWORD)strlen(text));
	else WriteFile(g_q.file, text, (DWORD)strlen(text), &w, NULL);
	LeaveCriticalSection(&g_oldLock);
}

static void CaseBlock()
{
	UseMem();
	g_delayMs = 5000;
	double t = Now();
	OldLogRaw("before\n");
	const double before = (Now() - t) * 1000;
	Check(before >= 4900, "today's way: the caller waits for the disk (ms)", (long)before);
	g_delayMs = 0;
	g_memLen = 0;
	LQ::SetFile(g_q, (HANDLE)1);
	Check(LQ::Start(g_q), "the writer starts");
	g_delayMs = 5000;
	double worst = 0;
	const double t0 = Now();
	for (int k = 1; k <= 100; ++k)
	{
		t = Now();
		Line("frame", k, k % 25 == 0);
		const double ms = (Now() - t) * 1000;
		if (ms > worst) worst = ms;
		Sleep(10);
	}
	printf("info: one line with a write of 5 s: before %.0f ms; now at most %.3f ms over 100 lines in %.0f ms\n", before, worst,
	       (Now() - t0) * 1000);
	Check(worst < 1000, "the caller does not wait (ms)", (long)worst);
	Check(g_memLen == 0, "the disk had not answered yet", g_memLen);
	Sleep(5500);
	g_delayMs = 0;
	UntilEmpty(12000);
	const std::vector<std::string> v = MemLines();
	Exactly(v, "frame", 1, 100);
	Check(Count(v, "log writer: a write of") >= 1, "the slow write has its line");
	Check(LQ::Stop(g_q, false, 12000, NULL, NULL) == ProxyThreadStop::kJoined, "stopped");
}

static volatile LONG g_go;
static DWORD WINAPI OrderThread(LPVOID arg)
{
	const int id = (int)(INT_PTR)arg;
	char what[16];
	sprintf_s(what, "t%d", id);
	for (int k = 1; k <= 2000; ++k)
	{
		Line(what, k, true);
		if (k == 700) InterlockedIncrement(&g_go);
		if (k == 700)
			while (g_go < 100) Sleep(0);
		if (k == 1400) InterlockedIncrement(&g_go);
	}
	return 0;
}

static void CaseOrder()  // direct, then queued, then direct again, under 8 threads: no line lost, each thread's order
{
	g_q.head = g_q.tail = (LONG)0xFFFF0123;  // the running count wraps on the way (a log of 4 GB)
	UseMem();
	HANDLE h[8];
	for (int i = 0; i < 8; ++i) h[i] = CreateThread(NULL, 0, OrderThread, (LPVOID)(INT_PTR)i, 0, NULL);
	Until(g_go, 8, 60000);
	Check(LQ::Start(g_q), "the writer starts");
	InterlockedExchangeAdd(&g_go, 100);
	Until(g_go, 100 + 8 + 4, 60000);
	Check(LQ::Stop(g_q, false, 10000, NULL, NULL) == ProxyThreadStop::kJoined, "stopped while lines come");
	WaitForMultipleObjects(8, h, TRUE, 60000);
	const std::vector<std::string> v = MemLines();
	Check(v.size() == 16000, "all lines", (long)v.size(), 16000);
	for (int i = 0; i < 8; ++i)
	{
		char what[16];
		sprintf_s(what, "t%d", i);
		Exactly(v, what, 1, 2000);
	}
	Check(g_q.dropped == 0, "nothing dropped");
}

static DWORD WINAPI LoudThread(LPVOID)
{
	for (int k = 21; k <= 520; ++k) Line("must", k, true);
	return 0;
}

static void CaseOverflow()
{
	UseMem();
	LQ::Start(g_q);
	g_holdWriter = 1;
	Line("first", 0, false);
	Check(Until(g_held, 1, 5000), "the writer is in its write");
	const double t = Now();
	for (int k = 1; k <= 2000; ++k)
	{
		Line("plain ................................................................................................", k, false);
		if (k % 100 == 0) Line("must", k / 100, true);
	}
	Check((Now() - t) * 1000 < 1500, "nobody waited (ms)", (long)((Now() - t) * 1000));
	const long dropped = (long)g_q.dropLines;
	Check(dropped > 1000, "ordinary lines were dropped", dropped);
	HANDLE h = CreateThread(NULL, 0, LoudThread, NULL, 0, NULL);  // more LOUD lines than the reserve holds
	Check(WaitForSingleObject(h, 1000) == WAIT_TIMEOUT, "a LOUD line without room waits");
	SetEvent(g_open);
	Check(WaitForSingleObject(h, 10000) == WAIT_OBJECT_0, "... and goes on when the disk answers");
	UntilEmpty(5000);
	Line("after", 1, false);
	UntilEmpty(5000);
	const std::vector<std::string> v = MemLines();
	Exactly(v, "must", 1, 520);
	const int plain = Count(v, "plain ...");
	Check(plain + dropped == 2000, "every ordinary line is there or counted", plain, dropped);
	Check(Count(v, "LOUD: log:") == 1, "one line about the drops", Count(v, "LOUD: log:"));
	char w[80];
	sprintf_s(w, "LOUD: log: %ld lines", dropped);
	Check(Index(v, w) > 0 && Index(v, w) < Index(v, "after 1"), "it has the number and stands before the next line", Index(v, w));
	Check(LQ::Stop(g_q, false, 5000, NULL, NULL) == ProxyThreadStop::kJoined, "stopped");
}

static DWORD WINAPI FrozenInPut(LPVOID)
{
	EnterCriticalSection(&g_q.put);  // a thread that is never run again while it copies its line
	memset(g_q.ring + ((DWORD)g_q.tail & (LQ::kRing - 1)), '#', 50);  // not published
	InterlockedExchange(&g_go, 1);
	Sleep(INFINITE);
	return 0;
}

static const char kCrash[] = "the filter's line\n";

// part: what of the held write is in the file
static void CaseCrash(int part)
{
	UseMem();
	LQ::Start(g_q);
	g_part = part;
	g_holdWriter = 1;
	Line("line", 1, false);
	Check(Until(g_held, 1, 5000), "the writer is in its write");
	int k = 2;
	while (!g_q.dropping) Line("line", k++, false);  // full
	const int last = k - 2;
	CreateThread(NULL, 0, FrozenInPut, NULL, 0, NULL);
	Until(g_go, 1, 5000);
	SuspendThread(g_q.worker.thread);
	const double t = Now();
	LQ::Crash(g_q, kCrash, sizeof(kCrash) - 1);
	const long ms = (long)((Now() - t) * 1000);
	printf("info: crash with a full queue, the lock held and the writer frozen in its write: %ld ms\n", ms);
	Check(ms >= 400 && ms < 3000, "bounded (ms)", ms);
	const std::vector<std::string> v = MemLines();
	Exactly(v, "line", 1, last);
	Check(v.size() >= 2 && v.back() == "the filter's line", "the filter's line is the last");
	Check(Count(v, "lines were dropped before this one") == 1, "the drops are said");
	const std::string was(g_mem, (size_t)g_memLen);
	SetEvent(g_open);
	ResumeThread(g_q.worker.thread);
	Sleep(300);
	Check(was == std::string(g_mem, (size_t)g_memLen) && g_q.head == g_q.tail && g_q.owner == 0,
	      "the writer that comes back changes nothing", g_memLen, (long)was.size());
}

static void CaseStuck()  // the disk does not answer at all: the filter gives its line up, the process can end
{
	UseMem();
	LQ::Start(g_q);
	g_holdWriter = 1;
	Line("line", 1, false);
	Until(g_held, 1, 5000);
	for (int k = 2; k <= 20; ++k) Line("line", k, false);
	double t = Now();
	LQ::Crash(g_q, kCrash, sizeof(kCrash) - 1);
	const long ms = (long)((Now() - t) * 1000);
	printf("info: crash with a disk that stands still: %ld ms\n", ms);
	Check(ms >= 2900 && ms < 6000, "the filter's wait has an end (ms)", ms);
	Check(g_memLen == 0, "nothing written");
	SetEvent(g_open);
	UntilEmpty(5000);
	Exactly(MemLines(), "line", 1, 20);
}

static DWORD WINAPI FrozenHolder(LPVOID)
{
	LQ::Acquire(g_q, LQ::kFrozenMs, INFINITE);
	InterlockedExchange(&g_go, 1);
	SuspendThread(GetCurrentThread());
	LQ::Drain(g_q, 4 * LQ::kRing, NULL);
	LQ::Release(g_q);
	return 0;
}

static void CaseThaw()  // a holder frozen before its write: taken over; resumed after the ring went round, it writes nothing
{
	UseMem();
	HANDLE h = CreateThread(NULL, 0, FrozenHolder, NULL, 0, NULL);
	Until(g_go, 1, 5000);
	Sleep(50);
	const double t = Now();
	Line("line", 1, false);  // direct: waits until the holder counts as frozen
	const long ms = (long)((Now() - t) * 1000);
	Check(ms >= 1900 && ms < 5000, "taken after the bound (ms)", ms);
	int k = 2;
	while ((DWORD)g_q.head < LQ::kRing + 1000) Line("line", k++, false);
	Check(LQ::Acquire(g_q, LQ::kFrozenMs, INFINITE) == LQ::kGot, "this thread holds it now");
	bool wake = false;
	LQ::Put(g_q, "pending\n", 8, true, &wake);
	const LONG len = g_memLen;
	ResumeThread(h);
	Check(WaitForSingleObject(h, 5000) == WAIT_OBJECT_0, "the old holder leaves");
	Check(g_memLen == len && g_q.owner == (LONG)GetCurrentThreadId(), "it wrote nothing and took nothing", g_memLen, len);
	LQ::Drain(g_q, 4 * LQ::kRing, NULL);
	LQ::Release(g_q);
	const std::vector<std::string> v = MemLines();
	Exactly(v, "line", 1, k - 1);
	Check(v.back() == "pending", "the pending line is the last");
}

static volatile LONG g_failNext;
static DWORD FailWrite(HANDLE f, LONGLONG at, const char* p, DWORD n)
{
	if (InterlockedExchange(&g_failNext, 0)) return 0;  // a full disk: the line is lost, as before
	return MemWrite(f, at, p, n);
}

static void CaseFailed()
{
	UseMem();
	g_q.write = &FailWrite;
	Line("line", 1, false);
	g_failNext = 1;
	Line("lost", 1, false);
	Line("line", 2, false);  // MemAdd refuses a write behind the end: a hole
	const std::vector<std::string> v = MemLines();
	Check(v.size() == 2, "two lines", (long)v.size());
	Exactly(v, "line", 1, 2);
}

static DWORD CrashInWrite(HANDLE f, LONGLONG at, const char* p, DWORD n)
{
	if (GetCurrentThreadId() == g_q.worker.tid && InterlockedExchange(&g_holdWriter, 0))
	{
		MemAdd(at, p, n / 2);
		LQ::Crash(g_q, kCrash, sizeof(kCrash) - 1);  // the filter runs on the thread that faulted: the writer itself
		InterlockedExchange(&g_go, 1);
		Sleep(INFINITE);
	}
	return MemWrite(f, at, p, n);
}

static void CaseSelf()
{
	UseMem();
	g_q.write = &CrashInWrite;
	LQ::Start(g_q);
	g_holdWriter = 1;
	Line("line", 1, false);
	Check(Until(g_go, 1, 5000), "no wait for itself");
	const std::vector<std::string> v = MemLines();
	Exactly(v, "line", 1, 1);
	Check(v.back() == "the filter's line", "the filter's line is the last");
}

static void CaseDead()  // the process's end: the writer died inside a write, another thread inside the copy
{
	UseMem();
	LQ::Start(g_q);
	g_part = 1;
	g_holdWriter = 1;
	Line("line", 1, false);
	Until(g_held, 1, 5000);
	for (int k = 2; k <= 50; ++k) Line("line", k, false);
	HANDLE h = CreateThread(NULL, 0, FrozenInPut, NULL, 0, NULL);
	Until(g_go, 1, 5000);
	TerminateThread(g_q.worker.thread, 0);
	TerminateThread(h, 0);
	WaitForSingleObject(h, 1000);
	g_q.pieceTick = GetTickCount() - 5000;
	const LONG len = g_memLen;
	LQ::Exit(g_q);
	Check(g_memLen == len, "killed in a write that had stood still for 5 s: no wait for that disk");
	g_q.pieceTick = GetTickCount();
	const double t = Now();
	LQ::Exit(g_q);
	Check((Now() - t) < 1.0, "no wait", (long)((Now() - t) * 1000));
	Exactly(MemLines(), "line", 1, 50);
}

static std::string ReadAll(const char* path)
{
	std::string s;
	FILE* f = _fsopen(path, "rb", _SH_DENYNO);  // the queue has it open for writing (fopen_s would refuse that)
	if (!f) return s;
	char b[4096];
	size_t n;
	while ((n = fread(b, 1, sizeof(b), f)) > 0) s.append(b, n);
	fclose(f);
	return s;
}

static void CaseNoFile()
{
	Check(!LQ::Start(g_q), "no writer without a file");
	Line("nowhere", 1, true);
	LQ::Sync(g_q);
	LQ::Crash(g_q, kCrash, 5);
	LQ::Exit(g_q);
	Check(g_q.lines == 0, "nothing is kept");
	Check(LQ::Stop(g_q, false, 100, NULL, NULL) == ProxyThreadStop::kNoThread, "nothing to stop");
}

static void CaseStop(const char* path)  // a real file; stop, direct lines, start again
{
	LQ::SetFile(g_q, OpenLog(path));
	Line("line", 1, false);
	Check(g_q.head == g_q.tail && ReadAll(path).find("line 1") != std::string::npos, "direct: in the file at once");
	int k = 2;
	for (int round = 0; round < 20; ++round)
	{
		Check(LQ::Start(g_q), "start", round);
		for (int i = 0; i < 100; ++i) Line("line", k++, i % 7 == 0);
		DWORD ms = 0;
		Check(LQ::Stop(g_q, false, 10000, NULL, &ms) == ProxyThreadStop::kJoined, "stop", round);
		Check(g_q.head == g_q.tail, "nothing left in the ring", round);
		Line("line", k++, false);
	}
	std::string big;  // the ini's problems: one text longer than a piece
	for (int i = 0; i < 400; ++i)
	{
		char b[64];
		sprintf_s(b, "a long text of the ini's problems, big %d\n", i);
		big += b;
	}
	LQ::Write(g_q, big.c_str(), false);
	const std::string all = ReadAll(path);
	const std::vector<std::string> v = Lines(all.data(), all.size());
	Exactly(v, "line", 1, k - 1);
	Exactly(v, "big", 0, 399);
	Check(all.find(big) != std::string::npos, "the long text in one piece");
}

static DWORD WINAPI OpenLater(LPVOID)
{
	Sleep(1500);
	SetEvent(g_open);
	return 0;
}

static void CaseLateStop()  // the disk does not answer before the stop's bound: the caller waits for it, as before 5785
{
	UseMem();
	LQ::Start(g_q);
	g_part = 2;
	g_holdWriter = 1;
	Line("line", 1, false);
	Until(g_held, 1, 5000);
	for (int k = 2; k <= 20; ++k) Line("line", k, false);
	CreateThread(NULL, 0, OpenLater, NULL, 0, NULL);
	Check(LQ::Stop(g_q, false, 300, NULL, NULL) == ProxyThreadStop::kPinned, "the bound ran out");
	Line("line", 21, false);
	Check(WaitForSingleObject(g_q.worker.thread, 5000) == WAIT_OBJECT_0, "the writer ends when the disk answers");
	Line("line", 22, false);
	Exactly(MemLines(), "line", 1, 22);
}

static volatile LONG g_nest;
static DWORD NestWrite(HANDLE f, LONGLONG at, const char* p, DWORD n)
{
	if (InterlockedExchange(&g_nest, 0)) Line("inner", 1, true);  // e.g. a vectored handler's line inside the write
	return MemWrite(f, at, p, n);
}

static void CaseNested()
{
	UseMem();
	g_q.write = &NestWrite;
	g_nest = 1;
	Line("outer", 1, false);  // direct
	LQ::Start(g_q);
	g_nest = 1;
	Line("outer", 2, false);  // the writer's
	UntilEmpty(5000);
	const std::vector<std::string> v = MemLines();
	Check(v.size() == 4 && Count(v, "inner 1") == 2, "both inner lines, no hang", (long)v.size());
	LQ::Stop(g_q, false, 5000, NULL, NULL);
}

static void CaseSame(const char* path)  // the same texts by today's way and by the queue: the same bytes
{
	std::string want;
	std::vector<std::string> t;
	for (int k = 0; k < 5000; ++k)
	{
		char b[400];
		_snprintf_s(b, sizeof(b), _TRUNCATE, "[%10.6f] [%5u] %s%.*s %d\n", k * 0.01, 1234u, k % 50 ? "" : "LOUD: ", k % 190,
		            "a line of the usual length, up to some two hundred characters, with UTF-8 text \xC3\xA9 in it, as the proxy "
		            "writes them in an ordinary game, again and again, until the number at its end is reached ......", k);
		t.push_back(b);
		want += b;
	}
	const std::string a = std::string(path) + ".old", b = std::string(path) + ".new";
	g_q.file = OpenLog(a.c_str());
	for (size_t i = 0; i < t.size(); ++i) OldLogRaw(t[i].c_str());
	CloseHandle(g_q.file);
	LQ::SetFile(g_q, OpenLog(b.c_str()));
	LQ::Start(g_q);
	for (size_t i = 0; i < t.size(); ++i)
	{
		LQ::Write(g_q, t[i].c_str(), strstr(t[i].c_str(), "LOUD") != NULL);
		if (i % 100 == 99) LQ::Sync(g_q);  // paced: no overflow, and two threads write out in turn
	}
	LQ::Stop(g_q, false, 10000, NULL, NULL);
	Check(ReadAll(a.c_str()) == want, "today's way: the texts");
	if (g_q.slowWrites) printf("info: the disk was slow: the log has its line, the bytes are not compared\n");
	else Check(ReadAll(b.c_str()) == want, "the queue: the same bytes");
}

static LONG WINAPI Prev(EXCEPTION_POINTERS*) { return EXCEPTION_EXECUTE_HANDLER; }
static void Sink(const char* line, DWORD n) { LQ::Crash(g_q, line, n); }
static DWORD HoldFile(HANDLE f, LONGLONG at, const char* p, DWORD n)  // the writer freezes with half of its write done
{
	if (GetCurrentThreadId() == g_q.worker.tid)
	{
		LQ::FileWrite(f, at, p, n / 2);
		InterlockedIncrement(&g_held);
		SuspendThread(GetCurrentThread());
	}
	return LQ::FileWrite(f, at, p, n);
}

static void CaseFault(const char* path)  // the real filter; the runner reads the two files
{
	SetErrorMode(SEM_NOGPFAULTERRORBOX | SEM_FAILCRITICALERRORS);
	SetUnhandledExceptionFilter(&Prev);
	LQ::SetFile(g_q, OpenLog(path));
	g_q.write = &HoldFile;
	char line[700];
	const std::string rec = std::string(path) + ".exe-crash.txt";
	ProxyCrashFilter::Install(rec.c_str(), g_q.file, GetCurrentThreadId(), &Now, line, sizeof(line));
	ProxyCrashFilter::SetLogSink(&Sink);
	LQ::Start(g_q);
	for (int k = 1; k <= 60; ++k) Line("line", k, false);
	Until(g_held, 1, 5000);
	CreateThread(NULL, 0, FrozenInPut, NULL, 0, NULL);
	Until(g_go, 1, 5000);
	fflush(stdout);
	*(volatile int*)16 = 1;
}

static int CmpD(const void* a, const void* b)
{
	const double x = *(const double*)a, y = *(const double*)b;
	return x < y ? -1 : x > y;
}

// One line by today's way and by the queue, 1 ms apart (an idle writer each time, as in a game), in turns; and the time
// from the call to the line's end in the file.
static void CaseBench(const char* path)
{
	const int N = 3000;
	static double c[3][N];
	const std::string a = std::string(path) + ".old", b = std::string(path) + ".new";
	HANDLE fo = OpenLog(a.c_str()), fn = OpenLog(b.c_str());
	LQ::SetFile(g_q, fn);
	MEMORYSTATUSEX m0, m1;
	m0.dwLength = m1.dwLength = sizeof(m0);
	GlobalMemoryStatusEx(&m0);
	LQ::Start(g_q);
	Sleep(200);
	GlobalMemoryStatusEx(&m1);
	printf("bench: address space: the writer thread %ld KB, the queue %ld KB (static)\n",
	       (long)((m0.ullAvailVirtual - m1.ullAvailVirtual) / 1024), (long)(sizeof(g_q) / 1024));
	char text[220];
	memset(text, 'x', sizeof(text));
	text[173] = '\n';
	text[174] = 0;  // the mean line of the logs counted for the ticket: 174 bytes
	for (int i = 0; i < N; ++i)
	{
		Sleep(1);
		double t = Now();
		EnterCriticalSection(&g_oldLock);
		DWORD w = 0;
		WriteFile(fo, text, (DWORD)strlen(text), &w, NULL);
		LeaveCriticalSection(&g_oldLock);
		c[0][i] = (Now() - t) * 1e6;
		Sleep(1);
		t = Now();
		LQ::Write(g_q, text, false);
		c[1][i] = (Now() - t) * 1e6;
		while (g_q.head != g_q.tail) YieldProcessor();
		c[2][i] = (Now() - t) * 1e6;
	}
	const char* const name[3] = {"today: WriteFile by the caller", "now: the caller's copy and wake", "now: call to written"};
	for (int k = 0; k < 3; ++k)
	{
		qsort(c[k], N, sizeof(double), CmpD);
		printf("bench: %-32s median %.1f us, p95 %.1f, p99 %.1f, max %.1f (n %d)\n", name[k], c[k][N / 2], c[k][N * 95 / 100],
		       c[k][N * 99 / 100], c[k][N - 1], N);
	}
	LQ::Stop(g_q, false, 10000, NULL, NULL);
	CloseHandle(fo);
}

int main(int argc, char** argv)
{
	const std::string c = argc > 1 ? argv[1] : "";
	const char* path = argc > 2 ? argv[2] : "log_queue.log";
	QueryPerformanceFrequency(&g_f);
	QueryPerformanceCounter(&g_t0);
	InitializeCriticalSection(&g_disk);
	InitializeCriticalSection(&g_oldLock);
	g_open = CreateEventW(NULL, TRUE, FALSE, NULL);
	LQ::Init(g_q, &Now);
	if (c == "block") CaseBlock();
	else if (c == "order") CaseOrder();
	else if (c == "overflow") CaseOverflow();
	else if (c == "crash-none") CaseCrash(0);
	else if (c == "crash-half") CaseCrash(1);
	else if (c == "crash-all") CaseCrash(2);
	else if (c == "crash-stuck") CaseStuck();
	else if (c == "thaw") CaseThaw();
	else if (c == "failed") CaseFailed();
	else if (c == "crash-self") CaseSelf();
	else if (c == "dead") CaseDead();
	else if (c == "nofile") CaseNoFile();
	else if (c == "stop") CaseStop(path);
	else if (c == "late-stop") CaseLateStop();
	else if (c == "nested") CaseNested();
	else if (c == "same") CaseSame(path);
	else if (c == "bench") CaseBench(path);
	else if (c == "fault") CaseFault(path);
	else if (c == "exit" || c == "exit-loud")
	{
		typedef int (*RunFn)(const char*, int);
		HMODULE m = LoadLibraryA("log_queue_test.dll");
		RunFn run = m ? (RunFn)GetProcAddress(m, "Run") : NULL;
		const int r = run ? run(path, c == "exit") : -1;
		printf("exit: Run %d\n", r);
		fflush(stdout);
		ExitProcess(r == 0 ? 7 : 1);
	}
	else ++g_fails;
	printf("log_queue_test: %s %s\n", g_fails ? "FAIL" : "PASS", c.c_str());
	fflush(stdout);
	TerminateProcess(GetCurrentProcess(), g_fails ? 1 : 0);  // threads are still held in some cases
	return 1;
}
#endif
