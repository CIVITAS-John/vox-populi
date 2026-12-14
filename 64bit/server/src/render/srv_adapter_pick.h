// srv_adapter_pick.h - the server renderer's adapter choice as a pure function (ticket 5566, fork #89).
// srv_render_host.cpp PickAdapter enumerates DXGI's adapters into AdapterRecord rows and takes the row this function
// names; server/tests/render/adapterpick/adapterpick_test.cpp tests it without D3D. No Windows header needed.
//
// The rule:
//   - a LUID asked for (wantLuid != 0: render_luid, or the composite's clientLuid): the adapter with that LUID, software
//     or not (ticket 0941's fow test opens WARP this way); none -> no adapter (CreateDevice then retries with 0 when the
//     LUID was only the composite's). Unchanged by 5566.
//   - no LUID asked: the hardware (non-software) adapter with the most dedicated video memory; ties keep the first one
//     listed, so when every hardware adapter reports 0 MB (Parallels on a Mac, Windows on ARM: "Parallels Display
//     Adapter (WDDM)" with shared memory only) the first one is taken. The software adapter ("Microsoft Basic Render
//     Driver", WARP) is never taken here. Before 5566 the test was `dedicated > bestVram` with bestVram starting at 0,
//     so an adapter with 0 MB dedicated was refused and such a machine ended at load with VPFSF_ADAPTER "no adapter".
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace srvrender {

// DXGI_ADAPTER_FLAG_SOFTWARE (dxgi.h); srv_render_host.cpp static_asserts the two are equal.
const uint32_t kAdapterFlagSoftware = 2u;

struct AdapterRecord
{
	const wchar_t* description;   // DXGI_ADAPTER_DESC1::Description (for logs and tests; not used by the choice)
	uint32_t flags;               // DXGI_ADAPTER_DESC1::Flags
	uint64_t dedicated;           // DXGI_ADAPTER_DESC1::DedicatedVideoMemory, bytes
	uint64_t luid;                // AdapterLuid as HighPart << 32 | LowPart
};

// The index of the adapter to use among recs[0..n), or -1 for none.
inline int ChooseAdapter(const AdapterRecord* recs, size_t n, uint64_t wantLuid)
{
	int best = -1;
	for(size_t i = 0; i < n; ++i)
	{
		const AdapterRecord& r = recs[i];
		bool pick;
		if(wantLuid)
			pick = r.luid == wantLuid;   // as before 5566: a later row with the same LUID would replace an earlier one
		else
			pick = !(r.flags & kAdapterFlagSoftware) && (best < 0 || r.dedicated > recs[best].dedicated);
		if(pick)
			best = (int)i;
	}
	return best;
}

}   // namespace srvrender
