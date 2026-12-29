// vp_terrainspare.h - the mark of a spare block in the EXE's terrain pools (ticket 5780). SPDX-License-Identifier:
// GPL-3.0-or-later. Written 2026-12-18 for this repository.
//
// With [Memory] PackTerrain = 1 the proxy (x86, proxy/src/proxy_terrainpack.h) stores every 16 x 16 block of the EXE's
// terrain field that holds one value in its directory entry ("packed") and shrinks the two block pools. The server's live
// terrain writer (x64, server/src/render/srv_liveterrain_exefield.cpp) needs a pool block again when it writes mixed texels
// into a packed block. It takes one of the spare blocks the proxy left inside each pool: below the pool's size, counted as
// in use, named by no directory entry and not in the free chain, so that the EXE's own allocator never hands one out and the
// server never has to change the pool's counters. A spare block starts with this mark; the rest of it is 0. The server
// overwrites the mark when it takes the block, and puts it back when it has to roll back. There is no other channel between
// the two: the server finds the spares by reading the directory and the marks, so a restarted server finds them too.
// Design and facts: research/03-dll-engine-boundary/upstream-13810-terrain-memory.md section 9. C++03 and C++14.
#pragma once
#include <stdint.h>
#include <string.h>

namespace vpterrainspare
{
enum
{
	kMarkBytes = 16,
	// The EXE's marsh stamp, the only code that writes the field during play, writes the kind of a texel only where its
	// height lies strictly between these two (builds 4390913 and 26577625). For every packed kind block with such a height the
	// pool keeps a free block behind its size, so that the EXE never has to grow the pool in play.
	kMarshAbove = 13000,
	kMarshBelow = 18000
};

// The mark of spare block `index` of a layer (0 the heights, 1 the kinds).
inline void MakeMark(unsigned char* out, uint32_t layer, uint32_t index)
{
	const uint32_t m[4] = {0x34365056u /* "VP64" */, 0x52415053u /* "SPAR" */, layer, index};
	memcpy(out, m, kMarkBytes);
}
inline bool IsMark(const unsigned char* p, uint32_t layer, uint32_t index)
{
	unsigned char m[kMarkBytes];
	MakeMark(m, layer, index);
	return memcmp(p, m, kMarkBytes) == 0;
}

// Whether the marsh stamp can write a texel of a block with these heights.
inline bool MarshCanWrite(const uint16_t* heights, uint32_t n)
{
	for (uint32_t i = 0; i < n; ++i)
		if (heights[i] > kMarshAbove && heights[i] < kMarshBelow) return true;
	return false;
}
}  // namespace vpterrainspare
