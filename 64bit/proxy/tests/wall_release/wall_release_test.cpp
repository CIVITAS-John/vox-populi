// wall_release_test.cpp - offline test of proxy_wall_release.cpp, its hook and proxy_pool_guard.cpp (ticket 5872, K89).
// Built and run by test_wall_release.py. SPDX-License-Identifier: GPL-3.0-or-later
//
//   wall_release_test.exe [--expect-fail] [-v]
//
// A fake EXE image in this process: a PE header with a known build's stamp and the pattern rows laid at that build's
// addresses from the build table (vp_exe_sigs.h); nothing of the EXE is read. On it runs a small model written from
// renderer-handle-pools.md: the two buffer pools and the record pool (numbers given out, the last free one first, 0 at the
// limit; one holder less at a release, the number free after the end of the scene), the D3D buffers by number, the list of
// cities, the walls' build, the end of a game (the DLL is told, the cities go without their numbers). The game's end runs
// the product's hook with the real options table; only the server's half and the EXE's release are stand-ins.
#include "proxy_ifaces.gen.h"   // fake/
#include "proxy_pool_guard.h"
#include "proxy_wall_release.h"
#include "vp64_options.h"
#include "vp_exe_sigs.h"
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

namespace WT = ProxyWallRelease::Test;
namespace GT = ProxyPoolGuard::Test;
using namespace ProxyWallRelease;

static std::string g_log;
static bool g_verbose = false, g_expectFail = false;
static int g_checks = 0, g_passed = 0;
static Vp64Opt::Options g_options;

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
void LiveOptionsValues(Vp64Opt::Options* out, unsigned* revision)   // proxy_options.cpp
{
	*out = g_options;
	*revision = 1;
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
size_t Lines() { return Count("\n"); }

// ================================================================================================ the model
const VpExeSig kSigs[] = {VP_WALL_RELEASE_PATTERNS(VPEXE_SIG_ENTRY)};
const int kSigCount = sizeof(kSigs) / sizeof(kSigs[0]);
const DWORD kImageBytes = 0x6600000;
const int kBuilds[2] = {kVpExeBuild4390913, kVpExeBuild26577625};
unsigned char* g_base = NULL;
int g_build = 0;

DWORD& W(int sym, DWORD off) { return *reinterpret_cast<DWORD*>(g_base + (VpExeVa(g_build, sym) - VPEXE_IMAGE_BASE) + off); }

enum { kIb = 0, kVb = 1, kRec = 2 };
const int kPoolSym[3] = {VPX_water_ibpool, VPX_water_vbpool, VPX_pxw_drawobj_alloc};
const int kTabSym[2] = {VPX_water_ibtab, VPX_water_vbtab};
const DWORD kLimit[3] = {0x1800, 0x1800, 0x20000};
const DWORD kField[3] = {kIndex, kVertex, kRecord};
std::vector<DWORD> g_free[3], g_waiting[3];
int g_zeroes = 0;                  // a buffer or a record was asked for and none was left
int g_badReleases = 0;             // a release of a number nobody holds: the EXE has no test for it
int g_releases = 0;                // calls of the EXE's wall release
DWORD g_leave = 0;                 // this field is left standing by the release (a surprise)
int g_forwards = 0;
bool g_forwarded = false;

DWORD& Holders(int k, DWORD n) { return W(kPoolSym[k], kCounts + 4 * n); }
DWORD& Buffer(int k, DWORD n) { return W(kTabSym[k], 4 * n); }

DWORD Take(int k)
{
	DWORD n = 0;
	if (!g_free[k].empty()) n = g_free[k].back(), g_free[k].pop_back();
	else if (W(kPoolSym[k], 0x40) + 1 < kLimit[k]) n = W(kPoolSym[k], 0x40)++;
	if (!n)
	{
		++g_zeroes;
		return 0;
	}
	++Holders(k, n);
	if (k != kRec) Buffer(k, n) = 0x10000000 + n;
	return n;
}
void Release(int k, DWORD n)
{
	if (!n) return;
	if (n >= kLimit[k] || Holders(k, n) == 0) ++g_badReleases;
	if (n < kLimit[k] && --Holders(k, n) == 0) g_waiting[k].push_back(n);
}
void Drain()                       // the end of the scene: the released buffers go, their numbers are free
{
	for (int k = 0; k < 3; ++k)
	{
		for (size_t i = 0; i < g_waiting[k].size(); ++i)
		{
			if (k != kRec) Buffer(k, g_waiting[k][i]) = 0;
			g_free[k].push_back(g_waiting[k][i]);
		}
		g_waiting[k].clear();
	}
}
DWORD LiveOf(int k)
{
	DWORD n = 0;
	for (DWORD i = 1; i < kLimit[k]; ++i) n += Holders(k, i) != 0;
	return n;
}

std::vector<unsigned char> g_cities;
DWORD& C(DWORD city, DWORD off) { return *reinterpret_cast<DWORD*>(&g_cities[city * kSlotBytes + off]); }
void ShowList()
{
	W(VPX_dl_city_system, kList) = g_cities.empty() ? 0 : (DWORD)(uintptr_t)&g_cities[0];
	W(VPX_dl_city_system, kListCount) = (DWORD)(g_cities.size() / kSlotBytes);
}
void BuildWalls(DWORD city)
{
	C(city, kRecord) = Take(kRec);
	C(city, kVertex) = Take(kVb);
	C(city, kIndex) = Take(kIb);
}
void StartGame(DWORD cities, DWORD walled)
{
	g_cities.assign(cities * kSlotBytes, 0);
	for (DWORD i = 0; i < cities; ++i)
	{
		C(i, kFlags) = 0x00000123;
		if (i < walled) BuildWalls(i);
	}
	ShowList();
}
// wr_release as the EXE has it: thiscall (the City system; the address of a slot's number, not used), the callee clears 8.
void __fastcall ExeRelease(void* system, void*, const DWORD* slot, DWORD)
{
	++g_releases;
	if (system != &W(VPX_dl_city_system, 0)) ++g_badReleases;
	const DWORD i = *slot;
	if (i >= W(VPX_dl_city_system, kListCount) || (C(i, kFlags) >> 31)) return;
	for (int k = 0; k < 3; ++k)
	{
		Release(k, C(i, kField[k]));
		if (kField[k] != g_leave) C(i, kField[k]) = 0;
	}
}
const void* EndSite() { return g_base + (VpExeVa(g_build, VPX_wr_end_call) - VPEXE_IMAGE_BASE) + kReturnsAt; }
const void* HostSite() { return g_base + 0x38E635; }   // any other place of the image

Proxy_ICvPreGame2 g_pre;
void Told(bool started, const void* site) { ProxyHook_ICvPreGame2_setGameStarted(g_pre, started, site); }
void EndGame()                     // the scene's end: the DLL is told, the cities go, the released buffers go
{
	Told(false, EndSite());
	g_cities.clear();
	ShowList();
	Drain();
}
void SetOptions(const char* text) { Vp64Opt::Parse(text, strlen(text), g_options, NULL, NULL); }
void Boot(int build, const char* options, int broken = -1)
{
	g_build = build;
	VirtualFree(g_base, kImageBytes, MEM_DECOMMIT);
	VirtualAlloc(g_base, kImageBytes, MEM_COMMIT, PAGE_READWRITE);
	VpExeFakeHeader(g_base, build);
	if (!VpExeLaySigs(build, (uintptr_t)g_base, g_base, kImageBytes, kSigs, kSigCount, broken)) Check(false, "the layout of build %d laid", build);
	for (int k = 0; k < 3; ++k)
	{
		W(kPoolSym[k], 0x40) = 1;
		g_free[k].clear();
		g_waiting[k].clear();
	}
	g_cities.clear();
	g_zeroes = g_badReleases = g_releases = g_forwards = 0;
	g_leave = 0;
	g_log.clear();
	WT::Reset();
	GT::Reset();
	WT::SetImage((uintptr_t)g_base, reinterpret_cast<WT::ReleaseFn>(ExeRelease));
	GT::SetImage((uintptr_t)g_base);
	g_options = Vp64Opt::Options();
	SetOptions(options);
	ProxyPoolGuard::OnFrame();     // a shown frame: the main thread is known
}
const char* const kOn = "[Extras]\nFixWallBuffers = 1\n";
const char* const kOff = "[Extras]\nFixWallBuffers = 0\n";

// ================================================================================================ the cases
// The fault: 246 walled cities, the key at 0 and with the bugfixes off. And that none of it enters the mend. (The key's
// default is 1 since ticket 5899, D432: no line runs WithTheMend.)
void WithoutTheMend(int build, const char* options, const char* what)
{
	Boot(build, options);
	for (int k = 0; k < 2; ++k)
		for (int i = 0; i < 1700; ++i) Take(k);   // what else is in the pools
	int game = 0;
	for (; game < 40 && g_zeroes == 0; ++game)
	{
		StartGame(260, 246);
		if (g_zeroes) break;
		EndGame();
	}
	Check(g_zeroes != 0 && game == 18, "without the mend (%s): the pools run out in game %d (19 expected), %d asked for nothing left",
	      what, game + 1, g_zeroes);
	Check(WT::Calls() == 0 && g_releases == 0, "without the mend (%s): nothing of it is called (%lu calls)", what, WT::Calls());
	Check(g_forwards == 18 && Lines() == 0, "without the mend (%s): each end goes to the server, no line is logged (%d, %u)", what,
	      g_forwards, (unsigned)Lines());
}

// The mend by the key's own 1 and by its default (no line; 1 since ticket 5899, D432).
void WithTheMend(int build, const char* options, const char* what)
{
	Boot(build, options);
	for (int k = 0; k < 2; ++k)
		for (int i = 0; i < 1700; ++i) Take(k);
	DWORD after[3] = {0, 0, 0};
	bool same = true;
	for (int game = 0; game < 40; ++game)
	{
		StartGame(260, 246);
		EndGame();
		for (int k = 0; k < 3; ++k)
		{
			const DWORD n = LiveOf(k);
			if (game == 0) after[k] = n;
			same = same && n == after[k];
		}
	}
	Check(g_zeroes == 0 && same && after[kVb] == 1700 && after[kIb] == 1700 && after[kRec] == 0,
	      "with the mend (%s): 40 games, the same numbers in use after each (%lu, %lu, %lu)", what, (unsigned long)after[0],
	      (unsigned long)after[1], (unsigned long)after[2]);
	Check(g_releases == 40 * 246 && g_badReleases == 0 && WT::SetsGivenBack() == 40 * 246, "with the mend (%s): one release for each walled city (%d), none twice (%d)",
	      what, g_releases, g_badReleases);
	Check(Lines() == 40 && Count("wall buffers: end of a game: 260 cities, the wall buffers of 246 given back; in use before: 1946 vertex and 1946 index buffers of 6142") == 40,
	      "with the mend (%s): one line for each end, with the counts (%u lines)", what, (unsigned)Lines());
	Check(g_forwards == 40 && !WT::Refused(), "with the mend (%s): each end goes to the server", what);
}

void OtherPlacesAndValues(int build)
{
	Boot(build, kOn);
	StartGame(5, 5);
	Told(false, HostSite());
	Check(g_releases == 0 && g_forwards == 1 && !g_forwarded && Lines() == 0, "a game is hosted: the old one keeps its walls");
	Told(true, EndSite());
	Check(g_releases == 0 && g_forwards == 2 && g_forwarded && WT::Calls() == 1, "the value true: nothing");
	Told(false, EndSite());
	Check(g_releases == 5 && LiveOf(kVb) == 0 && g_forwards == 3, "the end after both: given back");
	Told(false, EndSite());
	Check(g_releases == 5 && g_badReleases == 0 && Count("the wall buffers of 0 given back") == 1, "told twice: the second time there is nothing");
	SetOptions("[Extras]\nFixWallBuffers = 0\n");
	StartGame(3, 3);
	const unsigned long calls = WT::Calls();
	Told(false, EndSite());
	Check(g_releases == 5 && WT::Calls() == calls, "the key off from the next load on: not called");
	SetOptions(kOn);
	Told(false, EndSite());
	Check(g_releases == 8, "and on again");
}

void OddCities(int build)
{
	Boot(build, kOn);
	StartGame(6, 4);                       // 4 and 5 have no walls
	const DWORD razed = C(1, kVertex);
	C(1, kFlags) |= 0x80000000;            // razed in play: a free slot that still holds its numbers
	C(2, kVertex) = 0;                     // only a part of a set
	C(2, kRecord) = 0;
	Told(false, EndSite());
	Check(g_releases == 3 && g_badReleases == 0 && !WT::Refused(), "free slots and cities without walls are not touched (%d releases)", g_releases);
	Check(C(1, kVertex) == razed && Holders(kVb, razed) == 1, "a free slot keeps its old numbers");
	Check(Count("5 cities, the wall buffers of 3 given back") == 1, "the line counts them");
	Boot(build, kOn);
	ShowList();
	Told(false, EndSite());
	Check(g_releases == 0 && !WT::Refused() && Count("0 cities, the wall buffers of 0 given back") == 1, "no cities, no list: nothing to do");
}

// Each surprise: nothing given back, one LOUD line that says what, off from there on, the server told all the same.
enum Odd { kHolders0, kHolders2, kPast, kNoBuffer, kTwice, kNoList, kTooMany, kOdds };
void Surprise(int build, int odd, int k)
{
	Boot(build, kOn);
	StartGame(odd == kTooMany ? 4097 : 10, 10);   // a list that is really there: only its length is wrong
	const DWORD n = C(7, kField[k]);
	const char* says = "";
	switch (odd)
	{
	case kHolders0: Holders(k, n) = 0; says = "which has 0 holders and not one"; break;
	case kHolders2: Holders(k, n) = 2; says = "which has 2 holders and not one"; break;
	case kPast: C(7, kField[k]) = kLimit[k]; says = "past the pool's limit"; break;
	case kNoBuffer: Buffer(k, n) = 0; says = "which has no D3D buffer"; break;
	case kTwice: C(7, kField[k]) = C(2, kField[k]); says = "and so does another city"; break;
	case kNoList: W(VPX_dl_city_system, kList) = 0; says = "not of the known shape (10 cities at 0x00000000)"; break;
	case kTooMany: says = "not of the known shape (4097 cities"; break;
	}
	Told(false, EndSite());
	Check(WT::Refused() && g_releases == 0 && g_forwards == 1, "surprise %d at kind %d: nothing given back, the server is told", odd, k);
	Check(Lines() == 1 && Count("LOUD") == 1 && Count(says) == 1, "surprise %d at kind %d: one LOUD line with \"%s\"", odd, k, says);
	StartGame(10, 10);
	Told(false, EndSite());
	Check(g_releases == 0 && Lines() == 1 && g_forwards == 2, "surprise %d at kind %d: off from there on, no second line", odd, k);
}

DWORD WINAPI OtherThread(void*)
{
	Told(false, EndSite());
	return 0;
}
void Threads(int build)
{
	Boot(build, kOn);
	StartGame(4, 4);
	HANDLE t = CreateThread(NULL, 0, OtherThread, NULL, 0, NULL);
	WaitForSingleObject(t, INFINITE);
	CloseHandle(t);
	Check(WT::Refused() && g_releases == 0 && g_forwards == 1 && Count("LOUD") == 1 && Count("not on the main thread") == 1, "another thread: refused");
	Boot(build, kOn);
	GT::Reset();                           // no frame was shown yet
	StartGame(4, 4);
	Told(false, EndSite());
	Check(!WT::Refused() && g_releases == 0 && Count("no frame was shown") == 1 && Count("LOUD") == 0, "no frame shown yet: nothing, and not refused");
	ProxyPoolGuard::OnFrame();
	Told(false, EndSite());
	Check(g_releases == 4, "and after one it works");
}

void ReleaseLeavesAField(int build)
{
	for (int k = 0; k < 3; ++k)
	{
		Boot(build, kOn);
		StartGame(6, 6);
		g_leave = kField[k];
		Told(false, EndSite());
		Check(WT::Refused() && g_releases == 1 && Lines() == 1 && Count("left city 0 of 6 with its numbers") == 1,
		      "a release that leaves field %d: stopped after the first (%d)", k, g_releases);
	}
}

void AgainAfter(const char* what)     // refused before the mend was ready: the next end does not try again
{
	Told(false, EndSite());
	Check(g_releases == 0 && g_forwards == 2 && Lines() == 1, "%s: the next end: nothing, no second line", what);
}
void NotThisExe(int build)
{
	for (int i = 0; i < kSigCount; ++i)
	{
		Boot(build, kOn, i);
		StartGame(3, 3);
		Told(false, EndSite());
		Check(WT::Refused() && g_releases == 0 && g_forwards == 1 && Lines() == 1 && Count("LOUD") == 1 && Count(kSigs[i].name) == 1,
		      "one byte of \"%s\" changed: refused", kSigs[i].name);
		AgainAfter(kSigs[i].name);
	}
	static const int syms[] = {VPX_wr_release, VPX_wr_end_call, VPX_dl_city_system, VPX_water_vbpool, VPX_water_ibpool,
	                           VPX_pxw_drawobj_alloc, VPX_water_vbtab, VPX_water_ibtab};
	for (size_t i = 0; i < sizeof(syms) / sizeof(syms[0]); ++i)
	{
		Boot(build, kOn);
		StartGame(3, 3);
		ProxyExe::Test::DropSymbol(syms[i]);
		Told(false, EndSite());
		ProxyExe::Test::DropSymbol(-1);
		Check(WT::Refused() && g_releases == 0 && Lines() == 1 && Count("is not carried") == 1 && Count(VpExeSymName(syms[i])) == 1,
		      "%s is not carried: refused", VpExeSymName(syms[i]));
		AgainAfter(VpExeSymName(syms[i]));
	}
	Boot(build, kOn);
	StartGame(3, 3);
	VpExeTestForgetBuild((uintptr_t)g_base);
	Told(false, EndSite());
	Check(WT::Refused() && g_releases == 0 && Lines() == 1 && Count("not an EXE build the patch knows") == 1, "an unknown EXE build: refused");
	AgainAfter("an unknown EXE build");
}

// ------------------------------------------------------------------------------------------------ the guard
void Frames(int n)
{
	for (int i = 0; i < n; ++i) ProxyPoolGuard::FrameHook();
}
int g_chainCalls = 0;
void Chained() { ++g_chainCalls; }

void Guard(int build, int k)
{
	const int other = k == kVb ? kIb : kVb;
	Boot(build, kOff);                     // the guard has no key; the mend's off (its default 1 since 5899) adds no line
	ProxyPoolGuard::Init(Chained);
	g_chainCalls = 0;
	for (int i = 0; i < 5529; ++i) Take(k);
	for (int i = 0; i < 100; ++i) Take(other);
	Frames(ProxyPoolGuard::kFrames - 2);
	Check(GT::Looks() == 0 && g_chainCalls == ProxyPoolGuard::kFrames - 2, "guard: no look before %d frames, the chain runs", (int)ProxyPoolGuard::kFrames);
	Frames(1);
	Check(GT::Looks() == 1 && Lines() == 0, "guard: 5,529 live: one look, no line");
	Frames(5000);
	Check(GT::Looks() == 1, "guard: one look in a game");
	Take(k);
	Told(false, EndSite());
	Frames(ProxyPoolGuard::kFrames);
	Check(GT::Looks() == 2 && Lines() == 1 && Count("LOUD") == 1 && Count("5530") == 1 && Count("5530 vertex") == (k == kVb ? 1u : 0u),
	      "guard: 5,530 live in the next game: one LOUD line with the pool's count");
	for (int g = 0; g < 3; ++g)
	{
		Told(false, EndSite());
		Frames(ProxyPoolGuard::kFrames);
	}
	Check(Lines() == 1 && GT::Looks() == 2, "guard: said once, then quiet");
	Check(WT::Calls() == 0 && g_releases == 0, "guard: it never calls the mend");
}

void GuardOff(int build)
{
	for (int i = 0; i < 5; ++i)
	{
		Boot(build, kOff);                 // the mend off: only the guard's line (5899)
		for (int j = 0; j < 6000; ++j) Take(kVb);
		static const int syms[] = {VPX_water_pool_cap, VPX_water_vbpool, VPX_water_ibpool};
		if (i == 0) g_base[VpExeVa(build, VPX_water_pool_cap) - VPEXE_IMAGE_BASE + 2] = 0x20;   // another limit
		if (i == 1) VpExeTestForgetBuild((uintptr_t)g_base);
		if (i >= 2) ProxyExe::Test::DropSymbol(syms[i - 2]);
		Frames(ProxyPoolGuard::kFrames);
		Told(false, EndSite());
		Frames(ProxyPoolGuard::kFrames);
		ProxyExe::Test::DropSymbol(-1);
		Check(GT::Off() && !GT::Said() && GT::Looks() == 0 && Lines() == 1 && Count("buffer pools: not watched") == 1, "guard: not this EXE (%d): off, one line", i);
	}
}

void Cost()
{
	Boot(kVpExeBuild26577625, kOn);
	StartGame(400, 400);
	Told(false, HostSite());               // the checks of the first call
	LARGE_INTEGER f, a, b;
	QueryPerformanceFrequency(&f);
	QueryPerformanceCounter(&a);
	Told(false, EndSite());
	QueryPerformanceCounter(&b);
	printf("measure: the end of a game with 400 walled cities: %.3f ms (the EXE's release is a stand-in)\n",
	       1000.0 * (double)(b.QuadPart - a.QuadPart) / (double)f.QuadPart);
	Check(g_releases == 400, "cost: 400 cities");
}
}  // namespace

void ProxyFwd_ICvPreGame2_setGameStarted(Proxy_ICvPreGame2&, bool started)
{
	++g_forwards;
	g_forwarded = started;
}

int main(int argc, char** argv)
{
	for (int i = 1; i < argc; ++i)
	{
		if (!strcmp(argv[i], "-v")) g_verbose = true;
		else if (!strcmp(argv[i], "--expect-fail")) g_expectFail = true;
	}
	setvbuf(stdout, NULL, _IONBF, 0);
	g_base = static_cast<unsigned char*>(VirtualAlloc(NULL, kImageBytes, MEM_RESERVE, PAGE_READWRITE));
	if (!g_base)
	{
		printf("wall_release_test: no memory for the fake image\n");
		return 2;
	}
	for (int b = 0; b < 2; ++b)
	{
		const int build = kBuilds[b];
		WithoutTheMend(build, kOff, "0");
		WithoutTheMend(build, "[Extras]\nEnableBugfixes = 0\nFixWallBuffers = 1\n", "bugfixes off");
		WithTheMend(build, kOn, "1");
		WithTheMend(build, "", "no line: the default 1");   // 5899 (D432); was WithoutTheMend's first case
		OtherPlacesAndValues(build);
		OddCities(build);
		for (int k = 0; k < 3; ++k)
			for (int odd = 0; odd <= kTwice; ++odd)
				if (odd != kNoBuffer || k != kRec) Surprise(build, odd, k);
		Surprise(build, kNoList, 0);
		Surprise(build, kTooMany, 0);
		Threads(build);
		ReleaseLeavesAField(build);
		NotThisExe(build);
		Guard(build, kVb);
		Guard(build, kIb);
		GuardOff(build);
	}
	Cost();
	printf("wall_release_test: %d/%d checks passed\n", g_passed, g_checks);
	return g_passed == g_checks ? 0 : 1;
}
