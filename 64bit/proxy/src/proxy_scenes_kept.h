// proxy_scenes_kept.h - how many AI leaders' 3D scenes the 32-bit EXE keeps in memory ([Memory] LeaderScenesKept, ticket
// 5822; the find is ticket 5807's). Written 2026-12-19 for this repository. SPDX-License-Identifier: GPL-3.0-or-later
//
// What the EXE does [C, read of build 4390913, research/04-memory-investigation/ownership-and-ceiling.md 9.6 and 9.7]: with
// every game it loads the scenes of the AI leaders 1 to 21 and keeps them, about 155 MB of its own heap. It has a limit of
// its own, the ini key [LeaderheadSettings] MaxResidentScenes of GraphicsSettingsDX11.ini (shipped -1 = no limit), a number
// in its .data that only its start-up reader takes from the ini; its start-up check turns 0 into -1. When a scene is loaded
// or shown and more than the limit are resident, the one used longest ago is freed, and read again when its leader opens.
// The number never goes back into the ini: the reader is the only code that hands its address to the ini object, and that
// object keeps its own copy of every line.
//
// What this file does: before the proxy forwards ICvGame1::Init (new game) and ICvGame1::Read (load) to the server, before
// the EXE loads the first scene of that game, it writes the wanted number over the shipped -1. One aligned 4-byte write in
// .data (D228); no code byte, no .rdata, no ini. A number the player has set in the ini (anything but -1) stays. A number
// this file wrote itself is changed or put back to -1 when the option has changed, so the option counts from the next load;
// and it is put back when the proxy's image is unloaded (PutBack: the EXE does that at a mod change, the next image starts
// without knowledge of it and would take it for the player's). One log line per game start names the number found, the
// number written and why. Nothing here is game state: the EXE reads the number only where it loads, shows and frees a
// leader's models and textures, the DLL never sees it, and no network message or save holds it.
// Before the first write the running image is checked once: a known build (PE stamp + SizeOfImage), the symbols carried
// (exebuild/symbols/proxy.tsv lsk_*; local per-build tables, D202), two patterns that tie the number's address (the
// start-up check, the comparison where a scene is loaded) and its page (writable, not executable). Any failure writes
// nothing, and the game runs on with the EXE's own behaviour.
//
// Header only, C++03 (the proxy's VC9 toolchain); the unit test rt_tests/scenes_kept_unit.cpp includes it with a fake
// image. The glue is in proxy_terrainpool.cpp (Before).
#pragma once
#include <windows.h>
#include <stdio.h>
#include "proxy_exe.h"

// The run-time guard (exe-build-table.md section 4; exebuild/patterns.txt lists this file). Bytes of build 4390913.
//   lsk_start_check: the settings check at start-up: if the limit is 0, it becomes -1
//   lsk_load_check:  a scene was loaded: resident count (+0x18) + 1 compared with the limit, unsigned; not above: skip
#define VP_SCENES_KEPT_PATTERNS(X) \
	X(lsk_start_check, "start-up check of the scene limit", "53 33 DB 39 1D R(lsk_limit) 75 0A C7 05 R(lsk_limit) FF FF FF FF") \
	X(lsk_load_check, "scene limit at a scene's load", "8B 41 18 40 3B 05 R(lsk_limit) 76 43 8B 41 20 8B 51 0C")

namespace ProxyScenesKept
{
const int kExeAll = -1;   // the EXE's own value for "no limit", the shipped one

typedef void (*LogFn)(const char* line);

// The number the EXE should have for this option value: 1 to 42 = that many, -1 = the EXE's own behaviour, 0 = automatic:
// 1 under Wine/Proton, the EXE's own behaviour on Windows (until a slow disk has been measured).
inline int Wanted(int option, bool wine)
{
	if (option > 0) return option;
	return option == 0 && wine ? 1 : kExeAll;
}

struct State
{
	uintptr_t base;    // the image checked (0 = not yet)
	uintptr_t limit;   // the number's address in the running image, 0 when the check failed
	int written;       // what this file wrote last, kExeAll = nothing of ours stands in the EXE
	char why[224];     // the check's failure
};
inline State& St()
{
	static State s = {0, 0, kExeAll, {0}};
	return s;
}

// True if the 4 bytes at addr lie in committed memory that may be written and not executed (the EXE's .data).
inline bool WritableData(uintptr_t addr)
{
	MEMORY_BASIC_INFORMATION mi;
	if ((addr & 3) != 0 || VirtualQuery((const void*)addr, &mi, sizeof(mi)) != sizeof(mi)) return false;
	return mi.State == MEM_COMMIT && (mi.Protect == PAGE_READWRITE || mi.Protect == PAGE_WRITECOPY);
}

// Checks the image at base; fills s. Returns true when the number may be written.
inline bool CheckImage(uintptr_t base, State& s)
{
	s.base = base;
	s.limit = 0;
	s.why[0] = 0;
	uint32_t stamp = 0, size = 0;
	const int build = ProxyExe::BuildOfImage(base, &stamp, &size);
	if (build == kVpExeBuildUnknown)
	{
		ProxyExe::UnknownBuild(s.why, sizeof(s.why), "", stamp, size);
		return false;
	}
	const int syms[] = {VPX_lsk_limit, VPX_lsk_start_check, VPX_lsk_load_check};
	for (size_t i = 0; i < sizeof(syms) / sizeof(syms[0]); ++i)
		if (!ProxyExe::Va(build, syms[i]))
		{
			ProxyExe::NotCarried(s.why, sizeof(s.why), "", build, syms[i]);
			return false;
		}
	struct Row
	{
		int sym;
		const char* name;
		const char* bytes;
	};
#define VP_SCENES_KEPT_ROW(sym, name, bytes) {VPX_##sym, name, bytes},
	static const Row kRows[] = {VP_SCENES_KEPT_PATTERNS(VP_SCENES_KEPT_ROW)};
#undef VP_SCENES_KEPT_ROW
	for (size_t i = 0; i < sizeof(kRows) / sizeof(kRows[0]); ++i)
	{
		VpExePatternResult r;
		if (!ProxyExe::CheckPattern(build, base, kRows[i].sym, kRows[i].bytes, &r))
		{
			_snprintf_s(s.why, sizeof(s.why), _TRUNCATE, "the pattern %s does not match on %s (%s at %d)", kRows[i].name,
			            VpExeBuildLabel(build), r.reason, r.offset);
			return false;
		}
	}
	const uintptr_t at = ProxyExe::Addr(build, VPX_lsk_limit, base);
	if (!WritableData(at))
	{
		_snprintf_s(s.why, sizeof(s.why), _TRUNCATE, "the number does not lie in writable data on %s", VpExeBuildLabel(build));
		return false;
	}
	s.limit = at;
	return true;
}

// The step before a game. option: [Memory] LeaderScenesKept; trigger: "ICvGame1::Init" or "ICvGame1::Read". Returns NULL
// when the number was written, else why not: "unsupported_exe", "player" (a number the player has set), "same" (the wanted
// number stands there already). Writes one log line at every call. The caller holds a lock.
inline const char* BeforeGame(uintptr_t base, int option, bool wine, const char* trigger, LogFn log)
{
	State& s = St();
	char line[560];
	const int want = Wanted(option, wine);
	const char* how = option > 0 ? "that many" : option < 0 ? "as the EXE's own number says" :
	                  wine ? "automatic, 1 under Wine" : "automatic, as the EXE's own number says on Windows";
	if (s.base != base || base == 0) CheckImage(base, s);
	if (!s.limit)
	{
		_snprintf_s(line, sizeof(line), _TRUNCATE, "sceneskept: off before %s: %s: nothing written ([Memory] LeaderScenesKept "
		            "= %d: %s; ticket 5822)", trigger, s.why, option, how);
		log(line);
		return "unsupported_exe";
	}
	volatile LONG* at = reinterpret_cast<volatile LONG*>(s.limit);
	const int now = (int)*at;
	const char* result = NULL;
	char what[96];
	if (now != kExeAll && now != s.written)
	{
		result = "player";
		_snprintf_s(what, sizeof(what), _TRUNCATE, "stays, it is the player's own MaxResidentScenes");
	}
	else if (now == want)
	{
		result = "same";
		_snprintf_s(what, sizeof(what), _TRUNCATE, "stays, nothing to write");
	}
	else
	{
		InterlockedExchange(at, (LONG)want);
		s.written = want;
		_snprintf_s(what, sizeof(what), _TRUNCATE, "%d written", want);
	}
	_snprintf_s(line, sizeof(line), _TRUNCATE, "sceneskept: before %s: leaders' scenes the EXE keeps (-1 = all): found %d, %s "
	            "([Memory] LeaderScenesKept = %d: %s; ticket 5822)", trigger, now, what, option, how);
	log(line);
	return result;
}

// Before the proxy's image is unloaded (loader lock; logs nothing itself): the shipped -1 back where this file's number
// still stands. True with a line for the log when it was put back.
inline bool PutBack(char* line, size_t cap)
{
	State& s = St();
	if (line && cap) line[0] = 0;
	if (s.written == kExeAll || !s.limit || !WritableData(s.limit)) return false;
	const int ours = s.written;
	s.written = kExeAll;
	if (InterlockedCompareExchange(reinterpret_cast<volatile LONG*>(s.limit), (LONG)kExeAll, (LONG)ours) != (LONG)ours) return false;
	if (line && cap)
		_snprintf_s(line, cap, _TRUNCATE, "sceneskept: the EXE's own -1 is back in place of %d (ticket 5822)", ours);
	return true;
}

namespace Test
{
// Forgets the checked image and what was written, as a newly loaded image does.
inline void Reset()
{
	State& s = St();
	memset(&s, 0, sizeof(s));
	s.written = kExeAll;
}
}  // namespace Test
}  // namespace ProxyScenesKept
