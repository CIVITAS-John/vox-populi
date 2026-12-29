// music_state_test.cpp - offline test of proxy/src/proxy_music_state.cpp (ticket 5525, fork #83 follow-up of 5523).
// SPDX-License-Identifier: GPL-3.0-or-later. Written 2026-12-12 for this repository.
//
//   music_state_test.exe [--expect-fail] [-v]
//
// A fake EXE image in this process (VirtualAlloc, read-write): a PE header with a known build's stamp and SizeOfImage
// (vp_exe_sigs.h VpExeFakeHeader); the music object is laid at that build's pxa_audio_system + 0x18 from the build table,
// with a playlist block and an App object on the heap, written by this program as exe-audio.md 15.1 describes them.
// Nothing of the EXE is read. Built with VP_MUSIC_STATE_OFFLINE (no GetAtWarCount hook: NoteAtWarCount stands for it).
// Checks:
//   arm      on 26577625's and 4390913's layouts: one "on" line naming the build; a second Arm logs nothing.
//   lines    first line outside a game (no block); peace; a read inside kCheckMs logs nothing; war with the answers
//            noted (the calls since the previous line, GetAtWarCount(true) not counted); timers and flags alone log
//            nothing; the minute line (and none before it), also across GetTickCount's wrap; the poll gate set with no
//            calls (fork #83's candidate: "poll gate 1", then "0 calls since the previous line"); the leader-screen player;
//            the App's gate; a war list flag that is not 1 ("layout unexpected"); the block on a no-access page and the
//            block released ("not readable", no fault); back in a game.
//   refuse   one "off" line each and no line from Tick: an unknown build, pxa_audio_system not carried, cam_app not
//            carried, this test program's own image (OnUpdate's binding).
//   format   "no call yet" before the first answer; ReadAt(0) is "not readable".
//   kept     (ticket 5874, FixMusicKeptSound, second design: the orphaned state) on both builds' layouts: the key off; no
//            player; nothing kept; +0x14 != -1 (a resume possible) never written, also with the object back in the pool;
//            orphaned (the object ended, free, or another sound's; a silent start's): +0x10 = 0 and +0x14 = -1 only, the
//            lock left, one let-go line with the episode's counts; the live current sound left alone; the lock busy (held
//            by another thread: no write, no wait) and held by this thread; the fields read-only; the EXE letting go itself
//            (cleared, another kept, the same object kept anew, no player); a lock with a debug block; the totals; the
//            lock's layout in doubt (off for the session); the refusals (unknown build, the symbol, each pattern).
// Exit code 0 when every check passes, 1 otherwise; --expect-fail inverts one check (the runner's negative test of this
// program's own failure path: exit 1, one FAIL line, the summary one short).
#include "proxy_music_state.h"
#include "proxy_exe.h"
#include "vp_exe_sigs.h"
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

namespace ProxyRtInt
{
std::vector<std::string> g_lines;
void Log(const char* fmt, ...)
{
	char buf[2048];
	va_list ap;
	va_start(ap, fmt);
	_vsnprintf_s(buf, sizeof(buf), _TRUNCATE, fmt, ap);
	va_end(ap);
	g_lines.push_back(buf);
}
}  // namespace ProxyRtInt

namespace
{
namespace M = ProxyMusicState;
int g_checks = 0, g_passed = 0;
bool g_verbose = false, g_expectFail = false, g_inverted = false;

void Check(bool ok, const char* name, const std::string& detail = std::string())
{
	if (g_expectFail && !g_inverted)
	{
		ok = !ok;
		g_inverted = true;
	}
	++g_checks;
	if (ok) ++g_passed;
	if (!ok || g_verbose) printf("%s %s%s%s\n", ok ? "ok  " : "FAIL line:", name, detail.empty() ? "" : "  ", detail.c_str());
}

size_t LineCount() { return ProxyRtInt::g_lines.size(); }
std::string LastLine() { return ProxyRtInt::g_lines.empty() ? std::string("(no line)") : ProxyRtInt::g_lines.back(); }
bool Has(const std::string& s, const char* needle) { return s.find(needle) != std::string::npos; }

// One Tick; returns the new line ("" when none was logged). More than one new line is a failure of the caller's check.
std::string TickLine(unsigned now, size_t* added = NULL)
{
	const size_t before = LineCount();
	M::Tick(now);
	if (added) *added = LineCount() - before;
	return LineCount() > before ? LastLine() : std::string();
}

// ============================================================================================ the fake image
const DWORD kImageAlloc = 0x6600000;   // >= every known build's SizeOfImage
unsigned char* g_base = NULL;
unsigned char g_block[0x80];
unsigned char g_app[0x1400];

unsigned char* Music(int build) { return g_base + (VpExeVa(build, VPX_pxa_audio_system) - VPEXE_IMAGE_BASE) + M::kMusicInAudio; }
unsigned char* AppSlot(int build) { return g_base + (VpExeVa(build, VPX_cam_app) - VPEXE_IMAGE_BASE); }
void Put32(unsigned char* p, DWORD v) { memcpy(p, &v, 4); }
void PutF(unsigned char* p, float v) { memcpy(p, &v, 4); }

// The music object outside a game: no block, gate 0, no leader screen; the App at g_app with its gate 0.
// The three patterns of LeaderWarThemeAtWar's guard, written into the fake (the page is cleared with them).
struct ThemeRow
{
	int sym;
	const char* bytes;
};
#define THEME_ROW(sym, name, bytes) {VPX_##sym, bytes},
const ThemeRow kThemeRows[] = {VP_MUSIC_THEME_PATTERNS(THEME_ROW)};
#undef THEME_ROW
const unsigned kThemeRowCount = sizeof(kThemeRows) / sizeof(kThemeRows[0]);
unsigned char* ThemeCode(int build, unsigned row)
{
	return reinterpret_cast<unsigned char*>(ProxyExe::Addr(build, kThemeRows[row].sym, (size_t)g_base));
}
bool LayThemeCode(int build)
{
	for (unsigned i = 0; i < kThemeRowCount; ++i)
	{
		unsigned char exp[VPEXE_PATTERN_MAX], want[VPEXE_PATTERN_MAX];
		VpExePatternResult r;
		const DWORD va = VpExeVa(build, kThemeRows[i].sym);
		const int n = va ? VpExeExpandPatternAt(build, (uintptr_t)g_base, va, kThemeRows[i].bytes, exp, want, VPEXE_PATTERN_MAX, &r) : 0;
		if (n <= 0) return false;
		memcpy(ThemeCode(build, i), exp, (size_t)n);
	}
	return true;
}
bool Lay(int build)
{
	memset(g_base, 0, 0x1000);
	if (!VpExeFakeHeader(g_base, build)) return false;
	if (!VpExeVa(build, VPX_pxa_audio_system) || !VpExeVa(build, VPX_cam_app)) return false;
	unsigned char* m = Music(build);
	memset(m, 0, 0x50);
	Put32(m + M::kOffLeader, (DWORD)-1);
	PutF(m + M::kOffPoll, 1.0f);
	memset(g_block, 0, sizeof(g_block));
	Put32(g_block + M::kBlkPeace + M::kListPlayer, 0);
	Put32(g_block + M::kBlkWar + M::kListPlayer, 0);
	// the flag is one byte; the three after it hold other data (live 2026-12-12: a 4-byte read was never 1)
	g_block[M::kBlkWar + M::kListWarFlag] = 1;
	g_block[M::kBlkWar + M::kListWarFlag + 1] = 0xA7;
	g_block[M::kBlkWar + M::kListWarFlag + 2] = 0x03;
	g_block[M::kBlkWar + M::kListWarFlag + 3] = 0x5C;
	memset(g_app, 0, sizeof(g_app));
	Put32(AppSlot(build), (DWORD)(uintptr_t)g_app);
	return LayThemeCode(build);
}
void SetBlock(int build, const void* blk) { Put32(Music(build) + M::kOffBlock, (DWORD)(uintptr_t)blk); }
void SetList(int build, unsigned off) { Put32(Music(build) + M::kOffList, (DWORD)(uintptr_t)(g_block + off)); }
void SetWar(int build, int atWar)
{
	g_block[M::kBlkPrev] = g_block[M::kBlkAtWar];
	g_block[M::kBlkAtWar] = (unsigned char)atWar;
	SetList(build, atWar ? M::kBlkWar : M::kBlkPeace);
}

// ============================================================================================ the checks
void TestArm(int build, const char* label)
{
	M::Reset();
	ProxyExe::Test::DropSymbol(-1);
	char name[200];
	const bool laid = Lay(build);
	_snprintf_s(name, sizeof(name), _TRUNCATE, "arm: %s's layout laid", label);
	Check(laid, name);
	if (!laid) return;
	const size_t before = LineCount();
	const bool on = M::Arm((size_t)g_base);
	_snprintf_s(name, sizeof(name), _TRUNCATE, "arm: on for %s, one line naming the build", label);
	Check(on && LineCount() == before + 1 && Has(LastLine(), "music state: on: ") && Has(LastLine(), label), name, LastLine());
	const bool again = M::Arm((size_t)g_base);
	_snprintf_s(name, sizeof(name), _TRUNCATE, "arm: a second Arm on %s logs nothing and stays on", label);
	Check(again && LineCount() == before + 1, name, LastLine());
}

void TestLines(int build)
{
	TestArm(build, VpExeBuildLabel(build));
	unsigned t = 1000;
	size_t n = 0;
	std::string l = TickLine(t, &n);
	Check(n == 1 && Has(l, "music state (first): no playlist block (not in a game)") && Has(l, "poll gate 0") &&
	          Has(l, "App gate 0") && Has(l, "leader-screen player -1") && Has(l, "GetAtWarCount(false): no call yet"),
	      "lines: the first line outside a game: no block, gates 0, no leader screen, no call yet", l);

	SetBlock(build, g_block);
	SetWar(build, 0);
	l = TickLine(t + M::kCheckMs - 1, &n);
	Check(n == 0, "lines: a read inside kCheckMs after the previous one logs nothing", l);
	t += M::kCheckMs;
	l = TickLine(t, &n);
	Check(n == 1 && Has(l, "music state (change): at-war byte 0 (previous poll 0), list in use peace") &&
	          Has(l, "list players peace 0 war 0") && !Has(l, "layout unexpected"),
	      "lines: into a game at peace: one change line, the peace list", l);

	for (int i = 0; i < 3; ++i) M::NoteAtWarCount(false, 0, t + 100 * i);
	M::NoteAtWarCount(true, 2, t + 400);
	t += M::kCheckMs;
	l = TickLine(t, &n);
	Check(n == 0, "lines: answers noted at peace with nothing else changed log nothing", l);

	SetWar(build, 1);
	M::NoteAtWarCount(false, 1, t + 50);
	M::NoteAtWarCount(false, 1, t + 200);
	t += 1000;
	l = TickLine(t, &n);
	Check(n == 1 && Has(l, "music state (change): at-war byte 1 (previous poll 0), list in use war") &&
	          Has(l, "GetAtWarCount(false): last answer 1, 5 calls since the previous line, the last 0.8 s ago"),
	      "lines: war: one change line with the at-war byte, the war list and the answers (true not counted)", l);
	const M::WarCount w = M::ReadWarCount();
	Check(w.calls == 5 && w.callsMinors == 1 && w.last == 1, "lines: the counters: 5 calls with false, 1 with true, last 1");

	PutF(Music(build) + M::kOffPoll, 0.25f);
	PutF(Music(build) + M::kOffWait, 12.0f);
	Music(build)[M::kOffFlags + 1] = 1;
	Music(build)[M::kOffFlags + 6] = 1;
	t += M::kCheckMs;
	l = TickLine(t, &n);
	Check(n == 0, "lines: timers and flags alone log nothing", l);

	const unsigned lineAt = t - M::kCheckMs;
	l = TickLine(lineAt + M::kLineMs - M::kCheckMs, &n);
	Check(n == 0, "lines: no minute line before 60 s", l);
	l = TickLine(lineAt + M::kLineMs, &n);
	Check(n == 1 && Has(l, "music state (minute): at-war byte 1") && Has(l, "0 calls since the previous line") &&
	          Has(l, "poll timer 0.25 s, wait 12.00 s, flags +0x40..+0x48 [00 01 00 00 00 00 01 00 00]"),
	      "lines: the minute line after 60 s with the timers, the flags and 0 calls", l);
	t = lineAt + M::kLineMs;

	// fork #83's candidate: the poll gate left set; the EXE then asks nothing and the list stays where it was
	SetWar(build, 0);
	Music(build)[M::kOffGate] = 1;
	t += M::kCheckMs;
	l = TickLine(t, &n);
	Check(n == 1 && Has(l, "music state (change): at-war byte 0") && Has(l, "poll gate 1"),
	      "lines: the poll gate set: a change line with \"poll gate 1\"", l);
	l = TickLine(t + M::kLineMs, &n);
	Check(n == 1 && Has(l, "music state (minute)") && Has(l, "poll gate 1") &&
	          Has(l, "last answer 1, 0 calls since the previous line"),
	      "lines: the gate still set a minute later: 0 calls since the previous line (the poll stopped)", l);
	t += M::kLineMs;
	Music(build)[M::kOffGate] = 0;

	Put32(Music(build) + M::kOffLeader, 1);
	t += M::kCheckMs;
	l = TickLine(t, &n);
	Check(n == 1 && Has(l, "leader-screen player 1"), "lines: a leader screen: a change line with the player", l);
	Put32(Music(build) + M::kOffLeader, (DWORD)-1);
	t += M::kCheckMs;
	l = TickLine(t, &n);
	Check(n == 1 && Has(l, "leader-screen player -1"), "lines: the leader screen closed: a change line", l);

	g_app[M::kAppGate] = 1;
	t += M::kCheckMs;
	l = TickLine(t, &n);
	Check(n == 1 && Has(l, "App gate 1"), "lines: the App's gate set: a change line with \"App gate 1\"", l);
	g_app[M::kAppGate] = 0;
	Put32(AppSlot(build), 0);
	t += M::kCheckMs;
	l = TickLine(t, &n);
	Check(n == 1 && Has(l, "App gate -1"), "lines: no App: \"App gate -1\"", l);
	Put32(AppSlot(build), (DWORD)(uintptr_t)g_app);
	t += M::kCheckMs;
	TickLine(t);

	g_block[M::kBlkWar + M::kListWarFlag] = 0;
	t += M::kCheckMs;
	l = TickLine(t, &n);
	Check(n == 1 && Has(l, "layout unexpected"), "lines: the war list's flag not 1: \"layout unexpected\"", l);
	g_block[M::kBlkWar + M::kListWarFlag] = 1;
	t += M::kCheckMs;
	TickLine(t);

	// the block on a page that cannot be read, then released: "not readable", never a fault
	unsigned char* page = static_cast<unsigned char*>(VirtualAlloc(NULL, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
	DWORD old = 0;
	const bool noAccess = page && VirtualProtect(page, 0x1000, PAGE_NOACCESS, &old);
	Check(noAccess, "lines: a no-access page made");
	if (noAccess)
	{
		SetBlock(build, page);
		t += M::kCheckMs;
		l = TickLine(t, &n);
		Check(n == 1 && Has(l, "music state (change): the music object or its playlist block is not readable"),
		      "lines: the block on a no-access page: \"not readable\" (no fault)", l);
		VirtualFree(page, 0, MEM_RELEASE);
		t += M::kCheckMs;
		l = TickLine(t, &n);
		Check(n == 0, "lines: the block released: still \"not readable\", no new line", l);
		l = TickLine(t + M::kLineMs, &n);
		Check(n == 0, "lines: no minute line while not readable", l);
		t += M::kLineMs;
	}
	SetBlock(build, g_block);
	t += M::kCheckMs;
	l = TickLine(t, &n);
	Check(n == 1 && Has(l, "music state (change): at-war byte 0") && Has(l, "list in use peace"),
	      "lines: the block back: a change line", l);

	// GetTickCount's wrap: the minute counts on
	M::Reset();
	Lay(build);
	M::Arm((size_t)g_base);
	SetBlock(build, g_block);
	SetWar(build, 0);
	const unsigned wrapAt = 0xFFFFFFFFu - 1000u;
	TickLine(wrapAt);
	l = TickLine(wrapAt + M::kLineMs - M::kCheckMs, &n);
	Check(n == 0, "lines: across the wrap: no minute line before 60 s", l);
	l = TickLine(wrapAt + M::kLineMs, &n);
	Check(n == 1 && Has(l, "music state (minute)"), "lines: across the wrap: the minute line at 60 s", l);
}

void TestRefusals()
{
	// an unknown build
	M::Reset();
	ProxyExe::Test::DropSymbol(-1);
	memset(g_base, 0, 0x1000);
	VpExeFakeHeader(g_base, kVpExeBuildUnknown);
	size_t before = LineCount();
	bool on = M::Arm((size_t)g_base);
	Check(!on && LineCount() == before + 1 && Has(LastLine(), "music state: off: not an EXE build the patch knows"),
	      "refuse: an unknown build: one off line", LastLine());
	before = LineCount();
	M::Tick(5000);
	M::Tick(5000 + M::kLineMs);
	Check(LineCount() == before, "refuse: after the off line Tick logs nothing", LastLine());

	static const int kSyms[2] = {VPX_pxa_audio_system, VPX_cam_app};
	static const char* const kNames[2] = {"symbol pxa_audio_system is not carried", "symbol cam_app is not carried"};
	for (int i = 0; i < 2; ++i)
	{
		M::Reset();
		Lay(kVpExeBuild26577625);
		ProxyExe::Test::DropSymbol(kSyms[i]);
		before = LineCount();
		on = M::Arm((size_t)g_base);
		char name[200];
		_snprintf_s(name, sizeof(name), _TRUNCATE, "refuse: %s: one off line, no line from Tick", kNames[i]);
		M::Tick(5000);
		Check(!on && LineCount() == before + 1 && Has(LastLine(), "music state: off: ") && Has(LastLine(), kNames[i]), name,
		      LastLine());
		ProxyExe::Test::DropSymbol(-1);
	}

	// the product's binding on this program's own image (no EXE build): off, once
	M::Reset();
	before = LineCount();
	M::OnUpdate();
	M::OnUpdate();
	Check(LineCount() == before + 1 && Has(LastLine(), "music state: off: not an EXE build the patch knows"),
	      "refuse: OnUpdate on this test program's image: one off line for two calls", LastLine());
}

void TestFormat()
{
	M::Sample s;
	M::ReadAt(0, 0, &s);
	Check(s.status == M::kUnreadable && s.atWar == -1 && s.appGate == -1, "format: ReadAt(0) is not readable, nothing read");
	M::WarCount w;
	w.calls = 0;
	w.callsMinors = 0;
	w.last = -1;
	w.lastMs = 0;
	char line[700];
	M::FormatLine(line, sizeof(line), "first", s, w, 0, 0);
	Check(Has(line, "music state (first): the music object or its playlist block is not readable; GetAtWarCount(false): "
	                "no call yet"),
	      "format: the not-readable line with no call yet", line);
	char tiny[8];
	M::FormatLine(tiny, sizeof(tiny), "first", s, w, 0, 0);
	Check(strlen(tiny) == 7, "format: a short buffer is cut and terminated");
}

// ============================================================================================ WarSongsOnly (ticket 5548)
// The FAudioManager (its script map, object slots and script objects) and a playlist block, laid as exe-audio.md 15.8.1
// and 15.8.2 describe them, in static memory of this 32-bit program. A list entry's script names a sound by its handle;
// two scripts of one sound hold the same handle (a song of both lists: one SONG_<tag>_PEACE_n and one SONG_<tag>_WAR_m
// script, two ids, one sound).
const unsigned kScripts = 240, kSlotsN = 3, kPerSlot = 100;
unsigned char g_mgr[M::kMgrBytes];
unsigned char g_head[M::kNodeBytes];
unsigned char g_nodes[kScripts][M::kNodeBytes];
unsigned char g_slotv[kSlotsN * M::kSlotBytes];
DWORD g_slotArr[kSlotsN][kPerSlot];
unsigned char g_scripts[kScripts][0x40];
unsigned char g_pvec[100 * 8], g_wvec[100 * 8];
unsigned char g_wblock[M::kBlkBytes];
unsigned g_nScripts = 0;
unsigned g_scriptId[kScripts], g_order[kScripts];
unsigned g_warScript[100], g_peaceScript[100];   // the script index of each list entry
unsigned g_expect[100], g_nExpect = 0;          // the war-only entries' ids in their order
unsigned char g_keepAt[100];                    // 1 where the war entry is war-only
unsigned g_nWar = 0, g_nPeace = 0;
unsigned char g_noScript[kScripts];             // 1: the script is not in the map (ticket 5716)
// copies taken after the lay, for "nothing written" checks
unsigned char g_pvecSaved[sizeof(g_pvec)], g_wvecSaved[sizeof(g_wvec)], g_blockSaved[M::kBlkBytes];

DWORD A(const void* p) { return (DWORD)(uintptr_t)p; }
unsigned Get32(const unsigned char* p)
{
	unsigned v;
	memcpy(&v, p, 4);
	return v;
}
unsigned IdOf(unsigned k) { return 2654435761u * (k + 1); }   // distinct for every k used here
unsigned HandleOf(unsigned k) { return ((k % kSlotsN) << 16) | (k / kSlotsN); }
unsigned char* WarList() { return g_wblock + M::kBlkWar; }
unsigned char* PeaceList() { return g_wblock + M::kBlkPeace; }
unsigned char* MgrSlot(int build) { return g_base + (VpExeVa(build, VPX_pxa_audio_manager) - VPEXE_IMAGE_BASE); }

unsigned AddScript(unsigned sound)
{
	const unsigned k = g_nScripts++;
	unsigned char* s = g_scripts[k];
	memset(s, 0, sizeof(g_scripts[k]));
	g_scriptId[k] = IdOf(k);
	Put32(s + M::kScriptId, g_scriptId[k]);
	Put32(s + M::kScriptSound, sound);
	const unsigned slot = k % kSlotsN, index = k / kSlotsN;
	g_slotArr[slot][index] = A(s);
	if (Get32(g_slotv + slot * M::kSlotBytes + M::kSlotCount) < index + 1)
		Put32(g_slotv + slot * M::kSlotBytes + M::kSlotCount, index + 1);
	return k;
}

DWORD BuildTree(int lo, int hi, DWORD parent)
{
	if (lo > hi) return A(g_head);
	const int mid = (lo + hi) / 2;
	unsigned char* n = g_nodes[g_order[mid]];
	memset(n, 0, M::kNodeBytes);
	Put32(n + 4, parent);
	Put32(n + M::kNodeKey, g_scriptId[g_order[mid]]);
	Put32(n + M::kNodeValue, HandleOf(g_order[mid]));
	Put32(n + M::kNodeLeft, BuildTree(lo, mid - 1, A(n)));
	Put32(n + M::kNodeRight, BuildTree(mid + 1, hi, A(n)));
	return A(n);
}

void PutList(unsigned char* list, unsigned char* vec, const unsigned* script, unsigned n, int player, unsigned char flag)
{
	memset(list, 0, 0x38);
	for (unsigned i = 0; i < n; ++i)
	{
		Put32(vec + i * 8, (DWORD)player);
		Put32(vec + i * 8 + M::kEntryId, g_scriptId[script[i]]);
	}
	Put32(list + M::kListBegin, A(vec));
	Put32(list + M::kListEnd, A(vec) + n * 8);
	Put32(list + M::kListCap, A(vec) + 100 * 8);
	Put32(list + M::kListIndex, (DWORD)-1);
	Put32(list + M::kListCount, n);
	memset(list + 0x18, 0x5A, 0x18);   // the random generator's state: must stay as it is
	Put32(list + M::kListPlayer, (DWORD)player);
	list[M::kListWarFlag] = flag;
	list[M::kListWarFlag + 1] = 0xA7;  // the three bytes after the flag hold other data (15.1)
	list[M::kListWarFlag + 2] = 0x03;
}

void SaveWorld()
{
	memcpy(g_pvecSaved, g_pvec, sizeof(g_pvec));
	memcpy(g_wvecSaved, g_wvec, sizeof(g_wvec));
	memcpy(g_blockSaved, g_wblock, sizeof(g_wblock));
}
bool Unchanged()
{
	return !memcmp(g_pvecSaved, g_pvec, sizeof(g_pvec)) && !memcmp(g_wvecSaved, g_wvec, sizeof(g_wvec)) &&
	       !memcmp(g_blockSaved, g_wblock, sizeof(g_wblock));
}

// The script map: every script but the g_noScript ones, by id (a balanced tree).
void LayMap()
{
	unsigned n = 0;
	for (unsigned i = 0; i < g_nScripts; ++i)
		if (!g_noScript[i]) g_order[n++] = i;
	for (unsigned i = 1; i < n; ++i)   // by id
		for (unsigned j = i; j > 0 && g_scriptId[g_order[j - 1]] > g_scriptId[g_order[j]]; --j)
		{
			const unsigned t = g_order[j];
			g_order[j] = g_order[j - 1];
			g_order[j - 1] = t;
		}
	memset(g_head, 0, sizeof(g_head));
	g_head[M::kNodeIsNil] = 1;
	Put32(g_head + 4, BuildTree(0, (int)n - 1, A(g_head)));
	Put32(g_head + M::kNodeLeft, n ? A(g_nodes[g_order[0]]) : A(g_head));
	Put32(g_head + M::kNodeRight, n ? A(g_nodes[g_order[n - 1]]) : A(g_head));
	Put32(g_mgr + M::kMgrScriptMap + M::kMapHead, A(g_head));
	Put32(g_mgr + M::kMgrScriptMap + M::kMapSize, n);
}

// A civilization's two lists: the war list warOnly + shared songs, the peace list peaceOnly + the same shared songs, the
// shared ones scattered through both (a stride pattern), as the fill's shuffle leaves them. Player 3.
void LayWorld(unsigned warOnly, unsigned shared, unsigned peaceOnly)
{
	memset(g_mgr, 0, sizeof(g_mgr));
	memset(g_slotv, 0, sizeof(g_slotv));
	memset(g_slotArr, 0, sizeof(g_slotArr));
	memset(g_pvec, 0xEE, sizeof(g_pvec));
	memset(g_wvec, 0xEE, sizeof(g_wvec));
	memset(g_wblock, 0, sizeof(g_wblock));
	memset(g_noScript, 0, sizeof(g_noScript));
	g_nScripts = 0;
	g_nWar = warOnly + shared;
	g_nPeace = peaceOnly + shared;
	g_nExpect = 0;
	unsigned w = 0, s = 0, p = 0, se = 0;
	unsigned sharedSound[100];
	for (unsigned i = 0; i < shared; ++i) sharedSound[i] = 0x20000 + i;
	for (unsigned i = 0; i < g_nPeace; ++i)   // stride 29 (no list size here is a multiple of 29)
		g_peaceScript[i] = ((i * 29) % g_nPeace) < shared ? AddScript(sharedSound[se++]) : AddScript(0x10000 + p++);
	for (unsigned i = 0; i < g_nWar; ++i)     // stride 17
	{
		const bool sh = ((i * 17) % g_nWar) < shared;
		g_warScript[i] = sh ? AddScript(sharedSound[s++]) : AddScript(0x30000 + w++);
		g_keepAt[i] = sh ? 0 : 1;
		if (!sh) g_expect[g_nExpect++] = g_scriptId[g_warScript[i]];
	}
	LayMap();
	Put32(g_mgr + M::kMgrSlots, A(g_slotv));
	Put32(g_mgr + M::kMgrSlots + 4, A(g_slotv) + kSlotsN * M::kSlotBytes);
	for (unsigned i = 0; i < kSlotsN; ++i) Put32(g_slotv + i * M::kSlotBytes + M::kSlotArray, A(g_slotArr[i]));
	PutList(PeaceList(), g_pvec, g_peaceScript, g_nPeace, 3, 0);
	PutList(WarList(), g_wvec, g_warScript, g_nWar, 3, 1);
	g_wblock[M::kBlkAtWar] = 0;
	SaveWorld();
}

// The war list holds exactly the war-only entries, in their order, with the list's fields as 15.8.3 says.
bool WarListIsFiltered(unsigned* gotSize)
{
	const unsigned begin = Get32(WarList() + M::kListBegin), end = Get32(WarList() + M::kListEnd);
	const unsigned n = (end - begin) / 8;
	if (gotSize) *gotSize = n;
	if (begin != A(g_wvec) || n != g_nExpect || Get32(WarList() + M::kListCount) != n ||
	    Get32(WarList() + M::kListCap) != A(g_wvec) + 800)
		return false;
	for (unsigned i = 0; i < n; ++i)
		if (Get32(g_wvec + i * 8) != 3 || Get32(g_wvec + i * 8 + 4) != g_expect[i]) return false;
	// the peace list, the block's other bytes and the war list's random state and player untouched
	return !memcmp(g_pvecSaved, g_pvec, sizeof(g_pvec)) && !memcmp(g_blockSaved, g_wblock, M::kBlkWar) &&
	       !memcmp(g_blockSaved + M::kBlkWar + 0x18, WarList() + 0x18, 0x38 - 0x18) &&
	       !memcmp(g_blockSaved + M::kBlkWar + 0x38, g_wblock + M::kBlkWar + 0x38, M::kBlkBytes - M::kBlkWar - 0x38);
}

std::string Line(const M::FilterReport& r)
{
	char line[400];
	M::FormatFilterLine(line, sizeof(line), r);
	return line;
}

void TestFilter()
{
	// Indonesia (15.7): 44 war songs, 18 of them shared with the 44 peace songs -> 26
	LayWorld(26, 18, 26);
	M::FilterReport r;
	M::FilterBlock(A(g_wblock), A(g_mgr), &r);
	unsigned n = 0;
	Check(r.result == M::kFilterWrote && r.before == 44 && r.after == 26 && r.shared == 18 && r.peaceSongs == 44 && r.player == 3,
	      "filter: Indonesia's lists: wrote, 44 -> 26 songs, 18 shared, player 3", Line(r));
	Check(WarListIsFiltered(&n), "filter: the war vector holds the 26 war-only entries in their order (begin, capacity, random "
	      "state, peace list and block untouched; end and count 26)");
	Check(Get32(WarList() + M::kListIndex) == 0xFFFFFFFFu, "filter: the index -1 (after the fill) stays -1");
	Check(Has(Line(r), "player 3's war list: 44 -> 26 songs (dropped the 18 whose sound the peace list of 44 songs also plays)"),
	      "filter: the line names the player and the songs before and after", Line(r));
	SaveWorld();
	M::FilterBlock(A(g_wblock), A(g_mgr), &r);
	Check(r.result == M::kFilterNothingShared && r.before == 26 && Unchanged(),
	      "filter: a second run on the filtered list: nothing shared, nothing written (idempotent)", Line(r));

	// the index (15.8.3): the count of kept entries before it; past the end: kept - 1
	struct IndexCase
	{
		int index;
		const char* name;
	} cases[] = {{0, "0"}, {5, "5"}, {20, "20"}, {43, "43 (the last)"}, {44, "44 (past the end)"}, {90, "90"}};
	for (size_t c = 0; c < sizeof(cases) / sizeof(cases[0]); ++c)
	{
		LayWorld(26, 18, 26);
		Put32(WarList() + M::kListIndex, (DWORD)cases[c].index);
		SaveWorld();
		unsigned before = 0;
		for (int i = 0; i < cases[c].index && i < 44; ++i) before += g_keepAt[i];
		const unsigned expect = before >= 26 ? 25 : before;
		M::FilterBlock(A(g_wblock), A(g_mgr), &r);
		char name[200];
		_snprintf_s(name, sizeof(name), _TRUNCATE, "filter: index %s -> %u (kept entries before it, at most kept - 1)",
		            cases[c].name, expect);
		Check(r.result == M::kFilterWrote && Get32(WarList() + M::kListIndex) == expect, name, Line(r));
	}

	// nothing shared; exactly kMinKept kept; one fewer
	LayWorld(30, 0, 30);
	M::FilterBlock(A(g_wblock), A(g_mgr), &r);
	Check(r.result == M::kFilterNothingShared && r.shared == 0 && Unchanged() &&
	          Has(Line(r), "player 3's war list: 30 songs, none shared with the peace list of 30 songs: nothing to drop"),
	      "filter: no song shared: nothing written, its line", Line(r));
	LayWorld(4, 21, 5);
	M::FilterBlock(A(g_wblock), A(g_mgr), &r);
	Check(r.result == M::kFilterWrote && r.after == 4 && WarListIsFiltered(NULL), "filter: exactly 4 war-only songs: filtered to 4",
	      Line(r));
	LayWorld(3, 22, 5);
	M::FilterBlock(A(g_wblock), A(g_mgr), &r);
	Check(r.result == M::kFilterTooFew && r.after == 25 && Unchanged() &&
	          Has(Line(r), "player 3's war list kept: 25 songs, 22 shared with the peace list of 27; fewer than 4 would be left"),
	      "filter (guard): 3 war-only songs: the list kept, nothing written, its line", Line(r));
	LayWorld(10, 0, 0);
	M::FilterBlock(A(g_wblock), A(g_mgr), &r);
	Check(r.result == M::kFilterNothingShared && Unchanged(), "filter: an empty peace list: nothing written", Line(r));
}

// One layout guard: the world laid, `spoil` applied, FilterBlock must report kFilterLayout with `needle` and write nothing.
void GuardCase(void (*spoil)(), const char* needle, const char* name)
{
	LayWorld(26, 18, 26);
	spoil();
	SaveWorld();
	M::FilterReport r;
	M::FilterBlock(A(g_wblock), A(g_mgr), &r);
	Check(r.result == M::kFilterLayout && Has(r.why, needle) && Unchanged() && Has(Line(r), "war songs only: off for this session: "),
	      name, Line(r));
}
void SpoilScriptId() { Put32(g_scripts[g_warScript[7]] + M::kScriptId, 12345u); }
void SpoilPeaceScriptId() { Put32(g_scripts[g_peaceScript[2]] + M::kScriptId, 12345u); }
void SpoilSlot()
{
	// the node of war entry 9's script: a handle whose slot is past the three
	Put32(g_nodes[g_warScript[9]] + M::kNodeValue, (7u << 16) | 1u);
}
void SpoilIndex() { Put32(g_nodes[g_warScript[9]] + M::kNodeValue, (HandleOf(g_warScript[9]) & 0xFFFF0000u) | 99u); }
void SpoilManyMissing(const unsigned* script, unsigned from, unsigned n)   // n ids of a list, from entry `from`, not in the map
{
	for (unsigned i = 0; i < n; ++i) g_noScript[script[from + i]] = 1;
	LayMap();
}
void SpoilWarMissing() { SpoilManyMissing(g_warScript, 11, 12); }         // 12 of 44: more than 1 in 4
void SpoilPeaceMissing() { SpoilManyMissing(g_peaceScript, 5, 12); }
void SpoilEveryPeaceMissing() { SpoilManyMissing(g_peaceScript, 0, 44); }
void SpoilEmptyMap()
{
	memset(g_noScript, 1, sizeof(g_noScript));
	LayMap();
}
void SpoilKeys()   // every node's key one off: not the registry's ids
{
	for (unsigned i = 0; i < g_nScripts; ++i) Put32(g_nodes[i] + M::kNodeKey, Get32(g_nodes[i] + M::kNodeKey) + 1);
}
void SpoilWalk() { Put32(g_mgr + M::kMgrScriptMap + M::kMapSize, 2); }
void SpoilFlag() { WarList()[M::kListWarFlag] = 0; }
void SpoilPeaceFlag() { PeaceList()[M::kListWarFlag] = 1; }
void SpoilVector() { Put32(WarList() + M::kListEnd, A(g_wvec) + 44 * 8 + 4); }
void SpoilHuge() { Put32(WarList() + M::kListEnd, A(g_wvec) + 401 * 8); }
void SpoilSlots() { Put32(g_mgr + M::kMgrSlots + 4, A(g_slotv) + kSlotsN * M::kSlotBytes + 8); }
unsigned char* g_noAccess = NULL;
void SpoilNode()
{
	// the root's left child on a page that cannot be read
	unsigned char* root = reinterpret_cast<unsigned char*>((uintptr_t)Get32(g_head + 4));
	Put32(root + M::kNodeLeft, A(g_noAccess));
}
void SpoilScriptObject() { g_slotArr[g_warScript[4] % kSlotsN][g_warScript[4] / kSlotsN] = A(g_noAccess); }
void SpoilSlotMemory()
{
	Put32(g_mgr + M::kMgrSlots, A(g_noAccess));
	Put32(g_mgr + M::kMgrSlots + 4, A(g_noAccess) + kSlotsN * M::kSlotBytes);
}
void SpoilMap() { Put32(g_mgr + M::kMgrScriptMap + M::kMapHead, A(g_noAccess)); }

void TestGuards()
{
	g_noAccess = static_cast<unsigned char*>(VirtualAlloc(NULL, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
	DWORD old = 0;
	const bool made = g_noAccess && VirtualProtect(g_noAccess, 0x1000, PAGE_NOACCESS, &old);
	Check(made, "guards: a no-access page made");
	if (!made) return;
	GuardCase(SpoilScriptId, "the war list's entry 7: its script's +0x30 is not its id",
	          "guard: a war script's +0x30 not its id: off, nothing written");
	GuardCase(SpoilPeaceScriptId, "the peace list's entry 2: its script's +0x30 is not its id",
	          "guard: a peace script's +0x30 not its id: off, nothing written");
	GuardCase(SpoilSlot, "the war list's entry 9: its script handle is outside the object slots (slot 7 of 3)",
	          "guard: a handle outside the object slots: off, nothing written");
	GuardCase(SpoilIndex, "the war list's entry 9: its script handle is outside its slot's range (index 99 of",
	          "guard: a handle outside its slot's range: off, nothing written");
	GuardCase(SpoilWarMissing, "the war list's entry 11: its script id is not in the registry's script map, nor are 11 others of "
	          "the list's 44 (more than 1 in 4: no numbering gap)",
	          "guard: 12 of 44 war ids not in the script map: off, nothing written");
	GuardCase(SpoilPeaceMissing, "the peace list's entry 5: its script id is not in the registry's script map, nor are 11 others",
	          "guard: 12 of 44 peace ids not in the script map: off, nothing written");
	GuardCase(SpoilEveryPeaceMissing, "the peace list's entry 0: its script id is not in the registry's script map, nor are 43 others",
	          "guard: no peace id in the script map: off, nothing written");
	GuardCase(SpoilEmptyMap, "the peace list's entry 0: its script id is not in the registry's script map, nor are 43 others",
	          "guard: an empty script map: off, nothing written");
	GuardCase(SpoilKeys, "the peace list's entry 0: its script id is not in the registry's script map, nor are 43 others",
	          "guard: a map whose keys are not the scripts' ids: off, nothing written");
	GuardCase(SpoilSlotMemory, "the peace list's entry 0: its object slot is not readable",
	          "guard: the object slots on a no-access page: off, no fault");
	GuardCase(SpoilWalk, "the script map walk is longer than the map's size (2)",
	          "guard: a map walk longer than the map's size: off, nothing written");
	GuardCase(SpoilFlag, "the lists' flags are not peace 0 and war 1 (0, 0)", "guard: the war list's flag 0: off, nothing written");
	GuardCase(SpoilPeaceFlag, "the lists' flags are not peace 0 and war 1 (1, 1)",
	          "guard: the peace list's flag 1: off, nothing written");
	GuardCase(SpoilVector, "a list's vector is not whole 8-byte entries", "guard: a vector of 44.5 entries: off, nothing written");
	GuardCase(SpoilHuge, "of at most 400 songs", "guard: a vector of 401 entries: off, nothing written");
	GuardCase(SpoilSlots, "the object slots are not whole 0x60-byte slots", "guard: a slot vector of 3 slots and 8 bytes: off");
	GuardCase(SpoilNode, "a node of the script map is not readable", "guard: a map node on a no-access page: off, no fault");
	GuardCase(SpoilScriptObject, "the war list's entry 4: its script object is not readable",
	          "guard: a script object on a no-access page: off, no fault");
	GuardCase(SpoilMap, "the script map's head node is not readable", "guard: the map's head on a no-access page: off, no fault");

	// a manager on a no-access page; a block on a no-access page; a war vector that cannot be written
	LayWorld(26, 18, 26);
	M::FilterReport r;
	M::FilterBlock(A(g_wblock), A(g_noAccess), &r);
	Check(r.result == M::kFilterLayout && Has(r.why, "the FAudioManager's script map or object slots are not readable") && Unchanged(),
	      "guard: the manager on a no-access page: off, no fault, nothing written", Line(r));
	M::FilterBlock(A(g_noAccess), A(g_mgr), &r);
	Check(r.result == M::kFilterUnreadable && Has(Line(r), "war list left alone: the playlist block is not readable"),
	      "guard: the block on a no-access page: left alone, no fault", Line(r));
	unsigned char* ro = static_cast<unsigned char*>(VirtualAlloc(NULL, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
	if (ro)
	{
		memcpy(ro, g_wvec, 44 * 8);
		Put32(WarList() + M::kListBegin, A(ro));
		Put32(WarList() + M::kListEnd, A(ro) + 44 * 8);
		Put32(WarList() + M::kListCap, A(ro) + 100 * 8);
		const bool prot = VirtualProtect(ro, 0x1000, PAGE_READONLY, &old) != 0;
		unsigned char roSaved[44 * 8];
		memcpy(roSaved, ro, sizeof(roSaved));
		SaveWorld();
		M::FilterBlock(A(g_wblock), A(g_mgr), &r);
		Check(prot && r.result == M::kFilterUnreadable && Has(r.why, "the war list is not writable") && Unchanged() &&
		          !memcmp(roSaved, ro, sizeof(roSaved)),
		      "guard: a read-only war vector: left alone, nothing written, no fault", Line(r));
		VirtualFree(ro, 0, MEM_RELEASE);
	}
	M::FilterBlock(0, 0, &r);
	Check(r.result == M::kFilterUnreadable && r.player == -1, "guard: FilterBlock(0, 0): left alone, no fault", Line(r));
}

// Ticket 5716: ids with no script. The fill makes an entry for every number up to the soundtrack's highest, so a number the
// soundtrack leaves out is an id that is not in the map. Made-up soundtracks of 47 peace and 47 war numbers, 23 songs of
// both lists.
void NoScript(unsigned script)
{
	g_noScript[script] = 1;
	LayMap();
	// what must be left of the war list: every song but those whose sound a peace entry with a script plays
	g_nExpect = 0;
	for (unsigned i = 0; i < g_nWar; ++i)
	{
		bool shared = false;
		for (unsigned j = 0; j < g_nPeace && !g_noScript[g_warScript[i]]; ++j)
			shared = shared || (!g_noScript[g_peaceScript[j]] && Get32(g_scripts[g_peaceScript[j]] + M::kScriptSound) ==
			                                                         Get32(g_scripts[g_warScript[i]] + M::kScriptSound));
		g_keepAt[i] = shared ? 0 : 1;
		if (!shared) g_expect[g_nExpect++] = g_scriptId[g_warScript[i]];
	}
	SaveWorld();
}
// The nth (from 0) entry of the list that is one list's only (sound below 0x20000 or from 0x30000), or of both (0x2....).
unsigned NthEntry(const unsigned* script, unsigned n, bool ofBoth)
{
	for (unsigned i = 0;; ++i)
		if ((Get32(g_scripts[script[i]] + M::kScriptSound) >> 16 == 2) == ofBoth && n-- == 0) return i;
}

void TestNoScript()
{
	const char* const kNone = "entries with no script";
	M::FilterReport r;
	LayWorld(24, 23, 24);
	M::FilterBlock(A(g_wblock), A(g_mgr), &r);
	Check(r.result == M::kFilterWrote && r.before == 47 && r.after == 24 && r.shared == 23 && r.peaceSongs == 47 &&
	          !r.peaceNoScript && !r.warNoScript && WarListIsFiltered(NULL) && !Has(Line(r), kNone),
	      "no script: a soundtrack with all 47 peace scripts: 47 -> 24 songs, no word of missing scripts", Line(r));

	// the 46-script soundtrack, the missing one at any place of the shuffled list
	const unsigned places[] = {0, 7, 12, 23};
	for (size_t c = 0; c < sizeof(places) / sizeof(places[0]); ++c)
	{
		LayWorld(24, 23, 24);
		const unsigned at = NthEntry(g_peaceScript, places[c], false);
		NoScript(g_peaceScript[at]);
		M::FilterBlock(A(g_wblock), A(g_mgr), &r);
		char name[200];
		_snprintf_s(name, sizeof(name), _TRUNCATE, "no script: 46 of 47 peace scripts, the missing one at entry %u: filtered, "
		            "47 -> 24 songs, not off", at);
		Check(r.result == M::kFilterWrote && r.before == 47 && r.after == 24 && r.shared == 23 && r.peaceSongs == 47 &&
		          r.peaceNoScript == 1 && r.warNoScript == 0 && WarListIsFiltered(NULL),
		      name, Line(r));
	}
	Check(Has(Line(r), "player 3's war list: 47 -> 24 songs (dropped the 23 whose sound the peace list of 47 songs also plays); "
	                   "entries with no script, which play nothing: peace 1 (left out of the comparison), war 0 (kept)"),
	      "no script: the line counts the entries", Line(r));
	SaveWorld();
	M::FilterBlock(A(g_wblock), A(g_mgr), &r);
	Check(r.result == M::kFilterNothingShared && r.before == 24 && Unchanged() && Has(Line(r), "nothing to drop; entries with no script"),
	      "no script: a second run on the filtered list: nothing written", Line(r));

	// the peace script of a song of both lists missing: peace cannot play it, so it is a war-only song
	LayWorld(24, 23, 24);
	const unsigned both = NthEntry(g_peaceScript, 4, true);
	NoScript(g_peaceScript[both]);
	M::FilterBlock(A(g_wblock), A(g_mgr), &r);
	Check(r.result == M::kFilterWrote && r.after == 25 && r.shared == 22 && r.peaceNoScript == 1 && WarListIsFiltered(NULL),
	      "no script: the peace script of a song of both lists missing: the war list keeps that song (47 -> 25)", Line(r));

	// war entries with no script: kept in their places, also beside a peace entry with none (two missing are not "the same
	// sound"), and a song of both lists whose war script is missing
	LayWorld(24, 23, 24);
	NoScript(g_warScript[NthEntry(g_warScript, 9, false)]);
	NoScript(g_warScript[NthEntry(g_warScript, 2, true)]);
	NoScript(g_peaceScript[NthEntry(g_peaceScript, 3, false)]);
	M::FilterBlock(A(g_wblock), A(g_mgr), &r);
	Check(r.result == M::kFilterWrote && r.after == 25 && r.shared == 22 && r.peaceNoScript == 1 && r.warNoScript == 2 &&
	          WarListIsFiltered(NULL) && Has(Line(r), "peace 1 (left out of the comparison), war 2 (kept)"),
	      "no script: two war entries and a peace entry with no script: the war ones kept, 47 -> 25", Line(r));

	// kMinKept counts songs that play
	LayWorld(5, 21, 5);
	NoScript(g_warScript[NthEntry(g_warScript, 1, false)]);
	M::FilterBlock(A(g_wblock), A(g_mgr), &r);
	Check(r.result == M::kFilterWrote && r.after == 5 && WarListIsFiltered(NULL),
	      "no script: 4 war-only songs and one entry with no script left: filtered", Line(r));
	LayWorld(4, 22, 5);
	NoScript(g_warScript[NthEntry(g_warScript, 1, false)]);
	M::FilterBlock(A(g_wblock), A(g_mgr), &r);
	Check(r.result == M::kFilterTooFew && Unchanged() && Has(Line(r), "fewer than 4 would be left; entries with no script"),
	      "no script (guard): 3 war-only songs and one entry with no script left: the list kept, nothing written", Line(r));

	// the limit, 1 in 4 of a list: 11 of 44 pass (12 of 44 are the guard cases above); 1 of 4 passes, 1 of 3 does not
	LayWorld(26, 18, 26);
	for (unsigned i = 0; i < 11; ++i) NoScript(g_peaceScript[i]);
	for (unsigned i = 0; i < 11; ++i) NoScript(g_warScript[i]);
	M::FilterBlock(A(g_wblock), A(g_mgr), &r);
	Check(r.result == M::kFilterWrote && r.peaceNoScript == 11 && r.warNoScript == 11 && WarListIsFiltered(NULL),
	      "no script: 11 of 44 in each list (the limit): filtered", Line(r));
	LayWorld(10, 2, 2);
	NoScript(g_peaceScript[NthEntry(g_peaceScript, 0, false)]);
	M::FilterBlock(A(g_wblock), A(g_mgr), &r);
	Check(r.result == M::kFilterWrote && r.after == 10 && WarListIsFiltered(NULL), "no script: 1 of 4 peace entries: filtered", Line(r));
	LayWorld(10, 2, 1);
	NoScript(g_peaceScript[NthEntry(g_peaceScript, 0, false)]);
	M::FilterBlock(A(g_wblock), A(g_mgr), &r);
	Check(r.result == M::kFilterLayout && Unchanged() && Has(r.why, "nor are 0 others of the list's 3"),
	      "no script (guard): 1 of 3 peace entries: off, nothing written", Line(r));

	// through the poll: not off for the session, the next game's list filtered too, and the live switch-off puts all back
	const int build = kVpExeBuild26577625;
	M::Reset();
	ProxyExe::Test::DropSymbol(-1);
	Lay(build);
	LayWorld(24, 23, 24);
	NoScript(g_peaceScript[NthEntry(g_peaceScript, 7, false)]);
	SetBlock(build, g_wblock);
	Put32(MgrSlot(build), A(g_mgr));
	M::ArmWarSongs((size_t)g_base, true, NULL);
	size_t before = LineCount();
	int res = M::PollWarSongs();
	M::PollWarSongs();
	Check(res == M::kFilterWrote && LineCount() == before + 1 && !M::ReadWarSongs().sessionOff && WarListIsFiltered(NULL) &&
	          Has(LastLine(), "47 -> 24 songs"),
	      "no script: the poll filters a 46-script soundtrack's game, one line, the extra stays on", LastLine());
	M::SetWarSongsLive(false);
	const int took = M::TakeWarSongsLive((size_t)g_base);
	Check(took == M::kLiveOff && Get32(WarList() + M::kListCount) == 47 && Has(LastLine(), "24 -> 47 songs"),
	      "no script: switched off live: the 23 dropped songs back", LastLine());
	M::SetWarSongsLive(true);
	M::TakeWarSongsLive((size_t)g_base);
	LayWorld(26, 18, 26);   // the next game: a soundtrack with no gap
	res = M::PollWarSongs();
	Check(res == M::kFilterWrote && WarListIsFiltered(NULL) && M::ReadWarSongs().wrote == 2,
	      "no script: the next game's list (no gap) filtered as before", LastLine());
	M::Reset();
}

// The binding and the poll on the fake image: the music object at pxa_audio_system + 0x18, the manager pointer at
// pxa_audio_manager.
void TestWarSongsPoll(int build)
{
	const char* label = VpExeBuildLabel(build);
	char name[240];
	// key off: one line, no write
	M::Reset();
	ProxyExe::Test::DropSymbol(-1);
	Lay(build);
	LayWorld(26, 18, 26);
	SetBlock(build, g_wblock);
	Put32(MgrSlot(build), A(g_mgr));
	size_t before = LineCount();
	const bool offOn = M::ArmWarSongs((size_t)g_base, false,
	                                  "WarSongsOnly: off: EnableVisualAdditions = 0 (default) switches off every visual addition");
	Check(!offOn && LineCount() == before + 1 && Has(LastLine(), "war songs only: off: WarSongsOnly: off: EnableVisualAdditions = 0"),
	      "poll: key off: one off line naming the switch", LastLine());
	before = LineCount();
	const int rOff = M::PollWarSongs();
	M::PollWarSongs();
	Check(rOff == M::kFilterNone && LineCount() == before && Unchanged() && M::ReadWarSongs().polls == 0,
	      "poll: key off: no read, no write, no line (the war vector as the fill left it)");

	// key on
	M::Reset();
	Lay(build);
	LayWorld(26, 18, 26);
	SetBlock(build, g_wblock);
	Put32(MgrSlot(build), A(g_mgr));
	before = LineCount();
	const bool on = M::ArmWarSongs((size_t)g_base, true, NULL);
	_snprintf_s(name, sizeof(name), _TRUNCATE, "poll: key on, %s: one on line naming the build; a second Arm logs nothing", label);
	Check(on && M::ArmWarSongs((size_t)g_base, true, NULL) && LineCount() == before + 1 &&
	          Has(LastLine(), "war songs only: on: ") && Has(LastLine(), label),
	      name, LastLine());
	before = LineCount();
	int res = M::PollWarSongs();
	Check(res == M::kFilterWrote && LineCount() == before + 1 && Has(LastLine(), "player 3's war list: 44 -> 26 songs") &&
	          WarListIsFiltered(NULL),
	      "poll: the first poll in a game filters the war list, one line", LastLine());
	before = LineCount();
	res = M::PollWarSongs();
	M::PollWarSongs();
	M::WarSongsCounters c = M::ReadWarSongs();
	Check(res == M::kFilterNone && LineCount() == before && c.polls == 3 && c.filters == 1 && c.wrote == 1 && !c.sessionOff,
	      "poll: later polls with nothing changed: no filter, no line (3 polls, 1 filter, 1 write)");
	SetBlock(build, NULL);
	before = LineCount();
	res = M::PollWarSongs();
	Check(res == M::kFilterNone && LineCount() == before, "poll: no playlist block (outside a game): nothing");
	// a new game: the list built again (the same addresses, the end moved back to 44 entries)
	LayWorld(26, 18, 26);
	SetBlock(build, g_wblock);
	before = LineCount();
	res = M::PollWarSongs();
	Check(res == M::kFilterWrote && LineCount() == before + 1 && WarListIsFiltered(NULL) && M::ReadWarSongs().wrote == 2,
	      "poll: a new game (the war vector rebuilt): filtered again, one line", LastLine());
	// a civilization with too few war-only songs: one line, then quiet until the vector changes
	LayWorld(2, 20, 6);
	before = LineCount();
	res = M::PollWarSongs();
	M::PollWarSongs();
	Check(res == M::kFilterTooFew && LineCount() == before + 1 && Unchanged() && Has(LastLine(), "fewer than 4 would be left"),
	      "poll (guard): too few war-only songs: one line, the list kept, then quiet", LastLine());
	// no manager object: one line, then quiet
	LayWorld(26, 18, 26);
	Put32(MgrSlot(build), 0);
	before = LineCount();
	res = M::PollWarSongs();
	M::PollWarSongs();
	Check(res == M::kFilterUnreadable && LineCount() == before + 1 && Unchanged() && Has(LastLine(), "no FAudioManager object"),
	      "poll (guard): no FAudioManager object: one line, nothing written, then quiet", LastLine());
	Put32(MgrSlot(build), A(g_mgr));
	// a layout failure: one line, then off for the session (a good list later is not touched); 43 war songs, so that the
	// vector differs from the one the previous poll left
	LayWorld(25, 18, 26);
	SpoilScriptId();
	SaveWorld();
	before = LineCount();
	res = M::PollWarSongs();
	Check(res == M::kFilterLayout && LineCount() == before + 1 && Unchanged() && M::ReadWarSongs().sessionOff &&
	          Has(LastLine(), "war songs only: off for this session: the war list's entry 7: its script's +0x30 is not its id"),
	      "poll (guard): a layout failure: one line, nothing written, off for the session", LastLine());
	LayWorld(26, 18, 26);   // 44 songs: a vector that changed
	before = LineCount();
	res = M::PollWarSongs();
	Check(res == M::kFilterNone && LineCount() == before && Unchanged(), "poll: after the layout failure a good list is left alone");
	// Reset: back to not armed
	M::Reset();
	LayWorld(26, 18, 26);
	Check(M::PollWarSongs() == M::kFilterNone && Unchanged(), "poll: after Reset nothing is armed: no write");
}

void TestWarSongsRefusals()
{
	M::Reset();
	ProxyExe::Test::DropSymbol(-1);
	memset(g_base, 0, 0x1000);
	VpExeFakeHeader(g_base, kVpExeBuildUnknown);
	size_t before = LineCount();
	bool on = M::ArmWarSongs((size_t)g_base, true, NULL);
	Check(!on && LineCount() == before + 1 && Has(LastLine(), "war songs only: off: not an EXE build the patch knows") &&
	          M::PollWarSongs() == M::kFilterNone,
	      "refuse: war songs on an unknown build: one off line, the poll does nothing", LastLine());
	static const int kSyms[2] = {VPX_pxa_audio_system, VPX_pxa_audio_manager};
	static const char* const kNames[2] = {"symbol pxa_audio_system is not carried", "symbol pxa_audio_manager is not carried"};
	for (int i = 0; i < 2; ++i)
	{
		M::Reset();
		Lay(kVpExeBuild26577625);
		LayWorld(26, 18, 26);
		SetBlock(kVpExeBuild26577625, g_wblock);
		Put32(MgrSlot(kVpExeBuild26577625), A(g_mgr));
		ProxyExe::Test::DropSymbol(kSyms[i]);
		before = LineCount();
		on = M::ArmWarSongs((size_t)g_base, true, NULL);
		const int res = M::PollWarSongs();
		char name[200];
		_snprintf_s(name, sizeof(name), _TRUNCATE, "refuse: war songs, %s: one off line, nothing written", kNames[i]);
		Check(!on && res == M::kFilterNone && LineCount() == before + 1 && Has(LastLine(), "war songs only: off: ") &&
		          Has(LastLine(), kNames[i]) && Unchanged(),
		      name, LastLine());
		ProxyExe::Test::DropSymbol(-1);
	}
	M::Reset();
}

// Ticket 5670: WarSongsOnly changed live. The put-back restores the list's song set (the dropped songs after the kept ones;
// the index kept), so the list equals the fill's in content and count, as a load with the extra off has it.
bool WarListHasAll()
{
	const unsigned begin = Get32(WarList() + M::kListBegin), end = Get32(WarList() + M::kListEnd);
	const unsigned n = (end - begin) / 8;
	if (begin != A(g_wvec) || n != g_nWar || Get32(WarList() + M::kListCount) != n || Get32(WarList() + M::kListCap) != A(g_wvec) + 800)
		return false;
	unsigned seen[100] = {0};
	for (unsigned i = 0; i < n; ++i)
	{
		bool found = false;
		for (unsigned j = 0; j < g_nWar && !found; ++j)
			if (!seen[j] && Get32(g_wvec + i * 8 + 4) == g_scriptId[g_warScript[j]] && Get32(g_wvec + i * 8) == 3)
				found = (seen[j] = 1) != 0;
		if (!found) return false;
	}
	// the kept ones first, in their order (the song playing and those queued after it unchanged)
	for (unsigned i = 0; i < g_nExpect; ++i)
		if (Get32(g_wvec + i * 8 + 4) != g_expect[i]) return false;
	return true;
}

void TestWarSongsLive(int build)
{
	M::Reset();
	ProxyExe::Test::DropSymbol(-1);
	Lay(build);
	LayWorld(26, 18, 26);
	SetBlock(build, g_wblock);
	Put32(MgrSlot(build), A(g_mgr));
	// on at the start, filtered; the music plays the 6th song (index 5)
	M::ArmWarSongs((size_t)g_base, true, NULL);
	M::PollWarSongs();
	Check(WarListIsFiltered(NULL), "live: the war list filtered (26 songs)");
	Put32(WarList() + M::kListIndex, 5);
	// a hand-over and nothing else: the war list changes only at the music's next poll
	M::SetWarSongsLive(false);
	Check(WarListIsFiltered(NULL), "live: SetWarSongsLive(off) alone writes nothing (the music's thread does)");
	size_t before = LineCount();
	const int took = M::TakeWarSongsLive((size_t)g_base);
	const int res = M::PollWarSongs();
	Check(took == M::kLiveOff && res == M::kFilterNone && WarListHasAll() && Get32(WarList() + M::kListIndex) == 5 &&
	          Has(LastLine(), "options: live: [Extras] WarSongsOnly = 0 applied: player 3's war list: 26 -> 44 songs") &&
	          M::WarSongsPutBack() == 1 && LineCount() == before + 1,
	      "live: off: the 18 dropped songs back after the 26 kept ones, the index kept, one applied line; the poll writes "
	      "nothing", LastLine());
	M::PollWarSongs();
	Check(WarListHasAll() && M::TakeWarSongsLive((size_t)g_base) == M::kLiveNone, "live: later polls: nothing more");
	// on again: armed, filtered at that poll as a start's first poll
	M::SetWarSongsLive(true);
	before = LineCount();
	const int tookOn = M::TakeWarSongsLive((size_t)g_base);
	const int polledOn = M::PollWarSongs();
	char got[64];
	_snprintf_s(got, sizeof(got), _TRUNCATE, "took %d, polled %d, %d lines", tookOn, polledOn, (int)(LineCount() - before));
	Check(tookOn == M::kLiveOn && polledOn == M::kFilterWrote && WarListIsFiltered(NULL) && LineCount() >= before + 2 &&
	          Has(ProxyRtInt::g_lines[ProxyRtInt::g_lines.size() - 2], "WarSongsOnly = 1 applied: armed") &&
	          Has(LastLine(), "player 3's war list: 44 -> 26 songs"),
	      "live: on again: armed and the current list filtered at that poll", got);
	// off with nothing dropped by this session (a list filtered before and rebuilt since: a load) : nothing to put back
	LayWorld(26, 18, 26);   // the vector rebuilt whole
	M::SetWarSongsLive(false);
	const int tookRebuilt = M::TakeWarSongsLive((size_t)g_base);
	Check(tookRebuilt == M::kLiveOff && Unchanged() && Has(LastLine(), "WarSongsOnly = 0 applied:"),
	      "live: off after the list was rebuilt (unfiltered): nothing written, applied", LastLine());
	// negative: the vector changed since the filter (the EXE moved its end): left alone, LOUD
	M::Reset();
	Lay(build);
	LayWorld(26, 18, 26);
	SetBlock(build, g_wblock);
	Put32(MgrSlot(build), A(g_mgr));
	M::ArmWarSongs((size_t)g_base, true, NULL);
	M::PollWarSongs();
	Put32(WarList() + M::kListEnd, Get32(WarList() + M::kListEnd) - 8);
	Put32(WarList() + M::kListCount, 25);
	SaveWorld();
	M::SetWarSongsLive(false);
	before = LineCount();
	Check(M::TakeWarSongsLive((size_t)g_base) == M::kLiveFailed && Unchanged() &&
	          Has(LastLine(), "LOUD: live: [Extras] WarSongsOnly = 0 NOT applied: the war list's vector moved or changed"),
	      "live (negative): the list changed since the filter: left alone, one LOUD line", LastLine());
	// negative: no room (the capacity below the songs to put back)
	M::Reset();
	Lay(build);
	LayWorld(26, 18, 26);
	SetBlock(build, g_wblock);
	Put32(MgrSlot(build), A(g_mgr));
	M::ArmWarSongs((size_t)g_base, true, NULL);
	M::PollWarSongs();
	Put32(WarList() + M::kListCap, A(g_wvec) + 30 * 8);
	SaveWorld();
	M::SetWarSongsLive(false);
	Check(M::TakeWarSongsLive((size_t)g_base) == M::kLiveFailed && Unchanged() && Has(LastLine(), "cannot take the 18 songs back"),
	      "live (negative): no room for the songs: left alone, LOUD", LastLine());
	// negative: a layout failure earlier in the session refuses on
	M::Reset();
	Lay(build);
	LayWorld(25, 18, 26);
	SpoilScriptId();
	SetBlock(build, g_wblock);
	Put32(MgrSlot(build), A(g_mgr));
	M::ArmWarSongs((size_t)g_base, true, NULL);
	M::PollWarSongs();
	M::SetWarSongsLive(false);
	M::TakeWarSongsLive((size_t)g_base);
	M::SetWarSongsLive(true);
	Check(M::TakeWarSongsLive((size_t)g_base) == M::kLiveFailed && Has(LastLine(), "a layout check failed earlier in this session"),
	      "live (negative): on after a layout failure: refused, LOUD", LastLine());
	Check(M::WarSongsGivenUp(), "given up (5936): after a layout failure");
	// off at the start, on live on an unknown build: refused with the arm's off line
	M::Reset();
	memset(g_base, 0, 0x1000);
	VpExeFakeHeader(g_base, kVpExeBuildUnknown);
	M::ArmWarSongs((size_t)g_base, false, "WarSongsOnly = 0");
	Check(!M::WarSongsGivenUp(), "given up (5936): not when the key is off");
	M::SetWarSongsLive(true);
	Check(M::TakeWarSongsLive((size_t)g_base) == M::kLiveFailed && Has(LastLine(), "WarSongsOnly = 1 NOT applied: the extra cannot run"),
	      "live (negative): on, on an unknown build: refused", LastLine());
	Check(M::WarSongsGivenUp(), "given up (5936): on an unknown build");
	M::Reset();
	Lay(build);
	Check(M::ArmWarSongs((size_t)g_base, true, NULL) && !M::WarSongsGivenUp(), "given up (5936): not when it runs");
	M::Reset();
}

// ============================================================================================ LeaderWarThemeAtWar (ticket 5549)
// Playlist blocks of the fake (only the war list's begin, player and flag are read) and stand-ins for war vectors (only
// their addresses count: each fill allocates its own vector). Every check's name starts with "theme" (the fail-first run
// server/evidence/5549/failfirst_5549.py requires that the stand-in fails these checks and only these).
const unsigned kThemeTestBlocks = M::kThemeBlocks + 8;
unsigned char g_tb[kThemeTestBlocks][0x80];
unsigned char g_tv[kThemeTestBlocks + 4][8];
unsigned char g_thMusicSaved[0x50];
unsigned char g_thBlockSaved[0x80];

void LayThemeBlock(unsigned char* blk, int player, const void* warBegin)
{
	memset(blk, 0, 0x80);
	Put32(blk + M::kBlkPeace + M::kListPlayer, (DWORD)player);
	Put32(blk + M::kBlkWar + M::kListPlayer, (DWORD)player);
	blk[M::kBlkWar + M::kListWarFlag] = 1;
	Put32(blk + M::kBlkWar + M::kListBegin, (DWORD)(uintptr_t)warBegin);
}
unsigned char& ThemeFlag(int build) { return Music(build)[M::kOffLeaderTheme]; }
void SetTrack(int build, DWORD id) { Put32(Music(build) + M::kOffTrackId, id); }
// A snapshot of the music object and the current block; Same(build, blk, theme): equal to it, the byte +0x40 = theme;
// with cleared also the track's id +0x1C = 0.
void Snap(int build, const unsigned char* blk)
{
	memcpy(g_thMusicSaved, Music(build), sizeof(g_thMusicSaved));
	memcpy(g_thBlockSaved, blk, sizeof(g_thBlockSaved));
}
bool Same(int build, const unsigned char* blk, unsigned char theme, bool cleared = false)
{
	unsigned char want[sizeof(g_thMusicSaved)];
	memcpy(want, g_thMusicSaved, sizeof(want));
	want[M::kOffLeaderTheme] = theme;
	if (cleared) Put32(want + M::kOffTrackId, 0);
	return !memcmp(want, Music(build), sizeof(want)) && !memcmp(g_thBlockSaved, blk, sizeof(g_thBlockSaved));
}
// One poll: the result, and the new line ("" when none was logged; *added the number of lines).
int ThemePoll(int answer, std::string* line, size_t* added)
{
	const size_t before = LineCount();
	const int r = M::PollLeaderTheme(answer);
	*added = LineCount() - before;
	*line = LineCount() > before ? LastLine() : std::string();
	return r;
}

void TestLeaderTheme(int build)
{
	const char* label = VpExeBuildLabel(build);
	char name[260];
	std::string line;
	size_t added = 0;
	unsigned char* A = g_tb[0];
	unsigned char* B = g_tb[1];

	// key off: one line; no read, no write, no line at a war's start
	M::Reset();
	ProxyExe::Test::DropSymbol(-1);
	Lay(build);
	LayThemeBlock(A, 0, g_tv[0]);
	SetBlock(build, A);
	size_t before = LineCount();
	const bool offOn = M::ArmLeaderTheme((size_t)g_base, false,
	                                     "LeaderWarThemeAtWar: off: EnableVisualAdditions = 0 (default) switches off every "
	                                     "visual addition");
	Check(!offOn && LineCount() == before + 1 &&
	          Has(LastLine(), "leader war theme: off: LeaderWarThemeAtWar: off: EnableVisualAdditions = 0"),
	      "theme: key off: one off line naming the switch", LastLine());
	Snap(build, A);
	before = LineCount();
	int r0 = M::PollLeaderTheme(0), r1 = M::PollLeaderTheme(1), r2 = M::PollLeaderTheme(0), r3 = M::PollLeaderTheme(2);
	Check(r0 == M::kThemeNone && r1 == M::kThemeNone && r2 == M::kThemeNone && r3 == M::kThemeNone && LineCount() == before &&
	          Same(build, A, 0) && M::ReadLeaderTheme().polls == 0,
	      "theme: key off: 0 -> 1 -> 0 -> 2 writes nothing, logs nothing, reads nothing");
	Check(M::ArmLeaderTheme((size_t)g_base, true, NULL) == false && LineCount() == before,
	      "theme: key off: a second Arm (even with the key on) logs nothing and stays off");

	// key on
	M::Reset();
	Lay(build);
	LayThemeBlock(A, 0, g_tv[0]);
	LayThemeBlock(B, 3, g_tv[1]);
	SetBlock(build, NULL);
	before = LineCount();
	const bool on = M::ArmLeaderTheme((size_t)g_base, true, NULL);
	_snprintf_s(name, sizeof(name), _TRUNCATE, "theme: key on, %s: one on line naming the build; a second Arm logs nothing", label);
	Check(on && M::ArmLeaderTheme((size_t)g_base, true, NULL) && LineCount() == before + 1 &&
	          Has(ProxyRtInt::g_lines[before], "leader war theme: on: ") && Has(ProxyRtInt::g_lines[before], label) &&
	          Has(ProxyRtInt::g_lines[before], "no code write"),
	      name, LastLine());
	// no block (not in a game): nothing
	int r = ThemePoll(1, &line, &added);
	Check(r == M::kThemeNone && added == 0 && ThemeFlag(build) == 0 && M::ReadLeaderTheme().polls == 0,
	      "theme: no playlist block: nothing read further, nothing written, no line", line);
	// a block that cannot be read (freed at a game's end): nothing recorded
	unsigned char* gone = static_cast<unsigned char*>(VirtualAlloc(NULL, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_NOACCESS));
	if (gone)
	{
		SetBlock(build, gone);
		r = ThemePoll(0, &line, &added);
		const int r2b = M::PollLeaderTheme(1);
		Check(r == M::kThemeNone && r2b == M::kThemeNone && added == 0 && ThemeFlag(build) == 0 &&
		          M::ReadLeaderTheme().polls == 0 && M::ReadLeaderTheme().firstSights == 0,
		      "theme: a block on a no-access page: no fault, nothing recorded or written, no line", line);
		VirtualFree(gone, 0, MEM_RELEASE);
	}
	// first sight at peace (a start or load): recorded only
	SetBlock(build, A);
	ThemeFlag(build) = 0;
	SetTrack(build, 0x5A17C3u);
	Snap(build, A);
	r = ThemePoll(0, &line, &added);
	Check(r == M::kThemeFirstSight && added == 0 && Same(build, A, 0), "theme: first sight at peace: recorded, nothing written, no line",
	      line);
	r = ThemePoll(0, &line, &added);
	Check(r == M::kThemeNone && added == 0 && Same(build, A, 0), "theme: 0 -> 0: nothing", line);
	// a war begins: +0x40 = 1, the track's id +0x1C = 0 and one line; nothing else of the music object or the block changes
	r = ThemePoll(1, &line, &added);
	Check(r == M::kThemeWrote && added == 1 && Same(build, A, 1, true) &&
	          Has(line, "leader war theme: a war began (GetAtWarCount(false) 0 -> 1, player 0's playlist): the active "
	                    "leader's war theme plays next (the music object's +0x40 = 1, +0x1C = 0)"),
	      "theme: 0 -> 1: +0x40 = 1 and the track's id 0, nothing else, one line", line);
	// the EXE plays the theme and clears the byte; the war goes on
	ThemeFlag(build) = 0;
	SetTrack(build, 0x5A17C4u);
	Snap(build, A);
	before = LineCount();
	r = M::PollLeaderTheme(1);
	const int rMore = M::PollLeaderTheme(2);
	Check(r == M::kThemeNone && rMore == M::kThemeNone && LineCount() == before && Same(build, A, 0),
	      "theme: 1 -> 1 -> 2 (a second war while at war): nothing written, no line");
	// peace, then a new war: the theme again
	r = ThemePoll(0, &line, &added);
	Check(r == M::kThemeNone && added == 0 && Same(build, A, 0), "theme: 2 -> 0 (peace): nothing", line);
	r = ThemePoll(3, &line, &added);
	Check(r == M::kThemeWrote && added == 1 && Same(build, A, 1, true) && Has(line, "0 -> 3, player 0's playlist"),
	      "theme: 0 -> 3 (a new war after peace): +0x40 = 1 and the track's id 0 again, one line", line);
	// the previous poll's at-war byte already 1 (a war begun in a leader screen): the EXE starts no track in this call, so
	// the track playing keeps its id
	M::PollLeaderTheme(0);
	ThemeFlag(build) = 0;
	SetTrack(build, 0x5A17C5u);
	A[M::kBlkPrev] = 1;
	Snap(build, A);
	r = ThemePoll(1, &line, &added);
	Check(r == M::kThemeWrote && added == 1 && Same(build, A, 1) && Has(line, "+0x40 = 1; the track playing now goes on first)"),
	      "theme: 0 -> 1 with the previous poll's byte 1: +0x40 = 1 only, the track's id kept, one line", line);
	A[M::kBlkPrev] = 0;
	// the byte already 1 at a war's start: nothing written, one line
	M::PollLeaderTheme(0);
	ThemeFlag(build) = 1;
	Snap(build, A);
	r = ThemePoll(1, &line, &added);
	Check(r == M::kThemePending && added == 1 && Same(build, A, 1) && Has(line, "is due already") &&
	          Has(line, "nothing written"),
	      "theme: 0 -> 1 with +0x40 already 1: nothing written, one line", line);
	// a load at war into another block: first sight, nothing written (the set-up's +0x40 plays the theme)
	ThemeFlag(build) = 0;
	SetBlock(build, B);
	Snap(build, B);
	r = ThemePoll(1, &line, &added);
	Check(r == M::kThemeFirstSight && added == 0 && Same(build, B, 0), "theme: first sight at war (a load at war): nothing written",
	      line);
	// a load that reuses block A's address with a new war vector: first sight, even after A's last answer was 0
	SetBlock(build, A);
	M::PollLeaderTheme(0);
	LayThemeBlock(A, 0, g_tv[2]);
	Snap(build, A);
	r = ThemePoll(1, &line, &added);
	Check(r == M::kThemeFirstSight && added == 0 && Same(build, A, 0),
	      "theme: a block address reused by a load (a new war vector) at war: first sight, nothing written", line);
	r = ThemePoll(0, &line, &added);
	const int rWar = ThemePoll(1, &line, &added);
	Check(r == M::kThemeNone && rWar == M::kThemeWrote && added == 1 && ThemeFlag(build) == 1,
	      "theme: then peace and war in the loaded game: written", line);
	// hot seat: two blocks, each with its own last answer
	ThemeFlag(build) = 0;
	SetBlock(build, B);
	M::PollLeaderTheme(0);   // B: 1 -> 0
	SetBlock(build, A);
	M::PollLeaderTheme(1);   // A: 1 -> 1
	SetBlock(build, B);
	Snap(build, B);
	r = ThemePoll(2, &line, &added);
	Check(r == M::kThemeWrote && Same(build, B, 1, true) && Has(line, "0 -> 2, player 3's playlist"),
	      "theme: two blocks (hot seat): each block's own last answer; player 3's war begins", line);
	// the music object not writable: nothing written, one line, no fault
	ThemeFlag(build) = 0;
	M::PollLeaderTheme(0);
	DWORD old = 0;
	unsigned char* page = reinterpret_cast<unsigned char*>((uintptr_t)(Music(build) + M::kOffLeaderTheme) & ~(uintptr_t)0xFFF);
	Snap(build, B);
	const bool prot = VirtualProtect(page, 0x1000, PAGE_READONLY, &old) != 0;
	r = ThemePoll(1, &line, &added);
	DWORD back = 0;
	VirtualProtect(page, 0x1000, old, &back);
	Check(prot && r == M::kThemeUnwritable && added == 1 && Same(build, B, 0) && Has(line, "is not writable; nothing written"),
	      "theme: the music object read-only: nothing written, one line, no fault", line);
	const M::LeaderThemeCounters c = M::ReadLeaderTheme();
	_snprintf_s(name, sizeof(name), _TRUNCATE, "theme: counters (polls %ld, first %ld, wrote %ld, cleared %ld, pending %ld, unwritable %ld)",
	            c.polls, c.firstSights, c.wrote, c.cleared, c.pending, c.unwritable);
	Check(c.polls == 21 && c.firstSights == 3 && c.wrote == 5 && c.cleared == 4 && c.pending == 1 && c.unwritable == 1, name);

	// more blocks than remembered: the oldest are forgotten first (first sight again), the newest kept
	M::Reset();
	Lay(build);
	M::ArmLeaderTheme((size_t)g_base, true, NULL);
	for (unsigned i = 0; i < kThemeTestBlocks; ++i)
	{
		LayThemeBlock(g_tb[i], (int)i, g_tv[i]);
		SetBlock(build, g_tb[i]);
		M::PollLeaderTheme(0);
	}
	SetBlock(build, g_tb[0]);
	const int rOld = M::PollLeaderTheme(1);
	SetBlock(build, g_tb[kThemeTestBlocks - 1]);
	ThemeFlag(build) = 0;
	const int rNew = M::PollLeaderTheme(1);
	Check(rOld == M::kThemeFirstSight && rNew == M::kThemeWrote && M::ReadLeaderTheme().firstSights == (long)kThemeTestBlocks + 1,
	      "theme: more blocks than remembered: the oldest forgotten (first sight), the newest kept (written)");
	M::Reset();
}

void TestLeaderThemeRefusals()
{
	// an unknown build
	M::Reset();
	ProxyExe::Test::DropSymbol(-1);
	memset(g_base, 0, 0x1000);
	VpExeFakeHeader(g_base, kVpExeBuildUnknown);
	size_t before = LineCount();
	bool on = M::ArmLeaderTheme((size_t)g_base, true, NULL);
	const int r = M::PollLeaderTheme(1);
	Check(!on && r == M::kThemeNone && LineCount() == before + 1 &&
	          Has(LastLine(), "leader war theme: off: not an EXE build the patch knows"),
	      "theme refusal: an unknown build: one off line, the poll does nothing", LastLine());
	// pxa_audio_system not carried
	M::Reset();
	Lay(kVpExeBuild26577625);
	LayThemeBlock(g_tb[0], 0, g_tv[0]);
	SetBlock(kVpExeBuild26577625, g_tb[0]);
	ProxyExe::Test::DropSymbol(VPX_pxa_audio_system);
	before = LineCount();
	on = M::ArmLeaderTheme((size_t)g_base, true, NULL);
	M::PollLeaderTheme(0);
	M::PollLeaderTheme(1);
	Check(!on && LineCount() == before + 1 && Has(LastLine(), "leader war theme: off: ") &&
	          Has(LastLine(), "symbol pxa_audio_system is not carried") && ThemeFlag(kVpExeBuild26577625) == 0,
	      "theme refusal: pxa_audio_system not carried: one off line, nothing written", LastLine());
	ProxyExe::Test::DropSymbol(-1);
	// the guard, on both builds: a pattern that does not match, a pattern's symbol not carried, the object not in data
	const int builds[2] = {kVpExeBuild4390913, kVpExeBuild26577625};
	for (int k = 0; k < 2; ++k)
	{
		const int b = builds[k];
		bool allOff = true;
		for (unsigned i = 0; i < kThemeRowCount; ++i)
		{
			M::Reset();
			Lay(b);
			LayThemeBlock(g_tb[0], 0, g_tv[0]);
			SetBlock(b, g_tb[0]);
			ThemeCode(b, i)[0] ^= 0xFF;
			before = LineCount();
			on = M::ArmLeaderTheme((size_t)g_base, true, NULL);
			M::PollLeaderTheme(0);
			M::PollLeaderTheme(1);
			if (on || LineCount() != before + 1 || !Has(LastLine(), "leader war theme: off: the pattern \"") || ThemeFlag(b)) allOff = false;
			M::Reset();
			Lay(b);
			ProxyExe::Test::DropSymbol(kThemeRows[i].sym);
			before = LineCount();
			on = M::ArmLeaderTheme((size_t)g_base, true, NULL);
			ProxyExe::Test::DropSymbol(-1);
			if (on || LineCount() != before + 1 || !Has(LastLine(), "is not carried")) allOff = false;
		}
		Check(allOff, b == kVpExeBuild4390913 ? "theme refusal: each pattern wrong or not carried, 4390913: off, nothing written"
		                                     : "theme refusal: each pattern wrong or not carried, 26577625: off, nothing written",
		      LastLine());
		const DWORD prots[2] = {PAGE_READONLY, PAGE_EXECUTE_READWRITE};
		bool bothOff = true;
		for (int p = 0; p < 2; ++p)
		{
			M::Reset();
			Lay(b);
			DWORD old = 0, back = 0;
			void* page = reinterpret_cast<void*>((uintptr_t)(Music(b) + M::kOffTrackId) & ~(uintptr_t)0xFFF);
			const bool set = VirtualProtect(page, 0x1000, prots[p], &old) != 0;
			before = LineCount();
			on = M::ArmLeaderTheme((size_t)g_base, true, NULL);
			VirtualProtect(page, 0x1000, old, &back);
			if (!set || on || LineCount() != before + 1 || !Has(LastLine(), "does not lie in the EXE's writable data")) bothOff = false;
		}
		Check(bothOff, b == kVpExeBuild4390913 ? "theme refusal: the object's page read-only or executable, 4390913: off"
		                                      : "theme refusal: the object's page read-only or executable, 26577625: off",
		      LastLine());
	}
	// the key's default off reason when none is given
	M::Reset();
	before = LineCount();
	M::ArmLeaderTheme((size_t)g_base, false, NULL);
	Check(LineCount() == before + 1 && Has(LastLine(), "leader war theme: off: LeaderWarThemeAtWar is not in effect"),
	      "theme refusal: key off without a reason: the default off line", LastLine());
	M::Reset();
}

// ============================================================================================ FixMusicKeptSound (ticket 5874)
// The music player (two pages of their own: its fields end the first page, its lock, a real CRITICAL_SECTION, starts the
// second, so that the fields alone can be made read-only) and 2D sound objects (+0x28 the end byte, +0xA0 the pool place).
// The second design (impl-5874b): forget the kept sound when it is orphaned (+0x14 = -1). Every check's name starts with
// "kept" (the fail-first run server/evidence/5874/failfirst_5874.py requires that the stand-in fails these checks and only
// these).
const unsigned kKpObjects = 100;
unsigned char* g_kpPages = NULL;
unsigned char* g_kpPlayer = NULL;
__declspec(align(16)) unsigned char g_kpObj[kKpObjects][0xB0];
bool g_kpLockInit = false;
unsigned g_kpNow = 1000;   // the poll's clock (ms)
// the snapshot: the player's fields (not the lock) and the objects
unsigned char g_kpSnapPlayer[0x18];
unsigned char g_kpSnapObj[kKpObjects][0xB0];

struct KeptRow
{
	int sym;
	const char* bytes;
};
#define KEPT_ROW(sym, name, bytes) {VPX_##sym, bytes},
const KeptRow kKeptRows[] = {VP_MUSIC_KEPT_PATTERNS(KEPT_ROW)};
#undef KEPT_ROW
const unsigned kKeptRowCount = sizeof(kKeptRows) / sizeof(kKeptRows[0]);
unsigned char* KeptCode(int build, unsigned row)
{
	return reinterpret_cast<unsigned char*>(ProxyExe::Addr(build, kKeptRows[row].sym, (size_t)g_base));
}
unsigned char* PlayerSlot(int build) { return g_base + (VpExeVa(build, VPX_pxa_music_player) - VPEXE_IMAGE_BASE); }
CRITICAL_SECTION* KpLock() { return reinterpret_cast<CRITICAL_SECTION*>(g_kpPlayer + M::kOffPlayerLock); }
DWORD KeptOf() { return Get32(g_kpPlayer + M::kOffPlayerKept); }
DWORD Obj(unsigned i) { return (DWORD)(uintptr_t)g_kpObj[i]; }
bool LockFree()
{
	const unsigned char* cs = g_kpPlayer + M::kOffPlayerLock;
	return (int)Get32(cs + M::kCsRecursion) == 0 && Get32(cs + M::kCsOwner) == 0;
}
bool LayKeptCode(int build)
{
	for (unsigned i = 0; i < kKeptRowCount; ++i)
	{
		unsigned char exp[VPEXE_PATTERN_MAX], want[VPEXE_PATTERN_MAX];
		VpExePatternResult r;
		const DWORD va = VpExeVa(build, kKeptRows[i].sym);
		const int n = va ? VpExeExpandPatternAt(build, (uintptr_t)g_base, va, kKeptRows[i].bytes, exp, want, VPEXE_PATTERN_MAX, &r) : 0;
		if (n <= 0) return false;
		memcpy(KeptCode(build, i), exp, (size_t)n);
	}
	return true;
}
// The fake at a game's start: objects 0..59 taken (+0xA0 = the place), 60..99 free (+0xA0 = -1); none ended; the player
// plays object 3 (script 7) and keeps nothing; its lock new.
bool LayKept(int build)
{
	if (!Lay(build) || !LayKeptCode(build) || !VpExeVa(build, VPX_pxa_music_player)) return false;
	memset(g_kpObj, 0, sizeof(g_kpObj));
	for (unsigned i = 0; i < kKpObjects; ++i) Put32(g_kpObj[i] + M::kObjPlace, i < 60 ? i : 0xFFFFFFFFu);
	if (g_kpLockInit) DeleteCriticalSection(KpLock());
	memset(g_kpPlayer, 0, M::kOffPlayerLock);
	InitializeCriticalSection(KpLock());
	g_kpLockInit = true;
	Put32(g_kpPlayer + M::kOffPlayerCurrent, Obj(3));
	Put32(g_kpPlayer + 0x0C, 7);
	Put32(g_kpPlayer + M::kOffPlayerKept, 0);
	Put32(g_kpPlayer + M::kOffPlayerKeptIndex, 0xFFFFFFFFu);
	Put32(PlayerSlot(build), (DWORD)(uintptr_t)g_kpPlayer);
	return true;
}
// A leader screen's keep: object i paused for a resume (script index 12), taken, not ended.
void Keep(unsigned i)
{
	Put32(g_kpPlayer + M::kOffPlayerKept, Obj(i));
	Put32(g_kpPlayer + M::kOffPlayerKeptIndex, 12);
	g_kpObj[i][M::kObjEnding] = 0;
	Put32(g_kpObj[i] + M::kObjPlace, i);
}
// The orphaned state: +0x10 = object i, +0x14 = -1, the object as a start left it.
enum KpObjState
{
	kEnded,    // ended by the start (+0x28 = 1), not yet given back (+0xA0 its place)
	kFree,     // given back (reset: +0x28 = 0, +0xA0 = -1)
	kRetaken   // handed to another sound (+0x28 = 0, +0xA0 its place)
};
void Orphan(unsigned i, KpObjState st)
{
	Put32(g_kpPlayer + M::kOffPlayerKept, Obj(i));
	Put32(g_kpPlayer + M::kOffPlayerKeptIndex, 0xFFFFFFFFu);
	g_kpObj[i][M::kObjEnding] = st == kEnded ? 1 : 0;
	Put32(g_kpObj[i] + M::kObjPlace, st == kFree ? 0xFFFFFFFFu : i);
}
void SnapKept()
{
	memcpy(g_kpSnapPlayer, g_kpPlayer, sizeof(g_kpSnapPlayer));
	memcpy(g_kpSnapObj, g_kpObj, sizeof(g_kpSnapObj));
}
// Equal to the snapshot; with cleared the player's +0x10 = 0 and +0x14 = -1 and nothing else changed.
bool SameKept(bool cleared)
{
	unsigned char want[sizeof(g_kpSnapPlayer)];
	memcpy(want, g_kpSnapPlayer, sizeof(want));
	if (cleared)
	{
		Put32(want + M::kOffPlayerKept, 0);
		Put32(want + M::kOffPlayerKeptIndex, 0xFFFFFFFFu);
	}
	return !memcmp(want, g_kpPlayer, sizeof(want)) && !memcmp(g_kpSnapObj, g_kpObj, sizeof(g_kpSnapObj));
}
int KeptPoll(std::string* line, size_t* added, unsigned stepMs = 1000)
{
	const size_t before = LineCount();
	g_kpNow += stepMs;
	const int r = M::PollKeptSound(g_kpNow);
	*added = LineCount() - before;
	*line = LineCount() > before ? LastLine() : std::string();
	return r;
}
std::string LetGo(DWORD obj, const char* how)
{
	char b[120];
	_snprintf_s(b, sizeof(b), _TRUNCATE, "music kept sound: let go of 0x%08X by %s after ", (unsigned)obj, how);
	return b;
}
// Another thread holds the player's lock until Release.
struct Holder
{
	HANDLE entered, release, thread;
};
DWORD WINAPI HoldLock(void* p)
{
	Holder* h = static_cast<Holder*>(p);
	EnterCriticalSection(KpLock());
	SetEvent(h->entered);
	WaitForSingleObject(h->release, 20000);
	LeaveCriticalSection(KpLock());
	return 0;
}
bool Hold(Holder* h)
{
	h->entered = CreateEventA(NULL, TRUE, FALSE, NULL);
	h->release = CreateEventA(NULL, TRUE, FALSE, NULL);
	h->thread = CreateThread(NULL, 0, HoldLock, h, 0, NULL);
	return h->entered && h->release && h->thread && WaitForSingleObject(h->entered, 20000) == WAIT_OBJECT_0;
}
void Release(Holder* h)
{
	SetEvent(h->release);
	WaitForSingleObject(h->thread, 20000);
	CloseHandle(h->thread);
	CloseHandle(h->entered);
	CloseHandle(h->release);
}

void TestKeptSound(int build)
{
	const char* label = VpExeBuildLabel(build);
	char name[300];
	std::string line;
	size_t added = 0;
	Check(sizeof(CRITICAL_SECTION) == M::kCsBytes, "kept: the lock's size in a 32-bit process is 24 bytes");

	// key off: one line; nothing read or written, even with an orphaned kept sound
	M::Reset();
	ProxyExe::Test::DropSymbol(-1);
	const bool laid = LayKept(build);
	_snprintf_s(name, sizeof(name), _TRUNCATE, "kept: the fake laid on %s (the two patterns, the player)", label);
	Check(laid, name);
	if (!laid) return;
	Orphan(65, kFree);
	size_t before = LineCount();
	const bool offOn = M::ArmKeptSound((size_t)g_base, false,
	                                   "FixMusicKeptSound: off: EnableBugfixes = 0 switches off every bugfix");
	Check(!offOn && LineCount() == before + 1 && Has(LastLine(), "music kept sound: off: FixMusicKeptSound: off: EnableBugfixes = 0"),
	      "kept: key off: one off line naming the switch", LastLine());
	SnapKept();
	int r = KeptPoll(&line, &added);
	Check(r == M::kKeptNone && added == 0 && SameKept(false) && M::ReadKeptSound().polls == 0,
	      "kept: key off: an orphaned kept sound stays named; nothing read, written or logged", line);
	before = LineCount();
	Check(!M::ArmKeptSound((size_t)g_base, true, NULL) && LineCount() == before,
	      "kept: key off: a second Arm (even with the key on) logs nothing and stays off");

	// key on
	M::Reset();
	LayKept(build);
	Put32(PlayerSlot(build), 0);
	before = LineCount();
	const bool on = M::ArmKeptSound((size_t)g_base, true, NULL);
	_snprintf_s(name, sizeof(name), _TRUNCATE, "kept: key on, %s: one on line naming the build; a second Arm logs nothing", label);
	Check(on && M::ArmKeptSound((size_t)g_base, true, NULL) && LineCount() == before + 1 &&
	          Has(ProxyRtInt::g_lines[before], "music kept sound: on: ") && Has(ProxyRtInt::g_lines[before], label) &&
	          Has(ProxyRtInt::g_lines[before], "(+0x10 set, +0x14 = -1: orphaned)") &&
	          Has(ProxyRtInt::g_lines[before], "TryEnterCriticalSection, never a wait") &&
	          Has(ProxyRtInt::g_lines[before], "the pool not read; no code write"),
	      name, LastLine());
	// no player (outside a game): nothing
	r = KeptPoll(&line, &added);
	Check(r == M::kKeptNone && added == 0 && M::ReadKeptSound().polls == 0, "kept: no player: nothing read further, no line", line);
	Put32(PlayerSlot(build), (DWORD)(uintptr_t)g_kpPlayer);
	// nothing kept: nothing
	SnapKept();
	r = KeptPoll(&line, &added);
	Check(r == M::kKeptNone && added == 0 && SameKept(false) && M::ReadKeptSound().polls == 1,
	      "kept: nothing kept: nothing written, no line", line);

	// a leader screen's keep (+0x14 != -1, a resume possible): never written, also with the object back in the pool
	Keep(5);
	SnapKept();
	r = KeptPoll(&line, &added);
	const int rRes2 = M::PollKeptSound(g_kpNow += 1000);
	Check(r == M::kKeptResumable && rRes2 == M::kKeptResumable && added == 0 && SameKept(false) && LockFree(),
	      "kept: +0x14 != -1 (a resume possible): nothing written, no line (twice)", line);
	Put32(g_kpObj[5] + M::kObjPlace, 0xFFFFFFFFu);   // the first design's case: given back, still resumable by +0x14
	SnapKept();
	r = KeptPoll(&line, &added, 500);
	Check(r == M::kKeptResumable && added == 0 && SameKept(false),
	      "kept: +0x14 != -1 with the object back in the pool (+0xA0 = -1): still nothing written", line);
	// the orphaning start: the object ended (+0x28 = 1, not yet given back), +0x14 = -1: forgotten at the next poll
	Orphan(5, kEnded);
	SnapKept();
	r = KeptPoll(&line, &added, 1000);
	Check(r == M::kKeptCleared && added == 1 && SameKept(true) && LockFree() && Has(line, LetGo(Obj(5), "the mend").c_str()) &&
	          Has(line, "after 2.5 s: polls 4, resumable 3, orphaned 1, saw free 1, retaken 0, busy 0, own lock 0, changed 0, "
	                    "unwritable 0, live 0 (forgotten so far: 1)"),
	      "kept: orphaned (+0x14 = -1, the object ended): +0x10 = 0 and +0x14 = -1 only, the lock left, one let-go line with "
	      "the episode's counts and seconds",
	      line);
	r = KeptPoll(&line, &added);
	Check(r == M::kKeptNone && added == 0 && SameKept(true), "kept: the next poll: nothing kept, nothing", line);
	// orphaned, the object already given back (reset, free): forgotten, saw free 1
	Orphan(66, kFree);
	SnapKept();
	r = KeptPoll(&line, &added);
	Check(r == M::kKeptCleared && added == 1 && SameKept(true) && Has(line, LetGo(Obj(66), "the mend").c_str()) &&
	          Has(line, "polls 1, resumable 0, orphaned 1, saw free 1, retaken 0") && Has(line, "live 0 (forgotten so far: 2)"),
	      "kept: orphaned, the object back in the pool: forgotten, saw free 1", line);
	// orphaned, the object handed to another sound: forgotten (stock's next start would end that sound), retaken and live 1
	Orphan(8, kRetaken);
	SnapKept();
	r = KeptPoll(&line, &added);
	Check(r == M::kKeptCleared && added == 1 && SameKept(true) && Has(line, "saw free 0, retaken 1") &&
	          Has(line, "live 1 (forgotten so far: 3)"),
	      "kept: orphaned, the object another sound's now: forgotten, the object untouched, retaken 1 and live 1", line);
	// the silent start's own state: the kept object is also the current sound, ended: forgotten
	Orphan(9, kEnded);
	Put32(g_kpPlayer + M::kOffPlayerCurrent, Obj(9));
	SnapKept();
	r = KeptPoll(&line, &added);
	Check(r == M::kKeptCleared && added == 1 && SameKept(true) && Get32(g_kpPlayer + M::kOffPlayerCurrent) == Obj(9),
	      "kept: orphaned and the current sound, ended (a silent start): +0x10 forgotten, +0x04 untouched", line);
	// the guard: orphaned but the current sound and not ended (the code never makes it): nothing, one line per object
	Orphan(10, kRetaken);
	Put32(g_kpPlayer + M::kOffPlayerCurrent, Obj(10));
	SnapKept();
	r = KeptPoll(&line, &added);
	const size_t linesCur = LineCount();
	const int rCur2 = M::PollKeptSound(g_kpNow += 1000);
	Check(r == M::kKeptCurrent && rCur2 == M::kKeptCurrent && added == 1 && LineCount() == linesCur && SameKept(false) && LockFree() &&
	          Has(line, "is orphaned (+0x14 = -1) but is the current sound and not ended") && Has(line, "nothing written"),
	      "kept: orphaned but the live current sound: nothing written, one line, none at the next poll", line);
	g_kpObj[10][M::kObjEnding] = 1;
	SnapKept();
	r = KeptPoll(&line, &added);
	Check(r == M::kKeptCleared && SameKept(true) && Has(line, LetGo(Obj(10), "the mend").c_str()),
	      "kept: the current sound ended: forgotten", line);
	Put32(g_kpPlayer + M::kOffPlayerCurrent, Obj(3));

	// lock busy (another thread holds it): no write, no line, no wait; the next poll after its release forgets it
	Orphan(11, kEnded);
	SnapKept();
	Holder h;
	const bool held = Hold(&h);
	r = KeptPoll(&line, &added);
	const int rBusy2 = M::PollKeptSound(g_kpNow += 1000);
	const bool sameBusy = SameKept(false);
	Release(&h);
	Check(held && r == M::kKeptBusy && rBusy2 == M::kKeptBusy && added == 0 && sameBusy && M::ReadKeptSound().busy == 2,
	      "kept: the lock busy (held by another thread): no write, no line, no wait (twice)", line);
	r = KeptPoll(&line, &added);
	Check(r == M::kKeptCleared && added == 1 && SameKept(true) && LockFree() && Has(line, "orphaned 3, saw free 0, retaken 0, busy 2"),
	      "kept: the lock free again: forgotten at the next poll, the let-go line counting the busy polls", line);
	// the lock held by this thread: nothing
	Orphan(12, kEnded);
	SnapKept();
	EnterCriticalSection(KpLock());
	r = KeptPoll(&line, &added);
	const bool sameOwn = SameKept(false);
	LeaveCriticalSection(KpLock());
	Check(r == M::kKeptOwn && added == 0 && sameOwn && LockFree(), "kept: the lock held by this thread: nothing written, no line", line);
	r = KeptPoll(&line, &added);
	Check(r == M::kKeptCleared && SameKept(true) && Has(line, "busy 0, own lock 1"), "kept: then free: forgotten, own lock 1", line);

	// the player's two fields read-only: nothing written, one line per object, the lock left
	Orphan(22, kEnded);
	SnapKept();
	DWORD old = 0, back = 0;
	const bool prot = VirtualProtect(g_kpPages, 0x1000, PAGE_READONLY, &old) != 0;
	r = KeptPoll(&line, &added);
	const size_t linesRo = LineCount();
	const int rRo2 = M::PollKeptSound(g_kpNow += 1000);
	VirtualProtect(g_kpPages, 0x1000, old, &back);
	Check(prot && r == M::kKeptUnwritable && rRo2 == M::kKeptUnwritable && added == 1 && LineCount() == linesRo && SameKept(false) &&
	          LockFree() && Has(line, "is orphaned, but the player's +0x10 is not writable; nothing written"),
	      "kept: the player's fields read-only: nothing written, one line, no fault, the lock left", line);
	r = KeptPoll(&line, &added);
	Check(r == M::kKeptCleared && SameKept(true) && Has(line, "unwritable 2"), "kept: writable again: forgotten, unwritable 2", line);

	// the EXE lets go itself: a resume or a full stop (+0x10 = 0), another keep, a new keep of the same object, no player
	Keep(6);
	r = KeptPoll(&line, &added);
	Put32(g_kpPlayer + M::kOffPlayerKept, 0);
	SnapKept();
	r = KeptPoll(&line, &added);
	Check(r == M::kKeptNone && added == 1 && SameKept(false) && Has(line, LetGo(Obj(6), "the EXE: cleared").c_str()) &&
	          Has(line, "polls 1, resumable 1, orphaned 0"),
	      "kept: the EXE clears +0x10 itself: one let-go line, nothing written", line);
	Keep(7);
	r = KeptPoll(&line, &added);
	Keep(13);
	SnapKept();
	r = KeptPoll(&line, &added);
	Check(r == M::kKeptResumable && added == 1 && SameKept(false) && Has(line, LetGo(Obj(7), "the EXE: another kept").c_str()),
	      "kept: the EXE keeps another object: one let-go line for the first, nothing written", line);
	Orphan(13, kEnded);
	const bool held2 = Hold(&h);
	r = KeptPoll(&line, &added);   // orphaned, the lock busy
	Keep(13);                      // the pool handed object 13 out again and the EXE kept it anew
	Release(&h);
	SnapKept();
	r = KeptPoll(&line, &added);
	Check(held2 && r == M::kKeptResumable && added == 1 && SameKept(false) && Has(line, LetGo(Obj(13), "the EXE: another kept").c_str()) &&
	          Has(line, "polls 2, resumable 1, orphaned 1"),
	      "kept: the same object orphaned, then kept anew (+0x14 set again): a let-go line, a new episode, nothing written", line);
	Put32(PlayerSlot(build), 0);
	r = KeptPoll(&line, &added);
	Check(r == M::kKeptNone && added == 1 && Has(line, LetGo(Obj(13), "no player").c_str()),
	      "kept: the player gone (a game's end) during an episode: one let-go line", line);
	Put32(PlayerSlot(build), (DWORD)(uintptr_t)g_kpPlayer);
	Put32(g_kpPlayer + M::kOffPlayerKept, 0);

	// a lock with a debug block that points back at it (as Wine and debug heaps make it): accepted
	typedef BOOL(WINAPI * InitEx)(CRITICAL_SECTION*, DWORD, DWORD);
	InitEx initEx = reinterpret_cast<InitEx>(GetProcAddress(GetModuleHandleA("kernel32.dll"), "InitializeCriticalSectionEx"));
	if (initEx)
	{
		DeleteCriticalSection(KpLock());
		const bool made = initEx(KpLock(), 0, 0x10000000 /* RTL_CRITICAL_SECTION_FLAG_FORCE_DEBUG_INFO */) != 0;
		const DWORD dbg = Get32(g_kpPlayer + M::kOffPlayerLock);
		Orphan(23, kEnded);
		SnapKept();
		r = KeptPoll(&line, &added);
		Check(made && dbg != 0xFFFFFFFFu && dbg != 0 && r == M::kKeptCleared && SameKept(true) && LockFree(),
		      "kept: a lock with a debug block pointing back at it: accepted, forgotten", line);
	}
	const M::KeptSoundCounters c = M::ReadKeptSound();
	_snprintf_s(name, sizeof(name), _TRUNCATE,
	            "kept: totals (polls %ld, episodes %ld, cleared %ld, the EXE cleared %ld, another %ld, resumable %ld, orphaned %ld, "
	            "saw free %ld, retaken %ld, busy %ld, own %ld, changed %ld, unwritable %ld, live %ld, current %ld)",
	            c.polls, c.episodes, c.cleared, c.exeCleared, c.exeAnother, c.resumable, c.orphaned, c.sawFree, c.retaken, c.busy,
	            c.own, c.changed, c.unwritable, c.live, c.current);
	const long x = initEx ? 1 : 0;
	Check(c.polls == 26 + x && c.episodes == 12 + x && c.cleared == 8 + x && c.exeCleared == 1 && c.exeAnother == 2 &&
	          c.resumable == 7 && c.orphaned == 16 + x && c.sawFree == 2 && c.retaken == 3 && c.busy == 3 && c.own == 1 &&
	          c.changed == 0 && c.unwritable == 2 && c.live == 1 && c.current == 2,
	      name);

	// the lock's layout in doubt: off for the session, one line, nothing written, also once the lock is right again
	struct Spoil
	{
		unsigned off;
		DWORD value;
		const char* needle;
		const char* what;
	};
	static unsigned char fakeDebug[0x20];
	memset(fakeDebug, 0, sizeof(fakeDebug));
	const Spoil spoils[] = {
		{M::kCsDebugInfo, 0, "DebugInfo 0x00000000: neither -1 nor a block", "DebugInfo 0"},
		{M::kCsDebugInfo, (DWORD)(uintptr_t)fakeDebug, "neither -1 nor a block pointing back at the lock", "a debug block not pointing back"},
		{M::kCsLockCount, 0x20000, "LockCount 131072", "LockCount too high"},
		{M::kCsLockCount, (DWORD)-0x200000, "LockCount -2097152", "LockCount too low"},
		{M::kCsRecursion, (DWORD)-1, "RecursionCount -1", "RecursionCount negative"},
		{M::kCsRecursion, 0x20000, "RecursionCount 131072", "RecursionCount too high"},
	};
	bool allOff = true;
	std::string offLine;
	for (size_t i = 0; i < sizeof(spoils) / sizeof(spoils[0]); ++i)
	{
		M::Reset();
		LayKept(build);
		M::ArmKeptSound((size_t)g_base, true, NULL);
		Orphan(30, kEnded);
		unsigned char saved[0x18];
		memcpy(saved, g_kpPlayer + M::kOffPlayerLock, sizeof(saved));
		Put32(g_kpPlayer + M::kOffPlayerLock + spoils[i].off, spoils[i].value);
		SnapKept();
		r = KeptPoll(&line, &added);
		memcpy(g_kpPlayer + M::kOffPlayerLock, saved, sizeof(saved));
		const int rAfter = M::PollKeptSound(g_kpNow += 1000);
		const bool ok = r == M::kKeptLayout && rAfter == M::kKeptNone && added == 1 && SameKept(false) &&
		                Has(line, "music kept sound: off for this session: the player's lock at +0x18 does not look like a "
		                          "critical section") &&
		                Has(line, spoils[i].needle);
		if (!ok)
		{
			allOff = false;
			offLine = std::string(spoils[i].what) + ": " + line;
		}
	}
	_snprintf_s(name, sizeof(name), _TRUNCATE,
	            "kept: the lock's layout in doubt (DebugInfo 0, a block not pointing back, LockCount or RecursionCount out of "
	            "range), %s: off for the session, one line, nothing written", label);
	Check(allOff, name, offLine);
	M::Reset();
}

void TestKeptSoundRefusals()
{
	// an unknown build
	M::Reset();
	ProxyExe::Test::DropSymbol(-1);
	memset(g_base, 0, 0x1000);
	VpExeFakeHeader(g_base, kVpExeBuildUnknown);
	size_t before = LineCount();
	bool on = M::ArmKeptSound((size_t)g_base, true, NULL);
	const int r = M::PollKeptSound(g_kpNow += 1000);
	Check(!on && r == M::kKeptNone && LineCount() == before + 1 && Has(LastLine(), "music kept sound: off: not an EXE build the patch knows"),
	      "kept refusal: an unknown build: one off line, the poll does nothing", LastLine());
	// the player's pointer not carried
	M::Reset();
	LayKept(kVpExeBuild26577625);
	Orphan(40, kEnded);
	ProxyExe::Test::DropSymbol(VPX_pxa_music_player);
	before = LineCount();
	on = M::ArmKeptSound((size_t)g_base, true, NULL);
	M::PollKeptSound(g_kpNow += 1000);
	ProxyExe::Test::DropSymbol(-1);
	Check(!on && LineCount() == before + 1 && Has(LastLine(), "music kept sound: off: ") && Has(LastLine(), "is not carried") &&
	          KeptOf() == Obj(40),
	      "kept refusal: pxa_music_player not carried: one off line, nothing written", LastLine());
	// the guard on both builds: each pattern wrong or not carried
	const int builds[2] = {kVpExeBuild4390913, kVpExeBuild26577625};
	for (int k = 0; k < 2; ++k)
	{
		const int b = builds[k];
		bool allOff = true;
		for (unsigned i = 0; i < kKeptRowCount; ++i)
		{
			M::Reset();
			LayKept(b);
			Orphan(41, kEnded);
			KeptCode(b, i)[0] ^= 0xFF;
			before = LineCount();
			on = M::ArmKeptSound((size_t)g_base, true, NULL);
			M::PollKeptSound(g_kpNow += 1000);
			if (on || LineCount() != before + 1 || !Has(LastLine(), "music kept sound: off: the pattern \"") || KeptOf() != Obj(41))
				allOff = false;
			M::Reset();
			LayKept(b);
			ProxyExe::Test::DropSymbol(kKeptRows[i].sym);
			before = LineCount();
			on = M::ArmKeptSound((size_t)g_base, true, NULL);
			ProxyExe::Test::DropSymbol(-1);
			if (on || LineCount() != before + 1 || !Has(LastLine(), "is not carried")) allOff = false;
		}
		Check(allOff, b == kVpExeBuild4390913 ? "kept refusal: each pattern wrong or not carried, 4390913: off, nothing written"
		                                     : "kept refusal: each pattern wrong or not carried, 26577625: off, nothing written",
		      LastLine());
	}
	// the key's default off reason when none is given
	M::Reset();
	before = LineCount();
	M::ArmKeptSound((size_t)g_base, false, NULL);
	Check(LineCount() == before + 1 && Has(LastLine(), "music kept sound: off: FixMusicKeptSound is not in effect"),
	      "kept refusal: key off without a reason: the default off line", LastLine());
	M::Reset();
}

// ============================================================ the two music options changed live (ticket 5924, live group A)
// SetLeaderThemeLive and SetKeptSoundLive stand for the options apply step (any thread), Take..Live and Poll.. for the
// music's next poll, in the product's order (OnLeaderThemePoll, OnKeptSoundPoll). Every check's name starts with "theme live"
// or "kept live": the fail-first run server/evidence/5924/failfirst_5924.py requires that main's source fails these and only
// these.
int ThemeLivePoll(int answer, int* took)
{
	*took = M::TakeLeaderThemeLive((size_t)g_base);
	return M::PollLeaderTheme(answer);
}
std::string LineBefore(size_t back)   // back 0: the last line
{
	const size_t n = ProxyRtInt::g_lines.size();
	return n > back ? ProxyRtInt::g_lines[n - 1 - back] : std::string("(no line)");
}

void TestLeaderThemeLive(int build)
{
	unsigned char* A = g_tb[0];
	int took = 0;
	M::Reset();
	ProxyExe::Test::DropSymbol(-1);
	Lay(build);
	LayThemeBlock(A, 0, g_tv[0]);
	SetBlock(build, A);
	SetTrack(build, 0x5A17C3u);
	M::ArmLeaderTheme((size_t)g_base, false, "LeaderWarThemeAtWar: off: the line is 0");
	M::PollLeaderTheme(0);   // the first poll, at peace, with the option off
	// 0 -> 1: the setter writes nothing; the next poll arms (its first sight of the block); the next war plays the theme
	Snap(build, A);
	size_t before = LineCount();
	M::SetLeaderThemeLive(true);
	const bool quiet = LineCount() == before && Same(build, A, 0);
	int r = ThemeLivePoll(0, &took);
	Check(quiet && took == M::kLiveOn && r == M::kThemeFirstSight && Same(build, A, 0) && LineCount() == before + 2 &&
	          Has(LineBefore(1), "leader war theme: on: ") &&
	          Has(LastLine(), "options: live: [Extras] LeaderWarThemeAtWar = 1 applied: armed"),
	      "theme live: 0 -> 1 after the first poll: the setter alone does nothing, the next poll arms (first sight, nothing "
	      "written), the on line and one applied line", LastLine());
	r = ThemeLivePoll(1, &took);
	Check(took == M::kLiveNone && r == M::kThemeWrote && Same(build, A, 1, true),
	      "theme live: 0 -> 1: the war that begins next plays the theme (+0x40 = 1, the track's id 0)", LastLine());
	// 1 -> 0 with nothing due (the EXE has played the theme): a war that begins writes nothing
	ThemeFlag(build) = 0;
	M::PollLeaderTheme(0);
	Snap(build, A);
	before = LineCount();
	M::SetLeaderThemeLive(false);
	r = ThemeLivePoll(1, &took);
	Check(took == M::kLiveOff && r == M::kThemeNone && Same(build, A, 0) && LineCount() == before + 1 &&
	          Has(LastLine(), "options: live: [Extras] LeaderWarThemeAtWar = 0 applied: a war that begins from now on") &&
	          !Has(LastLine(), "is due already"),
	      "theme live: 1 -> 0: a war that begins at that poll writes nothing, one applied line", LastLine());
	// back to 1 while that war runs: the answer remembered from before the switch-off (peace) is forgotten
	M::SetLeaderThemeLive(true);
	r = ThemeLivePoll(1, &took);
	const int rRuns = M::PollLeaderTheme(1);
	Check(took == M::kLiveOn && r == M::kThemeFirstSight && rRuns == M::kThemeNone && Same(build, A, 0),
	      "theme live: 0 -> 1 while a war runs that began with the option off: nothing written (as a start's first poll)", LastLine());
	M::PollLeaderTheme(0);
	r = ThemeLivePoll(2, &took);
	Check(took == M::kLiveNone && r == M::kThemeWrote && ThemeFlag(build) == 1, "theme live: then peace and a new war: written", LastLine());
	// 1 -> 0 with the request still set: left as it is (the EXE's own request), and the line says so
	Snap(build, A);
	M::SetLeaderThemeLive(false);
	r = ThemeLivePoll(2, &took);
	Check(took == M::kLiveOff && r == M::kThemeNone && Same(build, A, 1) && Has(LastLine(), "+0x40 is 1) and still plays once"),
	      "theme live: 1 -> 0 with a theme due: +0x40 left at 1, the applied line says it", LastLine());
	// two changes between two polls: the newest wins; taken once
	ThemeFlag(build) = 0;
	Snap(build, A);
	M::SetLeaderThemeLive(true);
	M::SetLeaderThemeLive(false);
	r = ThemeLivePoll(0, &took);
	int again = 0;
	const int rAgain = ThemeLivePoll(1, &again);
	Check(took == M::kLiveOff && again == M::kLiveNone && r == M::kThemeNone && rAgain == M::kThemeNone && Same(build, A, 0) &&
	          Has(LastLine(), "= 0 applied: it was not running"),
	      "theme live: 1 then 0 between two polls: the newest is taken, once", LastLine());
	// off and on again between two polls while it runs: nothing is forgotten, the war that began in between is played
	M::SetLeaderThemeLive(true);
	ThemeLivePoll(0, &took);
	M::SetLeaderThemeLive(false);
	M::SetLeaderThemeLive(true);
	r = ThemeLivePoll(1, &took);
	Check(took == M::kLiveOn && r == M::kThemeWrote && ThemeFlag(build) == 1 && Has(LineBefore(1), "= 1 applied: it runs already"),
	      "theme live: 0 then 1 between two polls while it runs: it goes on as it was", LineBefore(1));
	// negative: the EXE's code is not as expected: refused, LOUD, nothing written
	M::Reset();
	Lay(build);
	LayThemeBlock(A, 0, g_tv[0]);
	SetBlock(build, A);
	M::ArmLeaderTheme((size_t)g_base, false, NULL);
	ThemeCode(build, 0)[0] ^= 0xFF;
	Snap(build, A);
	M::SetLeaderThemeLive(true);
	r = ThemeLivePoll(0, &took);
	const int rWar = M::PollLeaderTheme(1);
	Check(took == M::kLiveFailed && r == M::kThemeNone && rWar == M::kThemeNone && Same(build, A, 0) &&
	          Has(LineBefore(1), "leader war theme: off: the pattern \"") &&
	          Has(LastLine(), "options: LOUD: live: [Extras] LeaderWarThemeAtWar = 1 NOT applied: the extra cannot run on this EXE"),
	      "theme live (negative): 0 -> 1 with a pattern that does not match: LOUD, nothing written", LastLine());
	M::Reset();
}

int KeptLivePoll(int* took)
{
	g_kpNow += 1000;
	*took = M::TakeKeptSoundLive((size_t)g_base, g_kpNow);
	return M::PollKeptSound(g_kpNow);
}

void TestKeptSoundLive(int build)
{
	int took = 0;
	M::Reset();
	ProxyExe::Test::DropSymbol(-1);
	LayKept(build);
	M::ArmKeptSound((size_t)g_base, false, "FixMusicKeptSound: off: the line is 0");
	Orphan(65, kFree);
	M::PollKeptSound(g_kpNow += 1000);   // the first poll, with the option off: the orphaned sound stays named
	// 0 -> 1: the setter writes nothing; the next poll arms and forgets it
	SnapKept();
	size_t before = LineCount();
	M::SetKeptSoundLive(true);
	const bool quiet = LineCount() == before && SameKept(false);
	int r = KeptLivePoll(&took);
	Check(quiet && took == M::kLiveOn && r == M::kKeptCleared && SameKept(true) && LockFree() && LineCount() == before + 3 &&
	          Has(LineBefore(2), "music kept sound: on: ") &&
	          Has(LineBefore(1), "options: live: [Extras] FixMusicKeptSound = 1 applied: armed") &&
	          Has(LastLine(), LetGo(Obj(65), "the mend").c_str()),
	      "kept live: 0 -> 1 after the first poll: the setter alone does nothing, the next poll arms and forgets the orphaned "
	      "sound", LastLine());
	// 1 -> 0 while a leader screen's sound is kept: its let-go line, nothing written, no lock held; then orphaned: as the game
	Keep(5);
	M::PollKeptSound(g_kpNow += 1000);
	SnapKept();
	before = LineCount();
	M::SetKeptSoundLive(false);
	r = KeptLivePoll(&took);
	Check(took == M::kLiveOff && r == M::kKeptNone && SameKept(false) && LockFree() && LineCount() == before + 2 &&
	          Has(LineBefore(1), LetGo(Obj(5), "nobody: switched off").c_str()) && Has(LineBefore(1), "after 1.0 s: polls 1,") &&
	          Has(LastLine(), "options: live: [Extras] FixMusicKeptSound = 0 applied: a kept sound is left as the game leaves it"),
	      "kept live: 1 -> 0: nothing written, the lock free, the kept sound's line closed, one applied line", LastLine());
	Orphan(5, kEnded);
	SnapKept();
	before = LineCount();
	r = KeptLivePoll(&took);
	Check(took == M::kLiveNone && r == M::kKeptNone && SameKept(false) && LineCount() == before,
	      "kept live: after 1 -> 0 an orphaned sound stays named, no line", LastLine());
	// back to 1: forgotten, its counts new
	M::SetKeptSoundLive(true);
	r = KeptLivePoll(&took);
	Check(took == M::kLiveOn && r == M::kKeptCleared && SameKept(true) && Has(LastLine(), "after 0.0 s: polls 1, resumable 0, orphaned 1,"),
	      "kept live: 0 -> 1 again: the orphaned sound forgotten, its counts new", LastLine());
	// two changes between two polls: the newest wins
	Orphan(6, kEnded);
	SnapKept();
	M::SetKeptSoundLive(true);
	M::SetKeptSoundLive(false);
	r = KeptLivePoll(&took);
	Check(took == M::kLiveOff && r == M::kKeptNone && SameKept(false), "kept live: 1 then 0 between two polls: the newest is taken",
	      LastLine());
	// negative: the player's lock was not as expected earlier in the session: refused, also when the lock looks right again
	M::Reset();
	LayKept(build);
	M::ArmKeptSound((size_t)g_base, true, NULL);
	Orphan(30, kEnded);
	unsigned char saved[0x18];
	memcpy(saved, g_kpPlayer + M::kOffPlayerLock, sizeof(saved));
	Put32(g_kpPlayer + M::kOffPlayerLock + M::kCsRecursion, 0x20000);
	const int rLayout = M::PollKeptSound(g_kpNow += 1000);
	memcpy(g_kpPlayer + M::kOffPlayerLock, saved, sizeof(saved));
	SnapKept();
	M::SetKeptSoundLive(false);
	KeptLivePoll(&took);
	M::SetKeptSoundLive(true);
	r = KeptLivePoll(&took);
	Check(rLayout == M::kKeptLayout && took == M::kLiveFailed && r == M::kKeptNone && SameKept(false) &&
	          Has(LastLine(), "options: LOUD: live: [Extras] FixMusicKeptSound = 1 NOT applied: a check of the player's lock failed"),
	      "kept live (negative): the lock's layout failed earlier in the session: 0 then 1 is refused, LOUD, nothing written",
	      LastLine());
	// negative: the EXE's code is not as expected
	M::Reset();
	LayKept(build);
	M::ArmKeptSound((size_t)g_base, false, NULL);
	Orphan(41, kEnded);
	KeptCode(build, 0)[0] ^= 0xFF;
	SnapKept();
	M::SetKeptSoundLive(true);
	r = KeptLivePoll(&took);
	Check(took == M::kLiveFailed && r == M::kKeptNone && SameKept(false) &&
	          Has(LineBefore(1), "music kept sound: off: the pattern \"") &&
	          Has(LastLine(), "options: LOUD: live: [Extras] FixMusicKeptSound = 1 NOT applied: the fix cannot run on this EXE"),
	      "kept live (negative): 0 -> 1 with a pattern that does not match: LOUD, nothing written", LastLine());
	M::Reset();
}
}  // namespace

int main(int argc, char** argv)
{
	for (int i = 1; i < argc; ++i)
	{
		if (!strcmp(argv[i], "-v")) g_verbose = true;
		else if (!strcmp(argv[i], "--expect-fail")) g_expectFail = true;
	}
	g_base = static_cast<unsigned char*>(VirtualAlloc(NULL, kImageAlloc, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
	g_kpPages = static_cast<unsigned char*>(VirtualAlloc(NULL, 0x2000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
	if (!g_base || !g_kpPages)
	{
		printf("music_state_test: no memory for the fake image\n");
		return 2;
	}
	g_kpPlayer = g_kpPages + 0x1000 - M::kOffPlayerLock;   // ticket 5874: the player's fields end the first page
	TestFormat();
	TestArm(kVpExeBuild4390913, VpExeBuildLabel(kVpExeBuild4390913));
	TestLines(kVpExeBuild26577625);
	TestRefusals();
	TestFilter();
	TestGuards();
	TestNoScript();   // ticket 5716
	TestWarSongsPoll(kVpExeBuild26577625);
	TestWarSongsPoll(kVpExeBuild4390913);
	TestWarSongsRefusals();
	TestWarSongsLive(kVpExeBuild26577625);  // ticket 5670
	TestWarSongsLive(kVpExeBuild4390913);
	TestLeaderTheme(kVpExeBuild26577625);   // ticket 5549
	TestLeaderTheme(kVpExeBuild4390913);
	TestLeaderThemeRefusals();
	TestKeptSound(kVpExeBuild26577625);   // ticket 5874
	TestKeptSound(kVpExeBuild4390913);
	TestKeptSoundRefusals();
	TestLeaderThemeLive(kVpExeBuild26577625);   // ticket 5924
	TestLeaderThemeLive(kVpExeBuild4390913);
	TestKeptSoundLive(kVpExeBuild26577625);
	TestKeptSoundLive(kVpExeBuild4390913);
	printf("measure: %u log lines\n", (unsigned)LineCount());
	if (g_verbose)
		for (size_t i = 0; i < ProxyRtInt::g_lines.size(); ++i) printf("  log: %s\n", ProxyRtInt::g_lines[i].c_str());
	printf("music_state_test: %d/%d checks passed\n", g_passed, g_checks);
	if (g_kpLockInit) DeleteCriticalSection(KpLock());
	VirtualFree(g_kpPages, 0, MEM_RELEASE);
	VirtualFree(g_base, 0, MEM_RELEASE);
	return g_passed == g_checks ? 0 : 1;
}
