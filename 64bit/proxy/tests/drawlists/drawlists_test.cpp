// drawlists_test.cpp - offline test of proxy/src/proxy_drawlists.cpp (tickets 5791 and 5824, K85). Built and run by
// test_drawlists.py. SPDX-License-Identifier: GPL-3.0-or-later
//
//   drawlists_test.exe --observed server/evidence/5791/observed-game3.txt [--expect-fail] [-v]
//
// A fake EXE image in this process: a PE header with a known build's stamp and the pattern rows laid at that build's
// addresses from the build table (vp_exe_sigs.h); nothing of the EXE is read. On it runs a small model of the renderer
// written from ownership-and-ceiling.md 9.3 / 9.5: the manager (next number, holders, the released and the free numbers), the Unit and the Landmark pool (start,
// frame start, a pool that runs short), the City lists, the movement path's and the single lists, a frame's submission
// (halves swapped, the array of the frame's lists), the end of a list, the final clean-up. Every block is its own
// VirtualAlloc area; the model draws into the lists it deals, so a freed list in use faults, and a block freed twice or
// never made is counted. DRAWLISTS_5791: built with the code before 5824, to show that it fails the cases of 5824.
#include "proxy_drawlists.h"
#include "vp_exe_sigs.h"
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace PT = ProxyDrawLists::Test;
using namespace ProxyDrawLists;

static std::string g_log;
static const char* g_observed = "";   // server/evidence/5791/observed-game3.txt
static bool g_verbose = false, g_expectFail = false;
static int g_checks = 0, g_passed = 0;

namespace ProxyRtInt
{
void Log(const char* fmt, ...)
{
	char b[1200];
	va_list ap;
	va_start(ap, fmt);
	_vsnprintf_s(b, sizeof(b), _TRUNCATE, fmt, ap);
	va_end(ap);
	g_log += b;
	g_log += "\n";
	if (g_verbose) printf("    log: %s\n", b);
}
}  // namespace ProxyRtInt

namespace
{
void Check(bool ok, const char* fmt, ...)
{
	char b[500];
	va_list ap;
	va_start(ap, fmt);
	_vsnprintf_s(b, sizeof(b), _TRUNCATE, fmt, ap);
	va_end(ap);
	if (g_expectFail)
	{
		g_expectFail = false;
		ok = !ok;
	}
	++g_checks;
	if (ok) ++g_passed;
	else printf("FAIL line: %s\n", b);
	if (ok && g_verbose) printf("ok   %s\n", b);
}
size_t Count(const char* s)
{
	size_t n = 0;
	for (size_t at = g_log.find(s); at != std::string::npos; at = g_log.find(s, at + 1)) ++n;
	return n;
}

// ================================================================================================ the model
const VpExeSig kSigs[] = {VP_DRAWLISTS_PATTERNS(VPEXE_SIG_ENTRY)};
const int kSigCount = sizeof(kSigs) / sizeof(kSigs[0]);
const DWORD kImageBytes = 0x6600000;
unsigned char* g_base = NULL;
int g_build = 0;
DWORD g_T = 8;

DWORD& W(int sym, DWORD off) { return *reinterpret_cast<DWORD*>(g_base + (VpExeVa(g_build, sym) - VPEXE_IMAGE_BASE) + off); }
DWORD* E(DWORD i) { return &W(VPX_dl_table, i * kEntryBytes); }
DWORD Addr(const DWORD* p) { return (DWORD)(uintptr_t)p; }
DWORD Num(DWORD addr) { return addr ? (addr - Addr(E(0))) / kEntryBytes : 0xFFFFFFFF; }
struct Pool
{
	int sym;
	DWORD off, items, perThread, step;
};
#ifdef DRAWLISTS_5791
enum { kPoolCity = 0x10E4 };             // the code before 5824 did not know City
#endif
const Pool kPools[3] = {{VPX_dl_unit_system, kPoolUnit, kUnitItems, 4, 0x20}, {VPX_lb_vis_obj, kPoolLandmark, kLandmarkItems, 2, 0x10},
                       {VPX_dl_city_system, kPoolCity, kUnitItems, 2, 0x10}};
DWORD& P(int s, DWORD off) { return W(kPools[s].sym, kPools[s].off + off); }
DWORD& Slot(int s, DWORD k) { return P(s, 0x20 + k * kPools[s].step); }

DWORD g_rendererObject[0xD000];        // the renderer: its frame number at +0x33F74
bool g_counting = true;                // a submission counts the renderer's frame up
std::map<DWORD, DWORD> g_blocks;       // address -> bytes of every block alive
int g_badFrees = 0;
unsigned long g_ends = 0;

DWORD Block(DWORD bytes)
{
	void* p = VirtualAlloc(NULL, bytes, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
	if (!p)
	{
		printf("drawlists_test: no memory for a block of %lu bytes\n", (unsigned long)bytes);
		ExitProcess(2);
	}
	g_blocks[(DWORD)(uintptr_t)p] = bytes;
	return (DWORD)(uintptr_t)p;
}
void FreeBlock(DWORD p)
{
	if (!p) return;                      // both frees take 0
	if (!g_blocks.erase(p))
	{
		++g_badFrees;
		return;
	}
	VirtualFree(reinterpret_cast<void*>((uintptr_t)p), 0, MEM_RELEASE);
}
size_t Alive(DWORD bytes)
{
	size_t n = 0;
	for (std::map<DWORD, DWORD>::const_iterator i = g_blocks.begin(); i != g_blocks.end(); ++i) n += i->second == bytes;
	return n;
}
const DWORD kBig = 2 * kUnitItems * kItemBytes;   // 576 KB

enum { kMgrNext = 0x40, kMgrHolders = 0x44, kMgrStore = 0x11288 };
std::vector<DWORD> g_released, g_store;   // numbers without a holder until a frame's end; then free, the last one out first
bool g_cleaning = true;                   // the end of a frame ends the released lists
DWORD g_holdOn = 0;                       // somebody takes a hold on this list right before its release
DWORD& Holders(DWORD n) { return W(VPX_dl_manager, kMgrHolders + 4 * n); }
DWORD& Next() { return W(VPX_dl_manager, kMgrNext); }
bool Gone(DWORD n) { return Holders(n) == 0 && E(n)[4] == 0 && E(n)[5] == 0; }
bool There(DWORD n) { return Holders(n) == 1 && E(n)[4] != 0 && E(n)[5] != 0; }
DWORD Existing() { DWORD k = 0; for (DWORD i = 1; i < kEntries; ++i) k += Holders(i) != 0; return k; }

// A new list (dl_create): entry 0 when the table is full.
DWORD* Make(DWORD items, DWORD data)
{
	DWORD n = 0;
	if (!g_store.empty()) n = g_store.back(), g_store.pop_back(), W(VPX_dl_manager, kMgrStore) = (DWORD)g_store.size();
	else if (Next() + 1 < kEntries) n = Next()++;
	if (n) ++Holders(n);
	DWORD* e = E(n);
	const DWORD a = Block(2 * items * kItemBytes), b = Block(2 * data);
	memset(e, 0, kEntryBytes);
	e[0] = items;
	e[1] = data;
	e[3] = n;
	e[4] = a;
	e[10] = a + items * kItemBytes;
	e[5] = e[6] = b;
	e[9] = b + data;
	return e;
}
void StartPool(int s)                  // a system's start: a new set in the free chain, the slots as they are
{
	P(s, 0x00) = g_T;
	P(s, 0x08) = 2 * g_T;
	P(s, 0x18) = 0x10000;
	P(s, 0x1C) = kPools[s].items;
	P(s, 0x10) = 0;
	for (DWORD k = 0; k < kPools[s].perThread * g_T; ++k)
	{
		DWORD* e = Make(kPools[s].items, 0x10000);
		e[14] = P(s, 0x10);
		P(s, 0x10) = Addr(e);
	}
	P(s, 0x14) = 0;
}
void Change() { StartPool(0), StartPool(1); }   // one mod change
std::vector<DWORD> g_stream;                    // the lists this frame draws with
void BeginPool(int s, int drawn)                // a pool's frame start; `drawn` slots are then drawn with
{
	const DWORD n = kPools[s].perThread * g_T;
	for (DWORD k = 0; k < n; ++k)
	{
		DWORD p = Slot(s, k);
		if (!p) continue;
		DWORD* e = E(Num(p));
		while (e[14]) e = E(Num(e[14]));
		e[14] = P(s, 0x10);
		P(s, 0x10) = p;
		Slot(s, k) = 0;
	}
	for (DWORD made = P(s, 0x14); made; made = made > 0x10000 ? made - 0x10000 : 0)
	{
		DWORD* e = Make(kPools[s].items, 0x10000);
		e[14] = P(s, 0x10);
		P(s, 0x10) = Addr(e);
	}
	P(s, 0x14) = 0;
	for (DWORD k = 0; k < n; ++k)
	{
		const DWORD p = P(s, 0x10);
		if (!p) { P(s, 0x14) += 0x10000; continue; }
		DWORD* e = E(Num(p));
		P(s, 0x10) = e[14];
		e[14] = 0;
		e[2] = 0;
		e[6] = e[5];
		Slot(s, k) = p;
		if ((int)k < drawn)
		{
			memset(reinterpret_cast<void*>((uintptr_t)e[4]), 0x5A, 10 * kItemBytes);   // faults when the list was freed
			memset(reinterpret_cast<void*>((uintptr_t)e[5]), 0x5A, 400);
			e[2] = 10;
			e[6] += 400;
			g_stream.push_back(p);
		}
	}
}
void Overflow(int s, DWORD slot)               // a full list: a thread takes one more from the free chain in front of it
{
	const DWORD p = P(s, 0x10);
	if (!p) { P(s, 0x14) += 0x10000; return; }
	DWORD* e = E(Num(p));
	P(s, 0x10) = e[14];
	e[2] = 3;
	e[14] = Slot(s, slot);
	Slot(s, slot) = p;
	g_stream.push_back(p);
}
void __fastcall End(void* entry, void*)         // dl_list_end
{
	DWORD* e = static_cast<DWORD*>(entry);
	FreeBlock(e[10] <= e[4] ? e[10] : e[4]);
	FreeBlock(e[9] <= e[5] ? e[9] : e[5]);
	e[4] = e[5] = 0;
	++g_ends;
}
unsigned long __stdcall Release(void* entry)    // dl_release
{
	const DWORD n = static_cast<DWORD*>(entry)[3];
	if (n == 0) return 0;
	if (n == g_holdOn) ++Holders(n);
	if (Holders(n) == 0) ++g_badFrees;
	if (--Holders(n) == 0) g_released.push_back(n);
	return Holders(n);
}
#ifdef DRAWLISTS_5791
#define HOOK End
enum { kIdleLook = 1800 };
#else
#define HOOK Release
#endif
void Submit()
{
	W(VPX_dl_frame_count, 0) = (DWORD)g_stream.size();
	for (size_t i = 0; i < g_stream.size(); ++i)
	{
		W(VPX_dl_frame_lists, 4 * (DWORD)i) = g_stream[i];
		DWORD* e = E(Num(g_stream[i]));
		e[12] = e[2];
		e[11] = e[6] - e[5];
		std::swap(e[4], e[10]);
		std::swap(e[5], e[9]);
	}
	g_stream.clear();
	if (g_cleaning)                                    // dl_frame_end: the released lists end, their numbers are free
	{
		for (size_t i = 0; i < g_released.size(); ++i) End(E(g_released[i]), NULL);
		g_store.insert(g_store.end(), g_released.begin(), g_released.end());
		g_released.clear();
		W(VPX_dl_manager, kMgrStore) = (DWORD)g_store.size();
	}
	if (g_counting) ++g_rendererObject[0x33F74 / 4];
}
std::set<DWORD> Live(int s)
{
	std::set<DWORD> l;
	for (DWORD k = 0; k <= kPools[s].perThread * g_T; ++k)
		for (DWORD p = k ? Slot(s, k - 1) : P(s, 0x10); p && !l.count(Num(p)); p = E(Num(p))[14]) l.insert(Num(p));
	return l;
}
bool Whole(const std::set<DWORD>& l)            // every list of it still has both blocks
{
	for (std::set<DWORD>::const_iterator i = l.begin(); i != l.end(); ++i)
	{
		const DWORD* e = E(*i);
		if (Holders(*i) != 1 || !g_blocks.count(e[4] < e[10] ? e[4] : e[10]) || !g_blocks.count(e[5] < e[9] ? e[5] : e[9])) return false;
	}
	return true;
}

// The image of `build` before the game's first mod change: the boot's lists as on a real start (9.3's table).
void Boot(int build, DWORD threads = 8, bool lay = true)
{
	for (std::map<DWORD, DWORD>::iterator i = g_blocks.begin(); i != g_blocks.end(); ++i)
		VirtualFree(reinterpret_cast<void*>((uintptr_t)i->first), 0, MEM_RELEASE);
	g_blocks.clear();
	g_badFrees = 0;
	g_ends = 0;
	g_stream.clear();
	g_released.clear();
	g_store.clear();
	g_cleaning = true;
	g_holdOn = 0;
	g_build = build;
	g_T = threads;
	VirtualFree(g_base, kImageBytes, MEM_DECOMMIT);
	VirtualAlloc(g_base, kImageBytes, MEM_COMMIT, PAGE_READWRITE);
	VpExeFakeHeader(g_base, build);
	if (lay && !VpExeLaySigs(build, (uintptr_t)g_base, g_base, kImageBytes, kSigs, kSigCount, -1)) Check(false, "the layout of build %d laid", build);
	W(VPX_dl_threads, 0) = g_T;
	W(VPX_pxw_renderer, 0) = Addr(g_rendererObject);
	Next() = 1;
	g_counting = true;
	StartPool(0);
	Make(32, 0x10000);
	Make(4096, 0x10000), Make(4096, 0x10000);             // two single lists of the Landmark's capacity
	StartPool(2);                                         // City: the Units' capacity, one chain until its first frame
	for (DWORD k = 0; k < 2 * g_T; ++k) Make(1024, 0x10000);
	StartPool(1);
	DWORD before = 0;                                     // the movement path's 4T lists in a chain of their own
	for (DWORD k = 0; k < 4 * g_T; ++k)
	{
		DWORD* e = Make(1024, 0x10000);
		e[14] = before;
		before = Addr(e);
	}
}
void Attach()                                             // the proxy DLL loaded (again)
{
	PT::Reset();
	g_log.clear();
	const char* why = PT::InstallAt((uintptr_t)g_base, HOOK);
	Check(why == NULL, "attach: the checks pass (%s)", why ? why : "");
}
void Mods()                                               // one mod change of the EXE: the DLL anew, then the two starts
{
	Attach();
#ifndef DRAWLISTS_5791
	PT::StartLook();
#endif
	Change();
}
void Menu(int n) { for (int i = 0; i < n; ++i) Submit(); }   // frames of the menus: submitted, the hook does not run
void Frame(int units = 5, int landmarks = 14, int cities = 6)   // one in-game frame: the hook, then the drawing
{
	OnFrame();
	BeginPool(2, cities);
	BeginPool(0, units);
	BeginPool(1, landmarks);
	Submit();
}
void Frames(int n) { for (int i = 0; i < n; ++i) Frame(); }
void Standing(int n) { for (int i = 0; i < n; ++i) OnFrame(); }   // the hook without a submission

std::string Ranges(const std::set<DWORD>& l)
{
	std::string s;
	char b[40];
	for (std::set<DWORD>::const_iterator i = l.begin(); i != l.end();)
	{
		const DWORD a = *i;
		DWORD z = a;
		for (++i; i != l.end() && *i == z + 1; ++i) z = *i;
		_snprintf_s(b, sizeof(b), _TRUNCATE, "%s%lu-%lu", s.empty() ? "" : " ", (unsigned long)a, (unsigned long)z);
		s += b;
	}
	return s;
}

// ================================================================================================ the cases
void ExpectNothing(const char* what)
{
	Check(PT::ListsFreed() == 0 && g_ends == 0 && g_badFrees == 0, "%s: nothing freed (%lu)", what, PT::ListsFreed());
}
void ExpectRefused(const char* what, const char* text)
{
	Check(PT::GetState() == PT::kRefused && strstr(PT::Why(), text) != NULL, "%s: refused: \"%s\" (says: %s)", what, text, PT::Why());
	Check(Count("LOUD") == 1 && Count("goes on as without this part") == 1, "%s: one LOUD line (%lu)", what, (unsigned long)Count("LOUD"));
	const unsigned long looks = PT::Looks(), freed = PT::ListsFreed();
	Standing(50);
	Check(PT::Looks() == looks && PT::ListsFreed() == freed && Count("LOUD") == 1, "%s: quiet and idle afterwards", what);
}

void OneSet(int build)                  // a modpack game, or a game without mods
{
	Boot(build);
	Attach();
	Frames(200);
	ExpectNothing("one set");
	Check(PT::GetState() == PT::kIdle && Count("nothing left behind") == 1 && Count("LOUD") == 0, "one set: judged, idle, one quiet line");
	Check(Alive(kBig) == 48, "one set: 48 blocks of 576 KB (%lu)", (unsigned long)Alive(kBig));
	const unsigned long looks = PT::Looks();
	Frames(500);
	Check(PT::Looks() == looks, "one set: no walk after the sweep");
}

void FirstGame(int build)               // the Mods menu, then the first game of the process
{
	Boot(build);
	Change();
	Check(Alive(kBig) == 80, "first game: 80 blocks of 576 KB before (%lu)", (unsigned long)Alive(kBig));
	Attach();
	Standing(400);
	ExpectNothing("first game: a load screen of 400 hook calls, no frame submitted");
	Check(PT::WindowFrames() == 0 && PT::GetState() == PT::kWindow, "first game: standing frames do not count");
	int frames = 0;
	while (PT::ListsFreed() == 0 && frames < 500) Frame(), ++frames;
	Check(frames >= kWindowFrames && frames <= kWindowFrames + 20, "first game: the first free after %d submitted frames", frames);
	Frames(100);
	Check(PT::ChainsFreed() == 2 && PT::ListsFreed() == 48, "first game: 2 sets, 48 lists freed (%lu, %lu)", PT::ChainsFreed(), PT::ListsFreed());
	Check(PT::BytesFreed() == 32 * 720896ull + 16 * 425984ull, "first game: 28.5 MB (%llu bytes)", PT::BytesFreed());
	Check(Alive(kBig) == 48, "first game: 48 blocks of 576 KB after (%lu)", (unsigned long)Alive(kBig));
	Check(Whole(Live(0)) && Whole(Live(1)) && g_badFrees == 0, "first game: the lists in use are whole");
	Check(Gone(1) && Gone(32) && Gone(68) && Gone(83) && g_store.size() == 48 && g_ends == 48,
	      "first game: the EXE ended each given-back list once, its number is free again (%lu)", g_ends);
	Check(There(36) && There(34) && There(60), "first game: City, the single lists and the path's are left");
	Check(Count("freed 48 draw lists") == 1 && Count("28.5 MB") == 1 && Count("LOUD") == 0, "first game: one quiet line with the gain");
	const unsigned long looks = PT::Looks();
	Frames(1000);
	Check(PT::Looks() == looks, "first game: no walk after the sweep");
	for (DWORD i = 0; i < kEntries; ++i) End(E(i), NULL);
	Check(g_badFrees == 0 && g_blocks.empty(), "first game: the EXE's final clean-up frees the rest, nothing twice (%d, left %lu)", g_badFrees,
	      (unsigned long)g_blocks.size());
}

void Trips(DWORD threads)               // Mods form: main menu and back, three trips; the DLL is loaded anew each time
{
	Boot(kVpExeBuild26577625, threads);
	Change();
	Attach();
	Frames(120);
	const std::set<DWORD> first = Live(0), firstL = Live(1);
	const size_t game1 = g_blocks.size();
	size_t after[4] = {0, 0, 0, 0};
	for (int trip = 1; trip <= 3; ++trip)
	{
		Change();                           // out: the base game
		Change();                           // in: the mods again
		const std::set<DWORD> reach = Live(0);
		bool kept = true;
		for (std::set<DWORD>::const_iterator i = first.begin(); i != first.end(); ++i) kept = kept && reach.count(*i) != 0;
		Check(kept, "trips (T %lu): game %d still draws with the first game's lists (live %s)", (unsigned long)threads, trip + 1, Ranges(reach).c_str());
		Attach();
		Frames(150);
		after[trip] = g_blocks.size();
		Check(Whole(Live(0)) && Whole(Live(1)) && Whole(first) && Whole(firstL) && g_badFrees == 0, "trips (T %lu): trip %d: every list in use is whole",
		      (unsigned long)threads, trip);
		Check(PT::ChainsFreed() == (trip == 1 ? 2ul : 4ul) && Count("LOUD") == 0, "trips (T %lu): trip %d frees %lu sets", (unsigned long)threads, trip,
		      PT::ChainsFreed());
	}
	Check(after[1] == game1 + 12 * threads && after[2] == after[1] && after[3] == after[1],
	      "trips (T %lu): one unused set of each system more from game 2 on, then no growth (blocks %lu, %lu, %lu, %lu)", (unsigned long)threads,
	      (unsigned long)game1, (unsigned long)after[1], (unsigned long)after[2], (unsigned long)after[3]);
}

void OneSystemOnly()                    // a mod with only one of the two properties; the sets come at different times
{
	Boot(kVpExeBuild26577625);
	StartPool(0);
	Attach();
	Frames(120);
	Check(PT::ChainsFreed() == 1 && PT::ListsFreed() == 32 && Gone(1) && There(68), "units only: the old Unit set is freed, the Landmark set stays");
	StartPool(1);                         // in the same life of the proxy: seen by the last number
	Frames(120);
	Check(PT::ChainsFreed() == 1 && PT::ListsFreed() == 32 && Live(1).size() == 32 && Whole(Live(1)), "landmarks later: the new Landmark set is the unused one at the chain's end: kept (%lu)", PT::ListsFreed());
}
void OneSystemOnlyFresh()
{
	Boot(kVpExeBuild26577625);
	StartPool(1);
	StartPool(0);
	StartPool(1);
	Attach();
	Frames(120);
	Check(PT::ChainsFreed() == 3 && PT::ListsFreed() == 64 && Whole(Live(0)) && Whole(Live(1)) && g_badFrees == 0,
	      "landmarks, units, landmarks: 2 Landmark sets and 1 Unit set freed (%lu, %lu)", PT::ChainsFreed(), PT::ListsFreed());
}

void NoFrameBetween()                   // two restarts without a frame between them: the middle set was never drawn with
{
	Boot(kVpExeBuild26577625);
	Change();
	Change();
	Attach();
	Frames(120);
	Check(PT::ChainsFreed() == 4 && PT::ListsFreed() == 96 && Gone(116) && There(164) && Alive(kBig) == 48,
	      "two restarts, no frame between: the boot set and the middle set are freed (%lu)", PT::ListsFreed());
}

void ManyChanges()                      // ticket 0812's dump as a made-up table: in and out ten times, no proxy
{
	Boot(kVpExeBuild26577625);
	Change();
	Frames(0);
	BeginPool(0, 5), BeginPool(1, 14), Submit();   // the first game: lists 116-163 in the slots
	for (int i = 0; i < 17; ++i) Change();
	const std::set<DWORD> u = Live(0), l = Live(1);
	Check(Next() == 980 && u.size() == 64 && *u.begin() == 116 && *u.rbegin() == 963 && l.size() == 32,
	      "18 changes: the first game's lists are in the slots, the newest in the chain (units %s)", Ranges(u).c_str());
	Attach();
	Frames(300);
	Check(PT::ChainsFreed() == 34 && PT::ListsFreed() == 17 * 48, "18 changes: 17 + 17 sets freed (%lu, %lu lists)", PT::ChainsFreed(), PT::ListsFreed());
	Check(Whole(u) && Whole(l) && g_badFrees == 0, "18 changes: the first game's lists and the newest untouched");

	Boot(kVpExeBuild26577625);             // the same until the table is full: 19 + 18 dead sets beside the live ones
	Change();
	BeginPool(0, 5), BeginPool(1, 14), Submit();
	for (int i = 0; i < 18; ++i) Change();
	StartPool(0);
	Check(E(0)[0] == 8192 && Num(P(0, 0x10)) == 0 && Num(E(0)[14]) == 0, "20 changes: the table is full, entry 0 is its own next");
	Attach();
	Frames(50);
	Check(Count("was full and a list could not be made") == 1 && Count("LOUD") == 1 && PT::GetState() != PT::kRefused, "full table: one LOUD line, not refused");
	Frames(100);
	Check(PT::ListsFreed() > 800 && Existing() < 250 && g_badFrees == 0, "full table: the unused lists are given back all the same (%lu, left %lu)",
	      PT::ListsFreed(), (unsigned long)Existing());
	Mods();
	Frames(150);
	Check(!Live(0).count(0) && !Live(1).count(0) && Live(0).size() == 64 && Live(1).size() == 32 && Whole(Live(0)) && Whole(Live(1)) &&
	      Count("LOUD") == 0 && g_badFrees == 0, "full table: the next mod change has whole sets again (%lu, %lu)", (unsigned long)Live(0).size(),
	      (unsigned long)Live(1).size());
}

// 5824: the numbers come back, so any count of trips goes. The order of a real session: the DLL comes with each change.
void ManyTrips(DWORD threads, int trips)
{
	Boot(kVpExeBuild26577625, threads);
	Mods();
	Menu(3);
	Frames(120);
	DWORD next2 = 0, there2 = 0;
	size_t blocks2 = 0;
	int quiet = 0, whole = 0, same = 0;
	for (int trip = 1; trip <= trips; ++trip)
	{
		Change();                           // out: the base game's DLL, so no proxy and no look
		Menu(3);
		Mods();                             // in
		Menu(2);
		Frames(150);
		quiet += Count("LOUD") == 0;
		whole += Whole(Live(0)) && Whole(Live(1)) && g_badFrees == 0 && Holders(0) == 0 && E(0)[0] == 0;
		if (trip == 2) next2 = Next(), there2 = Existing(), blocks2 = g_blocks.size();
		if (trip > 2) same += Next() == next2 && Existing() == there2 && g_blocks.size() == blocks2;
	}
	Check(quiet == trips, "many trips (T %lu): no LOUD line in %d trips (%d quiet)", (unsigned long)threads, trips, quiet);
	Check(whole == trips, "many trips (T %lu): every list in use is whole, entry 0 never used (%d of %d)", (unsigned long)threads, whole, trips);
	Check(same == trips - 2, "many trips (T %lu): no growth from trip 2 on (%d of %d; next number %lu, lists %lu)", (unsigned long)threads, same, trips - 2,
	      (unsigned long)Next(), (unsigned long)Existing());
}

void MenuChanges()                      // ticket 0812's session: changes in the menus only, no game, so no hook
{
	Boot(kVpExeBuild26577625);
	DWORD most = 0;
	int quiet = 0;
	for (int i = 0; i < 25; ++i)
	{
		if (i % 2) Change();                // the mods off: no proxy, no look
		else Mods();
		quiet += Count("LOUD") == 0;
		Menu(2);
		if (Existing() > most) most = Existing();
	}
	Check(quiet == 25 && E(0)[0] == 0 && most <= 115 + 2 * 48 && Next() < 300 && g_badFrees == 0,
	      "changes in the menus: 25 of them and the table does not fill (next number %lu, at most %lu lists)", (unsigned long)Next(), (unsigned long)most);
	Frames(150);
	Check(Existing() == 115 && Whole(Live(0)) && Whole(Live(1)) && Count("LOUD") == 0, "changes in the menus, then a game: only the sets in use are left (%lu lists)",
	      (unsigned long)Existing());
}

void AtTheStart()                       // what the look at the proxy's start leaves for the window
{
	Boot(kVpExeBuild26577625);
	Change();
	E(70)[12] = 10;                       // the landmark boot set (68-83): one list was drawn with
	Mods();
	Check(PT::ListsFreed() == 32 && There(68) && There(70) && There(83) && Count("LOUD") == 0, "a set drawn with in the menus: left at the start (%lu)",
	      PT::ListsFreed());
	Check(Holders(1) == 0 && E(1)[4] != 0 && g_ends == 0, "at the start: the memory stays until a frame has been submitted");
	Menu(1);
	Check(Gone(1) && Gone(32) && g_ends == 32 && g_badFrees == 0, "at the start: then the EXE ends the lists");
	Frames(120);
	Check(Gone(70) && Whole(Live(0)) && Whole(Live(1)) && Count("LOUD") == 0, "a set drawn with in the menus: goes after the window");

	Boot(kVpExeBuild26577625);
	Change();
	W(VPX_dl_frame_lists, 0) = Addr(E(5));
	W(VPX_dl_frame_count, 0) = 1;
	Mods();
	Check(PT::ListsFreed() == 16 && There(1) && There(5) && There(32) && Count("LOUD") == 0, "a set the last frame named: left at the start (%lu)", PT::ListsFreed());
}

void Cities()                           // City's lists have the Units' size; they are in use, also when they hang in a chain
{
	Boot(kVpExeBuild26577625);
	Mods();                                 // the first start of a process: nothing drawn yet (the crash of the first live run)
	Check(PT::ListsFreed() == 0 && Count("LOUD") == 0 && Live(2).size() == 16, "City's lists before their first frame: left at the start (%lu)", PT::ListsFreed());
	Menu(3);
	Frames(120);
	Check(Whole(Live(2)) && PT::ListsFreed() == 48 && g_badFrees == 0, "City's lists before their first frame: whole in the game (%lu)", PT::ListsFreed());
	for (int i = 0; i < 4; ++i)             // a big picture of cities: the pool runs short, the EXE makes more
	{
		OnFrame();
		BeginPool(0, 5), BeginPool(1, 14), BeginPool(2, 16);
		for (DWORD k = 0; k < 3; ++k) Overflow(2, k);
		Submit();
	}
	const size_t all = Live(2).size();
	Change(), Change();                     // a trip, so that newer lists of the Units' size exist
	Attach();
	Frames(200);                            // only six drawn: the others hang unused in City's free chain
	Check(all >= 19 && Live(2).size() == all && Whole(Live(2)) && Count("LOUD") == 0 && g_badFrees == 0,
	      "City's unused lists in its own chain: left (%lu)", (unsigned long)all);
	const bool whole = Whole(Live(2));
	for (int i = 0; whole && i < 4; ++i) OnFrame(), BeginPool(2, 16), Overflow(2, 0), Overflow(2, 1), Overflow(2, 2), Submit();   // faults when one was freed
	P(2, 0x1C) = 4096;
	Attach();
	Frames(20);
	ExpectRefused("another City pool", "the pool of the cities is not of the known shape");

	Boot(kVpExeBuild26577625);              // a part of a set, never drawn with: not at the start
	Change();
	E(17)[14] = 0;                          // the units' boot set 1-32 in two parts
	Mods();
	Check(PT::ListsFreed() == 16 && There(1) && There(32) && Gone(1) == false && Count("LOUD") == 0, "a part of a set: left at the start (%lu)", PT::ListsFreed());
}

void GiveBackSurprises()
{
	const int b = kVpExeBuild26577625;
#define SETUP() Boot(b); Change(); Attach(); Frames(20)
	SETUP();
	Holders(70) = 2;
	Frames(60);
	Check(PT::ListsFreed() == 0 && Holders(70) == 2 && Holders(83) == 1, "a second holder: nothing of the set given back");
	ExpectRefused("a second holder", "draw list 70 (landmarks) has 2 holders, not one");

	SETUP();                                // somebody takes a hold in the middle of the chain 83 ... 68
	g_holdOn = 75;
	Frames(60);
	{
		bool rest = true;
		for (DWORD i = 68; i <= 75; ++i) rest = rest && There(i) && Num(E(i)[14]) == (i == 68 ? 0xFFFFFFFF : i - 1);
		Check(rest && PT::ListsFreed() == 8 && Gone(83) && Gone(76) && g_badFrees == 0 && There(1), "a hold in the middle: the rest of the chain is whole (%lu)",
		      PT::ListsFreed());
	}
	ExpectRefused("a hold in the middle", "release of draw list 75 answered 1, not 0");
	g_holdOn = 0;
	Mods();                                 // ... and a later life of the proxy finds it: a part of a set, so in the next game
	Check(There(75) && There(68), "a hold in the middle: the rest is left at the next start");
	Frames(120);
	Check(Gone(75) && Gone(68) && Count("LOUD") == 0 && g_badFrees == 0, "a hold in the middle: the next game gives the rest back (%lu)", PT::ListsFreed());

	SETUP();
	g_cleaning = false;
	Frames(100);
	ExpectRefused("never ended", "was given back and the EXE has not ended it after 30 frames");

	SETUP();                                // the numbers of the first set come back while the second is still watched
	while (PT::ListsFreed() == 0) Frame();
	std::set<DWORD> mine;
	for (int i = 0; i < 5; ++i) mine.insert(Num(Addr(Make(1024, 0x10000))));
	for (int i = 0; i < 5; ++i) mine.insert(Num(Addr(Make(8192, 0x10000))));
	Frames(120);
	Check(*mine.begin() >= 68 && *mine.rbegin() <= 83 && Whole(mine) && PT::ListsFreed() == 48 && Count("LOUD") == 0 && g_badFrees == 0,
	      "a number given out again: the new lists are left, no false alarm (%s; %lu)", Ranges(mine).c_str(), PT::ListsFreed());

	SETUP();                                // an unused set with the highest numbers, the set in use from given-back ones
	Frames(120);
	std::vector<DWORD> low;
	low.swap(g_store);
	Change();
	const DWORD high = Next() - 1;
	low.swap(g_store);
	Change();
	Check(!Live(0).count(high) && !Live(1).count(high) && Holders(high) == 1, "the highest numbers unused: laid (%lu)", (unsigned long)high);
	Attach();
	Frames(120);
	Check(Gone(high) && PT::ListsFreed() == 48 && Whole(Live(0)) && Whole(Live(1)) && Count("LOUD") == 0 && g_badFrees == 0,
	      "the highest numbers unused: given back (%lu)", PT::ListsFreed());

	SETUP();                                // two starts served from the free numbers alone: the next new number stands still
	Frames(120);
	const DWORD next = Next();
	Change();
	Frames(kIdleLook + 100);
	Check(Next() == next && PT::ListsFreed() == 48, "the next number stands still: the set in use before is not touched (%lu)", PT::ListsFreed());
	for (int i = 0; i < 48; ++i) g_store.push_back(Next()++);   // as after an earlier sweep
	Frames(120);                            // the next number moved: looked at, nothing there
	const DWORD next2 = Next();
	Change();
	Frames(kIdleLook + 100);
	Check(Next() == next2 && PT::ListsFreed() == 96 && Whole(Live(0)) && Whole(Live(1)) && g_badFrees == 0 && Count("LOUD") == 0,
	      "the next number stands still: a look now and then finds the unused sets (%lu)", PT::ListsFreed());

	SETUP();                                // a list being made while it is read: a holder, no memory yet
	Frames(120);
	DWORD* e = Make(8192, 0x10000);
	const DWORD a = e[4], d = e[5];
	e[4] = e[5] = 0;
	e[14] = Addr(E(40));                    // what the number's last list left standing
	for (int i = 0; i < 20; ++i) OnFrame();
	e[4] = a, e[5] = d, e[14] = 0;
	Frames(100);
	Check(PT::GetState() == PT::kIdle && Count("LOUD") == 0 && PT::ListsFreed() == 48, "a list being made: the look does not count (%s)", PT::Why());
#undef SETUP
}

void NotDealtYet()                      // the pools started, no live list at all: everything looks dead
{
	Boot(kVpExeBuild26577625);
	Change();
	const DWORD u = P(0, 0x10), l = P(1, 0x10);
	P(0, 0x10) = P(1, 0x10) = 0;
	Attach();
	Standing(2000);   // more than kMaxWindowRestarts looks, one every 16 frames: not judged is not refused
	for (int i = 0; i < 100; ++i)           // other lists swap meanwhile: frames are submitted
	{
		g_stream.push_back(Addr(E(40)));
		OnFrame();
		Submit();
	}
	ExpectNothing("pools without a live list");
	Check((PT::GetState() == PT::kWindow || PT::GetState() == PT::kWatching) && Count("LOUD") == 0, "pools without a live list: not judged, not refused");
	P(0, 0x10) = u;
	P(1, 0x10) = l;
	Frames(200);
	Check(PT::ListsFreed() == 48 && Whole(Live(0)) && Whole(Live(1)), "then dealt: the boot sets freed (%lu)", PT::ListsFreed());
}

void ServerDraws()                      // the shipped options: the server draws units and landmarks (MC-B's point 2)
{
	char line[400];
	Boot(kVpExeBuild26577625);
	Change();
	Attach();
	for (int i = 0; i < 120; ++i) OnFrame(), Submit();      // the pools' frame starts do not even run
	Check(PT::ListsFreed() == 48 && Whole(Live(0)) && Whole(Live(1)) && Count("LOUD") == 0,
	      "server draws, no frame start: the boot sets freed (%lu)", PT::ListsFreed());
	Boot(kVpExeBuild26577625);
	Change();
	Attach();
	Frame();
	for (int i = 0; i < 120; ++i) OnFrame(), BeginPool(0, 0), BeginPool(1, 0), Submit();   // dealt, but no list named
	Check(PT::ListsFreed() == 48 && Whole(Live(0)) && Whole(Live(1)) && Count("LOUD") == 0,
	      "server draws, lists dealt and not used: no half ever swaps, the boot sets freed (%lu)", PT::ListsFreed());
	Boot(kVpExeBuild26577625);
	Change();
	Attach();
	g_counting = false;
	Frames(300);
	StatusLine(line, sizeof(line));
	ExpectNothing("no submission counted");
	Check(Count("LOUD") == 0 && strstr(line, "window: 0 of 30") != NULL, "no submission counted: waits, says so (%s)", line);
	W(VPX_pxw_renderer, 0) = 0;
	Frames(20);
	Check(PT::ListsFreed() == 0 && Count("LOUD") == 0, "no renderer: waits");
}

void Cost()                             // one walk, on the largest table (printed, not judged)
{
	Boot(kVpExeBuild26577625);
	for (int i = 0; i < 18; ++i) Change();
	Attach();
	g_counting = false;
	Frames(40);
	LARGE_INTEGER f, a, b;
	QueryPerformanceFrequency(&f);
	QueryPerformanceCounter(&a);
	const unsigned long looks = PT::Looks();
	Standing(2000);
	QueryPerformanceCounter(&b);
	printf("NOTE one look at a table of %lu lists: %.1f us (%lu looks)\n", (unsigned long)Next() - 1,
	       1e6 * (double)(b.QuadPart - a.QuadPart) / (double)f.QuadPart / 2000, PT::Looks() - looks);
}

void PoolsRunShort()                    // a late game: threads take more lists, the EXE makes some; then a trip
{
	Boot(kVpExeBuild4390913);
	Change();
	Attach();
	Frames(120);
	for (int i = 0; i < 6; ++i)
	{
		OnFrame();
		BeginPool(0, 32), BeginPool(1, 16);
		Overflow(0, 3), Overflow(0, 3), Overflow(1, 2);
		Submit();
	}
	Check(Live(0).size() > 32, "short pool: the EXE made more lists (%lu)", (unsigned long)Live(0).size());
	Frames(120);
	Check(PT::ListsFreed() == 48 && PT::GetState() == PT::kIdle && Count("LOUD") == 0, "short pool: nothing more to free (%lu)", PT::ListsFreed());
	Change();
	Change();
	for (int i = 0; i < 3; ++i) BeginPool(0, 32), BeginPool(1, 16), Overflow(0, 7), Submit();
	Attach();
	for (int i = 0; i < 150; ++i)
	{
		OnFrame();
		BeginPool(0, 32), BeginPool(1, 16), Overflow(0, 7);
		Submit();
	}
	Check(Whole(Live(0)) && Whole(Live(1)) && g_badFrees == 0 && Count("LOUD") == 0 && PT::ChainsFreed() >= 2,
	      "short pool, then a trip: the sets in use are whole (%lu sets freed)", PT::ChainsFreed());
}

void ChainMoving()                      // a look while the EXE moves a chain: the newest set hangs on nothing
{
	Boot(kVpExeBuild26577625);
	Change();
	Attach();
	Frames(40 + 120);
	Change(), Change();
	const DWORD set = P(0, 0x10);           // the newest set's first list
	Attach();
	Frames(25);
	const std::set<DWORD> live = Live(0);
	DWORD* e = NULL;                        // the list whose link leads into the newest set
	for (std::set<DWORD>::const_iterator i = live.begin(); i != live.end(); ++i)
		if (E(*i)[14] == set) e = E(*i);
	DWORD* at = e ? &e[14] : &P(0, 0x10);
	const DWORD was = *at;
	*at = 0;
	for (int i = 0; i < 16; ++i) OnFrame();
	*at = was;
	Check(PT::GetState() != PT::kRefused && PT::ListsFreed() == 0, "a chain being moved: the look does not count");
	Frames(150);
	Check(PT::ChainsFreed() == 2 && Whole(Live(0)) && Whole(live) && g_badFrees == 0, "a chain being moved: then 2 sets freed, the newest kept (%lu)", PT::ChainsFreed());
}

void Surprises()
{
	const int b = kVpExeBuild26577625;
#define SETUP() Boot(b); Change(); Attach(); Frames(20)
	SETUP();
	W(VPX_dl_frame_lists, 4 * (W(VPX_dl_frame_count, 0)++)) = Addr(E(5));
	OnFrame();
	ExpectNothing("a dead list in the last frame");
	ExpectRefused("a dead list in the last frame", "the last frame drew with the unused draw list 5");

	SETUP();
	E(70)[6] += 16;
	Frames(60);
	Check(g_badFrees == 0 && There(70) && PT::ListsFreed() == 0, "a dead list written: the set is not freed");
	ExpectRefused("a dead list written", "changed while it was watched");

	SETUP();
	W(VPX_dl_threads, 0) = 4;
	OnFrame();
	ExpectNothing("another thread count");
	ExpectRefused("another thread count", "not of the known shape");

	SETUP();
	P(1, 0x1C) = 2048;
	OnFrame();
	ExpectRefused("another list size", "not of the known shape");

	SETUP();
	Slot(0, 3) = 0x12345678;
	OnFrame();
	ExpectRefused("a slot outside the table", "leaves the table");

	SETUP();
	E(9)[10] += 4;
	g_stream.clear();
	Attach();
	Frames(60);
	ExpectNothing("other halves");
	ExpectRefused("other halves", "does not have the known memory layout");

	Boot(b);
	Change();
	E(3)[4] = E(40)[4], E(3)[10] = E(40)[10];
	Attach();
	Frames(60);
	ExpectRefused("a block shared with City", "hold the same memory");
	Check(g_blocks.count(E(40)[4] < E(40)[10] ? E(40)[4] : E(40)[10]) == 1, "a block shared with City: City's is there");

	SETUP();                                // a chain in a circle: the walk ends
	{
		const DWORD p = Slot(0, 0);
		E(Num(p))[14] = p;
		OnFrame();
		Check(PT::GetState() == PT::kWindow, "a chain in a circle: the walk ends (%s)", PT::Why());
	}
	// Lists of the Units' capacity that another system would link and draw with: in use, so refused, not freed.
	Boot(b);
	DWORD before = 0;
	for (int k = 0; k < 16; ++k)
	{
		DWORD* e = Make(8192, 0x10000);
		e[14] = before;
		before = Addr(e);
	}
	Change();
	Attach();
	for (int i = 0; i < 120; ++i)
	{
		OnFrame();
		BeginPool(0, 5), BeginPool(1, 14);
		for (DWORD k = 0; k < 16; ++k) E(116 + k)[2] = 7, g_stream.push_back(Addr(E(116 + k)));
		Submit();
	}
	ExpectNothing("another system's chain in use");
	ExpectRefused("another system's chain in use", "changed while it was watched");
	// Malformed chains: the landmark boot set is 68 to 83, each leading to the one before.
	SETUP();
	E(70)[14] = 0x12345678;
	OnFrame();
	ExpectNothing("a link out of the table");
	ExpectRefused("a link out of the table", "leads out of the table");
	SETUP();
	E(75)[14] = Addr(E(70));
	OnFrame();
	ExpectNothing("two lists lead to one");
	ExpectRefused("two lists lead to one", "two draw lists lead to the unused draw list 70");
	SETUP();
	E(68)[14] = Addr(E(20));                // a Landmark list leads to a Unit list
	OnFrame();
	ExpectNothing("another kind in the chain");
	ExpectRefused("another kind in the chain", "two draw lists lead to the unused draw list 20");
	SETUP();
	E(68)[14] = Addr(E(34));                // ... to a list of another owner nobody leads to
	E(34)[1] = 0x80000;                     // (those two have more data)
	OnFrame();
	E(34)[1] = 0x10000;
	ExpectNothing("another owner's list in the chain");
	ExpectRefused("another owner's list in the chain", "lead to list 34 of another kind");
	SETUP();
	E(68)[14] = Addr(E(80));                // a loop
	OnFrame();
	ExpectNothing("a loop in the chain");
	ExpectRefused("a loop in the chain", "two draw lists lead to the unused draw list 80");
	SETUP();
	E(68)[14] = Slot(1, 0);                 // a thread has taken the head and hangs it in front of its slot's list
	for (int i = 0; i < 40; ++i) OnFrame(), Submit();   // longer than the window, shorter than the refusal
	Check(PT::GetState() != PT::kRefused, "a chain into a list in use: the look does not count");
	E(68)[14] = 0;
	ExpectNothing("a chain into a list in use");
	Frames(150);
	Check(PT::ListsFreed() == 48 && g_badFrees == 0 && Count("LOUD") == 0, "a chain into a list in use: then freed (%lu)", PT::ListsFreed());
	SETUP();                                // a taken head that leads to its slot's list, and stays so
	E(83)[14] = Slot(1, 0);
	for (int i = 0; i < 200; ++i) OnFrame(), Submit();
	ExpectNothing("a taken head that leads to its slot's list");
	ExpectRefused("a taken head that leads to its slot's list", "chains were being moved");
	SETUP();                                // a taken head whose link is 0 already: the rest of its old chain stands
	E(83)[14] = 0;
	Frames(150);
	Check(PT::ListsFreed() == 47 && There(83) && Gone(82) && Gone(68) && g_badFrees == 0 && Count("LOUD") == 0,
	      "a taken head with link 0: only the rest of its chain is freed (%lu)", PT::ListsFreed());
	SETUP();
	E(75)[14] = 0;                          // the chain changes inside the window: two chains of it
	Frames(150);
	Check(Whole(Live(0)) && Whole(Live(1)) && g_badFrees == 0 && PT::ListsFreed() == 48 && PT::ChainsFreed() == 3,
	      "a chain cut while it is watched: watched anew, then freed in two parts (%lu)", PT::ListsFreed());
	// The Units switched off: the pool never started.
	Boot(b);
	StartPool(1);
	for (DWORD o = 0; o < 0x440; o += 4) P(0, o) = 0;
	Attach();
	for (int i = 0; i < 120; ++i) OnFrame(), BeginPool(1, 14), Submit();
	Check(PT::ChainsFreed() == 1 && PT::ListsFreed() == 16 && Count("LOUD") == 0, "units off: only the Landmark set (%lu)", PT::ListsFreed());
#undef SETUP
}

void Small(bool there)                  // the single list of 9 items that each game makes and ends
{
	static DWORD number = 0;
	if (there) { number = E(0) ? Num(Addr(Make(9, 35712))) : 0; return; }
	Release(E(number));
}

void RealPlay()                         // as seen live (9.5): pools that ran short, numbers given out again, four trips
{
	Boot(kVpExeBuild26577625);
	Change();
	size_t big[6] = {0}, mid[6] = {0};
	for (int game = 1; game <= 5; ++game)
	{
		Attach();
		Frames(60);
		Small(true);
		for (int i = 0; i < 90; ++i)
		{
			OnFrame();
			BeginPool(0, 5), BeginPool(1, 16);
			if (i > 10) for (DWORD k = 0; k < 12 + (DWORD)game && k < 16; ++k) Overflow(1, k);
			if (game == 1 && i == 20) while (P(0, 0x10)) Overflow(0, 3);
			if (game == 1 && i == 20) Overflow(0, 3);
			Submit();
		}
		Frames(120);
		big[game] = Alive(kBig), mid[game] = Alive(2 * kLandmarkItems * kItemBytes);
		Check(Whole(Live(0)) && Whole(Live(1)) && g_badFrees == 0 && Count("LOUD") == 0, "real play: game %d: the lists in use are whole", game);
		Small(false);
		Change(), Change();
	}
	Check(big[1] == 49 && big[2] == big[1] + 32 && big[3] == big[2] && big[4] == big[2] && big[5] == big[2],
	      "real play: blocks of 576 KB: one unused set more in game 2, then no growth (%lu, %lu, %lu, %lu, %lu)", (unsigned long)big[1],
	      (unsigned long)big[2], (unsigned long)big[3], (unsigned long)big[4], (unsigned long)big[5]);
	Check(mid[5] <= mid[2] + 16, "real play: blocks of 288 KB do not grow by a set a trip (%lu, %lu, %lu, %lu, %lu)", (unsigned long)mid[1],
	      (unsigned long)mid[2], (unsigned long)mid[3], (unsigned long)mid[4], (unsigned long)mid[5]);
}

void Observed()                         // the table of the running game, entry by entry (2026-12-19, game 3)
{
	Boot(kVpExeBuild26577625);
	for (DWORD i = 0; i < kEntries; ++i)
		if (E(i)[0]) End(E(i), NULL), memset(E(i), 0, kEntryBytes);
	for (DWORD i = 0; i < kEntries; ++i) Holders(i) = 0;
	g_ends = 0;
	FILE* f = fopen(g_observed, "r");
	if (!f) { Check(false, "observed: %s is there", g_observed); return; }
	char line[300], own[8];
	std::set<DWORD> linked;
	DWORD head[2] = {0, 0}, slots[2] = {0, 0}, rows = 0, top = 0;
	std::vector<DWORD> chained[2];
	while (fgets(line, sizeof(line), f))
	{
		unsigned long n, items, link;
		int drawn;
		if (line[0] == '#' || sscanf(line, "%lu %7s %lu %lu %d", &n, own, &items, &link, &drawn) != 5) continue;
		Next() = n;
		DWORD* e = Make(items, 0x10000);
		e[14] = link ? Addr(E(link)) : 0;
		if (link) linked.insert(link);
		if (drawn) e[11] = 400, e[12] = 10;
		const int s = own[0] == 'L';
		if (own[0] != '-' && own[1] == 's') Slot(s, slots[s]++) = Addr(e);
		if (own[0] != '-' && own[1] == 'c') chained[s].push_back(n);
		top = n, ++rows;
	}
	fclose(f);
	Next() = top + 1;
	for (int s = 0; s < 2; ++s)
		for (size_t k = 0; k < chained[s].size(); ++k)
			if (!linked.count(chained[s][k])) head[s] = chained[s][k];
	P(0, 0x10) = Addr(E(head[0])), P(1, 0x10) = Addr(E(head[1]));
	for (DWORD k = 0; k < 16; ++k) Slot(2, k) = Addr(E(36 + k));   // City's own, dealt
	P(2, 0x10) = 0;
	Check(rows == 290 && slots[0] == 32 && slots[1] == 16 && Live(0).size() == 64 && Live(1).size() == 32, "observed: laid (%lu lists, slots %lu %lu, live %lu %lu)",
	      rows, slots[0], slots[1], (unsigned long)Live(0).size(), (unsigned long)Live(1).size());
	const size_t big = Alive(kBig);
	Attach();
	Frames(200);
	Check(PT::ChainsFreed() == 5 && PT::ListsFreed() == 32 + 32 + 32 + 12 + 17, "observed: the five chains are freed (%lu, %lu lists)", PT::ChainsFreed(), PT::ListsFreed());
	Check(big == 177 && Alive(kBig) == 81, "observed: 576 KB blocks 177 before (%lu), 81 after (%lu)", (unsigned long)big, (unsigned long)Alive(kBig));
	Check(Gone(208) && Gone(164) && Gone(273) && Gone(137) && Gone(176) && Gone(274), "observed: both ends of the chains are free");
	Check(There(144) && There(36) && There(51) && There(34) && There(99), "observed: 144 alone, City's and the path's lists stay");
	Check(Whole(Live(0)) && Whole(Live(1)) && g_badFrees == 0 && Count("LOUD") == 0, "observed: the lists in use are whole");
}

void Refusals(int build)
{
	for (int i = 0; i < kSigCount; ++i)
	{
		Boot(build);
		VpExeLaySigs(build, (uintptr_t)g_base, g_base, kImageBytes, kSigs, kSigCount, i);
		PT::Reset();
		g_log.clear();
		const char* why = PT::InstallAt((uintptr_t)g_base, HOOK);
		Check(why && strstr(why, "does not match") && strstr(why, kSigs[i].name) && Count("LOUD") == 1 && PT::GetState() == PT::kRefused,
		      "build %d: a byte of '%s' changed: refused (%s)", build, kSigs[i].name, why ? why : "ready");
	}
	const int syms[] = {VPX_dl_table, VPX_lb_vis_obj, VPX_dl_threads, VPX_dl_list_end, VPX_dl_release};
	Boot(build);
	for (int i = 0; i < (int)(sizeof(syms) / sizeof(syms[0])); ++i)
	{
		PT::Reset();
		ProxyExe::Test::DropSymbol(syms[i]);
		const char* why = PT::InstallAt((uintptr_t)g_base, HOOK);
		Check(why && strstr(why, "is not carried"), "build %d: %s not carried: refused", build, VpExeSymName(syms[i]));
	}
	ProxyExe::Test::DropSymbol(-1);
	VpExeTestForgetBuild((uintptr_t)g_base);
	PT::Reset();
	g_log.clear();
	Check(PT::InstallAt((uintptr_t)g_base, HOOK) && strstr(PT::Why(), "not an EXE build the patch knows") && Count("LOUD") == 1, "an unknown build: refused");
}

int g_chainCalls = 0;
void Chained() { ++g_chainCalls; }
void Product()                          // Init and FrameHook as the product calls them, in this program (not the EXE)
{
	PT::Reset();
	g_log.clear();
	SetEnvironmentVariableA("VP64_DRAWLISTS", "0");
	Init(Chained);
	FrameHook();
	Check(PT::GetState() == PT::kOff && Count("off (VP64_DRAWLISTS=0)") == 1 && g_chainCalls == 1 && Count("LOUD") == 0, "VP64_DRAWLISTS=0: off, the chain still runs");
	SetEnvironmentVariableA("VP64_DRAWLISTS", NULL);
	PT::Reset();
	g_log.clear();
	Init(Chained);
	FrameHook();
	FrameHook();
	Check(PT::GetState() == PT::kRefused && g_chainCalls == 3 && Count("LOUD") == 1, "not the EXE: refused once, the chain still runs");
	char line[400];
	StatusLine(line, sizeof(line));
	Check(strstr(line, "refused: not an EXE build") != NULL, "the status line says it (%s)", line);
}
}  // namespace

int main(int argc, char** argv)
{
	for (int i = 1; i < argc; ++i)
	{
		if (!strcmp(argv[i], "-v")) g_verbose = true;
		else if (!strcmp(argv[i], "--expect-fail")) g_expectFail = true;
		else if (!strcmp(argv[i], "--observed") && i + 1 < argc) g_observed = argv[++i];
	}
	setvbuf(stdout, NULL, _IONBF, 0);
	g_base = static_cast<unsigned char*>(VirtualAlloc(NULL, kImageBytes, MEM_RESERVE, PAGE_READWRITE));
	if (!g_base)
	{
		printf("drawlists_test: no memory for the fake image\n");
		return 2;
	}
	Refusals(kVpExeBuild4390913);
	Refusals(kVpExeBuild26577625);
	OneSet(kVpExeBuild26577625);
	FirstGame(kVpExeBuild4390913);
	FirstGame(kVpExeBuild26577625);
	Trips(8);
	Trips(2);
	RealPlay();
	Observed();
	OneSystemOnly();
	OneSystemOnlyFresh();
	NoFrameBetween();
	ManyChanges();
	Cities();
	ManyTrips(8, 14);
	ManyTrips(16, 8);
	MenuChanges();
	AtTheStart();
	GiveBackSurprises();
	NotDealtYet();
	ServerDraws();
	Cost();
	PoolsRunShort();
	ChainMoving();
	Surprises();
	Product();
	printf("drawlists_test: %d/%d checks passed\n", g_passed, g_checks);
	return g_passed == g_checks ? 0 : 1;
}
