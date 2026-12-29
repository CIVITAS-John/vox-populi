// proxy_terrainpool.cpp - the glue of proxy_terrainpool.h (ticket 5297): the three proxy hooks that run it and the
// product's environment. Written 2026-12-07 for this repository. SPDX-License-Identifier: GPL-3.0-or-later
//
// ICvGame1::Init (a new game) and ICvGame1::Read (a load) run ProxyTerrainPool::BeforeGame before the proxy forwards
// them to the server; ICvGameContext1::SetGraphicsInitialized(true), which the EXE calls after it has built the map's
// terrain, writes the usage line. Each hook then forwards the call unchanged (the generated body, ProxyFwd_). The
// option is [Memory] FreeTerrainReserve (D255), read from the proxy's options at each call. The main thread is the
// proxy's boot thread (the ui channel: the thread that called DllGetGameContext). Design and the live numbers:
// research/03-dll-engine-boundary/upstream-13810-terrain-memory.md sections 6 and 8.
// Ticket 5780: after the usage line the same hook packs the one-value blocks of the new map ([Memory] PackTerrain,
// proxy_terrainpack.h, section 9 there), with the option's value of the moment this game was started or loaded.
#include "proxy_rt_internal.h"
#include "proxy_ifaces.gen.h"
#include "vp64_options.h"
#include "proxy_terrainpool.h"
#include "proxy_options.h"   // ticket 5732: LiveOptionsBeforeLoad
#include "proxy_terrainpack.h"
#include "proxy_scenes_kept.h"   // ticket 5822
#include "proxy_addrspace.h"     // ticket 5822: DetectWine

namespace
{
// The EXE's pool resize: __thiscall (pool, n), ret 4; called through __fastcall with an unused EDX (proxy_pacing.cpp's
// form).
typedef void(__fastcall* ResizeFn)(void* pool, void* unusedEdx, uint32_t n);

class ProductEnv : public ProxyTerrainPool::Env
{
public:
	uintptr_t ImageBase() { return (uintptr_t)GetModuleHandleW(NULL); }
	bool OnMainThread()
	{
		uint32_t chan = 0;
		return ProxyRtInt::ThreadChannel(chan) && chan == 0;   // channel 0 = ui = the boot thread
	}
	unsigned long ThreadId() { return GetCurrentThreadId(); }
	void Resize(uintptr_t fn, uintptr_t pool, uint32_t n) { reinterpret_cast<ResizeFn>(fn)((void*)pool, NULL, n); }
	// PrivateUsage through kernel32's K32GetProcessMemoryInfo (looked up: the VC9 SDK has no K32 name), and a VirtualQuery
	// walk of the user range for the free space. Reads only; a few milliseconds, once per game start and map build.
	void Memory(ProxyTerrainPool::Mem& m)
	{
		m.ok = false;
		m.privateBytes = m.freeBytes = m.largestFree = 0;
		struct Counters
		{
			DWORD cb, pageFaultCount;
			SIZE_T peakWs, ws, quotaPeakPaged, quotaPaged, quotaPeakNonPaged, quotaNonPaged, pagefile, peakPagefile,
			    privateUsage;
		};
		typedef BOOL(WINAPI * InfoFn)(HANDLE, void*, DWORD);
		static InfoFn s_info = (InfoFn)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "K32GetProcessMemoryInfo");
		Counters c;
		memset(&c, 0, sizeof(c));
		c.cb = sizeof(c);
		if (!s_info || !s_info(GetCurrentProcess(), &c, sizeof(c))) return;
		SYSTEM_INFO si;
		GetSystemInfo(&si);
		uintptr_t at = (uintptr_t)si.lpMinimumApplicationAddress;
		const uintptr_t end = (uintptr_t)si.lpMaximumApplicationAddress;
		while (at < end)
		{
			MEMORY_BASIC_INFORMATION mi;
			if (VirtualQuery((const void*)at, &mi, sizeof(mi)) != sizeof(mi) || mi.RegionSize == 0) break;
			if (mi.State == MEM_FREE)
			{
				m.freeBytes += mi.RegionSize;
				if (mi.RegionSize > m.largestFree) m.largestFree = mi.RegionSize;
			}
			const uintptr_t next = (uintptr_t)mi.BaseAddress + mi.RegionSize;
			if (next <= at) break;
			at = next;
		}
		m.privateBytes = c.privateUsage;
		m.ok = true;
	}
	void Log(const char* line) { ProxyRtInt::Log("%s", line); }
};

// One caller at a time (Init, Read and SetGraphicsInitialized may come from different threads).
volatile LONG g_lock = 0;
struct Lock
{
	Lock()
	{
		while (InterlockedCompareExchange(&g_lock, 1, 0) != 0) Sleep(0);
	}
	~Lock() { InterlockedExchange(&g_lock, 0); }
};

bool g_packThisMap = false;   // ticket 5780: [Memory] PackTerrain when the game now loading was started
void LogLine(const char* line) { ProxyRtInt::Log("%s", line); }

void Before(const char* trigger)
{
	// ticket 5732: the look at the options file first, so that its values count for this very load (proxy_options.h); outside
	// the lock, because it posts to the server
	Vp64Opt::Options now;
	ProxyRtInt::LiveOptionsBeforeLoad(trigger, &now);
	Lock l;
	ProductEnv e;
	g_packThisMap = now.PackTerrain() != 0;   // of this load's values, as the lines below (ProxyOptions() has the process start's)
	// Ticket 5822: the number of leaders' scenes the EXE keeps, before it loads the first one of this game
	ProxyScenesKept::BeforeGame(e.ImageBase(), now.LeaderScenesKept(), ProxyAddrSpace::DetectWine(), trigger, LogLine);
	ProxyTerrainPool::BeforeGame(e, now.FreeTerrainReserve() != 0, trigger);
}
}  // namespace

void ProxyHook_ICvGame2_Init(Proxy_ICvGame2& self, HandicapTypes eHandicap)
{
	Before("ICvGame1::Init");
	ProxyFwd_ICvGame2_Init(self, eHandicap);
}

void ProxyHook_ICvGame2_Read(Proxy_ICvGame2& self, FDataStream& kStream)
{
	Before("ICvGame1::Read");
	ProxyFwd_ICvGame2_Read(self, kStream);
}

void ProxyHook_ICvGameContext3_SetGraphicsInitialized(Proxy_ICvGameContext3& self, bool bVal)
{
	ProxyFwd_ICvGameContext3_SetGraphicsInitialized(self, bVal);
	if (bVal)
	{
		Lock l;
		ProductEnv e;
		ProxyTerrainPool::AfterMapBuild(e);
		ProxyTerrainPack::AfterMapBuild(e, g_packThisMap);
	}
}
