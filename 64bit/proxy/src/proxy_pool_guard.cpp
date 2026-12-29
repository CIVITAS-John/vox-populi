// proxy_pool_guard.cpp - one LOUD line before one of the EXE's two buffer pools is full (ticket 5872, K89). See
// proxy_pool_guard.h. SPDX-License-Identifier: GPL-3.0-or-later
//
// Written 2026-12-20 from the knowledge base's description (renderer-handle-pools.md 6.7); no decompiler output (D83).
// Toolchain: clang-cl -m32, VC9 headers, C++03, x86 only.
#include "proxy_pool_guard.h"
#include "vp_exe_sigs.h"
#include <stdio.h>
#include <string.h>

namespace ProxyRtInt  // proxy_rt_internal.h (declared here so that the offline test needs only this file)
{
void Log(const char* fmt, ...);
}  // namespace ProxyRtInt

namespace ProxyPoolGuard
{
namespace
{
// Main thread only.
void (*g_chained)() = NULL;
uintptr_t g_image = 0;
bool g_checked = false, g_off = false, g_said = false;
const unsigned char* g_vertex = NULL;
const unsigned char* g_index = NULL;
DWORD g_thread = 0;
DWORD g_left = kFrames;           // shown frames to the next look; 0 = this game has been looked at
unsigned long g_looks = 0;

const VpExeSig kSigs[] = {VP_POOL_GUARD_PATTERNS(VPEXE_SIG_ENTRY)};

void Off(const char* why)
{
	g_off = true;
	ProxyRtInt::Log("buffer pools: not watched: %s (ticket 5872)", why);
}

void Check()
{
	char why[300];
	uint32_t stamp = 0, size = 0;
	g_checked = true;
	const uintptr_t base = g_image ? g_image : (uintptr_t)GetModuleHandleW(NULL);
	const int build = ProxyExe::BuildOfImage(base, &stamp, &size);
	if (build == kVpExeBuildUnknown)
	{
		Off(ProxyExe::UnknownBuild(why, sizeof(why), "", stamp, size));
		return;
	}
	static const int kNeed[] = {VPX_water_pool_cap, VPX_water_vbpool, VPX_water_ibpool};
	for (size_t i = 0; i < sizeof(kNeed) / sizeof(kNeed[0]); ++i)
		if (!ProxyExe::Va(build, kNeed[i]))
		{
			Off(ProxyExe::NotCarried(why, sizeof(why), "", build, kNeed[i]));
			return;
		}
	if (!VpExeCheckSigsOn(build, base, kSigs, (int)(sizeof(kSigs) / sizeof(kSigs[0])), why, sizeof(why)))
	{
		Off(why);
		return;
	}
	const uintptr_t v = ProxyExe::Addr(build, VPX_water_vbpool, base), i = ProxyExe::Addr(build, VPX_water_ibpool, base);
	if (!ProxyExe::Readable(v, kPoolBytes) || !ProxyExe::Readable(i, kPoolBytes))
	{
		Off("a pool is not readable");
		return;
	}
	g_vertex = reinterpret_cast<const unsigned char*>(v);
	g_index = reinterpret_cast<const unsigned char*>(i);
}
}  // namespace

DWORD Live(const unsigned char* pool)
{
	const DWORD* count = reinterpret_cast<const DWORD*>(pool + kCounts);
	DWORD n = 0;
	for (DWORD i = 1; i < kNumbers; ++i) n += count[i] != 0;
	return n;
}

void Init(void (*chained)()) { g_chained = chained; }

void FrameHook()
{
	if (g_chained) g_chained();
	OnFrame();
}

void OnFrame()
{
	if (!g_thread) g_thread = GetCurrentThreadId();
	if (g_left == 0 || --g_left != 0) return;
	if (g_said || g_off) return;
	if (!g_checked) Check();
	if (g_off) return;
	++g_looks;
	const DWORD v = Live(g_vertex), i = Live(g_index);
	if (v < kSayAt && i < kSayAt) return;
	g_said = true;
	ProxyRtInt::Log("buffer pools: LOUD: the EXE's buffers are running out: %lu vertex and %lu index buffers of %d are in use. "
	                "When none is left, city walls and other meshes are missing or wrong; start the game again before that "
	                "(ticket 5872, K89)", (unsigned long)v, (unsigned long)i, (int)kMost);
}

void GameEnded() { g_left = kFrames; }
DWORD MainThread() { return g_thread; }

namespace Test
{
void Reset()
{
	g_chained = NULL;
	g_image = 0;
	g_checked = g_off = g_said = false;
	g_vertex = g_index = NULL;
	g_thread = 0;
	g_left = kFrames;
	g_looks = 0;
}
void SetImage(uintptr_t base) { g_image = base; }
unsigned long Looks() { return g_looks; }
bool Said() { return g_said; }
bool Off() { return g_off; }
}  // namespace Test
}  // namespace ProxyPoolGuard
