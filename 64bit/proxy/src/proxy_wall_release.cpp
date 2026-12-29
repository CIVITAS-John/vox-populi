// proxy_wall_release.cpp - gives back the city wall buffers the EXE forgets at the end of a game (ticket 5872, K89). See
// proxy_wall_release.h for the fault, the place, the two passes and the refusals. SPDX-License-Identifier: GPL-3.0-or-later
//
// Written 2026-12-20 from the knowledge base's description (renderer-handle-pools.md section 6); no decompiler output
// (D83). Toolchain: clang-cl -m32, VC9 headers, C++03, x86 only.
#include "proxy_wall_release.h"
#include "proxy_pool_guard.h"   // Live: the counts of the log line
#include "vp_exe_sigs.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

namespace ProxyRtInt  // proxy_rt_internal.h (declared here so that the offline test needs only this file)
{
void Log(const char* fmt, ...);
}  // namespace ProxyRtInt

namespace ProxyWallRelease
{
namespace
{
enum { kKinds = 3 };
struct Pool
{
	const char* name;
	DWORD field;                    // the number's place in a city's slot
	DWORD numbers;
	const DWORD* counts;            // how many hold number n
	const DWORD* buffers;           // the D3D buffers by number (NULL: the records have none)
};
// Main thread only (AtGameEnd refuses another).
Pool g_pool[kKinds] = {{"index buffer", kIndex, kBuffers, NULL, NULL},
                       {"vertex buffer", kVertex, kBuffers, NULL, NULL},
                       {"draw record", kRecord, kRecords, NULL, NULL}};
uintptr_t g_image = 0;
Test::ReleaseFn g_testRelease = NULL, g_release = NULL;
unsigned char* g_system = NULL;
uintptr_t g_endReturn = 0;
bool g_ready = false, g_refused = false;
char g_why[300] = "";
unsigned long g_calls = 0, g_sets = 0;

void Refuse(const char* fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	_vsnprintf_s(g_why, sizeof(g_why), _TRUNCATE, fmt, ap);
	va_end(ap);
	g_refused = true;
	ProxyRtInt::Log("wall buffers: LOUD: %s. The patch leaves the EXE's wall buffers alone from here on; each load of a game "
	                "with walled cities uses some up until the game is started again (ticket 5872, K89; given back before: "
	                "%lu sets)", g_why, g_sets);
}

const VpExeSig kSigs[] = {VP_WALL_RELEASE_PATTERNS(VPEXE_SIG_ENTRY)};

void Install()
{
	static const int kNeed[] = {VPX_wr_release, VPX_wr_end_call, VPX_dl_city_system, VPX_water_vbpool, VPX_water_ibpool,
	                            VPX_pxw_drawobj_alloc, VPX_water_vbtab, VPX_water_ibtab};
	char why[300];
	uint32_t stamp = 0, size = 0;
	const uintptr_t base = g_image ? g_image : (uintptr_t)GetModuleHandleW(NULL);
	const int build = ProxyExe::BuildOfImage(base, &stamp, &size);
	if (build == kVpExeBuildUnknown)
	{
		Refuse("%s", ProxyExe::UnknownBuild(why, sizeof(why), "", stamp, size));
		return;
	}
	for (size_t i = 0; i < sizeof(kNeed) / sizeof(kNeed[0]); ++i)
		if (!ProxyExe::Va(build, kNeed[i]))
		{
			Refuse("%s", ProxyExe::NotCarried(why, sizeof(why), "", build, kNeed[i]));
			return;
		}
	if (!VpExeCheckSigsOn(build, base, kSigs, (int)(sizeof(kSigs) / sizeof(kSigs[0])), why, sizeof(why)))
	{
		Refuse("%s", why);
		return;
	}
	const uintptr_t system = ProxyExe::Addr(build, VPX_dl_city_system, base),
	                pools[kKinds] = {ProxyExe::Addr(build, VPX_water_ibpool, base), ProxyExe::Addr(build, VPX_water_vbpool, base),
	                                 ProxyExe::Addr(build, VPX_pxw_drawobj_alloc, base)},
	                tables[kKinds] = {ProxyExe::Addr(build, VPX_water_ibtab, base), ProxyExe::Addr(build, VPX_water_vbtab, base), 0};
	bool ok = ProxyExe::Readable(system + kList, 8);
	for (int k = 0; k < kKinds; ++k)
		ok = ok && ProxyExe::Readable(pools[k] + kCounts, 4 * g_pool[k].numbers) &&
		     (!tables[k] || ProxyExe::Readable(tables[k], 4 * g_pool[k].numbers));
	if (!ok)
	{
		Refuse("the EXE's city list or a pool is not readable");
		return;
	}
	for (int k = 0; k < kKinds; ++k)
	{
		g_pool[k].counts = reinterpret_cast<const DWORD*>(pools[k] + kCounts);
		g_pool[k].buffers = reinterpret_cast<const DWORD*>(tables[k]);
	}
	g_system = reinterpret_cast<unsigned char*>(system);
	g_release = g_testRelease ? g_testRelease : reinterpret_cast<Test::ReleaseFn>(ProxyExe::Addr(build, VPX_wr_release, base));
	g_endReturn = ProxyExe::Addr(build, VPX_wr_end_call, base) + kReturnsAt;
	g_ready = true;
}

DWORD Word(const unsigned char* p)
{
	DWORD v;
	memcpy(&v, p, 4);
	return v;
}

// The first pass: reads only. False: refused (logged). wanted[i] = city i holds at least one number.
bool Look(const unsigned char* list, DWORD count, unsigned char* wanted)
{
	static unsigned char seen[kRecords / 8];
	memset(wanted, 0, count);
	for (int k = 0; k < kKinds; ++k)
	{
		const Pool& p = g_pool[k];
		memset(seen, 0, sizeof(seen));
		for (DWORD i = 0; i < count; ++i)
		{
			const unsigned char* slot = list + i * kSlotBytes;
			const DWORD n = Word(slot + p.field);
			if ((Word(slot + kFlags) >> 31) != 0 || n == 0) continue;
			if (n >= p.numbers)
			{
				Refuse("city %lu of %lu holds %s %lu, past the pool's limit", (unsigned long)i, (unsigned long)count, p.name,
				       (unsigned long)n);
				return false;
			}
			if (p.counts[n] != 1)
			{
				Refuse("city %lu of %lu holds %s %lu, which has %lu holders and not one", (unsigned long)i, (unsigned long)count,
				       p.name, (unsigned long)n, (unsigned long)p.counts[n]);
				return false;
			}
			if (p.buffers && p.buffers[n] == 0)
			{
				Refuse("city %lu of %lu holds %s %lu, which has no D3D buffer", (unsigned long)i, (unsigned long)count, p.name,
				       (unsigned long)n);
				return false;
			}
			if ((seen[n / 8] >> (n % 8)) & 1)
			{
				Refuse("city %lu of %lu holds %s %lu, and so does another city", (unsigned long)i, (unsigned long)count, p.name,
				       (unsigned long)n);
				return false;
			}
			seen[n / 8] |= (unsigned char)(1 << (n % 8));
			wanted[i] = 1;
		}
	}
	return true;
}
}  // namespace

void AtGameEnd(const void* returnsTo, DWORD mainThread)
{
	++g_calls;
	if (g_refused) return;
	if (!g_ready) Install();
	if (g_refused) return;
	if (reinterpret_cast<uintptr_t>(returnsTo) != g_endReturn) return;   // a game is being hosted: the old one may still be drawn
	if (mainThread == 0)
	{
		ProxyRtInt::Log("wall buffers: no frame was shown in this session yet: nothing given back (ticket 5872)");
		return;
	}
	if (GetCurrentThreadId() != mainThread)
	{
		Refuse("the end of a game came on thread %lu, not on the main thread %lu", (unsigned long)GetCurrentThreadId(),
		       (unsigned long)mainThread);
		return;
	}
	const DWORD count = Word(g_system + kListCount);
	const unsigned char* list = reinterpret_cast<const unsigned char*>((uintptr_t)Word(g_system + kList));
	if (count > kMaxCities || (count != 0 && !ProxyExe::Readable((uintptr_t)list, count * kSlotBytes)))
	{
		Refuse("the EXE's city list is not of the known shape (%lu cities at 0x%08lX)", (unsigned long)count,
		       (unsigned long)(uintptr_t)list);
		return;
	}
	const DWORD vertex = ProxyPoolGuard::Live(reinterpret_cast<const unsigned char*>(g_pool[1].counts) - kCounts),
	            index = ProxyPoolGuard::Live(reinterpret_cast<const unsigned char*>(g_pool[0].counts) - kCounts);
	static unsigned char wanted[kMaxCities];
	if (!Look(list, count, wanted)) return;
	DWORD sets = 0, cities = 0;
	for (DWORD i = 0; i < count; ++i)
	{
		const unsigned char* slot = list + i * kSlotBytes;
		if ((Word(slot + kFlags) >> 31) == 0) ++cities;
		if (!wanted[i]) continue;
		g_release(g_system, &i, 0);
		if (Word(slot + kRecord) != 0 || Word(slot + kVertex) != 0 || Word(slot + kIndex) != 0)
		{
			Refuse("the EXE's release left city %lu of %lu with its numbers, after %lu sets of this game", (unsigned long)i,
			       (unsigned long)count, (unsigned long)sets);
			return;
		}
		++sets;
		++g_sets;
	}
	ProxyRtInt::Log("wall buffers: end of a game: %lu cities, the wall buffers of %lu given back; in use before: %lu vertex and "
	                "%lu index buffers of %d (ticket 5872)", (unsigned long)cities, (unsigned long)sets, (unsigned long)vertex,
	                (unsigned long)index, (int)ProxyPoolGuard::kMost);
}

namespace Test
{
void Reset()
{
	g_image = 0;
	g_testRelease = g_release = NULL;
	g_system = NULL;
	g_endReturn = 0;
	g_ready = g_refused = false;
	g_why[0] = 0;
	g_calls = g_sets = 0;
}
void SetImage(uintptr_t base, ReleaseFn release)
{
	g_image = base;
	g_testRelease = release;
}
unsigned long Calls() { return g_calls; }
unsigned long SetsGivenBack() { return g_sets; }
bool Refused() { return g_refused; }
const char* Why() { return g_why; }
}  // namespace Test
}  // namespace ProxyWallRelease
