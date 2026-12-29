// proxy_addrspace_rt.cpp - the sampler's thread of proxy_addrspace.h (ticket 5781): under Wine/Proton only, one sample of
// the free address space every kEveryMs, off the game's threads (a walk takes more than the 0.2 ms a frame may lose).
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Toolchain: clang-cl -m32, VC9 headers, C++03. It reads only: no reservation, no allocation, no write to the process.
#include "proxy_addrspace.h"
#include "proxy_thread_stop.h"
#include <stdio.h>

namespace ProxyAddrSpace
{
namespace
{
struct Sampler
{
	ProxyThreadStop::Worker w;
	Api api;
	LineFn log;
	DWORD everyMs;
	bool ran;
	unsigned long samples;
	double longestMs;
	bool logged;  // the two fields below are set
	DWORD logTick;
	U64 logFree;
};
Sampler g;

// NtQueryInformationProcess (ntdll by name), ProcessVmCounters. Under Wine: VmSize of /proc/self/status.
U64 VirtualSize()
{
	struct Counters  // VM_COUNTERS
	{
		SIZE_T peakVirtualSize, virtualSize;
		ULONG pageFaults;
		SIZE_T rest[8];
	};
	typedef LONG(WINAPI * QueryProcessFn)(HANDLE, int, void*, ULONG, ULONG*);
	const QueryProcessFn fn =
	    reinterpret_cast<QueryProcessFn>(GetProcAddress(GetModuleHandleA("ntdll.dll"), "NtQueryInformationProcess"));
	Counters c;
	ZeroMemory(&c, sizeof(c));
	if (!fn || fn(GetCurrentProcess(), 3, &c, sizeof(c), NULL) < 0) return 0;  // 3 = ProcessVmCounters
	return c.virtualSize;
}

double Ms()
{
	LARGE_INTEGER t, f;
	QueryPerformanceFrequency(&f);
	QueryPerformanceCounter(&t);
	return 1000.0 * static_cast<double>(t.QuadPart) / static_cast<double>(f.QuadPart);
}

void LogSample(const Sample& s)
{
	const U64 moved = s.freeBytes > g.logFree ? s.freeBytes - g.logFree : g.logFree - s.freeBytes;
	if (!g.log || (g.logged && s.tick - g.logTick < kLogMs && moved < kLogStep)) return;
	g.logged = true;
	g.logTick = s.tick;
	g.logFree = s.freeBytes;
	char line[600];
	Text t(line, sizeof(line));
	t.s("address space left: ");
	AppendSample(t, &s, s.tick);
	g.log(line);
}

DWORD WINAPI SamplerThread(LPVOID)
{
	do
	{
		const double t0 = Ms();
		Test::Look(g.api, GetTickCount());
		const double ms = Ms() - t0;
		++g.samples;
		if (ms > g.longestMs) g.longestMs = ms;
		LogSample(*Newest());
	} while (!ProxyThreadStop::WaitStopOr(g.w, NULL, g.everyMs));
	ProxyThreadStop::Leave(g.w);
}

void StatusLine(char* out, size_t cap)
{
	_snprintf_s(out, cap, _TRUNCATE, "address space left: %lu samples on a thread of their own, the longest %.2f ms", g.samples,
	            g.longestMs);
}
}  // namespace

Api SystemApi()
{
	Api a = {&VirtualQuery, &VirtualSize};
	return a;
}

void Start(LineFn log, char* line, size_t cap)
{
	line[0] = 0;
	if (!DetectWine()) return;
	if (!Test::StartWith(log, SystemApi(), kEveryMs))
	{
		_snprintf_s(line, cap, _TRUNCATE,
		            "address space left: LOUD: no thread (error %lu): under Wine %s no report can say how much address space is left",
		            (unsigned long)GetLastError(), State().version);
		return;
	}
	_snprintf_s(line, cap, _TRUNCATE,
	            "address space left: Wine %s: every other \"free\" and \"largest free block\" of this process in this log can be far "
	            "too low (Wine may count unused space as reserved); thread %lu counts what is left every %lu s (it reads only)",
	            State().version, (unsigned long)g.w.tid, (unsigned long)(kEveryMs / 1000));
}

void StopOrderly(char* line, size_t cap)
{
	line[0] = 0;
	if (!g.w.thread) return;
	DWORD ms = 0;
	const ProxyThreadStop::Result r = ProxyThreadStop::Stop(g.w, false, 2000, "address-space sampler", g.log, &ms);
	char st[200];
	StatusLine(st, sizeof(st));
	_snprintf_s(line, cap, _TRUNCATE, "%s; the thread stopped in order: %s (%lu ms)", st, ProxyThreadStop::ResultText(r),
	            (unsigned long)ms);
}

bool OnUnload(char* line, size_t cap)
{
	if (!g.ran) return false;
	if (g.w.thread)
	{
		if (WaitForSingleObject(g.w.thread, 0) == WAIT_OBJECT_0)
			ProxyThreadStop::Close(g.w);  // ended already (the process's exit ends every thread before the detach)
		else
			ProxyThreadStop::Stop(g.w, true, 2000, "address-space sampler", NULL, NULL);
	}
	StatusLine(line, cap);
	return true;
}

namespace Test
{
void Look(const Api& api, DWORD now)
{
	Sample n;
	ZeroMemory(&n, sizeof(n));
	n.tick = now;
	Measure(api, n.walk);
	n.virtualSize = api.virtualSize();
	Count(n);
	Publish(n);
}

bool StartWith(LineFn log, const Api& api, DWORD everyMs)
{
	if (g.w.thread) return true;
	ZeroMemory(&g, sizeof(g));
	g.api = api;
	g.log = log;
	g.everyMs = everyMs;
	if (!ProxyThreadStop::Start(g.w, SamplerThread, NULL)) return false;
	g.ran = true;
	return true;
}

void Reset()
{
	ZeroMemory(&State(), sizeof(Store));
	ZeroMemory(&g, sizeof(g));
}
}  // namespace Test
}  // namespace ProxyAddrSpace
