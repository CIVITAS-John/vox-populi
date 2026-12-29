// Ticket 5491: unit checks of proxy/src/proxy_luacrossing.h (the reply buffer of a kRt_LuaCall and the per-channel
// release queue). Built by test_luacrossing.py: once with -DLUACROSSING_TODAY (the behaviour before 5491: the failing-
// first arm, where exactly the checks marked [5491] fail) and once as the proxy builds it. Own code, 2026-12-11
// (GPL-3.0-or-later).
#include <windows.h>

#include "proxy_luacrossing.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <new>
#include <vector>

// ---- heap allocations counted (every operator new of the program) ----
static volatile long g_news = 0;
static volatile long g_newSize = 0;  // ticket 5906: the size of the last request
void* operator new(size_t n)
{
	InterlockedIncrement(&g_news);
	InterlockedExchange(&g_newSize, (long)n);
	void* p = malloc(n ? n : 1);
	if (!p) throw std::bad_alloc();
	return p;
}
void operator delete(void* p) { free(p); }
void* operator new[](size_t n) { return operator new(n); }
void operator delete[](void* p) { free(p); }

// ---- a scoped lock that counts its acquisitions (the proxy's LuaLock in the product) ----
static CRITICAL_SECTION g_cs;
static volatile long g_locks = 0;
struct CountingLock
{
	CountingLock()
	{
		EnterCriticalSection(&g_cs);
		InterlockedIncrement(&g_locks);
	}
	~CountingLock() { LeaveCriticalSection(&g_cs); }
};

static int g_checks = 0, g_failed = 0;
static bool g_verbose = false;
static void Check(const char* name, bool ok, const char* detail = "")
{
	++g_checks;
	if (!ok) ++g_failed;
	if (!ok || g_verbose) printf("%s %s%s%s\n", ok ? "ok  " : "FAIL", name, *detail ? "  -- " : "", detail);
}

using ProxyLuaCrossing::ReplyBuf;
typedef ProxyLuaCrossing::ReleaseQueue<CountingLock> Queue;

static void Fill(std::vector<unsigned char>& v, uint32_t n, unsigned seed)
{
	v.resize(n);
	for (uint32_t i = 0; i < n; ++i) v[i] = (unsigned char)(seed * 131u + i * 7u + (i >> 8));
}

static void TestReplyBytes()
{
	const uint32_t sizes[] = {0, 1, 12, 15, 16, 20, 24, 40, 255, 256, 257, 4096, 65536, 300000};
	bool all = true;
	char detail[128] = "";
	for (size_t k = 0; k < sizeof(sizes) / sizeof(sizes[0]); ++k)
	{
		std::vector<unsigned char> src;
		Fill(src, sizes[k], (unsigned)k);
		ReplyBuf b;
		b.Assign(src.empty() ? NULL : &src[0], sizes[k]);
		const bool ok = b.size() == sizes[k] && (!sizes[k] || memcmp(b.data(), &src[0], sizes[k]) == 0) &&
		                b.equals(src.empty() ? NULL : &src[0], sizes[k]) && b.str().size() == sizes[k];
		if (!ok && all) sprintf(detail, "size %u", (unsigned)sizes[k]);
		all = all && ok;
	}
	Check("reply: the bytes are the reply's exactly, 0 to 300,000 bytes (data, size, equals, str)", all, detail);

	// one buffer reused: small, large, small, large (the product makes one per call; a nested verify makes a second)
	ReplyBuf b;
	std::vector<unsigned char> a, c;
	Fill(a, 20, 1);
	Fill(c, 5000, 2);
	b.Assign(&a[0], 20);
	bool ok = b.equals(&a[0], 20);
	b.Assign(&c[0], 5000);
	ok = ok && b.equals(&c[0], 5000);
	b.Assign(&a[0], 20);
	ok = ok && b.equals(&a[0], 20) && !b.equals(&c[0], 5000);
	b.Assign(&c[0], 5000);
	ok = ok && b.equals(&c[0], 5000);
	b.Assign(NULL, 0);
	ok = ok && b.size() == 0 && b.equals(NULL, 0) && !b.equals(&a[0], 20);
	Check("reply: one buffer reassigned small, large, small, large, empty keeps each reply exactly", ok);

	// equals: a different byte or a different length is not equal
	Fill(a, 20, 3);
	b.Assign(&a[0], 20);
	std::vector<unsigned char> d(a);
	d[19] ^= 1;
	Check("reply (negative): one byte or one length different is not equal",
	      !b.equals(&d[0], 20) && !b.equals(&a[0], 19) && b.equals(&a[0], 20));
}

static void TestReplyHeap()
{
	// a number's reply: status 0, count 1, kLNumber, an f64 = 20 bytes; a boolean's 16; nil 12; a short string's 24
	std::vector<unsigned char> num, boo, str40, big;
	Fill(num, 20, 4);
	Fill(boo, 16, 5);
	Fill(str40, 40, 6);
	Fill(big, 257, 7);
	long before = g_news;
	{
		ReplyBuf b;
		b.Assign(&num[0], 20);
	}
	const long n20 = g_news - before;
	before = g_news;
	{
		ReplyBuf b;
		b.Assign(&boo[0], 16);
	}
	const long n16 = g_news - before;
	before = g_news;
	{
		ReplyBuf b;
		b.Assign(&str40[0], 40);
	}
	const long n40 = g_news - before;
	before = g_news;
	{
		ReplyBuf b;
		for (int i = 0; i < 1000; ++i) b.Assign(&num[0], 20);
	}
	const long n1000 = g_news - before;
	char detail[160];
	sprintf(detail, "allocations: 20 B %ld, 16 B %ld, 40 B %ld, 1000 x 20 B %ld", n20, n16, n40, n1000);
	Check("[5491] reply: a number's (20 B), a boolean's (16 B) and a 40 B reply allocate nothing", n20 == 0 && n16 == 0 &&
	      n40 == 0, detail);
	Check("[5491] reply: 1,000 replies of 20 B allocate nothing", n1000 == 0, detail);
	before = g_news;
	{
		ReplyBuf b;
		b.Assign(&big[0], 257);
		Check("reply: a reply over the inline size (257 B) is kept whole", b.equals(&big[0], 257));
	}
	Check("reply: a reply over the inline size takes the heap (the string path)", g_news - before >= 1);
}

static void TestQueue()
{
	Queue q;
	std::vector<uint32_t> out;
	long before = g_locks;
	bool took = q.Take(out);
	const long emptyLocks = g_locks - before;
	Check("queue: an empty queue gives nothing", !took && out.empty());
	before = g_locks;
	for (int i = 0; i < 10000; ++i) q.Take(out);
	const long manyLocks = g_locks - before;
	char detail[96];
	sprintf(detail, "locks: one empty Take %ld, 10,000 empty Takes %ld", emptyLocks, manyLocks);
	Check("[5491] queue: a Take of an empty queue takes no lock", emptyLocks == 0, detail);
	Check("[5491] queue: 10,000 Takes of an empty queue take no lock", manyLocks == 0, detail);

	q.Push(7);
	q.Push(9);
	q.Push(11);
	before = g_locks;
	took = q.Take(out);
	Check("queue: Push 7, 9, 11 then Take gives them in order, under the lock",
	      took && out.size() == 3 && out[0] == 7 && out[1] == 9 && out[2] == 11 && g_locks - before == 1);
	std::vector<uint32_t> again;
	Check("queue: after a Take the queue is empty", !q.Take(again) && again.empty());
	q.Push(5);
	again.clear();
	Check("queue: a Push after a Take is taken by the next Take", q.Take(again) && again.size() == 1 && again[0] == 5);
}

// Two threads: one pushes 200,000 ids, the other takes all the time. Every id is taken exactly once (the last ones by a
// Take after the pusher ended): a count read stale only delays an id to the next Take, never loses or doubles it.
struct Shared
{
	Queue q;
	volatile long done;
};
static DWORD WINAPI Pusher(LPVOID p)
{
	Shared* s = static_cast<Shared*>(p);
	for (uint32_t i = 1; i <= 200000; ++i) s->q.Push(i);
	InterlockedExchange(&s->done, 1);
	return 0;
}
static void TestQueueThreads()
{
	Shared* s = new Shared();
	s->done = 0;
	std::vector<unsigned char> seen(200001, 0);
	HANDLE h = CreateThread(NULL, 0, Pusher, s, 0, NULL);
	long taken = 0, twice = 0, takes = 0;
	for (;;)
	{
		const bool last = s->done != 0;
		std::vector<uint32_t> out;
		if (s->q.Take(out))
		{
			++takes;
			for (size_t i = 0; i < out.size(); ++i)
			{
				if (out[i] < seen.size() && seen[out[i]]) ++twice;
				if (out[i] < seen.size()) seen[out[i]] = 1;
				++taken;
			}
		}
		if (last)
		{
			std::vector<uint32_t> rest;
			while (s->q.Take(rest))
			{
				for (size_t i = 0; i < rest.size(); ++i)
				{
					if (rest[i] < seen.size() && seen[rest[i]]) ++twice;
					if (rest[i] < seen.size()) seen[rest[i]] = 1;
					++taken;
				}
				rest.clear();
			}
			break;
		}
	}
	WaitForSingleObject(h, INFINITE);
	CloseHandle(h);
	long missing = 0;
	for (size_t i = 1; i < seen.size(); ++i)
		if (!seen[i]) ++missing;
	char detail[128];
	sprintf(detail, "taken %ld, missing %ld, twice %ld, in %ld takes", taken, missing, twice, takes);
	Check("queue: two threads, 200,000 pushes against a taker: every id taken exactly once", taken == 200000 &&
	      missing == 0 && twice == 0, detail);
	if (g_verbose) printf("info queue threads: %s\n", detail);
	delete s;
}

// ---- the instance tokens (TokenStore) ----
typedef ProxyLuaCrossing::TokenStore<CountingLock> Tokens;
static const char* const kNames[] = {"Plot", "Unit", "City", "Player", "Team", "a type name longer than 15 bytes"};
static std::string NameOf(uint32_t i) { return kNames[i % 6]; }
static uint64_t PtrOf(uint32_t i) { return 0x7FF600000000ull + (uint64_t)i * 0x40ull; }

static void TestTokens()
{
	Tokens* t = new Tokens();
	bool appended = true;
	for (uint32_t i = 0; i < 10000; ++i)
	{
		CountingLock l;  // the caller's lock, as TokenFor holds the Lua lock
		appended = appended && t->Append(NameOf(i), PtrOf(i)) == i + 1;
	}
	Check("tokens: 10,000 appends give tokens 1..10,000 (over two chunk boundaries)", appended && t->Count() == 10000);
	bool exact = true;
	std::string name;
	uint64_t ptr = 0;
	for (uint32_t tok = 1; tok <= 10000; ++tok)
		exact = exact && t->Lookup(tok, name, ptr) && name == NameOf(tok - 1) && ptr == PtrOf(tok - 1);
	Check("tokens: every token's (type name, pointer) is the one appended", exact);
	Check("tokens (negative): token 0 and a token not appended yet are not found",
	      !t->Lookup(0, name, ptr) && !t->Lookup(10001, name, ptr) && !t->Lookup(0xFFFFFFFFu, name, ptr));
	const long before = g_locks;
	for (int k = 0; k < 10000; ++k) t->Lookup(1u + (uint32_t)(k * 7919) % 10000u, name, ptr);
	char detail[64];
	sprintf(detail, "locks: %ld", g_locks - before);
	Check("[5491] tokens: 10,000 lookups take no lock", g_locks - before == 0, detail);
	delete t;
}

struct TokShared
{
	Tokens* t;
	volatile long done;
};
static DWORD WINAPI Appender(LPVOID p)
{
	TokShared* s = static_cast<TokShared*>(p);
	for (uint32_t i = 0; i < 100000; ++i)
	{
		CountingLock l;
		s->t->Append(NameOf(i), PtrOf(i));
	}
	InterlockedExchange(&s->done, 1);
	return 0;
}
// Lookups race the appends: every token found below the published count is complete (its name and pointer match).
static void TestTokensThreads()
{
	TokShared* s = new TokShared();
	s->t = new Tokens();
	s->done = 0;
	HANDLE h = CreateThread(NULL, 0, Appender, s, 0, NULL);
	long found = 0, wrong = 0, rounds = 0;
	uint32_t x = 12345;
	std::string name;
	uint64_t ptr = 0;
	while (!s->done || rounds < 1000)
	{
		++rounds;
		const uint32_t n = s->t->Count();
		for (int k = 0; k < 64 && n; ++k)
		{
			x = x * 1103515245u + 12345u;
			const uint32_t tok = n - (x >> 8) % (n < 64 ? n : 64);  // the newest ones, where a torn read would show
			if (!s->t->Lookup(tok, name, ptr)) ++wrong;
			else if (name != NameOf(tok - 1) || ptr != PtrOf(tok - 1)) ++wrong;
			else ++found;
		}
	}
	WaitForSingleObject(h, INFINITE);
	CloseHandle(h);
	char detail[96];
	sprintf(detail, "found %ld, wrong %ld, rounds %ld", found, wrong, rounds);
	Check("tokens: lookups racing 100,000 appends always see complete entries", wrong == 0 && found > 0, detail);
	delete s->t;
	delete s;
}

// ---- ticket 5501: PhaseWord (proxy_lua.cpp) and the ProxyLocal functions it calls (proxy_local.cpp: IsCanonHandle,
// EngineCalls, MirrorBegin, StillValid), compiled from the product's own text: test_luacrossing.py copies them into
// phaseword_local.inl and phaseword_lua.inl. The stand-ins below are proxy_local.cpp's globals and lock. ----
#include "vpipc/marshal.h"
#include <set>
namespace PhaseTest
{
namespace
{
volatile long g_phaseLocks = 0;  // every CsLock taken (the product's g_cs: canonical table, local wrappers, mirror)
struct CsLock
{
	CRITICAL_SECTION& cs;
	explicit CsLock(CRITICAL_SECTION& c) : cs(c)
	{
		EnterCriticalSection(&cs);
		InterlockedIncrement(&g_phaseLocks);
	}
	~CsLock() { LeaveCriticalSection(&cs); }

private:
	CsLock& operator=(const CsLock&);
};
bool g_on = true, g_ready = true;
CRITICAL_SECTION g_cs;
volatile LONG g_epoch = 0;
volatile LONG g_inflight = 0;
std::set<std::pair<uint32_t, int32_t> > g_canonHandles;
volatile LONG g_wantWords[8] = {};
volatile LONG* g_want = g_wantWords;
volatile LONG g_nMisses = 0;
bool g_haveChannel = true;
}  // namespace
namespace ProxyRtInt
{
bool ThreadChannel(uint32_t& chan)
{
	chan = 1;  // the core channel
	return g_haveChannel;
}
}  // namespace ProxyRtInt
namespace ProxyLocal
{
struct Token
{
	bool ok;
	long epoch;
	long engine;
};
bool On() { return g_on && g_ready; }
#include "phaseword_local.inl"
}  // namespace ProxyLocal
#include "phaseword_lua.inl"

static void TestPhaseWord()
{
	InitializeCriticalSection(&g_cs);
	for (int i = 0; i < 20000; ++i) g_canonHandles.insert(std::make_pair(0x10000u + (uint32_t)(i % 7), (int32_t)i));
	// the phase word in every state, against what PhaseWord means (proxy_lua.cpp: 0 local answers off, 1 << 30 nothing
	// impure in flight, 2 << 30 an impure call in flight); the same in both arms
	g_on = false;
	const uint32_t off = PhaseWord();
	g_on = true;
	g_inflight = 0;
	const uint32_t open = PhaseWord();
	g_inflight = 1;
	const uint32_t busy = PhaseWord();
	g_inflight = 0;
	g_haveChannel = false;
	const uint32_t noChan = PhaseWord();
	g_haveChannel = true;
	char detail[160];
	sprintf(detail, "off %08X, open %08X, in flight %08X, no channel %08X", off, open, busy, noChan);
	Check("phase: the word is 0 with local answers off, 1 << 30 with nothing in flight, 2 << 30 with an impure call in "
	      "flight, 1 << 30 on a thread without a channel", off == 0 && open == (1u << 30) && busy == (2u << 30) &&
	      noChan == (1u << 30), detail);

	// [5501] nothing in flight (an idle UI read): PhaseWord takes no lock
	long before = g_phaseLocks;
	PhaseWord();
	const long one = g_phaseLocks - before;
	before = g_phaseLocks;
	for (int i = 0; i < 10000; ++i) PhaseWord();
	const long many = g_phaseLocks - before;
	sprintf(detail, "locks: one call %ld, 10,000 calls %ld", one, many);
	Check("[5501] phase: PhaseWord with nothing in flight takes no lock", one == 0, detail);
	Check("[5501] phase: 10,000 PhaseWords with nothing in flight take no lock", many == 0, detail);

	// [5501] a null handle in the canonical set (only a plot batch's null reply could put it there): still no miss counted
	g_canonHandles.insert(std::make_pair(0u, 0));
	long misses = g_nMisses;
	const uint32_t withNull = PhaseWord();
	misses = g_nMisses - misses;
	g_canonHandles.erase(std::make_pair(0u, 0));
	sprintf(detail, "misses %ld, word %08X", misses, withNull);
	Check("[5501] phase: PhaseWord counts no mirror miss even with a null handle in the canonical set", misses == 0, detail);
	Check("phase: the word with a null handle in the canonical set is the same", withNull == (1u << 30), detail);

	// MirrorBegin for real handles is unchanged: a canonical one is looked up (one lock), is ok and counts a miss; a
	// non-canonical one is looked up and not ok; with an impure call in flight nothing is looked up
	vpipc::Handle canon = {0x10003u, 3}, other = {0x10003u, 4}, nul = {0u, 0};
	before = g_phaseLocks;
	long m0 = g_nMisses;
	const ProxyLocal::Token tc = ProxyLocal::MirrorBegin(canon);
	const long lc = g_phaseLocks - before, mc = g_nMisses - m0;
	before = g_phaseLocks;
	m0 = g_nMisses;
	const ProxyLocal::Token to = ProxyLocal::MirrorBegin(other);
	const long lo = g_phaseLocks - before, mo = g_nMisses - m0;
	sprintf(detail, "canonical ok %d locks %ld misses %ld; other ok %d locks %ld misses %ld", (int)tc.ok, lc, mc, (int)to.ok,
	        lo, mo);
	Check("mirror: MirrorBegin of a canonical handle is ok, takes the lock once and counts a miss; of another handle not ok",
	      tc.ok && lc == 1 && mc == 1 && !to.ok && lo == 1 && mo == 0, detail);
	Check("mirror: StillValid of the canonical token holds while nothing changes, not after an epoch move",
	      ProxyLocal::StillValid(tc) && (InterlockedIncrement(&g_epoch), !ProxyLocal::StillValid(tc)));
	g_inflight = 1;
	before = g_phaseLocks;
	const ProxyLocal::Token tb = ProxyLocal::MirrorBegin(canon);
	const ProxyLocal::Token tn = ProxyLocal::MirrorBegin(nul);
	Check("mirror (negative): with an impure call in flight MirrorBegin is not ok and looks nothing up",
	      !tb.ok && !tn.ok && g_phaseLocks == before);
	g_inflight = 0;

	// an indication of the cost (not a check): PhaseWord with nothing in flight, 20,000 canonical handles
	LARGE_INTEGER f, q0, q1;
	QueryPerformanceFrequency(&f);
	volatile uint32_t sink = 0;
	QueryPerformanceCounter(&q0);
	for (int i = 0; i < 1000000; ++i) sink += PhaseWord();
	QueryPerformanceCounter(&q1);
	printf("info phase: PhaseWord with nothing in flight %.1f ns per call (20,000 canonical handles, one thread)\n",
	       (double)(q1.QuadPart - q0.QuadPart) * 1e9 / (double)f.QuadPart / 1e6);
	(void)sink;
}
}  // namespace PhaseTest

// ---- ticket 5906: the token index (TokenIndex), dropped at a map generation's end ----
// Before 5906 TokenFor's index kept every (type name, pointer) ever pushed to Lua: on fork 114's save ~14,000 more heap
// nodes a load (research/03-dll-engine-boundary/upstream-13810-terrain-memory.md 9.5.3). A load is modelled as a map
// generation whose 20,000 objects are new; the index is dropped at each generation's end, as PlotGenAfter does.
static void TestTokenIndex()
{
	Tokens* t = new Tokens();
	ProxyLuaCrossing::TokenIndex ix;
	long nodeNews = 0, nodeSize = 0;
	{
		ProxyLuaCrossing::TokenIndex probe;
		const long n0 = g_news;
		probe.Put("Plot", PtrOf(0), 1);
		nodeNews = g_news - n0;
		nodeSize = g_newSize;
	}
	char info[96];
	sprintf(info, "info index: one entry made %ld heap request(s), the last of %ld bytes\n", nodeNews, nodeSize);
	printf("%s", info);
	const uint32_t kGens = 10, kObjects = 20000;
	size_t peak = 0, dropped = 0;
	bool same = true, fresh = true, resolve = true;
	std::vector<uint32_t> firstOfGen;
	for (uint32_t g = 0; g < kGens; ++g)
	{
		for (int pass = 0; pass < 2; ++pass)  // a script sees each object twice: the second push finds the first token
			for (uint32_t i = 0; i < kObjects; ++i)
			{
				const std::string name = NameOf(i);
				const uint64_t ptr = PtrOf(g * kObjects + i);
				CountingLock l;
				uint32_t tok = ix.Find(name, ptr);
				if (!tok)
				{
					tok = t->Append(name, ptr);
					ix.Put(name, ptr, tok);
					fresh = fresh && pass == 0;
				}
				else
					same = same && pass == 1;
				if (i == 0 && pass == 0) firstOfGen.push_back(tok);
			}
		if (ix.Size() > peak) peak = ix.Size();
		dropped += ix.Drop();  // the generation's end
	}
	std::string name;
	uint64_t ptr = 0;
	for (uint32_t g = 0; g < kGens; ++g)  // a token an old Lua value still holds resolves as before
		resolve = resolve && t->Lookup(firstOfGen[g], name, ptr) && name == NameOf(0) && ptr == PtrOf(g * kObjects);
	Check("index: within a generation a second push finds the first token; a new object gets a new token", same && fresh);
	Check("index: the tokens of ended generations still resolve to their (type name, pointer)", resolve &&
	      t->Count() == kGens * kObjects);
	char detail[96];
	sprintf(detail, "after %u generations: %lu entries, peak %lu", kGens, (unsigned long)ix.Size(), (unsigned long)peak);
	Check("[5906] index: after 10 generations of 20,000 new objects the index holds no ended generation's entry",
	      ix.Size() == 0, detail);
	Check("[5906] index: each generation's end gives its 20,000 entries back", peak == kObjects &&
	      dropped == (size_t)kGens * kObjects, detail);
	const uint32_t again = ix.Find(NameOf(0), PtrOf(0));
	Check("[5906] index (negative): after a drop, an object of an ended generation is not found (its next push gets a new token)",
	      again == 0);
	delete t;
}

int main(int argc, char** argv)
{
	g_verbose = argc > 1 && !strcmp(argv[1], "-v");
	InitializeCriticalSection(&g_cs);
#ifdef LUACROSSING_TODAY
	printf("info built with LUACROSSING_TODAY (the behaviour before 5491 and 5501)\n");
#endif
	TestReplyBytes();
	TestReplyHeap();
	TestQueue();
	TestQueueThreads();
	TestTokens();
	TestTokensThreads();
	TestTokenIndex();
	PhaseTest::TestPhaseWord();
	printf("luacrossing_unit: %d/%d checks passed\n", g_checks - g_failed, g_checks);
	return g_failed ? 1 : 0;
}
