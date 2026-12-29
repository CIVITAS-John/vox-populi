// plotwrap_test.cpp - ticket 5873: offline test of proxy/src/proxy_plotwrap.h, the plot block's wrapper ledger. No game,
// no Windows call but the threads and the lock of TestThreads. The loads of a session are simulated: each plot generation the "EXE" asks for every plot of a map
// (a pooled wrapper each, as PlotAnswer's attach path makes them), keeps a few, releases the rest; some plots also get a
// thread-pool wrapper; then the generation ends (PlotClearLocked) and the next load begins with new handles.
// Checks marked [5873] fail when built with -DPLOTWRAP_TODAY (the behaviour before the ticket: nothing given back).
// Checks marked [5913] fail when built with -DPLOTWRAP_5913_TODAY (the ledger's own copy of the generation, which began at
// 0 while the plot block's begins at 1).
// Own code, GPL-3.0-or-later, impl-5873, 2026-12-21; the [5913] cases impl-5913, 2026-12-21.
#include "proxy_plotwrap.h"

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <map>
#include <set>
#include <utility>
#include <vector>

namespace
{
int g_pass = 0, g_fail = 0;
bool g_verbose = false;

void Check(const char* name, bool ok, const char* detail = "")
{
	if (ok)
		++g_pass;
	else
		++g_fail;
	if (!ok || g_verbose) printf("%s %s%s%s\n", ok ? "ok  " : "FAIL", name, detail[0] ? "  -- " : "", detail);
}

// A stand-in for a Proxy_ICvPlot1: its owner's bookkeeping lives outside it, as in the product.
struct Fake
{
	unsigned magic;
	uint32_t type;
	int32_t id;
	bool lent;
};
const unsigned kMagic = 0x504C4F54u;
std::set<Fake*> g_alive;
int g_freedWhileLent = 0, g_freedTwice = 0, g_freedForeign = 0;

Fake* NewFake(uint32_t type, int32_t id)
{
	Fake* f = new Fake();
	f->magic = kMagic;
	f->type = type;
	f->id = id;
	f->lent = true;
	g_alive.insert(f);
	return f;
}

void FreeFake(void* p)
{
	Fake* f = static_cast<Fake*>(p);
	if (!g_alive.count(f))
	{
		++g_freedTwice;
		return;
	}
	if (f->magic != kMagic) ++g_freedForeign;
	if (f->lent) ++g_freedWhileLent;
	g_alive.erase(f);
	f->magic = 0;
	delete f;
}

void FreeAll(std::vector<void*>& v)
{
	for (size_t i = 0; i < v.size(); ++i) FreeFake(v[i]);
	v.clear();
}

const uint32_t kPlotKind = 0x2A, kGameKind = 0x07;
struct IsPlot
{
	bool operator()(uint32_t type) const { return (type & 0xFFFF) == kPlotKind; }
};
typedef std::map<std::pair<uint32_t, int32_t>, std::vector<void*> > FreeMap;

// One simulated session: loads generations of nPlots plots; nHeld of each generation's pooled wrappers stay with the
// "EXE" until two generations later (late releases); nPool plots also get a thread-pool wrapper, released into the
// free list. Returns the live counts after each load (fake objects alive, ledger entries, canonical handles).
struct Session
{
	ProxyPlotWrap::Ledger led;
	FreeMap pool;
	std::set<std::pair<uint32_t, int32_t> > canon;  // g_canonHandles
	std::vector<std::vector<Fake*> > held;          // per generation, the wrappers the EXE keeps
	int32_t nextId;
	long gen;
	std::vector<size_t> alive, live, canonN;
	int lentInFree;  // a lent wrapper handed back for deleting
	Session() : nextId(1000), gen(1), lentInFree(0) {}

	void End()
	{
		std::vector<void*> freeMe;
		std::vector<std::pair<uint32_t, int32_t> > forget;
		++gen;
		led.TakeEnded(gen, freeMe, forget);
		for (size_t i = 0; i < forget.size(); ++i) canon.erase(forget[i]);
		for (size_t i = 0; i < freeMe.size(); ++i)
			if (static_cast<Fake*>(freeMe[i])->lent) ++lentInFree;
		FreeAll(freeMe);
	}

	void Load(int nPlots, int nHeld, int nPool)
	{
		std::vector<Fake*> keep;
		// the thread pool's first use in the new generation gives back the old plot wrappers (PlotAnswer)
		std::vector<void*> freeMe;
		ProxyPlotWrap::TakeThreadFree(pool, IsPlot(), freeMe);
		FreeAll(freeMe);
		for (int i = 0; i < nPlots; ++i)
		{
			const int32_t id = nextId++;
			if (canon.insert(std::make_pair(kPlotKind, id)).second) led.NoteHandle(kPlotKind, id);
			Fake* f = NewFake(kPlotKind, id);
			led.Make(f, gen);
			if (i < nHeld)
			{
				keep.push_back(f);
				continue;
			}
			f->lent = false;
			void* late = NULL;
			led.Release(f, gen, &late);
			if (late) FreeFake(late);
			if (i < nHeld + nPool)
			{
				// the pooled wrapper is lent at a second GetPlot of the plot: a thread-pool wrapper, released to the list
				Fake* q = NewFake(kPlotKind, id);
				q->lent = false;
				pool[std::make_pair(kPlotKind, id)].push_back(q);
			}
		}
		held.push_back(keep);
		// the EXE lets go of what it kept two loads ago (late releases)
		if (held.size() >= 3)
		{
			std::vector<Fake*>& old = held[held.size() - 3];
			for (size_t i = 0; i < old.size(); ++i)
			{
				old[i]->lent = false;
				void* late = NULL;
				led.Release(old[i], gen, &late);
				if (late) FreeFake(late);
			}
			old.clear();
		}
		alive.push_back(g_alive.size());
		live.push_back(led.Live());
		canonN.push_back(canon.size());
		End();
	}
};

void TestLoads()
{
	const int kPlots = 2000, kHeld = 12, kPool = 300, kLoads = 10;
	// a canonical object of another kind in the thread pool: never taken
	Session s;
	Fake* game = NewFake(kGameKind, 7);
	game->lent = false;
	s.pool[std::make_pair(kGameKind, 7)].push_back(game);
	for (int k = 0; k < kLoads; ++k) s.Load(kPlots, kHeld, kPool);
	char d[512];
	const size_t a2 = s.alive[1], a10 = s.alive[kLoads - 1];
	sprintf(d, "fake wrappers alive at the rest of load 2: %u, of load 10: %u", (unsigned)a2, (unsigned)a10);
	Check("[5873] the wrappers alive at load 10 are within 5 % of load 2's (acceptance 2's rule)",
	      a10 * 100 <= a2 * 105 && a10 * 100 >= a2 * 95, d);
	sprintf(d, "ledger entries at load 2: %u, at load 10: %u", (unsigned)s.live[1], (unsigned)s.live[kLoads - 1]);
	Check("[5873] the ledger holds one generation's wrappers, not all of them", s.live[kLoads - 1] <= (size_t)kPlots + 3 * kHeld, d);
	sprintf(d, "canonical handles at load 2: %u, at load 10: %u", (unsigned)s.canonN[1], (unsigned)s.canonN[kLoads - 1]);
	Check("[5873] the plot handles of ended generations leave the canonical set", s.canonN[kLoads - 1] <= (size_t)kPlots, d);
	Check("[5873] late releases are given back", s.led.c.freedLate >= (long)(kHeld * (kLoads - 2)));
	Check("[5873] every generation's end gave back the released wrappers", s.led.c.freedAtEnd >= (long)((kPlots - kHeld) * (kLoads - 1)));
	Check("[5873] the thread pool's plot wrappers are given back after their generation", s.pool.size() <= (size_t)kPool + 1);
	// these hold before and after 5873
	Check("no wrapper handed back for deleting while it was lent", s.lentInFree == 0 && g_freedWhileLent == 0);
	Check("no wrapper deleted twice, nothing deleted that was not a wrapper", g_freedTwice == 0 && g_freedForeign == 0);
	Check("the other kind's thread-pool wrapper stays in its list", s.pool.count(std::make_pair(kGameKind, 7)) == 1 && g_alive.count(game) == 1);
	Check("the ledger counted every pooled wrapper it made", s.led.c.made == (long)(kPlots * kLoads));
	// the end of the session: whatever is left is owned by the test
	std::vector<void*> rest;
	for (FreeMap::iterator it = s.pool.begin(); it != s.pool.end(); ++it) rest.insert(rest.end(), it->second.begin(), it->second.end());
	s.pool.clear();
	for (size_t g = 0; g < s.held.size(); ++g)
		for (size_t i = 0; i < s.held[g].size(); ++i)
		{
			s.held[g][i]->lent = false;
			void* late = NULL;
			s.led.Release(s.held[g][i], s.gen, &late);
			if (late) FreeFake(late);
		}
	FreeAll(rest);
	s.End();
	std::vector<void*> none;
	std::vector<std::pair<uint32_t, int32_t> > nh;
	s.led.TakeEnded(s.gen + 1, none, nh);
	FreeAll(none);
#ifndef PLOTWRAP_TODAY
	sprintf(d, "%u alive", (unsigned)g_alive.size());
	Check("[5873] after every holder let go and the last generation ended, no wrapper is left", g_alive.empty(), d);
#else
	Check("[5873] after every holder let go and the last generation ended, no wrapper is left", false, "today: kept for good");
	for (std::set<Fake*>::iterator it = g_alive.begin(); it != g_alive.end(); ++it) delete *it;  // ASan's leak check is off by default on Windows
	g_alive.clear();
#endif
}

// The pooled wrapper is lent again while its generation lasts (5111's reuse is kept), and is not freed by a release.
void TestReuse()
{
	ProxyPlotWrap::Ledger led;
	Fake* f = NewFake(kPlotKind, 1);
	ProxyPlotWrap::Wrap* w = led.Make(f, 5);
	void* late = (void*)1;
	Check("a release of the current generation's wrapper: known, nothing to delete",
	      led.Release(f, 5, &late) && late == NULL && led.Find(f) == w && !w->out);
	Check("Release of something that is not a plot wrapper: false", !led.Release(&late, 5, &late));
	f->lent = false;
	// one made for a generation that ended before it was recorded (the attach race): deleted at its release
	Fake* g = NewFake(kPlotKind, 2);
	led.Make(g, 4);
	g->lent = false;
	late = NULL;
	led.Release(g, 5, &late);
#ifndef PLOTWRAP_TODAY
	Check("[5873] a wrapper made over an ended generation's handle is given back at its release", late == g);
#else
	Check("[5873] a wrapper made over an ended generation's handle is given back at its release", false, "today: kept");
#endif
	if (late == g) FreeFake(g);
	std::vector<void*> freeMe;
	std::vector<std::pair<uint32_t, int32_t> > forget;
	led.TakeEnded(6, freeMe, forget);
#ifndef PLOTWRAP_TODAY
	Check("[5873] the released wrapper goes at its generation's end", freeMe.size() == 1 && freeMe[0] == f && led.Live() == 0);
#else
	Check("[5873] the released wrapper goes at its generation's end", false, "today: kept");
#endif
	FreeAll(freeMe);
	if (g_alive.count(f)) FreeFake(f);
	if (g_alive.count(g)) FreeFake(g);
}

// Ticket 5906: the canonical objects' thread pool (ProxyLocal::Answer). Ten canonical generations on one thread: each
// gives new handles to 63 players, 63 teams, the game and 40 info objects; the EXE takes a wrapper of each through the
// pool and releases it (back to the free list), keeps two of them across the generation's end and releases them in the
// next one; the plot pool's entries must not be touched by the canonical sweep. Checks marked [5906] fail with
// -DCANONPOOL_TODAY (before the ticket: the free lists keep every generation's wrappers).
void TestCanonPool()
{
	typedef std::map<std::pair<uint32_t, int32_t>, std::vector<void*> > FreeMap;
	struct NotPlot
	{
		bool operator()(uint32_t type) const { return type != 7; }
	};
	const uint32_t kPlayer = 3, kTeam = 4, kGame = 5, kInfo = 6, kPlotT = 7;
	const int kGens = 10, kPerGen = 63 + 63 + 1 + 40;
	FreeMap pool;
	long last = 0;
	int32_t nextId = 1;
	size_t freedTotal = 0, maxPool = 0, wrongType = 0;
	std::vector<Fake*> heldOver;
	const int lent0 = g_freedWhileLent;
	Fake* plotFree = NewFake(kPlotT, 999999);
	plotFree->lent = false;
	pool[std::make_pair(kPlotT, plotFree->id)].push_back(plotFree);
	for (int gen = 1; gen <= kGens; ++gen)
	{
		// the thread's first canonical answer in this generation
		if (ProxyPlotWrap::CanonPoolDue(last, gen))
		{
			std::vector<std::pair<uint32_t, void*> > out;
			ProxyPlotWrap::TakeThreadFreeTyped(pool, NotPlot(), out);
			for (size_t i = 0; i < out.size(); ++i)
			{
				Fake* f = static_cast<Fake*>(out[i].second);
				if (f->type != out[i].first) ++wrongType;
				FreeFake(f);
			}
			freedTotal += out.size();
		}
		std::vector<Fake*> made;
		for (int k = 0; k < kPerGen; ++k)
		{
			const uint32_t t = k < 63 ? kPlayer : (k < 126 ? kTeam : (k == 126 ? kGame : kInfo));
			made.push_back(NewFake(t, nextId++));
		}
		for (size_t i = 0; i < heldOver.size(); ++i)   // last generation's held ones come back now
		{
			heldOver[i]->lent = false;
			pool[std::make_pair(heldOver[i]->type, heldOver[i]->id)].push_back(heldOver[i]);
		}
		heldOver.clear();
		for (size_t i = 0; i < made.size(); ++i)
		{
			if (i < 2)
			{
				heldOver.push_back(made[i]);
				continue;
			}
			made[i]->lent = false;
			pool[std::make_pair(made[i]->type, made[i]->id)].push_back(made[i]);
		}
		size_t n = 0;
		for (FreeMap::iterator it = pool.begin(); it != pool.end(); ++it) n += it->second.size();
		if (n > maxPool) maxPool = n;
		if (ProxyPlotWrap::CanonPoolDue(last, gen)) ++wrongType;   // a second answer in the same generation sweeps nothing
	}
	char d[200];
	sprintf(d, "largest pool %u (one generation %d), given back %u, wrong types %u, freed while lent %d", (unsigned)maxPool, kPerGen,
	        (unsigned)freedTotal, (unsigned)wrongType, g_freedWhileLent - lent0);
	Check("[5906] the canonical pool holds about one generation, not all of them", maxPool <= (size_t)kPerGen + 3, d);
	Check("[5906] each new generation gives back the previous one's free wrappers", freedTotal >= (size_t)(kPerGen - 2) * (kGens - 1), d);
	Check("canonical pool: every wrapper given back with its own type, the sweep once a generation", wrongType == 0, d);
	Check("canonical pool: nothing given back while the EXE held it", g_freedWhileLent == lent0, d);
	Check("canonical pool: the plot pool's entry is left to the plot sweep", g_alive.count(plotFree) == 1 &&
	      pool.count(std::make_pair(kPlotT, plotFree->id)) == 1, d);
	for (FreeMap::iterator it = pool.begin(); it != pool.end(); ++it)
		for (size_t i = 0; i < it->second.size(); ++i) FreeFake(it->second[i]);
	for (size_t i = 0; i < heldOver.size(); ++i)
	{
		heldOver[i]->lent = false;
		FreeFake(heldOver[i]);
	}
}

// Ticket 5913: a model of the plot block around the ledger (proxy_local.cpp PlotFill, PlotAnswer's lending and attach,
// Release, PlotGenBefore/After): records that name their pooled wrapper, one lock, the wrappers deleted after it. It is
// a copy of that code's steps, not the code: it shows that these steps with the ledger's rules never leave a record
// naming a freed wrapper. That proxy_local.cpp takes these steps is checked by its text (test_plotwrap.py) and run by
// hutest (plot_block_identity, plot_two_threads).
struct Block
{
	enum { kPlots = 64 };
	struct Rec
	{
		int32_t id;              // the handle, 0: not read in this generation
		ProxyPlotWrap::Wrap* pw; // as PlotRec::pw
		void* p;                 // pw's wrapper, kept here so that a freed pw is seen without reading it
	};
	CRITICAL_SECTION cs;
	ProxyPlotWrap::Ledger led;
	Rec rec[kPlots];
	long gen;  // as g_plotGen: begins at 1
	int32_t nextId;
	LONG dangling;               // records found naming a wrapper the ledger no longer has
	volatile LONG made, freed, deadUse;
	Block() : gen(1), nextId(1), dangling(0), made(0), freed(0), deadUse(0)
	{
		InitializeCriticalSection(&cs);
		memset(rec, 0, sizeof(rec));
	}
	~Block() { DeleteCriticalSection(&cs); }
	void Free(void* p)
	{
		Fake* f = static_cast<Fake*>(p);
		if (InterlockedExchange(reinterpret_cast<volatile LONG*>(&f->magic), 0) != (LONG)kMagic) InterlockedIncrement(&deadUse);
		delete f;
		InterlockedIncrement(&freed);
	}
	void Fill(int i)  // under cs: PlotFill of one plot
	{
		if (!rec[i].id) rec[i].id = nextId++;
	}
	// PlotAnswer's first half: the pooled wrapper lent (returned), or NULL with the handle to make one over, or NULL and
	// id 0 when the pooled one is lent already (the thread pool's case, not modelled)
	void* Begin(int i, int32_t& id, long& hGen)
	{
		EnterCriticalSection(&cs);
		Fill(i);
		Rec& r = rec[i];
		void* lent = NULL;
		id = 0;
		if (r.pw && led.Find(r.p) != r.pw)
		{
			++dangling;
			r.pw = NULL;
		}
		if (!r.pw)
		{
			id = r.id;
			hGen = gen;
		}
		else if (!r.pw->out)
		{
			r.pw->out = true;
			lent = r.p;
		}
		LeaveCriticalSection(&cs);
		return lent;
	}
	// its second half: the wrapper made outside the lock, attached under it
	void* Attach(int i, int32_t id, long hGen)
	{
		Fake* f = new Fake();
		f->magic = kMagic;
		f->type = kPlotKind;
		f->id = id;
		f->lent = true;
		InterlockedIncrement(&made);
		EnterCriticalSection(&cs);
		ProxyPlotWrap::Wrap* w = led.Make(f, hGen);
		Rec& r = rec[i];
		if (r.id == id && !r.pw && ProxyPlotWrap::MayAttach(hGen, gen))
		{
			r.pw = w;
			r.p = f;
		}
		LeaveCriticalSection(&cs);
		return f;
	}
	void* Get(int i)
	{
		int32_t id = 0;
		long hGen = 0;
		void* p = Begin(i, id, hGen);
		return p || !id ? p : Attach(i, id, hGen);
	}
	void Use(void* p)
	{
		if (static_cast<Fake*>(p)->magic != kMagic) InterlockedIncrement(&deadUse);
	}
	void Release(void* p)
	{
		void* late = NULL;
		EnterCriticalSection(&cs);
		if (!led.Release(p, gen, &late)) InterlockedIncrement(&deadUse);
		LeaveCriticalSection(&cs);
		if (late) Free(late);
	}
	void EndGeneration()
	{
		std::vector<void*> freeMe;
		std::vector<std::pair<uint32_t, int32_t> > forget;
		EnterCriticalSection(&cs);
		++gen;
		memset(rec, 0, sizeof(rec));
		led.TakeEnded(gen, freeMe, forget);
		LeaveCriticalSection(&cs);
		for (size_t i = 0; i < freeMe.size(); ++i) Free(freeMe[i]);
	}
};

// The first plots of a process, before any generation has ended (hutest; no game, whose Init moves the generation).
void TestFirstGeneration()
{
	Block b;
	void* a = b.Get(3);
	b.Release(a);
	char d[128];
	sprintf(d, "freed %ld, live %u", (long)b.freed, (unsigned)b.led.Live());
	Check("[5913] before any generation has ended a release keeps the wrapper pooled", b.freed == 0 && b.led.Live() == 1, d);
	void* again = b.Get(3);
	Check("[5913] the plot's next GetPlot lends the same wrapper; its record never names a freed one", again == a && b.dangling == 0);
	b.Release(again);
	b.EndGeneration();
#ifndef PLOTWRAP_TODAY
	Check("first generation: its end gives the wrapper back", b.led.Live() == 0 && b.freed == b.made && b.deadUse == 0);
#endif
}

// The window between PlotAnswer's two halves: the generation ends (twice, as around a call) after the handle was read,
// and another thread has filled the plot's new record before the wrapper is attached. sameHandle: the new generation
// gives the handle out again. The server never does, so this is the rule without that help.
void AttachWindow(bool sameHandle, const char* name)
{
	Block b;
	int32_t id = 0;
	long hGen = 0;
	b.Begin(7, id, hGen);
	b.EndGeneration();
	b.EndGeneration();
	if (sameHandle) b.nextId = id;
	EnterCriticalSection(&b.cs);
	b.Fill(7);
	LeaveCriticalSection(&b.cs);
	void* p = b.Attach(7, id, hGen);
	b.Use(p);
	b.Release(p);
	void* q = b.Get(7);
	b.Use(q);
	b.Release(q);
	Check(name, b.dangling == 0 && b.deadUse == 0);
	b.EndGeneration();
	b.EndGeneration();
}

// Three threads that take, hold and release plots while a fourth ends generations. What it can show: a wrapper used,
// or named by a record, after it was freed, in the interleavings this run happens to meet (under ASan a read of freed
// memory ends the program). What it cannot: that no other interleaving exists, or that proxy_local.cpp does as Block does.
volatile LONG g_threadsStop = 0, g_threadOps = 0;
DWORD WINAPI Asker(LPVOID pv)
{
	Block& b = *static_cast<Block*>(pv);
	unsigned r = GetCurrentThreadId() * 2654435761u + 1;
	void* held[6] = {};
	while (!g_threadsStop)
	{
		r = r * 1103515245u + 12345u;
		const int slot = (r >> 8) % 6;
		if (held[slot])
		{
			b.Use(held[slot]);
			b.Release(held[slot]);
			held[slot] = NULL;
		}
		void* p = b.Get((r >> 16) % Block::kPlots);
		if (p)
		{
			b.Use(p);
			if ((r >> 12) % 4 == 0)
				held[slot] = p;  // over later generation ends
			else
				b.Release(p);
		}
		InterlockedIncrement(&g_threadOps);
	}
	for (int i = 0; i < 6; ++i)
		if (held[i]) b.Release(held[i]);
	return 0;
}
void TestThreads()
{
	Block b;
	g_threadsStop = g_threadOps = 0;
	HANDLE h[3];
	for (int i = 0; i < 3; ++i) h[i] = CreateThread(NULL, 0, Asker, &b, 0, NULL);
	const DWORD t0 = GetTickCount();
	int ends = 0;
	for (; ends < 5000 && GetTickCount() - t0 < 20000; ++ends)
	{
		const LONG want = g_threadOps + 40;
		while (g_threadOps < want) SwitchToThread();
		b.EndGeneration();
	}
	g_threadsStop = 1;
	WaitForMultipleObjects(3, h, TRUE, INFINITE);
	for (int i = 0; i < 3; ++i) CloseHandle(h[i]);
	b.EndGeneration();
	char d[256];
	sprintf(d, "%d ends, %ld asks, made %ld, freed %ld (late %ld), dangling %ld, dead uses %ld, live %u", ends, (long)g_threadOps,
	        (long)b.made, (long)b.freed, b.led.c.freedLate, (long)b.dangling, (long)b.deadUse, (unsigned)b.led.Live());
	Check("threads: no record names a freed wrapper and none is used after it was freed", b.dangling == 0 && b.deadUse == 0, d);
#ifndef PLOTWRAP_TODAY
	Check("threads: every wrapper is freed once after the last end, some of them at a late release",
	      ends >= 100 && b.made == b.freed && b.led.Live() == 0 && b.led.c.freedLate > 0, d);
#endif
}

// U64Map's erase (backward shift) against std::map, with many collisions and wraps around the table's end.
void TestMap()
{
	ProxyPlotWrap::U64Map<int> m;
	std::map<uint64_t, int*> ref;
	static int vals[64];
	unsigned rng = 12345;
	int bad = 0;
	for (int step = 0; step < 200000; ++step)
	{
		rng = rng * 1103515245u + 12345u;
		const uint64_t k = ((rng >> 8) % 6000) * 1024 + 1;  // keys 1024 apart: many share a home slot
		rng = rng * 1103515245u + 12345u;
		if ((rng >> 16) % 3 == 0)
		{
			const bool had = ref.erase(k) != 0;
			if (m.erase(k) != had) ++bad;
		}
		else
		{
			int* v = &vals[(rng >> 20) % 64];
			ref[k] = v;
			m.put(k, v);
		}
		if (step % 997 == 0)
			for (std::map<uint64_t, int*>::iterator it = ref.begin(); it != ref.end(); ++it)
				if (m.find(it->first) != it->second) ++bad;
	}
	size_t n = 0;
	for (size_t i = 0; i < m.t.size(); ++i)
		if (m.t[i].k)
		{
			++n;
			if (!ref.count(m.t[i].k)) ++bad;
		}
	char d[128];
	sprintf(d, "%d mismatches, %u keys in the table, %u in the reference, n %u", bad, (unsigned)n, (unsigned)ref.size(), (unsigned)m.n);
	Check("U64Map: put, find and erase agree with std::map over 200,000 steps", bad == 0 && n == ref.size() && m.n == ref.size(), d);
}
}  // namespace

int main(int argc, char** argv)
{
	g_verbose = argc > 1 && strcmp(argv[1], "-v") == 0;
	TestFirstGeneration();
	AttachWindow(false, "the attach window: a new handle in the new generation, no record names the old wrapper");
	AttachWindow(true, "[5913] the attach window: the same handle again, no record names the wrapper of the ended generation");
#ifndef PLOTWRAP_5913_TODAY  // that arm frees what is still named: the cases below would read freed memory
	TestThreads();
	TestMap();
	TestReuse();
	TestLoads();
	TestCanonPool();
#endif
	printf("plotwrap_test: %d/%d checks passed\n", g_pass, g_pass + g_fail);
	return g_fail ? 1 : 0;
}
