// srv_height_generation.h - a process-wide count of in-place writes into a height field (ticket 5531, epic 0686 C1b).
// Written 2026-12-12 for this repository. SPDX-License-Identifier: GPL-3.0-or-later
//
// The server writes heights into an existing c5r::heightfield::HeightGrid in one place [C, 2026-12-12]:
// liveterrain::ApplyWindow (srv_liveterrain.cpp), called live by the render scene's terrain change
// (srv_liveterrain_scene.cpp) and offline by liveterrain::Replay::advanceTo. Every other change of the scene's field is a
// new grid moved in (srv_render_scene.cpp tapPoll and the bundle player: a new h buffer). ApplyWindow bumps this count
// once per call that changes at least one height (a material alone does not move it); a reader that caches results derived from a field's heights
// (FixUnitPlacement's picks) keeps the count it saw and drops its cache when it moved. Process-wide, not per grid: a
// write into another field also drops the cache (conservative, never stale). Header only (an inline function's static:
// one counter in the binary), C++11.
#pragma once
#include <atomic>
#include <stdint.h>

namespace srvrender {

inline std::atomic<uint64_t>& HeightWriteCounter()
{
	static std::atomic<uint64_t> n(0);
	return n;
}
// The number of in-place height-field writes so far (monotonic).
inline uint64_t HeightWriteGeneration() { return HeightWriteCounter().load(std::memory_order_acquire); }
// Called by the one writer after it changed a field in place.
inline void BumpHeightWriteGeneration() { HeightWriteCounter().fetch_add(1, std::memory_order_acq_rel); }

}  // namespace srvrender
