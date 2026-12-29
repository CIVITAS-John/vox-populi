// proxy_drawlists.h - gives back the draw lists the EXE's renderer leaves behind at a mod change (5791, 5824, K85).
// Written 2026-12-18 and 2026-12-19 for this repository. SPDX-License-Identifier: GPL-3.0-or-later
//
// The fault (research/04-memory-investigation/ownership-and-ceiling.md 9.3 and 9.5): when a mod with ReloadUnitSystem or
// ReloadLandmarkSystem is active (CP, VP and EUI are), each mod change starts the EXE's Unit and Landmark systems again.
// Each start makes a new set of draw lists (Unit 4T of 8,192 items, Landmark 2T of 4,096; T = the job threads) and drops
// the free chain of the pool, whatever hangs in it: 28.5 MB of 32-bit address space before the first game with T = 8, and
// 57 MB each time the mods are switched off and on again (BACK in the Mods menu).
// Every list also takes one of the table's 1,022 numbers: after about ten such trips, or 19 changes in the menus, none is left.
//
// WHICH lists are dead is a question of REACHABILITY, never of age. The start resets the pool's free head but not the
// pool's slots (4T and 2T of them), which still hold the lists of the last game; at each frame's start the EXE puts the
// slots' lists in front of the free chain and deals again from the front. So the set of the FIRST game of the process
// stays the one that is drawn with, and the newer sets are the unused ones. A rule "keep the newest, free the older"
// frees the lists in use. Here:
//   live      every list reachable by the link field from the free head or one of the slots of the Unit, the Landmark or
//             the CITY pool (its lists have the Units' size; before its first drawn frame, and when it ran short, they hang
//             in a chain like a dead one's: 5824's first live run took them for one, and the game crashed);
//   dead      a chain of two or more lists of the system's shape, NONE of them live: it starts at a list nobody leads to, each
//             list has one that leads to it, the last one's link is 0. That is the free chain as it stood when a start
//             cut it off: a set never drawn with, or what the last game had besides its slots. The numbers say nothing (the
//             EXE gives numbers out again).
// Why no list of a dead chain is in a thread's hands: a thread takes the HEAD of the free chain, and the link of what it took
// is then 0 or leads to its slot's list, which is live. A list another one leads to was not taken.
// Four conditions together, then: out of reach; two or more lists; the same bytes over 30 submitted frames; none of them in
// the last frame's array. A single dead list is left alone: it is no chain.
// A pool without any live list is not judged (started, nothing dealt yet).
//
// What EXISTS is told by the EXE's count of holders of the number, never by the entry: the EXE's end of a list leaves the
// entry's capacities and its link standing.
//
// WHEN: OnFrame, the bridge's frame hook (the EXE's main thread, once per shown in-game frame). A dead chain goes only
// after a window of kWindowFrames frames which the EXE SUBMITTED: the renderer counts
// its frames after every submission (+0x33F74 of pxw_renderer), whatever was drawn. Not by the swap of the pools' lists:
// with the units and landmarks drawn by the server no frame may name one (MC-B). A standing picture only makes the window
// longer. The submission waits for the job of the one before it, so no job
// older than the window runs any more. Every look of the window does the whole walk anew; the dead chains must be the
// same, their entries bit-identical, and none of them in the EXE's own array of the lists of the last submitted frame.
// The last look and the giving back are one call on the main thread; the two starts run on that thread too (the Lua call
// that changes the mods).
// And once in Init (LookAtStart, proxy_drawlists.cpp): the EXE loads the DLL inside its mod change, so mod changes in the
// menus, where no game frame comes, are met there. Only whole sets go there of which no list was ever drawn with.
//
// HOW: the EXE's own release of a list (dl_release, stdcall (entry)), which its waves and its movement path use: under the
// manager's lock the count goes down by one, and at 0 the number is put down for the end of a submitted frame, where the
// EXE frees both blocks itself (dl_list_end) and gives the number out again later. Nothing of the entry, the table or the
// manager is written here. Each list must have exactly one holder before the first call, and the answer must be 0 left.
// After it this part looks until the EXE has ended every one of them. One chain per frame. No code byte (D4, D228).
//
// A FULL TABLE (entry 0 in use: a list could not be made) is said in one LOUD line; the unused lists are given back all
// the same, which frees the numbers. What the EXE could not make comes with the next mod change.
//
// REFUSAL: anything unexpected turns this part off for the process with one LOUD line; nothing (more) is touched and the
// game goes on as without it. Inside a chain the lists go from its head on, so the rest is a whole chain still. No popup: it
// costs memory, not the game. VP64_DRAWLISTS=0 in the environment turns it off (tests and stock figures). After a sweep
// OnFrame compares one word (the next new number) per frame and takes one look every kIdleLook frames.
//
// Header: C++03 (the proxy's VC9 toolchain), x86. The offline test is proxy/tests/drawlists/.
#pragma once
#include <windows.h>
#include <stddef.h>
#include "proxy_exe.h"

// The run-time guard (exe-build-table.md section 4; exebuild/patterns.txt lists this file). The fields the walk and the
// free rely on are in the compared bytes: the entry's +0x10 / +0x28 (items), +0x14 / +0x24 (data), +0x38 (link), the
// pool's +0x08 (2T), +0x10 (free head), slots from +0x20, the two pools' offsets and shapes.
#define VP_DRAWLISTS_PATTERNS(X) \
	X(dl_create, "a new draw list", "56 B9 R(dl_manager) E8 ?? ?? ?? ?? 8B C8 C1 E1 06 8D B1 R(dl_table) 85 F6 74 12 8B 54 24 0C 50 8B 44 24 0C 52 50 8B CE E8 C(dl_list_init) 8B C6 5E C2 08 00") \
	X(dl_last_number, "the next new number", "8B 7E 40 8D 47 01 3D 00 04 00 00 72 0A") \
	X(dl_number_free, "a given-back number is given out", "83 BE 88 12 01 00 00 74 5F 8B 86 84 12 01 00 8D 8E 68 12 01 00 C1 E0 08 03 41 08") \
	X(dl_number_count, "its holder is counted", "89 46 40 FF 44 BE 44 8B C7 5F C7 06 00 00 00 00") \
	X(dl_release, "a draw list's release", "8B 44 24 04 85 C0 74 11 8B 40 0C 89 44 24 04 B9 R(dl_manager) E9 C(dl_release_number) 33 C0 C2 04 00") \
	X(dl_release_number, "a number's release", "53 8B 5C 24 08 56 8B F1 85 DB 75 07 5E 33 C0 5B C2 04 00 55 57 8B 3D ?? ?? ?? ?? EB 03 8D 49 00 6A 00 6A 01 56 FF D7 83 F8 01 74 F4 83 44 9E 44 FF 8B 6C 9E 44 75 3B") \
	X(dl_end_released, "the end of the released lists", "B9 R(dl_manager) E8 ?? ?? ?? ?? 33 F6 39 2D ?? ?? ?? ?? 76 20 90 A1 ?? ?? ?? ?? 8B 0C B0 C1 E1 06 81 C1 R(dl_table) E8 C(dl_list_end) 46 3B 35 ?? ?? ?? ?? 72 E1 B9 R(dl_manager) E8 ?? ?? ?? ??") \
	X(dl_numbers_back, "their numbers go back", "39 BE 5C 11 01 00 76 38 53 8D 9E 68 12 01 00 8D 49 00 8B 86 58 11 01 00 8D 0C B8 51 8B CB E8 ?? ?? ?? ?? 47 3B BE 5C 11 01 00 72 E6") \
	X(dl_list_init, "a draw list's start", "53 55 8B 6C 24 0C 56 57 8B 7C 24 18 83 C7 0F 33 DB 83 E7 F0 8B F1 3B EB 74 3C 33 C9 8D 44 2D 00 BA 24 00 00 00 F7 E2 6A 0F 0F 90 C1 6A 09") \
	X(dl_list_end, "a draw list's end", "56 8B F1 8B 46 10 8B 4E 28 3B C1 72 02 8B C1 50 E8 C(uid_delete_array) 8B 46 14 8B 4E 24 83 C4 04 3B C1 72 02 8B C1 50 E8 C(uid_free_aligned) 33 C0 83 C4 04 89 46 10 89 46 14 5E C3") \
	X(dl_list_swap, "the swap of a draw list's halves", "8B 41 08 8B 51 18 2B 51 14 89 41 30 8D 41 14 56 89 51 2C 8D 51 28 8D 71 10 3B F2 74 0C") \
	X(dl_swap_frame, "the swap of a frame's draw lists", "33 F6 39 35 R(dl_frame_count) 76 16 90 8B 0C B5 R(dl_frame_lists) E8 C(dl_list_swap)") \
	X(dl_frame_end, "the renderer's end of a frame", "56 8B F1 8B 86 F8 04 03 00 8B 8E FC 04 03 00 8B 96 00 05 03 00 89 86 1C 05 03 00") \
	X(dl_frame_number, "the renderer's frame number", "E8 ?? ?? ?? ?? FF 86 74 3F 03 00 5E C3") \
	X(dl_frame_end_call, "the call of the renderer's end of a frame", "8B 0D R(pxw_renderer) E8 C(dl_frame_end) 5F 5E C2 04 00") \
	X(dl_unit_restart, "the Unit system's restart", "B9 R(dl_unit_system) E8 ?? ?? ?? ?? 6A 02 B9 R(dl_unit_system) E8 ?? ?? ?? ??") \
	X(dl_unit_pool, "the Unit pool's shape", "68 ?? ?? ?? ?? 6A 20 68 00 00 01 00 68 00 20 00 00 6A 00 6A 00 6A 06 8D 9E A0 0C 00 00 68 00 04 00 00 8B CB") \
	X(dl_unit_begin, "the Unit pool's frame start", "83 EC 08 53 8B D9 56 89 5C 24 0C E8 ?? ?? ?? ?? 8D 73 10 8B CE E8 ?? ?? ?? ?? 83 7B 08 00 C7 44 24 08 00 00 00 00 0F 86 ?? ?? ?? ?? 55 8B 2D ?? ?? ?? ?? 57 83 C3 40 89 73 04 8B 3E 85 FF 74 12 8B 47 38") \
	X(dl_unit_slots, "the Unit pool's slots", "33 FF 8B CF 89 3B E8 ?? ?? ?? ?? 89 73 E4 8B 3E") \
	X(dl_landmark_restart, "the Landmark system's restart", "B9 R(lb_vis_obj) E8 ?? ?? ?? ?? B9 R(lb_vis_obj) E8 ?? ?? ?? ??") \
	X(dl_landmark_pool, "the Landmark pool's shape", "68 ?? ?? ?? ?? 6A 20 68 00 00 01 00 68 00 10 00 00 6A 00 6A 00 6A 40 8D B3 2C 0C 00 00 6A 40 8B CE") \
	X(dl_landmark_begin, "the Landmark pool's frame start", "51 55 57 8B E9 E8 ?? ?? ?? ?? 8D 7D 10 8B CF E8 ?? ?? ?? ?? 83 7D 08 00 C7 44 24 08 00 00 00 00 76 4C 53 56 8D 5D 20 89 7B 04 8B 37 85 F6 74 16 8B 46 38") \
	X(dl_landmark_step, "the Landmark pool's slot step", "8B 44 24 10 40 83 C3 10") \
	X(dl_city_object, "the City system", "B9 R(dl_city_system) E8 ?? ?? ?? ?? B9 R(lb_vis_obj) E8 ?? ?? ?? ??") \
	X(dl_city_pool, "the City pool's shape", "68 ?? ?? ?? ?? 6A 20 68 00 00 01 00 68 00 20 00 00 6A 00 6A 00 6A 40 8D BE E4 10 00 00 6A 40 8B CF") \
	X(dl_city_begin, "the City pool's frame start", "8D BE E4 10 00 00 F3 0F 58 C8 68 ?? ?? ?? ?? 8B CF F3 0F 11 4C 24 38 E8 C(dl_landmark_begin)") \
	X(dl_threads_read, "the reader of the job thread count", "A1 R(dl_threads) C3")

namespace ProxyDrawLists
{
enum
{
	kEntries = 1024,           // the table; entry 0 is what a creator gets when the table is full
	kEntryBytes = 64,
	kItemBytes = 36,
	kMaxThreads = 16,          // the pools' slot arrays hold no more
	kWindowFrames = 30,        // submitted frames a dead chain must stay dead and untouched
	kMaxWindowRestarts = 50,   // windows begun again because the dead chains were not the same, before the refusal
	kIdleLook = 1800,          // frames between two looks when nothing has happened since the last sweep
	kPoolUnit = 0xCA0,         // the pools in their systems
	kPoolLandmark = 0xC2C,
	kPoolCity = 0x10E4,
	kDataBytes = 0x10000,      // one half of a list's data, both systems
	kUnitItems = 0x2000,
	kLandmarkItems = 0x1000
};

// Called once by the glue (proxy_ui_bridge_rt.cpp Init), before the first frame: `chained` is called first in every
// FrameHook (NULL: nothing). Reads VP64_DRAWLISTS, checks the EXE and takes the look at the proxy's start.
void Init(void (*chained)());

// The frame hook of the chain: the chained hook, then OnFrame. The EXE's main thread.
void FrameHook();
void OnFrame();

// One line for the log and the reports.
void StatusLine(char* out, size_t cap);

// ---- for the offline test (proxy/tests/drawlists/); the product calls none of these --------------------------------
namespace Test
{
typedef unsigned long(__stdcall* ReleaseFn)(void* entry);   // dl_release: how many holders are left
enum State { kNotChecked = 0, kOff, kWatching, kWindow, kIdle, kRefused };
void Reset();
// Runs the checks against the image at `base`; with `release` not NULL that function gives a list back instead of the
// image's. NULL = ready, else the reason.
const char* InstallAt(uintptr_t base, ReleaseFn release);
void StartLook();                 // what Init does after the checks
State GetState();
const char* Why();
unsigned long ChainsFreed();      // since Reset
unsigned long ListsFreed();
unsigned long long BytesFreed();
unsigned long WindowFrames();   // submitted frames of the window now
unsigned long Looks();          // whole walks since Reset
}  // namespace Test
}  // namespace ProxyDrawLists
