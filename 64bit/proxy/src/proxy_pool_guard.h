// proxy_pool_guard.h - says it before one of the EXE's two buffer pools is full (ticket 5872, K89). Written 2026-12-20 for
// this repository. SPDX-License-Identifier: GPL-3.0-or-later
//
// The EXE hands out its vertex and its index buffers by number: 6,142 of each, 0 when none is left, and a mesh whose
// buffer got number 0 is drawn from somebody else's memory or not at all (research/02-exe-internals/
// renderer-handle-pools.md). Whatever fills a pool, this part says so in one LOUD line while there is still room: at 5,530
// live numbers (90 %). It mends nothing; proxy_wall_release.h mends the one leak known.
//
// Reads only: the use counts of both pools (2 x 6,144 words), once kFrames shown frames after a game begins (the first
// frame of the process, or the first after a game's end), in the frame hook on the EXE's main thread. No option: it costs
// one test a frame. An EXE build it does not know, or another limit at the pools' limit site: off, one line.
//
// Header: C++03 (the proxy's VC9 toolchain), x86. The offline test is proxy/tests/wall_release/.
#pragma once
#include <windows.h>
#include <stddef.h>
#include "proxy_exe.h"

// The run-time guard (exe-build-table.md section 4; exebuild/patterns.txt lists this file): the next new number at +0x40,
// the limit and the use counts from +0x44 are in the compared bytes.
#define VP_POOL_GUARD_PATTERNS(X) \
	X(water_pool_cap, "the buffer pools' limit", "3D 00 18 00 00 72 0A 33 C0 5F 89 06 5E 83 C4 10 C3 89 46 40 FF 44 BE 44")

namespace ProxyPoolGuard
{
enum
{
	kNumbers = 0x1800,        // 6,144 in each pool, 0 not used
	kCounts = 0x44,           // the pool's use counts, one word a number
	kPoolBytes = kCounts + 4 * kNumbers,
	kMost = kNumbers - 2,     // can be in use: 1 to 6,142
	kSayAt = 5530,            // 90 %
	kFrames = 600             // shown frames from a game's beginning to the look
};

// Called once by the glue (proxy_ui_bridge_rt.cpp Init): `chained` is called first in every FrameHook (NULL: nothing).
void Init(void (*chained)());
void FrameHook();
void OnFrame();
// A game has ended: the next one is looked at again.
void GameEnded();
// The thread the frame hook ran on; 0 before the first shown frame.
DWORD MainThread();
// The live numbers of the two pools of the image at base (bytes checked by the caller's own patterns).
DWORD Live(const unsigned char* pool);

// ---- for the offline test; the product calls none of these ---------------------------------------------------------
namespace Test
{
void Reset();
void SetImage(uintptr_t base);    // the image the first frame checks; 0 = the process's
unsigned long Looks();
bool Said();
bool Off();
}  // namespace Test
}  // namespace ProxyPoolGuard
