// proxy_addrspace.h - the 32-bit EXE's true free address space under Wine/Proton (ticket 5781, fork #114, K82). Header
// only; the sampler's thread is proxy_addrspace_rt.cpp. Hand-written.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Why: Wine's i386 VirtualQuery calls unused address space outside its own reserved areas reserved, so a walk that adds
// up MEM_FREE says about 22 MB whatever is left. A crash report from Linux could not show whether the game had run out of
// address space (research/04-memory-investigation/ownership-and-ceiling.md sections 9 and 9.2, with the sources).
//
// How: Wine fills the process's VirtualSize with Linux's VmSize: every mapping, Wine's Linux half and its reserved areas
// included. What VirtualQuery calls free lies inside the reserved areas, so it is part of VmSize. Hence
//     free = 4096 MB - VirtualSize + VirtualQuery's free            (Count)
// A falsely reserved region is told from a real reservation by its protection (PAGE_NOACCESS, a real one has 0). Where
// there is none (Windows, the new WoW64), or where VirtualQuery's free is at least 4096 MB - VirtualSize (newer Wine asks
// the system itself), VirtualQuery is right and nothing is added: the figure is never too high.
//
// Nothing is reserved, allocated or written to find this out: a diagnosis must not be able to bring the game down.
// The crash filter makes no count: it prints the newest sample (Newest, AppendSample: no heap, no CRT call, no lock).
#pragma once
#include <windows.h>
#include <stddef.h>

namespace ProxyAddrSpace
{
typedef unsigned long long U64;
const U64 kMb = 1024ull * 1024ull;
const U64 kSpace = 4096 * kMb;     // a large-address-aware 32-bit process on a 64-bit system; the count asks the system (Walk::top)
const U64 kSlack = 4 * kMb;        // the ends of the range that no walk sees
const DWORD kEveryMs = 10000;      // a sample
const DWORD kLogMs = 300000;       // a log line, or sooner when the free space moved by kLogStep
const U64 kLogStep = 32 * kMb;

// The system calls, replaceable by the tests (a system that answers as Wine does).
struct Api
{
	SIZE_T(WINAPI* query)(LPCVOID, PMEMORY_BASIC_INFORMATION, SIZE_T);
	U64 (*virtualSize)();  // the process's VirtualSize, 0 when not available
};

// What VirtualQuery says.
struct Walk
{
	U64 committed, priv, freeBytes;
	U64 unseen;     // regions called reserved that are no reservation (Wine): unused space and Wine's Linux half
	U64 longest;    // the longest stretch of free and unseen regions
	unsigned long regions, unseenRegions;
	U64 top;        // the highest address the system gives this process
};

enum Method
{
	kUnknown = 0,  // the virtual size, or the top of the range, does not fit: no figure is given
	kQueried,      // VirtualQuery's own figure is right
	kAdded         // 4096 MB - VirtualSize + VirtualQuery's free
};

struct Sample
{
	DWORD tick;  // GetTickCount
	Walk walk;
	U64 virtualSize;
	Method method;
	U64 freeBytes;  // the free address space (0 when kUnknown)
	U64 largest;    // no block is larger than this
};

// One walk of the user range. Reads only, no heap.
inline void Measure(const Api& api, Walk& w)
{
	ZeroMemory(&w, sizeof(w));
	SYSTEM_INFO si;
	GetSystemInfo(&si);
	ULONG_PTR at = reinterpret_cast<ULONG_PTR>(si.lpMinimumApplicationAddress);
	const ULONG_PTR top = reinterpret_cast<ULONG_PTR>(si.lpMaximumApplicationAddress);
	w.top = top;
	U64 run = 0;
	while (at < top && w.regions < 1000000)
	{
		MEMORY_BASIC_INFORMATION m;
		if (api.query(reinterpret_cast<LPCVOID>(at), &m, sizeof(m)) != sizeof(m) || m.RegionSize == 0) break;
		++w.regions;
		const bool unseen = m.State == MEM_RESERVE && m.Protect == PAGE_NOACCESS;
		if (m.State == MEM_FREE) w.freeBytes += m.RegionSize;
		if (unseen)
		{
			w.unseen += m.RegionSize;
			++w.unseenRegions;
		}
		run = m.State == MEM_FREE || unseen ? run + m.RegionSize : 0;
		if (run > w.longest) w.longest = run;
		if (m.State == MEM_COMMIT)
		{
			w.committed += m.RegionSize;
			if (m.Type == MEM_PRIVATE) w.priv += m.RegionSize;
		}
		const ULONG_PTR next = reinterpret_cast<ULONG_PTR>(m.BaseAddress) + m.RegionSize;
		if (next <= at) break;
		at = next;
	}
}

// The free space from the walk and the virtual size (s.walk and s.virtualSize set).
inline void Count(Sample& s)
{
	s.method = kQueried;
	s.freeBytes = s.walk.freeBytes;
	if (s.walk.unseen != 0)
	{
		const U64 outside = s.virtualSize < kSpace ? kSpace - s.virtualSize : 0;  // mapped by nobody
		if (s.walk.top + kSlack < kSpace || s.virtualSize == 0 || s.virtualSize > kSpace ||
		    s.virtualSize < s.walk.committed || outside > s.walk.unseen + s.walk.freeBytes + kSlack)
		{
			s.method = kUnknown;
			s.freeBytes = 0;
		}
		else if (outside > s.walk.freeBytes)
		{
			s.method = kAdded;
			s.freeBytes += outside;
		}
	}
	s.largest = s.walk.longest < s.freeBytes ? s.walk.longest : s.freeBytes;
}

// ---------------------------------------------------------------------------------------------------- the samples
// Zero-initialised, one per image. The writer fills the slot that is not current and then switches, so the crash filter
// reads a whole sample at any moment (two writes are kEveryMs apart).
struct Store
{
	Sample s[2];
	volatile LONG cur;   // 0 no sample yet, else the slot + 1
	volatile LONG wine;  // 1 under Wine (set once by DetectWine)
	char version[33];
};

inline Store& State()
{
	static Store s;
	return s;
}

inline const Sample* Newest()
{
	const LONG c = State().cur;
	return c == 1 || c == 2 ? &State().s[c - 1] : NULL;
}

inline void Publish(const Sample& n)
{
	Store& st = State();
	const LONG slot = st.cur == 1 ? 2 : 1;
	st.s[slot - 1] = n;
	InterlockedExchange(&st.cur, slot);
}

// Wine's version for the report: up to the first character that is no letter, digit, '.' or '-', at most 32.
inline void SetWine(const char* version)
{
	Store& st = State();
	size_t n = 0;
	for (const char* p = version ? version : ""; *p && n + 1 < sizeof(st.version); ++p)
	{
		if (!((*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || *p == '.' || *p == '-')) break;
		st.version[n++] = *p;
	}
	st.version[n] = 0;
	InterlockedExchange(&st.wine, 1);
}

// Wine (and so Proton) exports wine_get_version from its ntdll; Windows never does (shell/frame/ring_common.h). At boot,
// not in the filter: the filter reads the flag only.
inline bool DetectWine()
{
	if (State().wine) return true;
	HMODULE nt = GetModuleHandleA("ntdll.dll");
	typedef const char*(__cdecl * VersionFn)();
	VersionFn fn = nt ? reinterpret_cast<VersionFn>(GetProcAddress(nt, "wine_get_version")) : NULL;
	if (!fn) return false;
	SetWine(fn());
	return true;
}

inline bool UnderWine() { return State().wine != 0; }

// ---------------------------------------------------------------------------------------------------- the texts
// O: an appender with s(const char*) and dec(unsigned long long) (the crash filter's Out, Text below).
struct Text
{
	char* p;
	size_t cap, n;
	Text(char* buf, size_t c) : p(buf), cap(c), n(0)
	{
		if (cap) p[0] = 0;
	}
	void s(const char* t)
	{
		for (; *t && n + 1 < cap; ++t) p[n++] = *t;
		if (cap) p[n] = 0;
	}
	void dec(U64 v)
	{
		char d[24];
		int k = sizeof(d) - 1;
		d[k] = 0;
		do
		{
			d[--k] = static_cast<char>('0' + static_cast<int>(v % 10));
			v /= 10;
		} while (v);
		s(d + k);
	}
};

// After a line with VirtualQuery's figures; nothing on Windows.
template <class O>
inline void AppendWineNote(O& o)
{
	if (!UnderWine()) return;
	o.s("; under Wine");
	if (State().version[0])
	{
		o.s(" ");
		o.s(State().version);
	}
	o.s(" the free figures of this line can be far too low (Wine may count unused space as reserved)");
}

// "the game had about 312 MB of address space left, ..." of one sample (one line, no line end).
template <class O>
inline void AppendSample(O& o, const Sample* s, DWORD now)
{
	if (!s)
	{
		o.s("no sample yet");
		return;
	}
	if (s->method == kUnknown)
		o.s("the address space left is not known");
	else
	{
		o.s("the game had about ");
		o.dec(s->freeBytes / kMb);
		o.s(" MB of address space left, at most ");
		o.dec(s->largest / kMb);
		o.s(" MB of it in one piece");
	}
	o.s(", ");
	o.dec((now - s->tick) / 1000);
	o.s(" s ago, with ");
	o.dec(s->walk.committed / kMb);
	o.s(" MB committed (private ");
	o.dec(s->walk.priv / kMb);
	o.s(" MB); ");
	o.s(s->method == kAdded ? "counted as 4096 MB less the virtual size, plus VirtualQuery's free: "
	    : s->method == kQueried ? "VirtualQuery's own free, nothing to add: "
	                            : "the figures do not fit together: ");
	o.s("Wine ");
	o.s(State().version[0] ? State().version : "(no version)");
	o.s(", highest address ");
	o.dec(s->walk.top / kMb);
	o.s(" MB, virtual size ");
	o.dec(s->virtualSize / kMb);
	o.s(" MB, free ");
	o.dec(s->walk.freeBytes / kMb);
	o.s(" MB, falsely reserved ");
	o.dec(s->walk.unseen / kMb);
	o.s(" MB in ");
	o.dec(s->walk.unseenRegions);
	o.s(" regions");
}

// ------------------------------------------------------------------------------- the product (proxy_addrspace_rt.cpp)
typedef void (*LineFn)(const char* line);

// At a 64-bit start, on the EXE's main thread. Under Wine it starts the sampler's thread; on Windows it starts nothing.
// *line receives the boot log's line ("" on Windows: the log stays as it was).
void Start(LineFn log, char* line, size_t cap);
// Before the loader lock (the proxy's Shutdown): the thread joined. "" when none ran.
void StopOrderly(char* line, size_t cap);
// From DLL_PROCESS_DETACH (loader lock, logs nothing itself): stops a thread that still runs. False when none ran.
bool OnUnload(char* line, size_t cap);
// The real system calls.
Api SystemApi();

namespace Test
{
void Look(const Api& api, DWORD now);  // one sample, published
// The thread with the tests' calls and period, whatever the system is.
bool StartWith(LineFn log, const Api& api, DWORD everyMs);
void Reset();  // every sample and Wine's flag forgotten (no thread may run)
}  // namespace Test
}  // namespace ProxyAddrSpace
