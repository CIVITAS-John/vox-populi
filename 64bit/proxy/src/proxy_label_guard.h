// proxy_label_guard.h - a UI label text of 16 KB or more no longer ends the game (ticket 5467, fork #77, K72 fix B).
// Written 2026-12-11 for this repository. SPDX-License-Identifier: GPL-3.0-or-later
//
// The fault (research/06-tooling-and-workflows/known-crash-causes.md K72.1; build 4390913 VAs): the EXE's label text
// setter (lbg_settext, thiscall (control, text), ret 4) takes n = strnlen(text, 0x4000) and asks the UI manager's
// size-bucket string allocator (lbg_stralloc) for n + 1 bytes. The allocator's largest bucket is 16 KB and it returns 0
// above that, so a text of 16,384 bytes or more gets 0 and the setter reads through it (EXE+0x2BE62A on build 26577625,
// fork #77: one VP notification of 50,600 bytes put into a label by VP's NotificationLogPopup at every load). Every
// producer of a long label text hits it, the patch's off mode (VP's own 32-bit DLL) too.
//
// The guard: the one in-memory code write the owner OKed for this crash (2026-12-10 on ticket 5464; D200 per fix,
// D228's conditions). At boot the proxy writes a 5-byte jump (E9 rel32) over the setter's first instructions, to
// GuardedSetText in this image. A text shorter than 16,384 bytes goes on unchanged; a longer one is copied into a buffer
// of the guard's own, cut under 16,384 bytes (CutLength: at the last "[NEWLINE]" in the second half of the window, else
// at a UTF-8 character boundary), and that copy is passed on. Either way the original setter runs, through a trampoline
// that holds the six bytes the jump covers (three whole instructions with no relative or absolute operand: push ebx;
// push esi; mov esi,[esp+0Ch]) and jumps back to the setter's seventh byte. One log line per cut (the first
// kLoudCuts; the rest are counted and said at unload). The caller's text is never written.
//
// Conditions (D228; checked in this order, each refusal one log line, nothing written):
//   - the running EXE is a build the patch knows (PE stamp and SizeOfImage, exebuild/include/vp_exe_build.h);
//   - the build has no CEG (BuildHasCeg: Steam build 4390913 carries Steam's CEG, which hashes code bytes and ends the
//     game later for a changed byte; the guard stays off there, D228);
//   - the build table carries the guard's symbols (exebuild/symbols/proxy.tsv lbg_*, uid_uimanager; the per-build tables
//     are local only, D202: no address of build 26577625 is in git or in a log line);
//   - the patterns below match at their symbols (the whole setter and the whole allocator, with the call from one to
//     the other tied by C(lbg_stralloc)): the jump is written only over the bytes the table expects.
// The write is made in memory, never to the EXE file (D228); the Steam check is not touched (D65). Always on, no
// option: it changes nothing a player sees except that the crash no longer happens (as the unit-flags guard, D235).
// Installed in a 64-bit start (proxy_rt.cpp DllGetGameContext, next to the Miles guard) and in off mode with the other
// guards ([Proxy] GuardsWhenOff = 1, BootOff). OnUnload (DLL_PROCESS_DETACH) writes the six original bytes back when
// the site still holds this image's jump, then waits (bounded) for calls still inside the guard.
//
// Header: C++03 (the proxy's VC9 toolchain). Needs exebuild/include and the emitted vp_exe_tables.gen.h on the include
// path (as proxy_exe.h). The offline test is proxy/tests/label_guard/.
#pragma once
#include <windows.h>
#include <stddef.h>
#include "proxy_exe.h"

// The run-time guard (exe-build-table.md section 4; exebuild/patterns.txt lists this file, so tools/exebuild/gen_table.py
// checks the rows on every build it generates). Bytes of build 4390913, read for ticket 5467 from the golden copy
// (research K72.1 gives the walk-through):
//   lbg_settext   the setter, 116 bytes: the text (NULL or "" -> the EXE's empty string, ?? here), strnlen through its
//                 import slot with 0x4000, the old block released through its vtable slot 1 when the text pointer
//                 differs from the control's (+0xC4), lbg_stralloc(n + 1) with ECX = the UI manager, the block stored at
//                 +0xC4 and read at +4 with no check, the copy of n + 1 bytes, the control's update, ret 4
//   lbg_stralloc  the allocator, 160 bytes: ten compares (0x20 ... 0x4000), each with a call to its pool; above 0x4000
//                 it returns 0
#define VP_LABELGUARD_PATTERNS(X) \
	X(lbg_settext, "label text setter", "53 56 8B 74 24 0C 57 8B D9 85 F6 74 05 80 3E 00 75 05 BE ?? ?? ?? ?? 68 00 40 00 00 56 FF 15 R(lbg_iat_strnlen) 8B 8B C4 00 00 00 8B F8 83 C4 08 33 C0 85 C9 74 03 8B 41 04 3B F0 74 2C 85 C9 74 07 8B 01 8B 50 04 FF D2 8B 0D R(uid_uimanager) 47 57 E8 C(lbg_stralloc) 57 89 83 C4 00 00 00 8B 40 04 56 50 E8 ?? ?? ?? ?? 83 C4 0C 8B CB E8 ?? ?? ?? ?? 5F 5E 5B C2 04 00") \
	X(lbg_stralloc, "UI string allocator", "8B 4C 24 04 33 C0 83 F9 20 77 08 E8 ?? ?? ?? ?? C2 04 00 83 F9 40 77 08 E8 ?? ?? ?? ?? C2 04 00 81 F9 80 00 00 00 77 08 E8 ?? ?? ?? ?? C2 04 00 81 F9 00 01 00 00 77 08 E8 ?? ?? ?? ?? C2 04 00 81 F9 00 02 00 00 77 08 E8 ?? ?? ?? ?? C2 04 00 81 F9 00 04 00 00 77 08 E8 ?? ?? ?? ?? C2 04 00 81 F9 00 08 00 00 77 08 E8 ?? ?? ?? ?? C2 04 00 81 F9 00 10 00 00 77 08 E8 ?? ?? ?? ?? C2 04 00 81 F9 00 20 00 00 77 08 E8 ?? ?? ?? ?? C2 04 00 81 F9 00 40 00 00 77 05 E8 ?? ?? ?? ?? C2 04 00")

namespace ProxyLabelGuard
{
const size_t kLimit = 0x4000;       // 16,384: a text of this many bytes or more is cut (the allocator's largest bucket
                                    // holds n + 1 = 16,384 bytes, so at most 16,383 are kept)
const size_t kNewlineFloor = 0x2000; // a "[NEWLINE]" is a cut point only from here on (a cut keeps at least 8 KB)
const int kSiteBytes = 6;           // the setter's bytes the trampoline carries (three whole instructions)
const int kJumpBytes = 5;           // E9 rel32
const int kLoudCuts = 32;           // cuts logged one by one; the rest are counted
const DWORD kDrainMs = 1000;        // OnUnload's longest wait for calls still inside the guard

// True for a build whose code bytes Steam's CEG hashes (a written code byte ends the game later): build 4390913
// (vp_exe_build.h's label; research/02-exe-internals/new-exe-build-26577625.md B.0).
inline bool BuildHasCeg(int build)
{
	return build == kVpExeBuild4390913;
}

// The number of bytes of `text` (len bytes, len >= kLimit) that the guard keeps, always below kLimit: the start of the
// last "[NEWLINE]" at kNewlineFloor .. kLimit - 1, else kLimit - 1 moved back to the first byte of a UTF-8 character
// (a byte 10xxxxxx is a continuation byte). Pure; no allocation.
size_t CutLength(const char* text, size_t len);

// ---- the product -------------------------------------------------------------------------------------------------
// From DllGetGameContext (mode=on) and BootOff (GuardsWhenOff), on the EXE's main thread. `when` names the boot for the
// line ("64-bit start", "off mode"). One log line: on, or off with the reason. A second call in one image does nothing.
void Install(const char* when);
// From DetachOnUnload (loader lock; logs nothing). Writes the setter's bytes back and fills `line` with the status and
// the counters; returns true when the guard had been installed.
bool OnUnload(char* line, size_t cap);
// "label guard: <status>; calls N, cuts C (the longest L bytes), inside now I".
void StatusLine(char* out, size_t cap);

// ---- for the offline test (proxy/tests/label_guard/); the product calls none of these -----------------------------
namespace Test
{
// Install on the image at base (instead of the EXE's). NULL = installed, else the reason refused (the logged line).
const char* InstallOn(uintptr_t base);
bool Installed();
const void* Hook();         // GuardedSetText: the jump's target
const void* Trampoline();   // the original setter's entry once installed
long Calls();
long Cuts();
long Longest();
long Inside();
// The site's bytes back (as OnUnload), every counter forgotten; true when it had been installed.
bool Reset();
}  // namespace Test
}  // namespace ProxyLabelGuard
