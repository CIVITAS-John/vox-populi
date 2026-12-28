// Vox Deorum: optional per-thread plot timing. The compositor stays loaded across proxy boots.
#pragma once
#include "../../shell/common/vp_plot_probe.h"
#include <windows.h>

extern VPPlotProbeFn g_plotProbe;

// Vox Deorum: time the whole local hook, including mirror misses and generated forwarders.
// The outer call owns time spent in any nested callbacks. Batch crossings are counted separately.
class ProxyPlotTimer
{
	VPPlotProbe* p;
	bool get;
	LARGE_INTEGER start;
public:
	// Start only while the compositor is collecting this thread.
	explicit ProxyPlotTimer(bool isGet = false) : p(g_plotProbe ? g_plotProbe() : NULL), get(isGet)
	{
		if (p && p->depth++ == 0) QueryPerformanceCounter(&start);
	}

	// Charge the completed lookup or getter once, including early returns.
	~ProxyPlotTimer()
	{
		if (!p || --p->depth) return;
		LARGE_INTEGER end;
		QueryPerformanceCounter(&end);
		const int64_t ticks = end.QuadPart - start.QuadPart;
		if (get) { ++p->gets; p->getTicks += ticks; }
		else { ++p->getters; p->getterTicks += ticks; }
	}
};
