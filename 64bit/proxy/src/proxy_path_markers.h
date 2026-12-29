// proxy_path_markers.h - the game's markers of a unit's planned move emptied while the server draws them ([Renderer]
// ServerPath = 1, ticket 5803). Written 2026-12-20 for this repository. SPDX-License-Identifier: GPL-3.0-or-later
//
// What the EXE does [C, read of build 4390913, research/02-exe-internals/arrows-and-movement-path.md 2.5]: its
// MovementPath system draws two things that do not depend on each other: the path's markers (instances of 18 marker
// models) and the column of light over the selected unit. The view mask's bit 0x800000 switches both. So with that bit
// cleared (ticket 0300) the server's markers stood alone, but the column was gone too.
//
// What this file does: the bit stays set, and the number of draw groups of each marker model is 0 while the server draws
// the markers. The EXE's recorder returns at once for a model without groups; the column has lists of its own and goes on
// as at 0: same clock, same depth, nothing to hand over. One aligned 4-byte value in .data per model (D228); no code byte.
//
// Rules: all 18 models or none. A value is replaced only when it looks as the loader leaves it (a model is there, its
// groups too, 1 to kMaxGroups of them), and the value found is kept per model, never a constant. A model that is not
// loaded has none and is left alone. The EXE may release and load the models at any time, so Look runs once per frame on
// its main thread and Hold empties what was loaded again. Anything else that is found: the others are put back and the
// caller clears the bit, as before this file. PutBack writes a kept value only into the same model and only over our 0.
// Before the first write the running image is checked once: a known build, the symbols carried, three patterns (an
// object's place and size, the fields the recorder is given, the system's address) and the memory (.data, writable).
//
// Header only, C++03 (the proxy's VC9 toolchain). Glue: proxy_shell.cpp (Mask, ProxyShellOverlay). Main thread only.
#pragma once
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "proxy_exe.h"

// The run-time guard (exe-build-table.md section 4; exebuild/patterns.txt lists this file). Bytes of build 4390913.
//   pxp_marker_object: a marker instance's model: index * 0x60, the instance pointer at +0x958, the object at +0x940
//   pxp_marker_draw:   what the recorder is given: the object's +0x48, +0x38 (the group count), +0x30, +0x40, +0x50
//   pxp_path_entry:    the frame's test of view bit 0x800000 and the system's address
#define VP_PATH_MARKER_PATTERNS(X) \
	X(pxp_marker_object, "path marker object", "0F BF 46 FC 8D 04 40 C1 E0 05 8B BC 28 58 09 00 00 8D 9C 28 40 09 00 00 83 C7 10") \
	X(pxp_marker_draw, "path marker draw", "8B 4B 48 8B 53 38 51 8B 4B 30 52 8B 53 40 51 8B 4B 50 52 C1 E0 04 51") \
	X(pxp_path_entry, "path system entry", "F7 86 B4 01 00 00 00 00 80 00 74 0A B9 R(pxp_path_system)")

namespace ProxyPathMarkers
{
const int kModels = 18;
const uint32_t kFirst = 0x940, kStride = 0x60;                       // the objects inside the system
const uint32_t kOffModel = 0x00, kOffGroups = 0x30, kOffCount = 0x38;   // the model loaded, its groups, how many
const LONG kMaxGroups = 64;

struct State
{
	uintptr_t base;           // the image checked (0 = not yet)
	uintptr_t system;         // the system's address in the running image, 0 when the check failed
	LONG kept[kModels];       // the count replaced by 0, 0 = nothing of ours stands there
	DWORD model[kModels];     // the model it belongs to
	char why[224];            // why not
};
inline State& St()
{
	static State s = {0, 0, {0}, {0}, {0}};
	return s;
}
inline uintptr_t Object(const State& s, int i) { return s.system + kFirst + (uintptr_t)i * kStride; }
inline volatile LONG* Count(const State& s, int i) { return reinterpret_cast<volatile LONG*>(Object(s, i) + kOffCount); }
inline DWORD Field(const State& s, int i, uint32_t off) { return *reinterpret_cast<const volatile DWORD*>(Object(s, i) + off); }

// True if [addr, addr + n) lies in committed memory that may be written and not executed (the EXE's .data).
inline bool WritableData(uintptr_t addr, size_t n)
{
	for (uintptr_t at = addr; at < addr + n;)
	{
		MEMORY_BASIC_INFORMATION mi;
		if (VirtualQuery((const void*)at, &mi, sizeof(mi)) != sizeof(mi) || mi.State != MEM_COMMIT ||
		    (mi.Protect != PAGE_READWRITE && mi.Protect != PAGE_WRITECOPY))
			return false;
		at = (uintptr_t)mi.BaseAddress + mi.RegionSize;
	}
	return true;
}

// Checks the image at base once; false with s.why when nothing may be written.
inline bool CheckImage(uintptr_t base, State& s)
{
	if (s.base == base && base) return s.system != 0;
	memset(&s, 0, sizeof(s));
	s.base = base;
	uint32_t stamp = 0, size = 0;
	const int build = ProxyExe::BuildOfImage(base, &stamp, &size);
	if (build == kVpExeBuildUnknown)
	{
		ProxyExe::UnknownBuild(s.why, sizeof(s.why), "", stamp, size);
		return false;
	}
	struct Row
	{
		int sym;
		const char* name;
		const char* bytes;
	};
#define VP_PATH_MARKER_ROW(sym, name, bytes) {VPX_##sym, name, bytes},
	static const Row kRows[] = {VP_PATH_MARKER_PATTERNS(VP_PATH_MARKER_ROW)};
#undef VP_PATH_MARKER_ROW
	if (!ProxyExe::Va(build, VPX_pxp_path_system))
	{
		ProxyExe::NotCarried(s.why, sizeof(s.why), "", build, VPX_pxp_path_system);
		return false;
	}
	for (size_t i = 0; i < sizeof(kRows) / sizeof(kRows[0]); ++i)
	{
		if (!ProxyExe::Va(build, kRows[i].sym))
		{
			ProxyExe::NotCarried(s.why, sizeof(s.why), "", build, kRows[i].sym);
			return false;
		}
		VpExePatternResult r;
		if (!ProxyExe::CheckPattern(build, base, kRows[i].sym, kRows[i].bytes, &r))
		{
			_snprintf_s(s.why, sizeof(s.why), _TRUNCATE, "the pattern \"%s\" does not match on %s (%s at +%d)", kRows[i].name,
			            VpExeBuildLabel(build), r.reason, r.offset);
			return false;
		}
	}
	const uintptr_t at = ProxyExe::Addr(build, VPX_pxp_path_system, base);
	if ((at & 3) != 0 || !WritableData(at + kFirst, kModels * kStride))
	{
		_snprintf_s(s.why, sizeof(s.why), _TRUNCATE, "the marker models do not lie in writable data on %s", VpExeBuildLabel(build));
		return false;
	}
	s.system = at;
	return true;
}

enum Seen
{
	kNothing,   // not loaded, or our 0 stands there
	kFull,      // as the loader leaves it: the count may be replaced
	kStrange    // neither
};
inline Seen SeenAt(const State& s, int i)
{
	const DWORD model = Field(s, i, kOffModel);
	const LONG n = *Count(s, i);
	if (n == 0) return model == 0 || (s.kept[i] != 0 && s.model[i] == model) ? kNothing : kStrange;
	return model != 0 && n > 0 && n <= kMaxGroups && Field(s, i, kOffGroups) != 0 ? kFull : kStrange;
}

// Is there anything to do? One look per frame while the markers are held: reads only.
inline bool Look()
{
	const State& s = St();
	if (!s.system) return false;
	for (int i = 0; i < kModels; ++i)
		if (SeenAt(s, i) != kNothing) return true;
	return false;
}

// Puts every kept count back where our 0 still stands in the same model; returns how many.
inline int PutBack()
{
	State& s = St();
	int n = 0;
	for (int i = 0; i < kModels && s.system; ++i)
	{
		if (s.kept[i] && Field(s, i, kOffModel) == s.model[i] &&
		    InterlockedCompareExchange(Count(s, i), s.kept[i], 0) == 0)
			++n;
		s.kept[i] = 0;
		s.model[i] = 0;
	}
	return n;
}

// Empties every loaded marker model of the image at base. Returns how many were emptied now (0: nothing new), or -1 with
// St().why: nothing is held, what was is put back.
inline int Hold(uintptr_t base)
{
	State& s = St();
	if (!CheckImage(base, s)) return -1;
	for (int i = 0; i < kModels; ++i)
		if (SeenAt(s, i) == kStrange)
		{
			_snprintf_s(s.why, sizeof(s.why), _TRUNCATE, "marker model %d is not as the game's loader leaves it (model 0x%08lx, "
			            "groups 0x%08lx, count %ld)", i, Field(s, i, kOffModel), Field(s, i, kOffGroups), *Count(s, i));
			PutBack();
			return -1;
		}
	int n = 0;
	for (int i = 0; i < kModels; ++i)
	{
		const LONG c = *Count(s, i);
		if (c == 0)
		{
			if (Field(s, i, kOffModel) == 0) s.kept[i] = 0;   // released since
			continue;
		}
		s.model[i] = Field(s, i, kOffModel);
		s.kept[i] = c;
		InterlockedExchange(Count(s, i), 0);
		++n;
	}
	return n;
}
}  // namespace ProxyPathMarkers
