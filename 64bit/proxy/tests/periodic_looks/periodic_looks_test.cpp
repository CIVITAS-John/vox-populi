// periodic_looks_test.cpp - ticket 5954: the two file looks the game needs again and again (VP64Options.ini's stamp,
// luaexec.enabled) on the log's writer thread. The product's own proxy_options.cpp, vp64_ini_writer.cpp, proxy_luaexec.cpp
// and proxy_log_queue.h; the file system's answers through hook.h. Built and run by test_periodic_looks.py.
// SPDX-License-Identifier: GPL-3.0-or-later
//   periodic_looks_test.exe <case> <folder with a trailing backslash>
// Prints "FAIL ..." lines and "periodic_looks_test: PASS|FAIL <case>"; exit 0 = pass.
#include "hook.h"
#include "proxy_options.cpp"
#include "proxy_log_queue.h"
#include <process.h>
#include <stdarg.h>
#include <stdio.h>
#include <algorithm>
#include <string>
#include <vector>
#ifdef LOOKS_ASAN
#define BOUND 200.0
#else
#define BOUND 50.0   // ms: a caller that did not wait for a look of 1500 ms (the figure itself is printed)
#endif
volatile LONG g_lateMs = 0, g_looks = 0, g_inLook = 0, g_answer = 0;
bool LuaLook(const wchar_t* folder);
namespace ProxyLuaExec { void EnabledLook(); void LooksElsewhere(bool on); }
static CRITICAL_SECTION g_cs;
static std::string g_text;       // the lines logged
static int g_fails = 0;
namespace ProxyRtInt
{
void Log(const char* fmt, ...)
{
	char b[4096];
	va_list ap;
	va_start(ap, fmt);
	_vsnprintf_s(b, sizeof(b), _TRUNCATE, fmt, ap);
	va_end(ap);
	EnterCriticalSection(&g_cs);
	g_text += std::string(b) + "\n";
	LeaveCriticalSection(&g_cs);
}
bool PostLiveOptions(const unsigned char*, unsigned, std::string*) { return true; }
}
namespace ProxyLive { void Restart() {} }
void ProxyLiveApply(const Vp64Opt::Options&, const Vp64Opt::Options&, unsigned) {}
int ProxyLiveBeforeLoad(const Vp64Opt::Options&, unsigned, ProxyLiveLoadPost, const char*) { return 0; }

static double Ms()
{
	static LARGE_INTEGER f;
	if (!f.QuadPart) QueryPerformanceFrequency(&f);
	LARGE_INTEGER t;
	QueryPerformanceCounter(&t);
	return t.QuadPart * 1e3 / f.QuadPart;
}
static double Clock() { return Ms() / 1000; }
static void Check(const char* what, bool ok, double n = 0)
{
	if (!ok) ++g_fails;
	printf("%s %s (%.3f)\n", ok ? "ok  " : "FAIL", what, n);
}
static int Count(const char* s)
{
	int n = 0;
	EnterCriticalSection(&g_cs);
	for (size_t i = 0; (i = g_text.find(s, i)) != std::string::npos; ++i) ++n;
	LeaveCriticalSection(&g_cs);
	return n;
}

static std::wstring g_dir;
static std::string g_dirA;
static unsigned long g_ms = 100000;   // the poll's clock where a case turns it
static ProxyLogQueue::Queue g_q;
static std::string Ini() { return g_dirA + "VP64Options.ini"; }
static void Put(const std::string& path, const std::string& text)
{
	FILE* f = NULL;
	if (fopen_s(&f, path.c_str(), "wb") != 0 || !f) { Check("test file written", false); return; }
	fwrite(text.data(), 1, text.size(), f);
	fclose(f);
}
static std::string Rate(int n)   // each its own size, so that the stamp differs whatever the clock's tick
{
	char b[200];
	_snprintf_s(b, sizeof(b), _TRUNCATE, "[Performance]\r\nMaxFrameRate = %d\r\n;%*s\r\n", n, n, "x");
	return b;
}
static int InForce()
{
	Vp64Opt::Options o;
	unsigned r;
	ProxyRtInt::LiveOptionsValues(&o, &r);
	return o.value[Vp64Opt::kMaxFrameRate];
}
static void Boot()
{
	Put(Ini(), Rate(45));
	SetEnvironmentVariableW(L"VP64_OPTIONS", (g_dir + L"VP64Options.ini").c_str());
	ProxyRtInt::OptionsBoot("", false, "test");
	Check("the file's value is in force", InForce() == 45);
}
static void Poll() { ProxyRtInt::LiveOptionsPollAt(g_ms += 1000); }
static void PollNow() { ProxyRtInt::LiveOptionsPoll(); }
static void Lua() { LuaLook(g_dir.c_str()); }
static void DiskLooks()   // proxy_rt.cpp's
{
	ProxyRtInt::LiveOptionsLook();
	ProxyLuaExec::EnabledLook();
}
static void Elsewhere(bool on)
{
	ProxyRtInt::LiveOptionsLooksElsewhere(on);
	ProxyLuaExec::LooksElsewhere(on);
}
static double g_writeMs = 0;   // spent in the test's own file writes (the disk's, not the queue's)
static DWORD TimedWrite(HANDLE f, LONGLONG at, const char* p, DWORD n)   // one at a time: under the queue's owner word
{
	const double t = Ms();
	const DWORD w = ProxyLogQueue::FileWrite(f, at, p, n);
	g_writeMs += Ms() - t;
	return w;
}
static void OpenLog(bool look)
{
	const HANDLE f = CreateFileA((g_dirA + "test.log").c_str(), GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, 0, NULL);
	ProxyLogQueue::Init(g_q, Clock);
	g_q.write = TimedWrite;
	ProxyLogQueue::SetFile(g_q, f);
	g_q.look = look ? DiskLooks : NULL;
	Check("the writer thread runs", ProxyLogQueue::Start(g_q));
	if (look) Elsewhere(true);
}
static double Took(void (*fn)()) { const double t = Ms(); fn(); return Ms() - t; }
static double Worst(void (*fn)(), int n) { double w = 0; for (int i = 0; i < n; ++i) { w = (std::max)(w, Took(fn)); Sleep(5); } return w; }
static void (*g_fn)();
static unsigned __stdcall Run(void*) { g_fn(); return 0; }
static HANDLE Thread(void (*fn)()) { g_fn = fn; return (HANDLE)_beginthreadex(NULL, 0, Run, NULL, 0, NULL); }
static bool WaitFor(volatile LONG* v, LONG n) { for (int i = 0; i < 5000; ++i) { if (*v == n) return true; Sleep(1); } return false; }
static void StandingLook(LONG ms)   // returns with the writer thread inside a look that takes ms
{
	const LONG n = g_looks;
	for (int i = 0; i < 5000 && (g_looks == n || g_inLook); ++i) Sleep(1);   // past a look that began before this
	g_lateMs = ms;
	bool in = WaitFor(&g_inLook, 1);
	Sleep(20);
	in = in && g_inLook == 1;
	Check("a look stands", in);
}
static void Values() { Vp64Opt::Options o; unsigned r; ProxyRtInt::LiveOptionsValues(&o, &r); }

static void CaseLate()
{
	Boot();
	PollNow();
	Lua();
	Lua();
	g_lateMs = 1500;
	Check("without the writer thread the poll waits for the look, as before", Took(Poll) >= 1400);
	Check("... and the luaexec look too", Took(Lua) >= 1400);
	g_lateMs = 0;
	OpenLog(true);
	Lua();
	Sleep(700);
	PollNow();
	StandingLook(1500);
	const double p = Worst(PollNow, 100), l = Worst(Lua, 40), v = Worst(Values, 40);
	Check("the look still stands", g_inLook == 1);
	Check("with it 100 polls do not wait, worst ms", p < BOUND, p);
	Check("... nor the luaexec check", l < BOUND, l);
	Check("... nor the menu's read of the values", v < BOUND, v);
	g_lateMs = 0;
	Put(Ini(), Rate(60));
	const double t = Ms();
	while (InForce() != 60 && Ms() - t < 6000) { PollNow(); Sleep(5); }
	Check("a hand edit during the standstill is taken after it", InForce() == 60, Ms() - t);
	Put(Ini(), Rate(72));
	const double t2 = Ms();
	while (InForce() != 72 && Ms() - t2 < 6000) { PollNow(); Sleep(5); }
	Check("a hand edit is in force within 2 s (two looks a second apart), ms", InForce() == 72 && Ms() - t2 < 2000 + BOUND, Ms() - t2);
	DeleteFileW((g_dir + L"luaexec.enabled").c_str());
	Check("luaexec: off", !LuaLook(g_dir.c_str()));
	Put(g_dirA + "luaexec.enabled", "");
	Sleep(1200);
	Check("luaexec: on after the file came", LuaLook(g_dir.c_str()));
	DeleteFileW((g_dir + L"luaexec.enabled").c_str());
	Check("slow looks counted", g_q.slowLooks >= 1);
}

// The menu writes while a look is under way that began before (its answer: the old stamp, or "no such file").
static void MenuChange(LONG answer, const char* value, int n)
{
	g_answer = answer;
	g_lateMs = 1000;
	const HANDLE h = Thread(ProxyRtInt::LiveOptionsLook);
	Check("a look is under way", WaitFor(&g_inLook, 1));
	g_answer = 0;
	g_lateMs = 0;
	std::string why;
	const LONG before = g_lookCount;
	Check("the menu's change is written", ProxyRtInt::LiveOptionsSet("MaxFrameRate", value, &why));
	Poll();
	Check("... and in force at the next poll", InForce() == n && g_lookCount == before, InForce());
	const unsigned rev = g_liveRev;
	const Vp64Opt::FileStamp st = g_liveStamp;
	WaitForSingleObject(h, INFINITE);
	CloseHandle(h);
	Check("the older look has ended", g_lookCount == before + 1);
	Poll();
	Check("it undoes nothing: value, revision and stamp stay", InForce() == n && g_liveRev == rev && Vp64Opt::SameStamp(st, g_liveStamp));
	Check("... and says nothing of a missing file", Count("cannot be found") == 0);
	for (int i = 0; i < 4; ++i) { ProxyRtInt::LiveOptionsLook(); Poll(); }
	Check("later looks change nothing", InForce() == n && g_liveRev == rev);
}
static void CaseMenu()
{
	Boot();
	ProxyRtInt::LiveOptionsLooksElsewhere(true);
	ProxyRtInt::LiveOptionsLook();
	Poll();
	MenuChange(0, "60", 60);
	MenuChange(1, "75", 75);
	// the look of the old stamp ends before the poll that takes the change
	const HANDLE h = Thread(ProxyRtInt::LiveOptionsLook);
	WaitForSingleObject(h, INFINITE);
	CloseHandle(h);
	std::string why;
	ProxyRtInt::LiveOptionsSet("MaxFrameRate", "90", &why);
	Poll();
	Poll();
	Check("a look taken neither before nor after the menu's change", InForce() == 90, InForce());
}

static void CaseMissing()
{
	Boot();
	ProxyRtInt::LiveOptionsLooksElsewhere(true);
	for (int i = 0; i < 2; ++i) { ProxyRtInt::LiveOptionsLook(); Poll(); }
	DeleteFileA(Ini().c_str());
	for (int i = 0; i < 4; ++i) { ProxyRtInt::LiveOptionsLook(); Poll(); }
	Check("missing: one LOUD line for four looks, the value kept", Count("cannot be found") == 1 && InForce() == 45);
	Put(Ini(), Rate(45));
	for (int i = 0; i < 3; ++i) { ProxyRtInt::LiveOptionsLook(); Poll(); }
	Check("back as it was: nothing changed", InForce() == 45 && g_liveRev == 0);
	DeleteFileA(Ini().c_str());
	ProxyRtInt::LiveOptionsLook();
	Poll();
	Check("missing again: a second line", Count("cannot be found") == 2);
	Put(Ini(), Rate(61));
	ProxyRtInt::LiveOptionsLook();
	Poll();
	Check("back with another value: not at the first look", InForce() == 45);
	ProxyRtInt::LiveOptionsLook();
	Poll();
	Check("... in force at the second", InForce() == 61);
}

static volatile LONG g_done = 0;
static void Publish() { for (int i = 0; i < 2000000; ++i) ProxyRtInt::LiveOptionsLook(); InterlockedExchange(&g_done, 1); }
static void CaseTorn()
{
	Boot();
	g_answer = 2;
	const HANDLE h = Thread(Publish);
	long taken = 0, torn = 0, back = 0;
	unsigned long last = 0;
	while (!g_done)
	{
		LiveLook l;
		if (!TakeLook(&l)) continue;
		++taken;
		const unsigned long v = (unsigned long)l.stamp.size;
		const unsigned long long whole = ((unsigned long long)v << 32) | v;
		if (l.stamp.size != whole || l.stamp.writeTime != whole || !l.there) ++torn;
		if (v < last) ++back;
		last = v;
	}
	WaitForSingleObject(h, INFINITE);
	Check("2,000,000 looks published beside a reader: many taken", taken > 1000, taken);
	Check("no half-written one", torn == 0, torn);
	Check("never an older one after a newer", back == 0, back);
}

static void CaseStop()
{
	Boot();
	OpenLog(true);
	StandingLook(1500);
	DWORD ms = 0;
	Elsewhere(false);
	g_writeMs = 0;
	Check("stop: a look of 1.5 s is waited for", ProxyLogQueue::Stop(g_q, false, 10000, NULL, &ms) == ProxyThreadStop::kJoined, ms);
	Check("... no longer than it stood and the disk took for the lines", ms < 1500 + g_writeMs + BOUND, ms);
	printf("     the lines' writes took %.1f ms\n", g_writeMs);
	g_lateMs = 0;
	Check("the writer starts again", ProxyLogQueue::Start(g_q));
	StandingLook(4000);
	ProxyLogQueue::Write(g_q, "[  1.000000] [    1] while it stands\n", false);
	g_writeMs = 0;
	const double t = Ms();
	const ProxyThreadStop::Result r = ProxyLogQueue::Stop(g_q, false, 1000, NULL, &ms);
	Check("stop: a look longer than the bound: the image is pinned, the caller goes on", r == ProxyThreadStop::kPinned, ms);
	const double took = Ms() - t;
	Check("... at the bound, and the disk's time for the waiting line", took < 1000 + g_writeMs + BOUND, took);
	printf("     the lines' writes took %.1f ms\n", g_writeMs);
	LARGE_INTEGER size;
	GetFileSizeEx(g_q.file, &size);
	Check("... and the waiting line is in the file", size.QuadPart > 30, (double)size.QuadPart);
	g_lateMs = 0;
	Check("the thread leaves when the look ends", WaitForSingleObject(g_q.worker.thread, 6000) == WAIT_OBJECT_0);
}
static void CaseDetach()   // under the loader lock's rules: 2 s at most, as for a write that stands
{
	Boot();
	OpenLog(true);
	StandingLook(6000);
	DWORD ms = 0;
	const ProxyThreadStop::Result r = ProxyLogQueue::Stop(g_q, true, 2000, NULL, &ms);
	Check("detach: left suspended at the bound", r == ProxyThreadStop::kParked && ms < 2000 + BOUND, ms);
}

static void CaseRing()
{
	Boot();
	OpenLog(true);
	StandingLook(1500);
	double w = 0;
	g_writeMs = 0;
	char b[200];
	for (int i = 0; i < 3000; ++i)
	{
		_snprintf_s(b, sizeof(b), _TRUNCATE, "[  1.000000] [    1] %s%04d ....................................................\n", i % 50 ? "line " : "LOUD: ", i);
		const double t = Ms();
		ProxyLogQueue::Write(g_q, b, i % 50 == 0);
		w = (std::max)(w, Ms() - t);
	}
	Check("a full ring while a look stands: no line waits longer than the disk takes for a LOUD line's caller, worst ms", g_inLook == 1 && w < g_writeMs + BOUND, w);
	Check("ordinary lines dropped and counted", g_q.dropped > 0, g_q.dropped);
	g_lateMs = 0;
	Sleep(1800);
	ProxyLogQueue::Stop(g_q, false, 10000, NULL, NULL);
	CloseHandle(g_q.file);
	FILE* f = NULL;
	fopen_s(&f, (g_dirA + "test.log").c_str(), "rb");
	std::string s(400000, 0);
	s.resize(fread(&s[0], 1, s.size(), f));
	fclose(f);
	int loud = 0;
	for (int i = 0; i < 3000; i += 50) { _snprintf_s(b, sizeof(b), _TRUNCATE, "LOUD: %04d", i); if (s.find(b) != std::string::npos) ++loud; }
	Check("every LOUD line is in the file", loud == 60, loud);
	Check("the drop has its line", s.find("dropped here") != std::string::npos);
	Check("the slow look has its line", s.find("a look at the options file") != std::string::npos);
}

static ULONG64 Cycles() { ULONG64 c = 0; QueryThreadCycleTime(g_q.worker.thread, &c); return c; }
static size_t HeapUsed()   // busy blocks and their bytes
{
	PROCESS_HEAP_ENTRY e;
	size_t n = 0;
	e.lpData = NULL;
	HeapLock(GetProcessHeap());
	while (HeapWalk(GetProcessHeap(), &e)) if (e.wFlags & PROCESS_HEAP_ENTRY_BUSY) n += e.cbData + 1;
	HeapUnlock(GetProcessHeap());
	return n;
}
// ... with no look under way: Windows keeps the path in a heap block of its own for the length of a GetFileAttributes call
static size_t HeapAtRest()
{
	for (int i = 0; i < 1000; ++i)
	{
		const LONG looks = g_looks;
		if (g_inLook == 0)
		{
			const size_t n = HeapUsed();
			if (g_looks == looks) return n;
		}
		Sleep(1);
	}
	Check("a moment without a look", false);
	return 0;
}
static void CaseIdle()   // nothing happens for 5 s: what the thread costs with and without the looks
{
	Boot();
	DeleteFileW((g_dir + L"luaexec.enabled").c_str());
	ULONG64 used[2];
	for (int k = 0; k < 2; ++k)
	{
		OpenLog(k == 1);
		Lua(); Lua();
		Sleep(1100);
		const LONG looks = g_looks;
		const size_t heap = HeapAtRest();
		const DWORD lines = g_q.lines;
		const ULONG64 c = Cycles();
		Sleep(5000);
		used[k] = Cycles() - c;
		const size_t heapAfter = HeapAtRest();
		printf("     %s: %ld looks, %.0f k cycles in 5 s\n", k ? "with the looks" : "without", (long)(g_looks - looks), used[k] / 1e3);
		LARGE_INTEGER size;
		GetFileSizeEx(g_q.file, &size);
		Check("nothing written", g_q.lines == lines && size.QuadPart == 0);
		Check("no heap block left", heapAfter == heap, (double)heapAfter - (double)heap);
		if (k) Check("two looks each 0.5 s", g_looks - looks >= 16 && g_looks - looks <= 22, g_looks - looks);
		Elsewhere(false);
		ProxyLogQueue::Stop(g_q, false, 10000, NULL, NULL);
		CloseHandle(g_q.file);
	}
}

static void Row(const char* name, void (*fn)(), int n, DWORD gap)
{
	std::vector<double> v;
	const LONG before = g_looks;
	for (int i = 0; i < n; ++i)
	{
		if (gap) Sleep(gap);
		v.push_back(Took(fn) * 1000);
	}
	std::sort(v.begin(), v.end());
	printf("%-34s n %5d gap %3lu ms looks %5ld | median %7.1f p99 %8.1f worst %9.1f us\n", name, n, (unsigned long)gap,
	       (long)(g_looks - before), v[n / 2], v[n * 99 / 100], v[n - 1]);
}
static void CaseBench()
{
	Boot();
	Poll();
	Poll();
	Poll();
	Row("poll, its own look", Poll, 10000, 0);
	Row("luaexec check, its own look", Lua, 10000, 0);
	Row("poll, its own look", Poll, 100, 50);
	Row("luaexec check, its own look", Lua, 100, 50);
	Elsewhere(true);
	Lua();
	Row("the writer thread's two looks", DiskLooks, 10000, 0);
	Row("the writer thread's two looks", DiskLooks, 100, 50);
	Row("poll, nothing new", PollNow, 10000, 0);
	Row("luaexec check, nothing new", Lua, 10000, 0);
}

int main(int c, char** a)
{
	if (c < 3) return 2;
	InitializeCriticalSection(&g_cs);
	const std::string k = a[1];
	g_dirA = a[2];
	g_dir.assign(g_dirA.begin(), g_dirA.end());   // ASCII
	SetEnvironmentVariableA("VP_LUAEXEC", NULL);
	if (k == "late") CaseLate();
	else if (k == "menu") CaseMenu();
	else if (k == "missing") CaseMissing();
	else if (k == "torn") CaseTorn();
	else if (k == "stop") CaseStop();
	else if (k == "detach") CaseDetach();
	else if (k == "ring") CaseRing();
	else if (k == "idle") CaseIdle();
	else if (k == "bench") CaseBench();
	else { printf("unknown case\n"); return 2; }
	printf("periodic_looks_test: %s %s\n", g_fails ? "FAIL" : "PASS", k.c_str());
	fflush(stdout);
	TerminateProcess(GetCurrentProcess(), g_fails ? 1 : 0);   // a case may leave a thread suspended
	return 0;
}
