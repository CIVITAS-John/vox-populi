// proxy_drawlists.cpp - gives back the draw lists the EXE's renderer leaves behind at a mod change (tickets 5791 and 5824,
// K85). See proxy_drawlists.h for the fault, the rule (reachability, not age), the window, the start's look and the refusals.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Written 2026-12-18 and 2026-12-19 from the knowledge base's description (ownership-and-ceiling.md 9.3, 9.5 and 5824's section); no decompiler output
// (D83). Toolchain: clang-cl -m32, VC9 headers, C++03, x86 only.
#include "proxy_drawlists.h"
#include "vp_exe_sigs.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

namespace ProxyRtInt  // proxy_rt_internal.h (declared here so that the offline test needs only this file)
{
void Log(const char* fmt, ...);
}  // namespace ProxyRtInt

namespace ProxyDrawLists
{
namespace
{
struct Entry                 // one draw list, 64 bytes
{
	DWORD itemCap, dataCap;   // +00, +04: of one half
	DWORD items;              // +08: in the half being filled
	DWORD number;             // +0C: its own index
	DWORD itemsNow, dataNow;  // +10, +14: the half being filled
	DWORD dataPos, f1C, f20;
	DWORD dataOther;          // +24: the other half's data
	DWORD itemsOther;         // +28: and items
	DWORD dataUsedOther, itemsUsedOther, f34;
	DWORD link;               // +38: the next list of the chain
	DWORD mask;
};
typedef char EntryIs64Bytes[sizeof(Entry) == kEntryBytes ? 1 : -1];

struct System
{
	const char* name;
	DWORD itemCap;
	DWORD perThread;          // lists and slots per job thread
	DWORD slotStep;
};
// The three systems whose lists have one of the two sizes and hang in chains (every maker of lists in the EXE was read).
// Chains left behind are looked for with the first two; City's lists are only marked as in use: they have the Units' size
// and hang in one chain until City draws its first frame, and again when its pool ran short.
enum { kUnit = 0, kLandmark = 1, kJudged = 2, kCity = 2, kSystems = 3 };
const System kSystem[kSystems] = {{"units", kUnitItems, 4, 0x20}, {"landmarks", kLandmarkItems, 2, 0x10}, {"cities", kUnitItems, 2, 0x10}};
enum { kPoolThreads = 0x00, kPoolSlotPairs = 0x08, kPoolFree = 0x10, kPoolDataCap = 0x18, kPoolItemCap = 0x1C, kPoolSlots = 0x20 };
enum { kMaxChains = kEntries / 2, kFrameNumber = 0x33F74 };   // the frame number's place in the renderer
enum { kNextNumber = 0x40, kCounts = 0x44, kStoreSize = 0x11288, kManagerBytes = 0x1128C };   // the manager's fields

// ================================================================================================ state (main thread)
void (*g_chained)() = NULL;
bool g_wanted = true;
Test::State g_state = Test::kNotChecked;
char g_why[300] = "";
Entry* g_table = NULL;                 // in the EXE image
const DWORD* g_nextNumber = NULL;       // the manager: the next new number, ...
const DWORD* g_holders = NULL;          // ... how many hold list n (0: the list does not exist) ...
const DWORD* g_store = NULL;            // ... and how many given-back numbers wait to be given out again
const DWORD* g_threads = NULL;
const DWORD* g_frameCount = NULL;
const DWORD* g_renderer = NULL;         // the global that holds the renderer
DWORD g_rendererSeen = 0, g_frameSeen = 0;
const DWORD* g_frameLists = NULL;
const unsigned char* g_pool[kSystems] = {NULL, NULL, NULL};
Test::ReleaseFn g_release = NULL;

DWORD g_count[kEntries];               // this look's copy of the counts of holders
Entry g_now[kEntries];                 // this look's copy of the table; a list that does not exist is all 0 in it
Entry g_then[kEntries];                // the window's first look (the dead chains' entries are compared with it)

struct Chain
{
	int system;
	DWORD head;                        // the number of its first list; the link field leads to the others, the last one's is 0
	DWORD n;
};
struct Look                            // what one walk found
{
	Chain dead[kMaxChains];
	int count;
	DWORD live[kSystems];              // live lists of the system (0: not judged)
	bool running[kSystems];            // the pool has been started
	unsigned char isLive[kEntries];
	bool odd;                          // a chain was being moved while it was read: the look does not count
};
Look g_look;
Chain g_window[kMaxChains];            // the dead chains the window stands for
int g_windowCount = 0;
DWORD g_windowFrames = 0;              // submitted frames so far
DWORD g_windowRestarts = 0;
bool g_windowOpen = false;
DWORD g_doneNext = 0xFFFFFFFF;         // the next number at the end of the last sweep
DWORD g_idleFrames = 0;
DWORD g_frames = 0;
bool g_saidNothing = false, g_saidFull = false;
unsigned char g_given[kEntries];       // given back by this part, not yet seen ended by the EXE
DWORD g_givenCount = 0, g_givenFrames = 0;

DWORD g_chainsFreed = 0, g_listsFreed = 0, g_looks = 0;
unsigned long long g_bytesFreed = 0;
DWORD g_sweepChains[kJudged] = {0, 0};  // of the sweep in progress
DWORD g_sweepLists = 0;
DWORD g_startLists = 0;                  // given back by the look at the proxy's start
unsigned long long g_sweepBytes = 0;
double g_sweepMs = 0;

// ================================================================================================ helpers
const char* Refuse(const char* fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	_vsnprintf_s(g_why, sizeof(g_why), _TRUNCATE, fmt, ap);
	va_end(ap);
	g_state = Test::kRefused;
	ProxyRtInt::Log("draw lists: LOUD: %s. The patch leaves this memory of the EXE alone from here on (the unused draw lists "
	                "of each mod change stay allocated, about 28 MB each) and the game goes on as without this part "
	                "(tickets 5791 and 5824, K85; given back before: %lu chains)", g_why, (unsigned long)g_chainsFreed);
	return g_why;
}

// The entry's number of an address in the table, -1 when it is none.
int IndexOf(DWORD p)
{
	const DWORD base = (DWORD)(uintptr_t)g_table;
	if (p < base || p >= base + kEntries * kEntryBytes || (p - base) % kEntryBytes != 0) return -1;
	return (int)((p - base) / kEntryBytes);
}

DWORD PoolWord(int sys, DWORD off)
{
	DWORD v;
	memcpy(&v, g_pool[sys] + off, 4);
	return v;
}

// Marks every list of the chain from address p as live. At most kEntries steps, so a chain that changes under the walk
// or runs into itself ends. False: a link that is neither 0 nor an entry. A list in reach that does not exist by the
// counts (copied first, so it was made since): the look does not count.
bool MarkChain(DWORD p, DWORD* live)
{
	for (int step = 0; p != 0 && step < kEntries; ++step)
	{
		const int i = IndexOf(p);
		if (i < 0) return false;
		if (g_look.isLive[i]) return true;
		if (i != 0 && g_count[i] == 0) { g_look.odd = true; return true; }
		g_look.isLive[i] = 1;
		++*live;
		p = g_now[i].link;
	}
	return true;
}

DWORD Lower(DWORD a, DWORD b) { return a < b ? a : b; }
DWORD Apart(DWORD a, DWORD b) { return a < b ? b - a : a - b; }

// A list as the EXE's start of a list leaves it, whatever has been drawn with it: two halves of one block each.
bool WholeList(const Entry& e, const System& s)
{
	return e.itemCap == s.itemCap && e.dataCap == kDataBytes && e.itemsNow != 0 && e.itemsOther != 0 && e.dataNow != 0 &&
	       e.dataOther != 0 && Apart(e.itemsNow, e.itemsOther) == s.itemCap * kItemBytes &&
	       Apart(e.dataNow, e.dataOther) == kDataBytes && (Lower(e.dataNow, e.dataOther) & 15) == 0;
}

bool OfSystem(const Entry& e, int s) { return e.itemCap == kSystem[s].itemCap && e.dataCap == kDataBytes; }

// One whole walk: the copy of the table, the live lists of both pools, the dead chains. NULL, or the refusal (logged).
const char* Walk()
{
	++g_looks;
	memcpy(g_count, g_holders, sizeof(g_count));
	memcpy(g_now, g_table, sizeof(g_now));
	memset(&g_look, 0, sizeof(g_look));
	const DWORD next = *g_nextNumber;
	if (next >= kEntries) return Refuse("the next draw list number %lu is out of range", (unsigned long)next);
	// The EXE's own end of a list leaves its capacities and its link: what exists is told by the count alone. One that has
	// a holder and no memory is being made while it is read.
	for (int i = 1; i < kEntries; ++i)
	{
		if (g_count[i] == 0) memset(&g_now[i], 0, sizeof(Entry));
		else if (g_now[i].itemsNow == 0 && g_now[i].dataNow == 0) g_look.odd = true;
	}
	if (g_look.odd) return NULL;

	const DWORD threads = *g_threads;
	for (int s = 0; s < kSystems; ++s)
	{
		const DWORD t = PoolWord(s, kPoolThreads);
		if (t == 0) continue;   // not started (the system is switched off, or not yet)
		if (t != threads || t > kMaxThreads || PoolWord(s, kPoolSlotPairs) != 2 * t ||
		    PoolWord(s, kPoolDataCap) != kDataBytes || PoolWord(s, kPoolItemCap) != kSystem[s].itemCap)
			return Refuse("the pool of the %s is not of the known shape (threads %lu, the EXE's %lu; pairs %lu, items %lu, "
			              "data %lu)", kSystem[s].name, (unsigned long)t, (unsigned long)threads,
			              (unsigned long)PoolWord(s, kPoolSlotPairs), (unsigned long)PoolWord(s, kPoolItemCap),
			              (unsigned long)PoolWord(s, kPoolDataCap));
		g_look.running[s] = true;
		bool ok = MarkChain(PoolWord(s, kPoolFree), &g_look.live[s]);
		for (DWORD k = 0; ok && k < kSystem[s].perThread * t; ++k)
			ok = MarkChain(PoolWord(s, kPoolSlots + k * kSystem[s].slotStep), &g_look.live[s]);
		if (!ok) return Refuse("a list chain of the %s leaves the table", kSystem[s].name);
		if (g_look.odd) return NULL;
	}

	if (g_look.running[kCity] && g_look.live[kCity] == 0) { g_look.odd = true; return NULL; }   // its lists are somewhere

	if (g_look.isLive[0] && !g_saidFull)
	{
		// The EXE got no number for a list and hung entry 0 in. The unused lists are given back all the same: that frees the
		// numbers, and the next mod change drops the chain entry 0 hangs in and makes a whole set again.
		g_saidFull = true;
		ProxyRtInt::Log("draw lists: LOUD: the EXE's table of 1,022 draw lists was full and a list could not be made (entry 0 is in "
		                "use). The unused lists are given back now; units or landmarks may be missing until the mods change or the "
		                "game is started again (ticket 5824, K85)");
	}

	// How many lists lead to each list. A dead chain starts at a list nobody leads to.
	static unsigned char leads[kEntries];
	memset(leads, 0, sizeof(leads));
	for (int i = 1; i < kEntries; ++i)
	{
		const int to = g_now[i].itemCap ? IndexOf(g_now[i].link) : -1;
		if (to >= 0 && leads[to] < 2) ++leads[to];
	}
	for (int s = 0; s < kJudged; ++s)
	{
		if (!g_look.running[s] || g_look.live[s] == 0) continue;   // nothing live: not judged
		for (DWORD head = 1; head < kEntries; ++head)
		{
			// A list alone (link 0, nobody leads to it) is never judged: City's lists have the Units' size and look like that.
			if (!OfSystem(g_now[head], s) || g_look.isLive[head] || leads[head] != 0 || g_now[head].link == 0) continue;
			DWORD n = 0;
			for (DWORD at = head;;)
			{
				const Entry& e = g_now[at];
				if (!OfSystem(e, s) || e.number != at)
					return Refuse("the unused draw lists from %lu on (%s) lead to list %lu of another kind", (unsigned long)head,
					              kSystem[s].name, (unsigned long)at);
				if (!WholeList(e, kSystem[s]))
					return Refuse("unused draw list %lu of the %s does not have the known memory layout", (unsigned long)at,
					              kSystem[s].name);
				if (++n >= kEntries) return Refuse("the unused draw lists from %lu on have no end", (unsigned long)head);
				if (e.link == 0) break;
				const int to = IndexOf(e.link);
				if (to <= 0) return Refuse("unused draw list %lu of the %s leads out of the table", (unsigned long)at, kSystem[s].name);
				if (g_look.isLive[to])   // a thread has just taken the head and hangs it into its slot
				{
					g_look.odd = true;
					return NULL;
				}
				if (leads[to] != 1) return Refuse("two draw lists lead to the unused draw list %d (%s)", to, kSystem[s].name);
				at = (DWORD)to;
			}
			Chain& d = g_look.dead[g_look.count++];
			d.system = s;
			d.head = head;
			d.n = n;
		}
	}
	return NULL;
}

// The numbers of the chain's lists, head first, from a look's copy of the table (its links were checked by Walk).
DWORD Members(const Chain& d, const Entry* look, DWORD* out)
{
	DWORD n = 0;
	for (int at = (int)d.head; at > 0 && n < d.n; at = IndexOf(look[at].link)) out[n++] = (DWORD)at;
	return n;
}

// The list of the chain that the last submitted frame named, 0 for none. Each submission waits for the job of the one
// before it, so a job that still reads lists can only be the last one's, and the array holds all its lists.
DWORD InLastFrame(const DWORD* number, DWORD n)
{
	static unsigned char mine[kEntries];
	memset(mine, 0, sizeof(mine));
	for (DWORD k = 0; k < n; ++k) mine[number[k]] = 1;
	const DWORD count = *g_frameCount;
	for (DWORD i = 0; i < count && i < kEntries; ++i)
	{
		const int at = IndexOf(g_frameLists[i]);
		if (at >= 0 && mine[at]) return (DWORD)at;
	}
	return 0;
}

bool SameChains()
{
	if (g_look.count != g_windowCount) return false;
	for (int i = 0; i < g_windowCount; ++i)
		if (g_look.dead[i].head != g_window[i].head || g_look.dead[i].n != g_window[i].n ||
		    g_look.dead[i].system != g_window[i].system)
			return false;
	return true;
}

// True when the EXE has submitted a frame since the last call: the renderer's own frame number is another one.
bool Submitted()
{
	const DWORD renderer = *g_renderer;
	if (renderer == 0) return false;
	if (renderer != g_rendererSeen)
	{
		if (!ProxyExe::Readable(renderer + kFrameNumber, 4)) return false;
		g_rendererSeen = renderer;
		g_frameSeen = *reinterpret_cast<const DWORD*>((uintptr_t)(renderer + kFrameNumber));
		return false;
	}
	const DWORD now = *reinterpret_cast<const DWORD*>((uintptr_t)(renderer + kFrameNumber));
	const bool any = now != g_frameSeen;
	g_frameSeen = now;
	return any;
}

// The chain's entries are what they were at the window's first look, and the last submitted frame named none of them. The
// whole entry is compared, its blocks too: a number that was given back and out again is another list (5824).
const char* StillUntouched(const Chain& d)
{
	static DWORD number[kEntries];
	const DWORD n = Members(d, g_then, number);
	for (DWORD k = 0; k < n; ++k)
	{
		const DWORD i = number[k];
		if (memcmp(&g_now[i], &g_then[i], sizeof(Entry)) != 0)
			return Refuse("the unused draw list %lu (%s) changed while it was watched", (unsigned long)i, kSystem[d.system].name);
	}
	const DWORD drawn = InLastFrame(number, n);
	if (drawn) return Refuse("the last frame drew with the unused draw list %lu (%s)", (unsigned long)drawn, kSystem[d.system].name);
	return NULL;
}

// No other entry holds a block of the chain, and the blocks are there.
const char* BlocksAreItsOwn(const Chain& d)
{
	static DWORD number[kEntries];
	const DWORD n = Members(d, g_now, number);
	for (DWORD k = 0; k < n; ++k)
	{
		const DWORD i = number[k];
		const DWORD items = Lower(g_now[i].itemsNow, g_now[i].itemsOther), data = Lower(g_now[i].dataNow, g_now[i].dataOther);
		for (DWORD j = 1; j < kEntries; ++j)
			if (j != i && g_now[j].itemCap != 0 &&
			    (Lower(g_now[j].itemsNow, g_now[j].itemsOther) == items || Lower(g_now[j].dataNow, g_now[j].dataOther) == data))
				return Refuse("draw lists %lu and %lu hold the same memory", (unsigned long)i, (unsigned long)j);
		if (!ProxyExe::Readable(items, 2 * kSystem[d.system].itemCap * kItemBytes) || !ProxyExe::Readable(data, 2 * kDataBytes))
			return Refuse("the memory of the unused draw list %lu is not there", (unsigned long)i);
	}
	return NULL;
}

// Gives every list of the chain back with the EXE's own function. All of them are looked at before the first call. That the
// count cannot change between the look and the call: it is raised only for a number that is given out, and a number in use
// is not; it is lowered only by the same function, which the EXE calls for the waves' and the movement path's own lists.
// And the function itself is the last word: under the EXE's lock it counts down and puts the number back only at 0.
// Head first, so that what is left after a surprise is a whole chain that ends in 0; nothing more is touched then.
const char* GiveBack(const Chain& d)
{
	static DWORD number[kEntries];
	const DWORD n = Members(d, g_now, number);
	for (DWORD k = 0; k < n; ++k)
		if (g_holders[number[k]] != 1)
			return Refuse("the unused draw list %lu (%s) has %lu holders, not one", (unsigned long)number[k], kSystem[d.system].name,
			              (unsigned long)g_holders[number[k]]);
	LARGE_INTEGER f, a, b;
	QueryPerformanceFrequency(&f);
	QueryPerformanceCounter(&a);
	for (DWORD k = 0; k < n; ++k)
	{
		const DWORD i = number[k];
		const DWORD bytes = 2 * (g_now[i].itemCap * kItemBytes + g_now[i].dataCap);
		const DWORD left = g_release(&g_table[i]);
		if (left != 0)
			return Refuse("the EXE's release of draw list %lu answered %lu, not 0", (unsigned long)i, (unsigned long)left);
		g_given[i] = 1;
		++g_givenCount;
		++g_listsFreed;
		++g_sweepLists;
		g_bytesFreed += bytes;
		g_sweepBytes += bytes;
	}
	g_givenFrames = 0;
	QueryPerformanceCounter(&b);
	g_sweepMs += 1000.0 * (double)(b.QuadPart - a.QuadPart) / (double)f.QuadPart;
	++g_chainsFreed;
	++g_sweepChains[d.system];
	return NULL;
}

// The EXE ends a given-back list at the end of the next submitted frame; its number may then be another list at once.
const char* CheckGiven(bool submitted)
{
	if (g_givenCount == 0) return NULL;
	if (submitted) ++g_givenFrames;
	int open = 0;
	for (int i = 1; i < kEntries; ++i)
	{
		if (!g_given[i]) continue;
		if (g_count[i] != 0 || (g_table[i].itemsNow == 0 && g_table[i].dataNow == 0)) g_given[i] = 0, --g_givenCount;
		else open = i;
	}
	if (g_givenCount && g_givenFrames >= kWindowFrames)
		return Refuse("draw list %d was given back and the EXE has not ended it after %d frames", open, (int)kWindowFrames);
	return NULL;
}

// As the EXE's start of a list leaves it: never drawn with.
bool NeverDrawn(const Entry& e)
{
	return e.items == 0 && e.itemsUsedOther == 0 && e.dataUsedOther == 0 && e.dataPos == e.dataNow && e.f1C == 0 &&
	       (e.f20 & 0xFFFF) == 0 && e.mask == 0 && e.itemsNow < e.itemsOther && e.dataNow < e.dataOther;
}

// The look at the proxy's start. The EXE loads the DLL inside its own mod change, on the main thread and outside a frame.
// Here only whole sets go, of which no list was ever drawn with: what mod changes left while no game was shown (19 such changes fill the table; OnFrame runs only in a game). No window is needed:
//   - the one job that may still read lists is the last submitted frame's, and that frame's lists are all in the array;
//   - the release only marks. The memory goes at the end of a later submitted frame, after its submission has waited for
//     that job;
//   - no list of a dead chain can be handed to a thread (proxy_drawlists.h).
// A chain with a list that was drawn with waits for the window of OnFrame.
void LookAtStart()
{
	g_saidFull = true;                       // a full table is said from the frame hook: the restarts of this mod change may mend it
	const bool whole = Walk() == NULL && !g_look.odd;
	g_saidFull = false;
	if (!whole) return;
	static DWORD number[kEntries];
	for (int c = 0; c < g_look.count; ++c)
	{
		const Chain& d = g_look.dead[c];
		const DWORD n = Members(d, g_now, number);
		bool never = n == kSystem[d.system].perThread * *g_threads && InLastFrame(number, n) == 0;   // a set as a start makes it
		for (DWORD k = 0; k < n; ++k) never = never && NeverDrawn(g_now[number[k]]);
		if (!never) continue;
		if (BlocksAreItsOwn(d) || GiveBack(d)) return;
	}
	g_startLists = g_sweepLists;
	if (g_startLists)
		ProxyRtInt::Log("draw lists: at the start: %lu draw lists the EXE left behind at earlier mod changes and never drew with are "
		                "given back (%.1f MB, %.1f ms; next number %lu) (ticket 5824)", (unsigned long)g_startLists,
		                (double)g_sweepBytes / 1048576.0, g_sweepMs, (unsigned long)*g_nextNumber);
	g_sweepChains[kUnit] = g_sweepChains[kLandmark] = g_sweepLists = 0;
	g_sweepBytes = 0;
	g_sweepMs = 0;
}

void OpenWindow()
{
	memcpy(g_then, g_now, sizeof(g_then));
	g_windowCount = g_look.count;
	memcpy(g_window, g_look.dead, sizeof(Chain) * (size_t)g_look.count);
	g_windowFrames = 0;
	g_windowOpen = true;
	g_state = Test::kWindow;
}

void EndSweep()
{
	if (g_sweepLists)
		ProxyRtInt::Log("draw lists: freed %lu draw lists the EXE left behind at mod changes (chains: units %lu, landmarks %lu): "
		                "%.1f MB of the game's memory back, in %.1f ms; in use: units %lu, landmarks %lu, next number %lu, "
		                "numbers left %lu (tickets 5791, 5824)", (unsigned long)g_sweepLists, (unsigned long)g_sweepChains[kUnit],
		                (unsigned long)g_sweepChains[kLandmark], (double)g_sweepBytes / 1048576.0, g_sweepMs,
		                (unsigned long)g_look.live[kUnit], (unsigned long)g_look.live[kLandmark], (unsigned long)*g_nextNumber,
		                (unsigned long)(kEntries - 1 - *g_nextNumber + *g_store));
	else if (!g_saidNothing)   // once: a pool that runs short makes a list by itself, and that is looked at too
	{
		g_saidNothing = true;
		ProxyRtInt::Log("draw lists: nothing left behind (in use: units %lu, landmarks %lu, next number %lu, numbers left %lu)",
		                (unsigned long)g_look.live[kUnit], (unsigned long)g_look.live[kLandmark], (unsigned long)*g_nextNumber,
		                (unsigned long)(kEntries - 1 - *g_nextNumber + *g_store));
	}
	g_sweepChains[kUnit] = g_sweepChains[kLandmark] = g_sweepLists = 0;
	g_sweepBytes = 0;
	g_sweepMs = 0;
	g_windowOpen = false;
	g_windowRestarts = 0;
	g_doneNext = *g_nextNumber;
	g_idleFrames = 0;
	g_state = Test::kIdle;
}

const VpExeSig kSigs[] = {VP_DRAWLISTS_PATTERNS(VPEXE_SIG_ENTRY)};

const char* Install(uintptr_t base, Test::ReleaseFn release)
{
	static const int kNeed[] = {VPX_dl_manager, VPX_dl_table, VPX_dl_frame_count, VPX_dl_frame_lists, VPX_dl_unit_system,
	                            VPX_dl_city_system,
	                            VPX_lb_vis_obj, VPX_dl_threads, VPX_pxw_renderer, VPX_dl_release, VPX_dl_list_end,
	                            VPX_uid_delete_array, VPX_uid_free_aligned};
	char why[300];
	uint32_t stamp = 0, size = 0;
	const int build = ProxyExe::BuildOfImage(base, &stamp, &size);
	if (build == kVpExeBuildUnknown) return Refuse("%s", ProxyExe::UnknownBuild(why, sizeof(why), "", stamp, size));
	for (size_t i = 0; i < sizeof(kNeed) / sizeof(kNeed[0]); ++i)
		if (!ProxyExe::Va(build, kNeed[i]))
			return Refuse("%s", ProxyExe::NotCarried(why, sizeof(why), "", build, kNeed[i]));
	if (!VpExeCheckSigsOn(build, base, kSigs, (int)(sizeof(kSigs) / sizeof(kSigs[0])), why, sizeof(why)))
		return Refuse("%s", why);
	const uintptr_t table = ProxyExe::Addr(build, VPX_dl_table, base), manager = ProxyExe::Addr(build, VPX_dl_manager, base),
	                threads = ProxyExe::Addr(build, VPX_dl_threads, base), count = ProxyExe::Addr(build, VPX_dl_frame_count, base),
	                lists = ProxyExe::Addr(build, VPX_dl_frame_lists, base),
	                renderer = ProxyExe::Addr(build, VPX_pxw_renderer, base),
	                unit = ProxyExe::Addr(build, VPX_dl_unit_system, base) + kPoolUnit,
	                landmark = ProxyExe::Addr(build, VPX_lb_vis_obj, base) + kPoolLandmark,
	                city = ProxyExe::Addr(build, VPX_dl_city_system, base) + kPoolCity;
	if (!ProxyExe::Readable(table, kEntries * kEntryBytes) || !ProxyExe::Readable(manager, kManagerBytes) ||
	    !ProxyExe::Readable(threads, 4) || !ProxyExe::Readable(count, 4) || !ProxyExe::Readable(lists, kEntries * 4) || !ProxyExe::Readable(renderer, 4) ||
	    !ProxyExe::Readable(unit, kPoolSlots + 0x20 * 4 * kMaxThreads) ||
	    !ProxyExe::Readable(landmark, kPoolSlots + 0x10 * 2 * kMaxThreads) ||
	    !ProxyExe::Readable(city, kPoolSlots + 0x10 * 2 * kMaxThreads))
		return Refuse("the EXE's draw list table or a pool is not readable");
	g_table = reinterpret_cast<Entry*>(table);
	g_nextNumber = reinterpret_cast<const DWORD*>(manager + kNextNumber);
	g_holders = reinterpret_cast<const DWORD*>(manager + kCounts);
	g_store = reinterpret_cast<const DWORD*>(manager + kStoreSize);
	g_threads = reinterpret_cast<const DWORD*>(threads);
	g_frameCount = reinterpret_cast<const DWORD*>(count);
	g_frameLists = reinterpret_cast<const DWORD*>(lists);
	g_renderer = reinterpret_cast<const DWORD*>(renderer);
	g_pool[kUnit] = reinterpret_cast<const unsigned char*>(unit);
	g_pool[kLandmark] = reinterpret_cast<const unsigned char*>(landmark);
	g_pool[kCity] = reinterpret_cast<const unsigned char*>(city);
	g_release = release ? release : reinterpret_cast<Test::ReleaseFn>(ProxyExe::Addr(build, VPX_dl_release, base));
	g_state = Test::kWatching;
	ProxyRtInt::Log("draw lists: on (%s): the draw lists the EXE leaves behind at a mod change are given back (tickets 5791, 5824)",
	                VpExeBuildLabel(build));
	return NULL;
}
}  // namespace

void Init(void (*chained)())
{
	g_chained = chained;
	char v[8] = "";
	const DWORD n = GetEnvironmentVariableA("VP64_DRAWLISTS", v, sizeof(v));
	g_wanted = !(n == 1 && v[0] == '0');
	if (!g_wanted)
	{
		g_state = Test::kOff;
		ProxyRtInt::Log("draw lists: off (VP64_DRAWLISTS=0): the draw lists the EXE leaves behind at a mod change stay");
		return;
	}
	if (Install((uintptr_t)GetModuleHandleW(NULL), NULL) == NULL) LookAtStart();
}

void FrameHook()
{
	if (g_chained) g_chained();
	OnFrame();
}

void OnFrame()
{
	if (g_state == Test::kRefused || g_state == Test::kOff) return;
	if (g_state == Test::kNotChecked && Install((uintptr_t)GetModuleHandleW(NULL), NULL)) return;
	if (g_state == Test::kIdle)
	{
		// No new number since the last sweep. A start may have been served from the given-back ones (a mod change loads this
		// part anew, so that takes an unknown way), so a look is taken now and then all the same; it wakes this part only when
		// it finds something. The store's size is no sign: each movement path that is shown takes a number and gives it back.
		if (*g_nextNumber == g_doneNext)
		{
			if (++g_idleFrames < kIdleLook) return;
			g_idleFrames = 0;
			if (Walk() || g_look.odd || g_look.count == 0) return;
		}
		g_state = Test::kWatching;
	}
	++g_frames;
	if (g_state == Test::kWatching && g_frames % 16 != 0) return;   // no window yet: a look every 16 frames
	if (Walk()) return;
	const bool submitted = Submitted();
	if (CheckGiven(submitted)) return;
	if (g_look.odd)
	{
		g_windowOpen = false;
		if (++g_windowRestarts > kMaxWindowRestarts) Refuse("the draw lists' chains were being moved for %d looks", (int)kMaxWindowRestarts);
		return;
	}
	if (!g_windowOpen)
	{
		OpenWindow();
		return;
	}
	if (!SameChains())
	{
		// A start or an end of a system inside the window; or a live list caught between two chains. Watch anew.
		if (++g_windowRestarts > kMaxWindowRestarts)
		{
			Refuse("the unused draw lists were not the same for %d looks", (int)kMaxWindowRestarts);
			return;
		}
		OpenWindow();
		return;
	}
	for (int i = 0; i < g_windowCount; ++i)
		if (StillUntouched(g_window[i])) return;
	if (submitted) ++g_windowFrames;
	if (g_windowFrames < kWindowFrames) return;
	if (g_windowCount == 0)
	{
		if (g_givenCount) return;   // given back, not ended yet: the window stays open
		// A started pool without a live list was not judged: watch on until it has been dealt from.
		for (int s = 0; s < kJudged; ++s)
			if (g_look.running[s] && g_look.live[s] == 0)
			{
				g_state = Test::kWatching;   // the window stays open; a look every 16 frames from here on
				return;
			}
		EndSweep();
		return;
	}
	const Chain d = g_window[g_windowCount - 1];
	if (BlocksAreItsOwn(d) || GiveBack(d)) return;
	--g_windowCount;   // the rest stays watched; the next one next frame. The last look ends the sweep.
}

void StatusLine(char* out, size_t cap)
{
	static const char* const kNames[] = {"not checked yet", "off", "watching", "window", "idle", "refused"};
	_snprintf_s(out, cap, _TRUNCATE, "draw lists: %s%s%s (window: %lu of %d submitted frames, %d chains unused); freed %lu lists, %.1f MB",
	            kNames[g_state], g_why[0] ? ": " : "", g_why, (unsigned long)g_windowFrames, (int)kWindowFrames, g_windowCount, (unsigned long)g_listsFreed, (double)g_bytesFreed / 1048576.0);
}

namespace Test
{
void Reset()
{
	g_chained = NULL;
	g_wanted = true;
	g_state = kNotChecked;
	g_why[0] = 0;
	g_table = NULL;
	g_release = NULL;
	g_renderer = NULL;
	g_rendererSeen = g_frameSeen = 0;
	g_windowOpen = false;
	g_windowCount = 0;
	g_windowFrames = g_windowRestarts = g_frames = 0;
	g_doneNext = 0xFFFFFFFF;
	g_idleFrames = 0;
	g_saidNothing = g_saidFull = false;
	memset(g_given, 0, sizeof(g_given));
	g_givenCount = g_givenFrames = g_startLists = 0;
	g_chainsFreed = g_listsFreed = g_looks = 0;
	g_bytesFreed = g_sweepBytes = 0;
	g_sweepChains[0] = g_sweepChains[1] = g_sweepLists = 0;
	g_sweepMs = 0;
}
const char* InstallAt(uintptr_t base, ReleaseFn release) { return Install(base, release); }
void StartLook() { if (g_state == kWatching) LookAtStart(); }
State GetState() { return g_state; }
const char* Why() { return g_why; }
unsigned long ChainsFreed() { return g_chainsFreed; }
unsigned long ListsFreed() { return g_listsFreed; }
unsigned long long BytesFreed() { return g_bytesFreed; }
unsigned long WindowFrames() { return g_windowFrames; }
unsigned long Looks() { return g_looks; }
}  // namespace Test
}  // namespace ProxyDrawLists
