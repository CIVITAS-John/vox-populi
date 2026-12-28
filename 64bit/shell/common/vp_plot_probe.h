// Vox Deorum: x86 proxy and compositor share the presenting thread's plot totals (QPC ticks).
#pragma once
#include <stdint.h>

struct VPPlotProbe
{
	int64_t getTicks, getterTicks, batchTicks, callTicks, longestTicks;
	uint32_t gets, getters, batches, calls, longestMethod, depth;
};
typedef VPPlotProbe* (__cdecl *VPPlotProbeFn)(void);
