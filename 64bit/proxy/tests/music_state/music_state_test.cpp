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
	return true;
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
}  // namespace

int main(int argc, char** argv)
{
	for (int i = 1; i < argc; ++i)
	{
		if (!strcmp(argv[i], "-v")) g_verbose = true;
		else if (!strcmp(argv[i], "--expect-fail")) g_expectFail = true;
	}
	g_base = static_cast<unsigned char*>(VirtualAlloc(NULL, kImageAlloc, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
	if (!g_base)
	{
		printf("music_state_test: no memory for the fake image\n");
		return 2;
	}
	TestFormat();
	TestArm(kVpExeBuild4390913, VpExeBuildLabel(kVpExeBuild4390913));
	TestLines(kVpExeBuild26577625);
	TestRefusals();
	printf("measure: %u log lines\n", (unsigned)LineCount());
	if (g_verbose)
		for (size_t i = 0; i < ProxyRtInt::g_lines.size(); ++i) printf("  log: %s\n", ProxyRtInt::g_lines[i].c_str());
	printf("music_state_test: %d/%d checks passed\n", g_passed, g_checks);
	VirtualFree(g_base, 0, MEM_RELEASE);
	return g_passed == g_checks ? 0 : 1;
}
