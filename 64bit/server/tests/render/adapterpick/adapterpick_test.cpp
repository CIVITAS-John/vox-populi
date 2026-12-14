// adapterpick_test.cpp - ticket 5566 (fork #89): the server renderer's adapter choice, srvrender::ChooseAdapter
// (server/src/render/srv_adapter_pick.h), offline: no D3D, no DXGI, no game files.
//
//   adapterpick_test.exe     runs every case below; one PASS or FAIL line each; exit 0 when all pass, 1 otherwise
//
// Cases (no LUID asked unless the name says "luid"):
//   parallels          fork #89's list: "Parallels Display Adapter (WDDM)" 0 MB hardware, "Microsoft Basic Render
//                      Driver" 0 MB software -> the Parallels adapter (before 5566: none, VPFSF_ADAPTER)
//   zero_then_2gb      0 MB hardware, then 2 GB hardware -> the 2 GB one
//   2gb_then_zero      2 GB hardware, then 0 MB hardware -> the 2 GB one
//   all_zero_first     0 MB hardware, 0 MB hardware, software -> the first (ties keep the first)
//   tie_keeps_first    4 GB hardware twice -> the first
//   software_only      software only -> none
//   software_largest   software with 1 GB listed first, then 0 MB hardware -> the hardware one (software never taken)
//   empty              no adapters -> none
//   largest            512 MB, 8 GB, 4 GB hardware and software -> the 8 GB one (the behaviour before 5566 kept)
//   luid_software      a LUID asked naming the software adapter -> the software adapter (0941's fow test path)
//   luid_zero_hw       a LUID asked naming a 0 MB hardware adapter beside an 8 GB one -> the asked one
//   luid_unknown       a LUID no adapter has -> none (CreateDevice then retries without a LUID when it was the composite's)
#include "srv_adapter_pick.h"
#include <stdio.h>

using srvrender::AdapterRecord;
using srvrender::ChooseAdapter;
using srvrender::kAdapterFlagSoftware;

namespace {

const uint64_t MB = 1ull << 20;
const uint32_t SW = kAdapterFlagSoftware;
int g_fail = 0;
int g_cases = 0;

template <size_t N>
void Case(const char* name, const AdapterRecord (&recs)[N], uint64_t wantLuid, int expect)
{
	++g_cases;
	const int got = ChooseAdapter(recs, N, wantLuid);
	if(got == expect)
		printf("PASS %s: index %d%s%ls%s\n", name, got, got >= 0 ? " ('" : "", got >= 0 ? recs[got].description : L"",
		       got >= 0 ? "')" : " (none)");
	else
	{
		++g_fail;
		printf("FAIL %s: expected index %d, got %d\n", name, expect, got);
	}
}

void CaseEmpty()
{
	++g_cases;
	const int got = ChooseAdapter(nullptr, 0, 0);
	if(got == -1)
		printf("PASS empty: index -1 (none)\n");
	else
	{
		++g_fail;
		printf("FAIL empty: expected index -1, got %d\n", got);
	}
}

}   // namespace

int main()
{
	// fork #89 (2026-12-13): the two adapters DXGI listed in the report's render.log, in its order and with its LUIDs
	const AdapterRecord parallels[] = {{L"Parallels Display Adapter (WDDM)", 0, 0, 0x12147ull},
	                                   {L"Microsoft Basic Render Driver", SW, 0, 0x122C6ull}};
	Case("parallels", parallels, 0, 0);

	const AdapterRecord zeroThen2[] = {{L"shared-memory GPU", 0, 0, 0x100}, {L"discrete 2 GB", 0, 2048 * MB, 0x200}};
	Case("zero_then_2gb", zeroThen2, 0, 1);

	const AdapterRecord twoThenZero[] = {{L"discrete 2 GB", 0, 2048 * MB, 0x200}, {L"shared-memory GPU", 0, 0, 0x100}};
	Case("2gb_then_zero", twoThenZero, 0, 0);

	const AdapterRecord allZero[] = {{L"shared A", 0, 0, 0x100}, {L"shared B", 0, 0, 0x101}, {L"WARP", SW, 0, 0x102}};
	Case("all_zero_first", allZero, 0, 0);

	const AdapterRecord tie[] = {{L"4 GB A", 0, 4096 * MB, 0x100}, {L"4 GB B", 0, 4096 * MB, 0x101}};
	Case("tie_keeps_first", tie, 0, 0);

	const AdapterRecord swOnly[] = {{L"Microsoft Basic Render Driver", SW, 0, 0x122C6ull}};
	Case("software_only", swOnly, 0, -1);

	const AdapterRecord swLargest[] = {{L"software 1 GB", SW, 1024 * MB, 0x100}, {L"shared-memory GPU", 0, 0, 0x101}};
	Case("software_largest", swLargest, 0, 1);

	CaseEmpty();

	const AdapterRecord largest[] = {{L"iGPU 512 MB", 0, 512 * MB, 0x100},
	                                 {L"dGPU 8 GB", 0, 8192 * MB, 0x101},
	                                 {L"dGPU 4 GB", 0, 4096 * MB, 0x102},
	                                 {L"Microsoft Basic Render Driver", SW, 0, 0x103}};
	Case("largest", largest, 0, 1);

	const AdapterRecord asked[] = {{L"dGPU 8 GB", 0, 8192 * MB, 0x101},
	                               {L"shared-memory GPU", 0, 0, 0x102},
	                               {L"Microsoft Basic Render Driver", SW, 0, 0x103}};
	Case("luid_software", asked, 0x103, 2);
	Case("luid_zero_hw", asked, 0x102, 1);
	Case("luid_unknown", asked, 0x7FFFFFFF7FFFFFFFull, -1);

	printf("adapterpick_test: %d of %d cases passed\n", g_cases - g_fail, g_cases);
	return g_fail ? 1 : 0;
}
