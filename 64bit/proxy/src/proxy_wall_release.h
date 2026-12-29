// proxy_wall_release.h - gives back the city wall buffers the EXE forgets at the end of a game (ticket 5872, K89). Written
// 2026-12-20 for this repository. SPDX-License-Identifier: GPL-3.0-or-later
//
// The fault (research/02-exe-internals/renderer-handle-pools.md 3 and 6): a city with walls holds one draw record, one
// vertex buffer and one index buffer by number. At the end of a game the EXE drops its list of cities and never gives these
// numbers back. Each pool of buffers has 6,142; with 246 walled cities the 16th load of one session finds none left, and
// walls and other meshes are missing or drawn from foreign memory.
//
// WHERE: the EXE tells the DLL about the end of a game, ICvPreGame1::setGameStarted(false), right before it takes the
// cities down. The call lands in the proxy already (proxy_wall_release_hook.cpp). It says false at a second place, where a
// game is hosted from a save while the old one may still be drawn: the address the call returns to tells them apart, and
// nothing is done there.
//
// HOW: the EXE's own "take this city's walls away" (wr_release), which it runs before each rebuild of a wall, called for
// each live city that holds numbers. It gives the three numbers back and clears the three fields; the buffers themselves go
// at the end of a later frame, by the EXE's own waiting lists. Nothing is written here, no code byte (D4, D228).
//
// The EXE's release has NO test for a number that is already free. So first a pass that only reads: each number inside its
// pool's limit, held exactly once, its D3D buffer there, and no number in two cities. Anything odd, and nothing at all is
// given back.
//
// REFUSAL: one LOUD line, the part is off for the process, and the game goes on as without it (the numbers stay lost). No
// popup. A city razed in play loses its three numbers too; its slot is a free one and is left alone (6.6 there).
//
// OPTION: [Extras] FixWallBuffers. Off: the hook calls nothing here.
//
// Header: C++03 (the proxy's VC9 toolchain), x86. The offline test is proxy/tests/wall_release/.
#pragma once
#include <windows.h>
#include <stddef.h>
#include "proxy_exe.h"

// The run-time guard (exe-build-table.md section 4; exebuild/patterns.txt lists this file). wr_release's bytes fix the
// list (+0x1F9B4), its count (+0x1F9B8), the slot's size, its free bit and the three fields.
#define VP_WALL_RELEASE_PATTERNS(X) \
	X(wr_release, "a city's walls are taken away", "8B 44 24 04 56 8B 30 3B B1 B8 F9 01 00 0F 83 AD 00 00 00 8B 81 B4 F9 01 00 8B D6 69 D2 F0 04 00 00 8B 94 02 B8 04 00 00 C1 EA 1F F6 C2 01 0F 85 8C 00 00 00 69 F6 F0 04 00 00 03 F0 0F B6 86 A8 04 00 00 53 33 DB 3B C3 76 11 50 8D 8E F8 02 00 00 53 51 E8 ?? ?? ?? ?? 83 C4 0C 8B 86 B4 04 00 00 88 9E A8 04 00 00 88 9E AA 04 00 00 88 9E A9 04 00 00 3B C3 74 0B 50 B9 R(water_ibpool) E8 C(wr_buffer_release)") \
	X(wr_release_end, "its vertex buffer, its record and its fields", "8B 86 B0 04 00 00 3B C3 74 0B 50 B9 R(water_vbpool) E8 C(wr_buffer_release) 8B 86 AC 04 00 00 3B C3 74 0C 8B 0D R(pxw_renderer) 50 E8 C(wr_record_release) 89 9E B4 04 00 00 89 9E B0 04 00 00 89 9E AC 04 00 00 5B 5E C2 08 00") \
	X(wr_release_call, "the EXE's own call of it", "8D 9E F0 06 00 00 53 B9 R(dl_city_system) C6 44 24 28 00 E8 C(wr_release)") \
	X(wr_buffer_release, "a buffer's number is given back", "51 53 56 57 8B 7C 24 14 8B F1 85 FF 75 09 33 C0 5F 5E 5B 59 C2 04 00 8B 1D ?? ?? ?? ?? 8D 49 00 6A 00 6A 01 56 FF D3 83 F8 01 74 F4 83 44 BE 44 FF 8B 7C BE 44 75 1D 8B 8E 44 60 00 00 69 C9 10 01 00 00") \
	X(wr_record_release, "a draw record's number is given back", "B9 R(pxw_drawobj_alloc) E9 C(wr_record_number)") \
	X(wr_record_number, "the same by its pool", "53 8B 5C 24 08 56 8B F1 85 DB 75 07 5E 33 C0 5B C2 04 00 55 57 8B 3D ?? ?? ?? ?? EB 03 8D 49 00 6A 00 6A 01 56 FF D7 83 F8 01 74 F4 83 44 9E 44 FF 8B 6C 9E 44 75 3B 8B 86 44 00 08 00") \
	X(wr_end_call, "the end of a game is told", "8B 0F 8B 91 10 02 00 00 6A 00 57 FF D2 A1 R(cam_app)") \
	X(wr_end_order, "the cities go after that", "B9 ?? ?? ?? ?? E8 ?? ?? ?? ?? B9 R(dl_city_system) E8 ?? ?? ?? ??") \
	X(water_pool_cap, "the buffer pools' limit", "3D 00 18 00 00 72 0A 33 C0 5F 89 06 5E 83 C4 10 C3 89 46 40 FF 44 BE 44")

namespace ProxyWallRelease
{
enum
{
	kReturnsAt = 0x0D,        // wr_end_call: the instruction after the call
	kList = 0x1F9B4, kListCount = 0x1F9B8,   // in the city system
	kMaxCities = 4096,
	kSlotBytes = 0x4F0,
	kRecord = 0x4AC, kVertex = 0x4B0, kIndex = 0x4B4, kFlags = 0x4B8,   // in a slot; flags bit 31: the slot is free
	kBuffers = 0x1800,        // the numbers of each buffer pool
	kRecords = 0x20000,       // and of the record pool
	kCounts = 0x44
};

// The hook's call, with the option on and the value false: `returnsTo` is where the EXE's call returns to, `mainThread` the
// thread of the shown frames (0: none was shown yet).
void AtGameEnd(const void* returnsTo, DWORD mainThread);

// ---- for the offline test; the product calls none of these ---------------------------------------------------------
namespace Test
{
typedef void(__thiscall* ReleaseFn)(void* system, const DWORD* slot, DWORD unused);   // wr_release
void Reset();
// The image AtGameEnd works on instead of the process's, and the function that stands for the image's wr_release.
void SetImage(uintptr_t base, ReleaseFn release);
unsigned long Calls();            // of AtGameEnd since Reset
unsigned long SetsGivenBack();
bool Refused();
const char* Why();
}  // namespace Test
}  // namespace ProxyWallRelease
