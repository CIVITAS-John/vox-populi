// proxy_plotwrap.h - ticket 5873: the plot wrappers of the plot block (proxy_local.cpp, tickets 0951 and 5111) are given
// back when their map ends. Hand-written; used by proxy_local.cpp and by proxy/tests/plotwrap. No Windows header, no
// lock: the caller holds proxy_local.cpp's g_cs around every call and frees what a call hands back after leaving it.
//
// Before 5873 every wrapper the plot block made stayed for the life of the process (the comment "never freed, as every
// wrapper"): a plot's pooled wrapper (PlotWrap, ticket 5111) and its entry in g_plotWraps, the wrapper's entry in
// ProxyRt's g_wrappers, its handle in g_canonHandles, and, when the pooled one was lent out, the thread pool's wrappers
// over the same handle. A load from the running game ends the plot generation and the server answers with new handles,
// so the old ones were never used again: on fork 114's save (180 x 94) about 20,500 wrappers a load
// (server/evidence/5827/run2-20261220/census.txt; research/03-dll-engine-boundary/upstream-13810-terrain-memory.md 9.5.2).
//
// The rule now, the in-process DLL's: a wrapper is freed when nobody holds it any more. A wrapper the EXE has released
// (Destroy) stays pooled while its generation lasts, as before (its next GetPlot lends it again); at the generation's
// end it is freed. One the EXE still holds then is freed at its release. Nothing is freed while lent, and nothing is
// freed under the caller's lock (the caller deletes what Take* hands back after leaving it).
//
// Ticket 5913 (2026-12-21): the ledger keeps no copy of the plot generation; every call that compares one gets the
// caller's (g_plotGen, read under the same lock). Until then it kept one that began at 0 while g_plotGen begins at 1 and
// was first set at a generation's end: before that end every release was taken for a late one and freed the wrapper and
// its Wrap while the plot's live record still named them (hutest, 0xC0000005 / 0xC0000374; no game asks for a plot
// before ICvGameContext1::Init, which moves the generation).
//
// PLOTWRAP_5913_TODAY (tests only): that copy again, and the attach without its generation check.
// PLOTWRAP_TODAY (tests only): the behaviour before 5873 (nothing given back), for the failing-first arm.
#ifndef PROXY_PLOTWRAP_H
#define PROXY_PLOTWRAP_H

#include <stddef.h>
#include <stdint.h>
#include <utility>
#include <vector>

namespace ProxyPlotWrap
{
// Open addressing with linear probing; key 0 is unused (callers add 1). erase shifts the run back (no tombstones), so a
// table that lives for the whole process stays as large as its largest generation, not as all of them together.
template <typename V>
struct U64Map
{
	struct Slot
	{
		uint64_t k;
		V* v;
	};
	std::vector<Slot> t;
	size_t n;
	U64Map() : n(0) {}
	void clear()
	{
		t.clear();
		n = 0;
	}
	static size_t Home(uint64_t k, size_t m) { return (size_t)((k * 0x9E3779B97F4A7C15ULL) >> 32) & m; }
	V* find(uint64_t k) const
	{
		if (t.empty()) return NULL;
		const size_t m = t.size() - 1;
		for (size_t i = Home(k, m);; i = (i + 1) & m)
		{
			if (t[i].k == k) return t[i].v;
			if (t[i].k == 0) return NULL;
		}
	}
	void put(uint64_t k, V* v)
	{
		if ((n + 1) * 2 > t.size())
		{
			std::vector<Slot> old;
			old.swap(t);
			Slot z = {0, NULL};
			t.assign(old.empty() ? 1024 : old.size() * 2, z);
			n = 0;
			for (size_t i = 0; i < old.size(); ++i)
				if (old[i].k) put(old[i].k, old[i].v);
		}
		const size_t m = t.size() - 1;
		for (size_t i = Home(k, m);; i = (i + 1) & m)
		{
			if (t[i].k == k)
			{
				t[i].v = v;
				return;
			}
			if (t[i].k == 0)
			{
				t[i].k = k;
				t[i].v = v;
				++n;
				return;
			}
		}
	}
	bool erase(uint64_t k)
	{
		if (t.empty()) return false;
		const size_t m = t.size() - 1;
		size_t i = Home(k, m);
		while (t[i].k != k)
		{
			if (t[i].k == 0) return false;
			i = (i + 1) & m;
		}
		// backward shift: every later key of the run whose home is not inside (i, j] moves into the hole
		for (size_t j = (i + 1) & m; t[j].k != 0; j = (j + 1) & m)
		{
			const size_t h = Home(t[j].k, m);
			const bool between = i <= j ? (i < h && h <= j) : (i < h || h <= j);
			if (!between)
			{
				t[i] = t[j];
				i = j;
			}
		}
		t[i].k = 0;
		t[i].v = NULL;
		--n;
		return true;
	}
};

inline uint64_t KeyP(const void* p) { return (uint64_t)(uintptr_t)p + 1; }

// A plot's pooled wrapper. out = lent (the EXE, or another thread, holds it); gen = the plot generation of its handle.
struct Wrap
{
	void* p;
	bool out;
	long gen;
};

struct Counts
{
	long made;          // pooled wrappers made
	long freedAtEnd;    // given back at a generation's end (released before it)
	long heldAtEnd;     // lent at a generation's end, summed over the ends (given back at their release)
	long lastHeldAtEnd; // the same, at the last end
	long freedLate;     // given back at a release after their generation's end
	long ends;          // generation ends that found anything
	long handlesForgot; // handles of ended generations handed back to the caller (taken out of g_canonHandles)
};

class Ledger
{
public:
	Ledger()
	{
#ifdef PLOTWRAP_5913_TODAY
		m_cur = 0;
#endif
		Counts z = {0, 0, 0, 0, 0, 0, 0};
		c = z;
	}
	~Ledger()
	{
		for (size_t i = 0; i < m_byAddr.t.size(); ++i)
			delete m_byAddr.t[i].v;
	}
	// A new pooled wrapper p over a handle read in plot generation gen, lent out at once.
	Wrap* Make(void* p, long gen)
	{
		Wrap* w = new Wrap();
		w->p = p;
		w->out = true;
		w->gen = gen;
		m_byAddr.put(KeyP(p), w);
		++c.made;
		return w;
	}
	Wrap* Find(const void* p) const { return m_byAddr.find(KeyP(p)); }

	// A handle given out in this generation that the caller also keeps elsewhere (g_canonHandles): handed back to it
	// at the generation's end by TakeEnded.
	void NoteHandle(uint32_t type, int32_t id) { m_handles.push_back(std::make_pair(type, id)); }

	// The release of p by its holder; cur: the plot generation now (g_plotGen, read under the caller's lock). false: p is
	// not a pooled plot wrapper. *freeMe: the wrapper to delete after the caller's lock (its generation has ended), else
	// NULL.
	bool Release(const void* p, long cur, void** freeMe)
	{
#ifdef PLOTWRAP_5913_TODAY
		cur = m_cur;
#endif
		*freeMe = NULL;
		Wrap* w = m_byAddr.find(KeyP(p));
		if (!w) return false;
		w->out = false;
#ifndef PLOTWRAP_TODAY
		if (w->gen != cur)
		{
			*freeMe = w->p;
			m_byAddr.erase(KeyP(p));
			delete w;
			++c.freedLate;
		}
#else
		(void)cur;
#endif
		return true;
	}

	// The plot generation moved to gen (records cleared by the caller): every wrapper of an earlier generation that
	// nobody holds is handed back in freeMe (delete them after the lock), the held ones stay until their release, and
	// the handles noted so far are handed back in forgetHandles.
	void TakeEnded(long gen, std::vector<void*>& freeMe, std::vector<std::pair<uint32_t, int32_t> >& forgetHandles)
	{
#ifdef PLOTWRAP_5913_TODAY
		m_cur = gen;
#endif
#ifdef PLOTWRAP_TODAY
		(void)gen;
		(void)freeMe;
		(void)forgetHandles;
#else
		std::vector<uint64_t> gone;
		long held = 0;
		for (size_t i = 0; i < m_byAddr.t.size(); ++i)
		{
			Wrap* w = m_byAddr.t[i].v;
			if (!m_byAddr.t[i].k || !w || w->gen == gen) continue;
			if (w->out)
			{
				++held;
				continue;
			}
			gone.push_back(m_byAddr.t[i].k);
			freeMe.push_back(w->p);
			delete w;
			m_byAddr.t[i].v = NULL;
		}
		for (size_t i = 0; i < gone.size(); ++i)
			m_byAddr.erase(gone[i]);
		c.freedAtEnd += (long)gone.size();
		c.heldAtEnd += held;
		c.lastHeldAtEnd = held;
		c.handlesForgot += (long)m_handles.size();
		forgetHandles.insert(forgetHandles.end(), m_handles.begin(), m_handles.end());
		m_handles.clear();
		if (!gone.empty() || held) ++c.ends;
#endif
	}

	size_t Live() const { return m_byAddr.n; }
	size_t Lent() const
	{
		size_t k = 0;
		for (size_t i = 0; i < m_byAddr.t.size(); ++i)
			if (m_byAddr.t[i].k && m_byAddr.t[i].v && m_byAddr.t[i].v->out) ++k;
		return k;
	}
	size_t NotedHandles() const { return m_handles.size(); }
	Counts c;

private:
	Ledger(const Ledger&);
	Ledger& operator=(const Ledger&);
	U64Map<Wrap> m_byAddr;
	std::vector<std::pair<uint32_t, int32_t> > m_handles;
#ifdef PLOTWRAP_5913_TODAY
	long m_cur;
#endif
};

// Whether a wrapper made outside the caller's lock over a handle read in generation madeGen may become the pooled one of a
// record of generation cur (ticket 5913). A record must never name a wrapper of an earlier generation: that wrapper is
// freed at its release, which does not know the record. Until 5913 only the comparison of the two handles kept them
// apart, which holds because the server never gives a plot handle out twice.
inline bool MayAttach(long madeGen, long cur)
{
#ifdef PLOTWRAP_5913_TODAY
	(void)madeGen;
	(void)cur;
	return true;
#else
	return madeGen == cur;
#endif
}

// The thread pool (ProxyLocal's ThreadLocal::freeByHandle): a plot's wrappers made while its pooled one was lent, one
// list per handle. At the first use after a generation's end, the calling thread takes its free plot wrappers out (none
// of them is held; a held one comes back to the list at its release and goes at the next end). isPlot(type) says which
// handles are plots. Returns how many were taken; their pointers are appended to freeMe.
template <class FreeMap, class IsPlot>
size_t TakeThreadFree(FreeMap& freeByHandle, IsPlot isPlot, std::vector<void*>& freeMe)
{
#ifdef PLOTWRAP_TODAY
	(void)freeByHandle;
	(void)isPlot;
	(void)freeMe;
	return 0;
#else
	size_t n = 0;
	for (typename FreeMap::iterator it = freeByHandle.begin(); it != freeByHandle.end();)
	{
		if (!isPlot(it->first.first))
		{
			++it;
			continue;
		}
		n += it->second.size();
		freeMe.insert(freeMe.end(), it->second.begin(), it->second.end());
		freeByHandle.erase(it++);
	}
	return n;
#endif
}

// Ticket 5906: the canonical objects' pooled wrappers (ProxyLocal::Answer) belong to handles of one canonical generation;
// a load makes new ones and the old handles are never handed out again, so before 5906 every generation's pool stayed
// for good (Proxy_ICvPlayer3 +177 a load and others, 9.5.2). At a thread's first canonical answer in a new generation
// (CanonPoolDue) its free wrappers of the kinds `take` accepts are taken out of its free lists with their handle types
// (the caller deletes them after its lock, VpProxyDeleteWrapper); the ones the EXE still holds are not in the lists
// (they come back at their release and go at the next sweep). Free wrappers of the current generation go too: the next
// answer makes one again (a few a load).
template <typename FreeMap, typename Take>
size_t TakeThreadFreeTyped(FreeMap& freeByHandle, Take take, std::vector<std::pair<uint32_t, void*> >& out)
{
#ifdef CANONPOOL_TODAY
	(void)freeByHandle;
	(void)take;
	(void)out;
	return 0;
#else
	size_t n = 0;
	for (typename FreeMap::iterator it = freeByHandle.begin(); it != freeByHandle.end();)
	{
		if (!take(it->first.first))
		{
			++it;
			continue;
		}
		for (size_t i = 0; i < it->second.size(); ++i) out.push_back(std::make_pair(it->first.first, it->second[i]));
		n += it->second.size();
		freeByHandle.erase(it++);
	}
	return n;
#endif
}

// Ticket 5906: true once per thread and canonical generation (lastGen is the thread's own).
inline bool CanonPoolDue(long& lastGen, long gen)
{
	if (lastGen == gen) return false;
	lastGen = gen;
	return true;
}
}  // namespace ProxyPlotWrap

#endif  // PROXY_PLOTWRAP_H
