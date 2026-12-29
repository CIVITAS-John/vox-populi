// addrspace_test.cpp - the address space left under Wine (ticket 5781): proxy/src/proxy_addrspace.h and
// proxy_addrspace_rt.cpp in this process, with a stand-in for what Wine's i386 version answers: VirtualQuery calls all
// unused space outside one window reserved (PAGE_NOACCESS), and the virtual size counts everything but that space
// (research/04-memory-investigation/ownership-and-ceiling.md 9.2). Windows' own VirtualQuery gives the true figure.
// SPDX-License-Identifier: GPL-3.0-or-later
//
//   addrspace_test.exe [--today] [--no-fill] [--expect-fail]
// --today: VirtualQuery's free is taken as the answer (the code before the ticket): the checks of the real figure FAIL.
// --no-fill: without the parts that cut or fill the process's address space (ASan needs its own).
#include "proxy_addrspace.h"
#include <stdio.h>
#include <string.h>

using namespace ProxyAddrSpace;

static int g_total, g_passed;
static bool g_today;
static void Check(const char* name, bool ok, const char* detail = "")
{
	++g_total;
	if (ok) ++g_passed;
	printf("%s %s%s%s\n", ok ? "ok  " : "FAIL", name, ok || !*detail ? "" : ": ", ok ? "" : detail);
}

// ------------------------------------------------------------------------------------------------ the stand-ins
static ULONG_PTR g_winLo, g_winHi;  // the only unused space "Wine" calls free
static SIZE_T WINAPI WineQuery(LPCVOID at, PMEMORY_BASIC_INFORMATION m, SIZE_T n)
{
	const SIZE_T got = VirtualQuery(at, m, n);
	if (got != n || m->State != MEM_FREE) return got;
	const ULONG_PTR lo = (ULONG_PTR)m->BaseAddress;
	ULONG_PTR hi = lo + m->RegionSize;
	const bool inside = lo >= g_winLo && lo < g_winHi;
	if (lo < g_winLo && hi > g_winLo) hi = g_winLo;
	if (inside && hi > g_winHi) hi = g_winHi;
	m->RegionSize = hi - lo;
	if (!inside)
	{
		m->State = MEM_RESERVE;
		m->Protect = m->AllocationProtect = PAGE_NOACCESS;
		m->Type = MEM_PRIVATE;
	}
	return got;
}

static Api WindowsApi()
{
	Api a = {&VirtualQuery, SystemApi().virtualSize};
	return a;
}
static Walk Truth()
{
	Walk w;
	Measure(WindowsApi(), w);
	return w;
}
static U64 Window() { return g_winHi - g_winLo; }
// 4096 MB less the unused space outside the window (the window is mapped by "Wine" without access).
static U64 WineSize() { return kSpace - (Truth().freeBytes - Window()); }
static U64 g_size;
static U64 FixedSize() { return g_size; }

static Sample Take(const Api& api)
{
	Sample s;
	ZeroMemory(&s, sizeof(s));
	Measure(api, s.walk);
	s.virtualSize = api.virtualSize();
	Count(s);
	if (g_today && s.walk.unseen) s.freeBytes = s.largest = s.walk.freeBytes;
	return s;
}
static U64 Apart(U64 a, U64 b) { return a > b ? a - b : b - a; }

static char g_d[500];
static const char* Figures(const Sample& s, const Walk& truth)
{
	_snprintf_s(g_d, sizeof(g_d), _TRUNCATE,
	            "counted free %I64u KB, at most %I64u KB in one piece (VirtualQuery said free %I64u KB); Windows: free %I64u KB, largest %I64u KB",
	            s.freeBytes / 1024, s.largest / 1024, s.walk.freeBytes / 1024, truth.freeBytes / 1024, truth.longest / 1024);
	return g_d;
}

// The window: `len` bytes, 64 MB into the largest hole when it has the room, else at its start.
static bool SetWindow(SIZE_T len)
{
	SYSTEM_INFO si;
	GetSystemInfo(&si);
	ULONG_PTR at = (ULONG_PTR)si.lpMinimumApplicationAddress, big = 0;
	SIZE_T most = 0;
	MEMORY_BASIC_INFORMATION m;
	while (at < (ULONG_PTR)si.lpMaximumApplicationAddress && VirtualQuery((void*)at, &m, sizeof(m)) == sizeof(m))
	{
		if (m.State == MEM_FREE && m.RegionSize > most) most = m.RegionSize, big = (ULONG_PTR)m.BaseAddress;
		if ((ULONG_PTR)m.BaseAddress + m.RegionSize <= at) break;
		at = (ULONG_PTR)m.BaseAddress + m.RegionSize;
	}
	g_winLo = big + (most > 64 * kMb + len ? 64 * 1024 * 1024 : 0);
	g_winHi = g_winLo + len;
	return most >= len;
}

// ------------------------------------------------------------------------------------------------ filling the space
static void* g_guard[16384];
static int g_guards;
static void Release()
{
	while (g_guards) VirtualFree(g_guard[--g_guards], 0, MEM_RELEASE);
}
static void Guard(ULONG_PTR at, SIZE_T len)
{
	void* p = g_guards < 16384 ? VirtualAlloc((void*)at, len, MEM_RESERVE, PAGE_READWRITE) : NULL;
	if (p) g_guard[g_guards++] = p;
}
// stride: every free hole gets a 64 KB reservation every `stride` bytes. keep: else every free hole of 1 MB or more is
// reserved, but for the first `keep` bytes of the largest.
static void Fill(SIZE_T stride, SIZE_T keep)
{
	SYSTEM_INFO si;
	GetSystemInfo(&si);
	ULONG_PTR big = 0;
	SIZE_T bigLen = 0;
	MEMORY_BASIC_INFORMATION m;
	for (int pass = 0; pass < 2; ++pass)
	{
		ULONG_PTR at = (ULONG_PTR)si.lpMinimumApplicationAddress;
		while (at < (ULONG_PTR)si.lpMaximumApplicationAddress && VirtualQuery((void*)at, &m, sizeof(m)) == sizeof(m))
		{
			const ULONG_PTR raw = (ULONG_PTR)m.BaseAddress, end = raw + m.RegionSize;
			ULONG_PTR base = (raw + 0xFFFF) & ~(ULONG_PTR)0xFFFF;
			if (m.State == MEM_FREE && end > base && end - base >= 0x100000)
			{
				if (pass == 0 && end - base > bigLen) bigLen = end - base, big = base;
				if (pass == 1 && stride)
					for (ULONG_PTR g = base + stride; g > base && g < end && end - g >= 0x10000; g += stride + 0x10000) Guard(g, 0x10000);
				if (pass == 1 && !stride)
				{
					if (base == big) base += keep;
					if (end > base + 0xFFFF) Guard(base, (end - base) & ~(SIZE_T)0xFFFF);
				}
			}
			if (end <= at) break;
			at = end;
		}
	}
}

static char g_log[8192];
static void LogLine(const char* line)
{
	strncat_s(g_log, sizeof(g_log), line, _TRUNCATE);
	strncat_s(g_log, sizeof(g_log), "\n", _TRUNCATE);
}

static Sample Given(U64 freeMb, U64 unseenMb, U64 longestMb, U64 sizeMb)
{
	Sample s;
	ZeroMemory(&s, sizeof(s));
	s.walk.freeBytes = freeMb * kMb;
	s.walk.unseen = unseenMb * kMb;
	s.walk.unseenRegions = unseenMb ? 310 : 0;
	s.walk.top = 0xFFFEFFFFu;
	s.walk.longest = longestMb * kMb;
	s.walk.committed = 2761 * kMb;
	s.walk.priv = 2516 * kMb;
	s.virtualSize = sizeMb * kMb;
	Count(s);
	return s;
}
static bool Is(const Sample& s, Method m, U64 freeMb, U64 largestMb)
{
	return s.method == m && s.freeBytes == freeMb * kMb && s.largest == largestMb * kMb;
}

static void Timing(const char* what)
{
	LARGE_INTEGER f, a, b;
	QueryPerformanceFrequency(&f);
	double us[21];
	unsigned long regions = 0;
	for (int i = 0; i < 21; ++i)
	{
		Walk w;
		QueryPerformanceCounter(&a);
		Measure(WindowsApi(), w);
		QueryPerformanceCounter(&b);
		double v = 1e6 * (double)(b.QuadPart - a.QuadPart) / (double)f.QuadPart;
		int k = i;
		for (; k > 0 && us[k - 1] > v; --k) us[k] = us[k - 1];
		us[k] = v;
		regions = w.regions;
	}
	QueryPerformanceCounter(&a);
	SystemApi().virtualSize();
	QueryPerformanceCounter(&b);
	printf("measure: %s: a walk of %lu regions takes %.0f us (median of 21; longest %.0f), the virtual size %.1f us\n", what, regions,
	       us[10], us[20], 1e6 * (double)(b.QuadPart - a.QuadPart) / (double)f.QuadPart);
}

int main(int argc, char** argv)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	bool fill = true, expectFail = false;
	for (int i = 1; i < argc; ++i)
	{
		if (!strcmp(argv[i], "--today")) g_today = true;
		if (!strcmp(argv[i], "--no-fill")) fill = false;
		if (!strcmp(argv[i], "--expect-fail")) expectFail = true;
	}
	char b[900];
	const Api wine = {&WineQuery, &WineSize};
	const SIZE_T k22 = 22 * 1024 * 1024;

	// ---- 1. "Wine" calls 22 MB free, in the middle of the largest hole
	Check("1a the largest hole of this process has room for the window", SetWindow(k22));
	Walk truth = Truth();
	Sample s = Take(wine);
	printf("measure: %s\n", Figures(s, truth));
	Check("1b VirtualQuery's walk, as before the ticket, says free 22 MB", s.walk.freeBytes == 22 * kMb && truth.freeBytes > 200 * kMb, Figures(s, truth));
	Check("1c the counted free space is Windows' own within 1 MB", Apart(s.freeBytes, truth.freeBytes) <= kMb, Figures(s, truth));
	Check("1d the bound for one piece is Windows' own largest block within 1 MB", Apart(s.largest, truth.longest) <= kMb, Figures(s, truth));
	Check("1e committed and private as Windows says", s.walk.committed == truth.committed && s.walk.priv == truth.priv);
	s = Take(WindowsApi());
	Check("1f on Windows itself both figures are VirtualQuery's own",
	      s.method == kQueried && s.walk.unseen == 0 && s.freeBytes == truth.freeBytes && s.largest == truth.longest, Figures(s, truth));
	_snprintf_s(b, sizeof(b), _TRUNCATE, "virtual size %I64u KB; 4096 MB less Windows' free %I64u KB", s.virtualSize / 1024,
	            (kSpace - truth.freeBytes) / 1024);
	printf("measure: %s\n", b);
	Check("1g the system's virtual size is 4096 MB less what is free, within 4 MB", Apart(s.virtualSize, kSpace - truth.freeBytes) <= 4 * kMb, b);
	Timing("this process");

	if (fill)
	{
		// ---- 2. fragmented into holes of 8 MB and of 1.9 MB
		const SIZE_T strides[2] = {8 * 1024 * 1024, 30 * 0x10000};
		for (int k = 0; k < 2; ++k)
		{
			Fill(strides[k], 0);
			SetWindow(0x100000);
			truth = Truth();
			s = Take(wine);
			_snprintf_s(b, sizeof(b), _TRUNCATE, "2%c fragmented into holes of %lu KB (%d guards): both figures within 1 MB", 'a' + k,
			            (unsigned long)(strides[k] / 1024), g_guards);
			Check(b, g_guards > 50 && Apart(s.freeBytes, truth.freeBytes) <= kMb && Apart(s.largest, truth.longest) <= kMb, Figures(s, truth));
			printf("measure: %s\n", Figures(s, truth));
			Timing(k ? "holes of 1.9 MB" : "holes of 8 MB");
			Release();
		}
		// ---- 3. nearly full: 100 MB, then 30 MB left beside the holes below 1 MB
		Fill(0, 100 * 1024 * 1024);
		SetWindow(k22);
		truth = Truth();
		s = Take(wine);
		Check("3a one hole of 100 MB left: both figures within 1 MB",
		      truth.longest < 102 * kMb && Apart(s.freeBytes, truth.freeBytes) <= kMb && Apart(s.largest, truth.longest) <= kMb, Figures(s, truth));
		printf("measure: %s\n", Figures(s, truth));
		Release();
		Fill(0, 30 * 1024 * 1024);
		SetWindow(k22);
		truth = Truth();
		s = Take(wine);
		Check("3b 30 MB left: never too high, too low by no more than what VirtualQuery calls free",
		      truth.longest < 32 * kMb && s.method != kUnknown && s.freeBytes <= truth.freeBytes + kMb && s.freeBytes * 2 + kMb >= truth.freeBytes,
		      Figures(s, truth));
		printf("measure: %s\n", Figures(s, truth));
		Release();
	}
	// ---- 4. the rule, with given figures (MB: free, falsely reserved, longest stretch, virtual size)
	Check("4a 22 free + (4096 - 3806)", Is(Given(22, 1200, 140, 3806), kAdded, 312, 140));
	Check("4b the bound is never above the total", Is(Given(22, 1313, 900, 4090), kQueried, 22, 22) && Is(Given(5, 1313, 900, 4080), kAdded, 21, 21));
	Check("4c a Wine that asks the system itself: nothing is added", Is(Given(700, 1100, 400, 3500), kQueried, 700, 400));
	Check("4d no falsely reserved region (Windows, the new WoW64 with its cut virtual size): VirtualQuery's figure",
	      Is(Given(700, 0, 400, 1234), kQueried, 700, 400));
	Check("4e a virtual size of 0, below the committed 2761, over 4096 or too small for what is not committed: not known",
	      Is(Given(22, 1313, 300, 0), kUnknown, 0, 0) && Is(Given(22, 1313, 300, 2760), kUnknown, 0, 0) &&
	          Is(Given(22, 1313, 300, 4097), kUnknown, 0, 0) && Is(Given(22, 300, 300, 2800), kUnknown, 0, 0));
	s = Given(22, 1200, 140, 3806);
	s.walk.top = 0xBFFFFFFFu;
	Count(s);
	Check("4f the system gives the process less than 4 GB: not known", Is(s, kUnknown, 0, 0));
	// fork #114's last sample: committed 2761, free 22, 1313 MB neither. Its log has no virtual size, so the new line's
	// figure cannot be worked out: it lies between these two ends, and the virtual size alone decides.
	Check("4g the player's figures: 22 MB left if the virtual size was 4096, 1335 if it was 2783",
	      Is(Given(22, 1313, 1335, 4096), kQueried, 22, 22) && Is(Given(22, 1313, 1335, 2783), kAdded, 1335, 1335));
	// ---- 5. the texts
	{
		Test::Reset();
		Text o(b, sizeof(b));
		AppendWineNote(o);
		Check("5a on Windows nothing is added to a line", b[0] == 0, b);
		Text o1(b, sizeof(b));
		AppendSample(o1, Newest(), 0);
		Check("5b no sample yet", !strcmp(b, "no sample yet"), b);
		SetWine("10.0-3 (Build /home/someone)");
		Text o2(b, sizeof(b));
		AppendWineNote(o2);
		Check("5c the mark under Wine, the version cut at the first other character",
		      !strcmp(b, "; under Wine 10.0-3 the free figures of this line can be far too low (Wine may count unused space as reserved)"), b);
		s = Given(22, 1200, 140, 3806);
		s.tick = 0xFFFFF000u;  // the tick count wraps
		Text o3(b, sizeof(b));
		AppendSample(o3, &s, s.tick + 14000);
		Check("5d the sample in one sentence with its age",
		      !strcmp(b, "the game had about 312 MB of address space left, at most 140 MB of it in one piece, 14 s ago, with 2761 MB "
		                 "committed (private 2516 MB); counted as 4096 MB less the virtual size, plus VirtualQuery's free: Wine "
		                 "10.0-3, highest address 4095 MB, virtual size 3806 MB, free 22 MB, falsely reserved 1200 MB in 310 regions"), b);
		s = Given(22, 300, 300, 2000);
		Text o4(b, sizeof(b));
		AppendSample(o4, &s, 0);
		Check("5e a figure that is not known is not given", !strncmp(b, "the address space left is not known, 0 s ago, with 2761 MB", 58), b);
		char tiny[12];
		memset(tiny, 'x', sizeof(tiny));
		Text o5(tiny, 8);
		AppendSample(o5, &s, 0);
		Check("5f a short buffer is cut and ended, nothing past it", strlen(tiny) == 7 && tiny[8] == 'x', tiny);
	}
	// ---- 6. the thread
	{
		Test::Reset();
		char b2[600];
		Start(&LogLine, b, sizeof(b));
		StopOrderly(b2, sizeof(b2));
		Check("6a on Windows no line, no thread, no sample", b[0] == 0 && b2[0] == 0 && !Newest() && !OnUnload(b2, sizeof(b2)) && !g_log[0], b);
		SetWine("10.0");
		SetWindow(k22);
		const bool started = Test::StartWith(&LogLine, wine, 20);
		Sleep(500);
		StopOrderly(b, sizeof(b));
		printf("measure: %s\n", b);
		unsigned long samples = 0;
		sscanf_s(b, "address space left: %lu samples", &samples);
		Check("6b the thread took several samples and stopped in order", started && samples >= 3 && Newest() && strstr(b, "stopped in order: ended"), b);
		Check("6c the log has the first sample once (nothing moved by 32 MB since)",
		      !strncmp(g_log, "address space left: the game had about ", 39) && strchr(g_log, '\n') == g_log + strlen(g_log) - 1, g_log);
		StopOrderly(b, sizeof(b));
		Check("6d a second stop does nothing; the detach still has its line", b[0] == 0 && OnUnload(b, sizeof(b)) && b[0]);
		Test::Reset();
		SetWine("10.0");
		g_size = 3000 * kMb;
		const Api odd = {&VirtualQuery, &FixedSize};
		Test::Look(odd, 1);
		const Sample* first = Newest();
		Test::Look(odd, 2);
		Check("6e two samples in turn: the older stays whole while the newer is written", first != Newest() && first->tick == 1 && Newest()->tick == 2);
	}
	if (expectFail) Check("(--expect-fail) a false check", false);
	printf("addrspace_test: %d/%d checks passed\n", g_passed, g_total);
	return g_passed == g_total ? 0 : 1;
}
