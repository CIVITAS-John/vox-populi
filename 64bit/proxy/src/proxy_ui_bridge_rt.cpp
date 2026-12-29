// proxy_ui_bridge_rt.cpp - the proxy glue of the Lua bridge (issue 0178). Hand-written. The bridge itself:
// proxy_ui_bridge.h/.cpp (no proxy runtime dependency, unit-tested in proxy/tests/ui_bridge/).
// SPDX-License-Identifier: GPL-3.0-or-later
//
// What this file adds to the proxy:
//   - the switches: vpproxy.ini ui_bridge=0|1 (default 0) and ui_bridge_test=0|1 (proxy_rt_logic.h);
//   - the main thread: the thread bound to the ui channel (the EXE's boot thread, which runs the UI's Lua);
//   - the post hook: a record made on the main thread goes on the ui channel as a vpipc POST (vp_wire.h kRt_UiRecord),
//     flushed at once. A full ring makes end_post wait for the server to drain it (ipc/PROTOCOL.md section 4), so no
//     record is dropped and no synchronous fallback is needed; a post that fails (no server attached, peer gone) is
//     counted and logged, never retried as a call (a failed call would run the proxy's failure policy);
//   - ProxyUiBridgeRt::OnStateRegistered: called by proxy_lua.cpp's RegisterScriptLibraries hook (main thread) after the
//     DLL's globals were set in the state;
//   - ProxyUiBridgeRt::OnUpdate: called by proxy_update.cpp's BeforeUpdate (game-core thread): the heartbeat and a stats
//     line every 3,600 Updates;
//   - issue 4754: ProxyUiBridgeRt::RequestUnitPositions, the unit option's positions-only install (4759 calls it), and
//     its TEST ONLY switch, the environment variable VPPROXY_TEST_UI_POSITIONS=1 of the EXE's process (live runs before
//     4759 lands), read once with the ini.
//   - ticket 0199 part 2: ProxyUiBridgeRt::RequestArrows, the arc option's arrows install (proxy_shell.cpp's ArcLines
//     calls it with [Renderer] ServerArc = 1);
//   - ticket 0300 part 2: ProxyUiBridgeRt::RequestPath, the path option's install (proxy_shell.cpp's PathLines calls it
//     with [Renderer] ServerPath = 1), and its tests hook PathTests (the EXE's DLL calls, path-models.md 7.1);
//   - ticket 0865: the fog install (UiBridge::ConfigureFog), always on (D255: stock's behaviour, no option): the EXE-side
//     whole-map Events.HexFOWStateChanged (FOW_SetAll: InGame Editor+'s Reveal map / Cover map, the '~' debug panel's
//     Reveal All) goes to the server's fog as kind 9 (research/05-graphics-composition/fog-of-war.md 13.5); with no server
//     attached there is no ui channel thread, so nothing is armed;
//   - ticket 0487: the growth of the EXE's UI draw buffers (proxy_uidraw.h), always on since one-off 9081 (the owner,
//     2026-11-22; it was VP64Options.ini [Renderer] UiDrawListGrowth, default 1): its frame hook is the bridge's drain (installed alone when ui_bridge=0), and its
//     failure is reported here as the D119 report with the non-fatal stage "uidraw" and the helper's popup, once per
//     session, on the game-core thread (never on the main thread inside a Lua listener); the game goes on.
//     The report's Input is built here from ProxyIniSettings(); its writing, the popup and the log lines are the shared
//     ProxyReport::ReportNonFatal (proxy_report.h, ticket 5414; it was an inline tail here and in the four route S parts).
//   - ticket 5200 (epic 0377, R2): with the composite's test switch minimap_probe (shell_composite.ini beside this DLL, or
//     VPSHELL_MINIMAP_PROBE) not 0, the bridge's minimap listener and the hook that writes each
//     MinimapTextureBroadcastEvent into the main section's VPShellMinimap block (shell_shared.h) for the composite's
//     probe (shell/composite/minimap_copy.cpp); 0 (the product) installs nothing of it.
#include "proxy_turnstatus.h"
#include "proxy_core_wake.h"  // ticket 5811
#include "proxy_rt_internal.h"
#include "proxy_rt_logic.h"
#include "proxy_report.h"
#include "proxy_session.h"
#include "proxy_u8.h"  // ticket 0920
#include "proxy_ui_bridge.h"
#include "proxy_ui_bridge_rt.h"
#include "proxy_drawlists.h"
#include "proxy_pool_guard.h"
#include "proxy_uidraw.h"
#include "proxy_livereload.h"   // ticket 0586
#include "proxy_live_apply.h"   // ticket 5731: ProxyLive::Refuse
#include "proxy_name_trim.h"    // ticket 5860
namespace ProxyCombatHold  // proxy_combat_hold.cpp (ticket 4773, route S): its drop runs in the bridge's frame hook
{
void Init(void (*existingFrameHook)());
void FrameHook();
}
namespace ProxySoundExec  // proxy_sound_exec.cpp (ticket 4723, route S): the server's sound records, in the frame hook
{
void Init(void (*existingFrameHook)());
void FrameHook();
}
namespace ProxyEffectPlayer  // proxy_effect_player.cpp (ticket 4727, route S): the server's effect records, in the frame hook
{
void Init(void (*existingFrameHook)());
void FrameHook();
}
namespace ProxyRouteS  // proxy_route_s.cpp (ticket 4783, MC #8543): the three parts arm as one, at the server's question
{
void Init(void (*existingFrameHook)());
void FrameHook();
}
namespace ProxyMinimapFog  // proxy_minimap_fog.cpp (ticket 0727): the minimap's unexplored cells, in the frame hook
{
void Init(void (*existingFrameHook)());
void FrameHook();
void CountersLine(char* out, size_t cap);
namespace Test
{
long Noted();
}
}
#include "vp64_options.h"
#include "shell_shared.h"   // ticket 5200: VPShellMinimap, the minimap broadcast block of the main section
#include "proxy_minimap_fog.h"   // ticket 5203: the box reader (ProxyMinimapFog::ReadActiveBox)
#include <stdarg.h>
#include <string.h>
namespace ProxyShellMinimap  // proxy_shell.cpp (ticket 5203): the view mask's side of route (a)
{
bool Allowed();
uint32_t ViewGen();
void SetClear(bool clear);
int BitNow();
}
namespace ProxyShellOverlay  // proxy_shell.cpp (ticket 5729): the view mask's side of a live change
{
bool CanHandOver(char* why, size_t cap);
void SetOption(int which, bool on);
void PathFrame();   // ticket 5803
}

const ProxyLogic::Settings& ProxyIniSettings();  // proxy_update.cpp
void ProxyBuildIdText(HMODULE self, char* out, size_t outSize);  // proxy_buildid.cpp

namespace
{
volatile LONG g_init = 0;
volatile LONG g_postFailures = 0;
uint32_t g_updates = 0;  // core thread only
volatile LONG g_uiThread = 0;   // issue 4754: the thread bound to the ui channel, seen at a registration (0 = not yet)

// Ticket 0487: the uidraw failure, handed from the main thread (Fail) to the core thread (OnUpdate).
volatile LONG g_uidrawReport = 0;  // 0 none, 1 pending, 2 written
char g_uidrawCode[64];
char g_uidrawDetail[400];

void LogLine(const char* line)
{
	ProxyRtInt::Log("%s", line);
}

void PostRecord(const UiBridge::Record& r)
{
	uint32_t chan = 0;
	if (!ProxyRtInt::ThreadChannel(chan) || chan != vpipc::kChannelUi)
	{
		// The bridge calls the hook on its main thread only, which is the ui thread; anything else is a bug.
		if (InterlockedIncrement(&g_postFailures) <= 3)
			ProxyRtInt::Log("ui bridge: post refused: the calling thread %lu is not bound to the ui channel",
			                GetCurrentThreadId());
		return;
	}
	vpipc::Channel& ch = ProxyRt::Chan();
	vpipc::Writer& w = ch.begin_post(vpw::kRt_UiRecord);
	w.bytes(&r, (uint32_t)sizeof(r));
	const vpipc::Status st = ch.end_post();
	if (st == vpipc::Status::Ok)
	{
		ch.flush();
		return;
	}
	const LONG n = InterlockedIncrement(&g_postFailures);
	if (n <= 3 || (n % 1000) == 0)
		ProxyRtInt::Log("ui bridge: post of record seq %u (kind %u) failed: %s (%ld failures)", r.seq, (unsigned)r.kind,
		                vpipc::status_name(st), n);
}

// ---- ticket 0487 ---------------------------------------------------------------------------------------------------
void UiDrawReportHook(const char* code, const char* detail)
{
	if (InterlockedCompareExchange(&g_uidrawReport, 1, 0) != 0) return;
	strcpy_s(g_uidrawCode, sizeof(g_uidrawCode), code ? code : "?");
	strcpy_s(g_uidrawDetail, sizeof(g_uidrawDetail), detail ? detail : "");
	MemoryBarrier();
}

HMODULE SelfModule()
{
	HMODULE self = NULL;
	GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
	                   reinterpret_cast<LPCSTR>(&SelfModule), &self);
	return self;
}

std::string ModuleFile(HMODULE h) { return U8::ModulePath(h); }  // ticket 0920: UTF-8 (was GetModuleFileNameA)

// ---- ticket 5200 (epic 0377, R2): the minimap broadcast into the main section ---------------------------------------
// The switch is the composite's test switch, read the way the composite reads it: VPSHELL_MINIMAP_PROBE in the EXE's
// environment, else [composite] minimap_probe of shell_composite.ini beside this DLL (the composite's folder); 0 or absent
// = nothing here is installed (the product). Not 0: the bridge's minimap listener (UiBridge::ConfigureMinimap) hands each
// MinimapTextureBroadcastEvent to MinimapHook, which writes VPShellMinimap into the main section named by VPSHELL_SECTION
// (opened, never created: the server makes it; written only once its header is initialised). A broadcast that comes before
// the section is there is kept and written by the frame hook (every 60 frames). Main thread only (the bridge's listener and
// its drain): one producer for the block's seqlock.
// Ticket 5203: the same listener and block with [Renderer] ServerMinimap = 1 (RequestMinimap, called by proxy_shell.cpp's
// MinimapLines), plus route (a) in the frame hook (RouteFrame below). Readiness (shell_shared.h, after VPShellMinimap):
// the block is written once the main section OPENS; the header's magic is not required (the product's ring hand-over
// never writes it: 5200 #25405).
int g_mmProbe = 0;
bool g_mmServer = false;            // ticket 5203: RequestMinimap ran (ServerMinimap = 1 and this boot writes the render lines)
bool g_mmHaveBroadcast = false;     // a broadcast of this proxy load was seen (g_mmLast holds it)
UiBridge::MinimapRoute g_route;     // ticket 5203: route (a)'s decision
uint32_t g_mmRouteLines = 0;
bool g_mmLastLive = false;
int g_mmLastBox = -1;
volatile LONG g_mmWant = -1;        // ticket 5729: the live value handed over by the options' apply (-1 = none waits)
uint32_t g_mmKept = 0;              // ticket 5729: broadcasts kept while the game draws its own minimap (D255)
HANDLE g_mmMap = NULL;
VPShellHeader* g_mmHdr = NULL;
wchar_t g_mmName[256];
bool g_mmPending = false;
UiBridge::MinimapBroadcast g_mmLast;
uint32_t g_mmWrites = 0, g_mmOpenFails = 0, g_mmFrames = 0;

int ReadMinimapProbe()
{
	wchar_t v[32] = L"";
	if (GetEnvironmentVariableW(L"VPSHELL_MINIMAP_PROBE", v, 32) == 0 || !v[0])
	{
		wchar_t ini[MAX_PATH * 2];
		const DWORD n = GetModuleFileNameW(SelfModule(), ini, MAX_PATH * 2);
		if (n == 0 || n >= MAX_PATH * 2) return 0;
		wchar_t* sl = wcsrchr(ini, L'\\');
		if (!sl) return 0;
		wcscpy_s(sl + 1, MAX_PATH * 2 - (sl + 1 - ini), L"shell_composite.ini");
		GetPrivateProfileStringW(L"composite", L"minimap_probe", L"", v, 32, ini);
	}
	const int p = _wtoi(v);
	return p < 0 ? 0 : (p > 2 ? 2 : p);
}

// The main section, mapped once (again when VPSHELL_SECTION names another section: the proxy's second boot, issue 3308).
bool MinimapOpenMain()
{
	wchar_t name[256];
	const DWORD n = GetEnvironmentVariableW(L"VPSHELL_SECTION", name, 256);
	if (n == 0 || n >= 256) return false;
	if (g_mmHdr && wcscmp(name, g_mmName) == 0) return true;
	if (g_mmHdr) UnmapViewOfFile(g_mmHdr);
	if (g_mmMap) CloseHandle(g_mmMap);
	g_mmHdr = NULL;
	g_mmMap = OpenFileMappingW(FILE_MAP_READ | FILE_MAP_WRITE, FALSE, name);
	if (!g_mmMap) return false;
	g_mmHdr = (VPShellHeader*)MapViewOfFile(g_mmMap, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, VPSHELL_SECTION_BYTES);
	if (!g_mmHdr)
	{
		CloseHandle(g_mmMap);
		g_mmMap = NULL;
		return false;
	}
	wcscpy_s(g_mmName, 256, name);
	return true;
}

// Writes g_mmLast into the block when the section is there; else keeps it pending.
void MinimapTryWrite()
{
	if (!g_mmPending) return;
	// Ticket 5203: the section opening is the readiness (shell_shared.h); was "&& magic == VPSHELL_MAGIC" (ticket 5200),
	// which the ring hand-over never satisfies.
	if (!MinimapOpenMain())
	{
		if (++g_mmOpenFails <= 3)
			ProxyRtInt::Log("minimap broadcast (tickets 5200, 5203): the main section (VPSHELL_SECTION) is not open yet: "
			                "broadcast seq %u kept, written when it is", g_mmLast.seq);
		return;
	}
	VPShellMinimap* b = VPSHELL_MINIMAP(g_mmHdr);
	const UiBridge::MinimapBroadcast& m = g_mmLast;
	LARGE_INTEGER q;
	QueryPerformanceCounter(&q);
	UiBridge::WriteMinimapBlock(g_mmHdr, m, GetCurrentProcessId(), ++g_mmWrites, q.QuadPart);   // ticket 5203: one writer, tested
	g_mmPending = false;
	ProxyRtInt::Log("minimap broadcast (tickets 5200, 5203): broadcast %u written to the main section: handle %d, %d x %d, "
	                "paddingX %d, load gen %u, flags 0x%X (block seq %ld)", g_mmWrites, m.handle, m.width, m.height, m.paddingX,
	                m.gen, m.flags, (long)b->seq);
}

void MinimapHook(const UiBridge::MinimapBroadcast& m)
{
	g_mmLast = m;
	g_mmHaveBroadcast = true;
	g_mmPending = true;
	// ticket 5729: the listener is there in every session, because the EXE announces the texture once per load; with the
	// option off the values are only kept (written when the option is switched on), so no other part sees them
	if (g_mmProbe || g_mmServer) MinimapTryWrite();
	else ++g_mmKept;
}

// ---- ticket 5203: route (a), once per frame on the main thread ---------------------------------------------------------
const double kMmLiveFreshMs = 1000.0;   // the compositor's LIVE older than this counts as not live

int64_t Qpc()
{
	LARGE_INTEGER q;
	QueryPerformanceCounter(&q);
	return q.QuadPart;
}
double QpcMs(int64_t d)
{
	static double s_msPerTick = 0;
	if (!s_msPerTick)
	{
		LARGE_INTEGER f;
		QueryPerformanceFrequency(&f);
		s_msPerTick = 1000.0 / (double)f.QuadPart;
	}
	return (double)d * s_msPerTick;
}

// The server's part under its seqlock: false when it was being written (the caller takes "not valid" this frame).
bool ReadServerPart(const VPShellMinimapLive* L, uint32_t* picLoadGen, uint32_t* picBoxGen, uint64_t* picSeq)
{
	for (int i = 0; i < 4; ++i)
	{
		const uint32_t s0 = L->seqS;
		if (s0 & 1) continue;
		MemoryBarrier();
		*picLoadGen = L->picLoadGen;
		*picBoxGen = L->picBoxGen;
		*picSeq = L->picSeq;
		MemoryBarrier();
		if (L->seqS == s0) return s0 != 0;
	}
	return false;
}

void RouteLog(const char* fmt, ...)
{
	if (g_mmRouteLines >= 60) return;
	++g_mmRouteLines;
	char b[700];
	va_list a;
	va_start(a, fmt);
	_vsnprintf_s(b, sizeof(b), _TRUNCATE, fmt, a);
	va_end(a);
	ProxyRtInt::Log("minimap route (a) (ticket 5203): %s%s", b, g_mmRouteLines == 60 ? " (last route line; the stats line goes on)" : "");
}

// Ticket 5206 (a): the loaded map's plots from the camera block's grid constants in the main section (shell_shared.h
// VPShellCamera: samplesX = 64 W (64 (W + 4) when the map does not wrap, 5922), samplesY = 64 (H + 4), gridValid 1 while the EXE's grid is made for a map; the composite
// writes the block under its seqlock at every Present; the server's minimap takes the same grid for this map, 4.11). A
// torn read keeps the last size; a grid not valid, never written or not of that form = 0 x 0 (not known: no size check).
int g_mmMapW = 0, g_mmMapH = 0;
void LoadedMapSize(int* w, int* h)
{
	if (g_mmHdr)
	{
		const VPShellCamera* c = VPSHELL_CAMERA(g_mmHdr);
		for (int i = 0; i < 4; ++i)
		{
			const uint32_t s0 = c->seq;
			if (s0 == 0)
			{
				g_mmMapW = g_mmMapH = 0;   // never written
				break;
			}
			if (s0 & 1) continue;
			MemoryBarrier();
			const uint32_t valid = c->gridValid, sx = c->samplesX, sy = c->samplesY;
			const int32_t wrapX = c->wrapX;
			MemoryBarrier();
			if (c->seq != s0) continue;
			UiBridge::MapSizeFromGrid(valid, wrapX, sx, sy, &g_mmMapW, &g_mmMapH);   // 0 x 0 when not valid (tested)
			break;
		}
	}
	*w = g_mmMapW;
	*h = g_mmMapH;
}

void RouteFrame()
{
	const bool open = MinimapOpenMain();
	ProxyMinimapFog::ActiveBox ab;
	int mapW = 0, mapH = 0;
	if (open) LoadedMapSize(&mapW, &mapH);
	const int r = ProxyMinimapFog::ReadActiveBox(&ab, mapW, mapH);
	if (r != g_mmLastBox)
	{
		static const char* const kBox[] = {"read", "no block for the active slot yet", "off (not armed)",
		                                   "OFF (refused: the EXE draws its own minimap)",
		                                   "not of the loaded map's size (ticket 5206: not live, the EXE draws its own minimap)"};
		RouteLog("the EXE's box: %s (slot %d, block %d x %d, box %d,%d..%d,%d, map %d x %d)", r >= 0 && r <= 4 ? kBox[r] : "?",
		         ab.slot, ab.w, ab.h, ab.lowCol, ab.lowRow, ab.highCol, ab.highRow, mapW, mapH);
		g_mmLastBox = r;
	}
	UiBridge::MinimapRouteIn in;
	memset(&in, 0, sizeof(in));
	in.option = ProxyShellMinimap::Allowed();
	in.boxOk = r == ProxyMinimapFog::kBoxOk;
	in.box[0] = ab.lowCol;
	in.box[1] = ab.lowRow;
	in.box[2] = ab.highCol;
	in.box[3] = ab.highRow;
	in.slot = ab.slot;
	in.none = ab.none;
	in.viewGen = ProxyShellMinimap::ViewGen();
	VPShellMinimapLive* L = open ? VPSHELL_MMLIVE(g_mmHdr) : NULL;
	const uint32_t gen = g_mmHaveBroadcast ? g_mmLast.gen : 0;
	if (L && gen)
	{
		// a 64-bit value another process stores with one interlocked store: read the halves until they agree
		int64_t live = 0;
		for (int i = 0; i < 8; ++i)
		{
			const volatile uint32_t* h = reinterpret_cast<const volatile uint32_t*>(&L->liveQpc);
			const uint32_t hi0 = h[1], lo = h[0], hi1 = h[1];
			if (hi0 == hi1)
			{
				live = (int64_t)(((uint64_t)hi0 << 32) | lo);
				break;
			}
		}
		in.compositorLive = L->copyState == VPMMC_LIVE && L->ackLoadGen == gen && live != 0 && QpcMs(Qpc() - live) < kMmLiveFreshMs;
		uint32_t pl = 0, pb = 0;
		uint64_t ps = 0;
		if (ReadServerPart(L, &pl, &pb, &ps)) in.picValid = pl == gen && ps != 0;
		in.picBoxGen = pb;
	}
	const UiBridge::MinimapRouteOut out = g_route.Step(in);
	ProxyShellMinimap::SetClear(out.clearBit);
	const bool live = g_route.Cleared();
	if (live != g_mmLastLive)
	{
		RouteLog("%s (load gen %u, box %d,%d..%d,%d slot %d, box gen %u)", live ? "LIVE: the server's minimap is shown, the "
		         "Minimap view bit cleared (set for one frame at each box change)" : "not live: the Minimap view bit kept, the "
		         "EXE draws its own minimap", gen, ab.lowCol, ab.lowRow, ab.highCol, ab.highRow, ab.slot, out.boxGen);
		g_mmLastLive = live;
	}
	if (!L) return;
	// the proxy's part: the box under seqP, the counters as single stores
	LONG s = InterlockedIncrement((volatile LONG*)&L->seqP);
	if (!(s & 1)) InterlockedIncrement((volatile LONG*)&L->seqP);
	MemoryBarrier();
	L->version = VPSHELL_MMLIVE_VERSION;
	L->proxyPid = GetCurrentProcessId();
	// ticket 5206 (a): a block not of the loaded map's size is published as "no block" (the server waits, as for a slot
	// without a block); mapW, mapH below stay the block's own (its size, for the readers of the live rows)
	L->boxState = r == ProxyMinimapFog::kBoxOk ? VPMMBOX_OK
	            : (r == ProxyMinimapFog::kBoxNoBlock || r == ProxyMinimapFog::kBoxNotMap) ? VPMMBOX_NO_BLOCK : VPMMBOX_OFF;
	L->loadGen = gen;
	L->boxGen = out.boxGen;
	L->lowCol = ab.lowCol;
	L->lowRow = ab.lowRow;
	L->highCol = ab.highCol;
	L->highRow = ab.highRow;
	L->mapW = (uint32_t)ab.w;
	L->mapH = (uint32_t)ab.h;
	L->wrap = (uint32_t)ab.wrap;
	L->slot = (uint32_t)ab.slot;
	L->none = (uint32_t)ab.none;
	MemoryBarrier();
	InterlockedIncrement((volatile LONG*)&L->seqP);
	const UiBridge::MinimapRouteStats& st = g_route.Stats();
	L->bitCleared = out.clearBit ? 1 : 0;
	L->boxChanges = st.boxChanges;
	L->pulses = st.pulses;
	L->pulseWaits = st.pulseWaits;
	L->rePulses = st.rePulses;
	L->liveLosses = st.liveLosses;
}

// The frame hook chain: ticket 0727's hook (and everything it chains) first, then a pending broadcast (probe or ticket
// 5203), then route (a) (ticket 5203). Without either, one flag test.
// Ticket 5455: the turn-status calls queued off the main thread (proxy_turnstatus.h), first in every frame; their
// counters at most once a minute when they changed (a harness stop never reaches the shutdown line).
void TurnStatusFrame()
{
	static DWORD lastLog = 0;
	static uint32_t lastServed = 0;
	const DWORD now = GetTickCount();
	ProxyTurnStatus::Flush(now);
	if (now - lastLog < 60000) return;
	const ProxyTurnStatus::Stats st = ProxyTurnStatus::GetStats();
	if (st.served == lastServed) return;
	lastLog = now;
	lastServed = st.served;
	char line[400];
	ProxyTurnStatus::FormatStats(line, sizeof(line));
	ProxyRtInt::Log("%s", line);
}

// Ticket 5729: [Renderer] ServerMinimap switched in the running game. The options' apply hands the value over from the
// thread of ICvGame1::Update (OverlayLive); it is taken here, on the main thread at the top of a frame, so that the view
// bit and the words the compositor and the server read change between two frames of the EXE. Only the newest value counts:
// a value switched back before it was taken changes nothing.
//   on:  the route runs from this frame; the EXE keeps drawing until the route says LIVE (the server's picture of the
//        current box is in the compositor's hands), as after a load.
//   off: the bit is set back at once (the EXE draws this frame's minimap: its redraw word is kept while the bit is
//        cleared), and the box is published as OFF: the compositor stops copying, the server draws no more pictures.
void MinimapLiveStep()
{
	const LONG want = g_mmWant;
	if (want < 0) return;
	if ((want != 0) != g_mmServer)
	{
		if (want != 0)
		{
			if (!ProxyMinimapFog::EnableReader())   // it logged its reason, LOUD
				ProxyRtInt::Log("options: LOUD: live: [Renderer] ServerMinimap = 1 NOT applied: the game's explored area cannot be "
				                "read on this version of the game (line above): the game goes on drawing its own minimap");
			else
			{
				g_mmServer = true;
				ProxyShellOverlay::SetOption(0, true);
				MinimapTryWrite();
				ProxyRtInt::Log("options: live: [Renderer] ServerMinimap = 1 applied: the game draws its minimap until the server's "
				                "first picture is ready, then the server's is shown");
			}
		}
		else
		{
			UiBridge::MinimapRouteIn in;
			memset(&in, 0, sizeof(in));
			in.viewGen = ProxyShellMinimap::ViewGen();
			g_route.Step(in);                        // not live: the next switch starts from "kept"
			ProxyShellMinimap::SetClear(false);      // writes the view at once
			ProxyShellOverlay::SetOption(0, false);
			g_mmServer = false;
			g_mmLastLive = false;
			g_mmLastBox = -1;
			if (MinimapOpenMain())
			{
				VPShellMinimapLive* L = VPSHELL_MMLIVE(g_mmHdr);
				LONG s = InterlockedIncrement((volatile LONG*)&L->seqP);
				if (!(s & 1)) InterlockedIncrement((volatile LONG*)&L->seqP);
				MemoryBarrier();
				L->boxState = VPMMBOX_OFF;
				MemoryBarrier();
				InterlockedIncrement((volatile LONG*)&L->seqP);
				L->bitCleared = 0;
			}
			ProxyRtInt::Log("options: live: [Renderer] ServerMinimap = 0 applied: the game draws its own minimap from this frame");
		}
	}
	InterlockedCompareExchange(&g_mmWant, -1, want);   // a newer value that came meanwhile is taken at the next frame
}

// ---- ticket 5729: the arc and the path: who draws them, once per frame on the main thread ------------------------------
// UiBridge::OverlayOwner decides; this reads its inputs, makes its changes (the EXE's view bit and the posting in one
// call, before this frame's draws) and words its lines. Off and never switched on: one flag test per overlay and frame.
struct OverlayGlue
{
	UiBridge::OverlayOwner owner;
	bool active;                // the option is on, or the server still owns it
	bool option;
	uint32_t shown;             // frames of the server's turn in which the overlay was shown (the game's are not counted)
	uint32_t drawnAt;           // the server's count of drawn frames at the last change of the owner
	uint32_t startBack;         // ticket 5732: starts of this process whose pass never came and that went back to the game
};
OverlayGlue g_ovl[UiBridge::kOvlCount];
volatile LONG g_ovlWant[UiBridge::kOvlCount] = {-1, -1};   // the live value handed over (-1 = none waits)

// The server's ready bit of an overlay, false once that server has ended (its section outlives it). why: the reason of a
// false, for the LOUD lines (ticket 5732).
const char* g_ovlWhy[UiBridge::kOvlCount] = {"", ""};
bool OverlayReady(int o)
{
	static uint32_t s_pid = 0;
	static HANDLE s_server = NULL;
	static uint32_t s_frames = 0;
	g_ovlWhy[o] = "the server's picture section is not there";
	if ((!g_mmHdr || (++s_frames % 60) == 0) && !MinimapOpenMain()) return false;
	const VPShellOverlay* b = VPSHELL_OVERLAY(g_mmHdr);
	if (!(b->bits & (o == UiBridge::kOvlArc ? VPOVL_ARC : VPOVL_PATH)))
	{
		g_ovlWhy[o] = b->serverPid ? "the server says that its drawing pass is not ready (its render log names the cause)"
		                           : "the server has not reported its drawing passes";
		return false;
	}
	g_ovlWhy[o] = "the server's process has ended or cannot be watched";
	const uint32_t pid = b->serverPid;
	if (pid != s_pid)
	{
		if (s_server) CloseHandle(s_server);
		s_pid = pid;
		s_server = pid ? OpenProcess(SYNCHRONIZE, FALSE, pid) : NULL;
		if (!s_server)
			ProxyRtInt::Log("LOUD: the server's process (pid %u) cannot be watched (error %lu): its arc and path markers count as "
			                "not ready", pid, GetLastError());
		else
			ProxyRtInt::Log("the server's arc and path markers: state 0x%X of server pid %u, generation %u", b->bits, pid,
			                b->generation);
	}
	return s_server && WaitForSingleObject(s_server, 0) == WAIT_TIMEOUT;
}

// The server's count of frames it drew with the overlay (0 without a section).
uint32_t OverlayDrawn(int o) { return g_mmHdr ? VPSHELL_OVERLAY(g_mmHdr)->drawn[o == UiBridge::kOvlArc ? 0 : 1] : 0; }

const char* OverlayKey(int o) { return o == UiBridge::kOvlArc ? "ServerArc" : "ServerPath"; }
const char* OverlayWhat(int o) { return o == UiBridge::kOvlArc ? "the arc of a ranged attack" : "the markers of a planned move"; }

void OverlaySay(int o, UiBridge::OverlayOwnerSay say)
{
	const char* const kWhat = OverlayWhat(o);
	const bool server = g_ovl[o].owner.Server(), on = g_ovl[o].option;
	const UiBridge::OverlaySeen s = UiBridge::GetOverlaySeen((UiBridge::Overlay)o);
	char head[80];
	_snprintf_s(head, sizeof(head), _TRUNCATE, "live: [Renderer] %s = %d", OverlayKey(o), on ? 1 : 0);
	// the turn that ends here: what the server drew in it. Both at once: any frame of the server's in the game's turn
	const uint32_t drawn = OverlayDrawn(o), at = g_ovl[o].drawnAt;
	const uint32_t turn = drawn >= at ? drawn - at : drawn;   // less: another server's count, from 0
	switch (say)
	{
	case UiBridge::kOwnToServer:
		ProxyRtInt::Log("options: %s%s applied: the server draws %s from its next showing (change %u; while the game drew it, %u of "
		                "its events stayed with the game and the server drew it in %u frames, right is 0)", turn ? "LOUD: " : "", head,
		                kWhat, g_ovl[o].owner.Changes(), s.notPosted, turn);
		break;
	case UiBridge::kOwnToExe:
		ProxyRtInt::Log("options: %s%s: the game draws %s from its next showing (change %u; in the server's turn it was shown in "
		                "%u frames, and the server drew %u new frames with it)", head, on ? " is not in effect" : " applied", kWhat,
		                g_ovl[o].owner.Changes(), g_ovl[o].shown, turn);
		break;
	case UiBridge::kOwnHeld:
	case UiBridge::kOwnHeldLong:
		ProxyRtInt::Log("options: %s waits%s: %s %s: %s draws it until it is gone", head,
		                say == UiBridge::kOwnHeldLong ? " for a minute now" : "", kWhat,
		                s.shown == 1 ? "is on the screen" : "may be on the screen (its next hiding tells)",
		                server ? "the server" : "the game");
		break;
	case UiBridge::kOwnNotReady:
		ProxyRtInt::Log("options: LOUD: %s is NOT in effect: the server is not able to draw %s (its own log says why): the game "
		                "goes on drawing it; it changes by itself once the server is", head, kWhat);
		break;
	case UiBridge::kOwnStartNotReady:   // ticket 5732
		ProxyRtInt::Log("options: LOUD: [Renderer] %s = 1 is NOT in effect: %u s into the game the server is still not able to draw "
		                "%s: %s. The game draws it from now on; the server takes it over by itself once it is able to (count %u, "
		                "ticket 5732)", OverlayKey(o), (unsigned)(UiBridge::kOwnNotReadyMs / 1000), kWhat, g_ovlWhy[o],
		                g_ovl[o].startBack);
		break;
	case UiBridge::kOwnReadyLost:
		ProxyRtInt::Log("options: LOUD: %s: the server can no longer draw %s (its own log says why): the game draws it again "
		                "from its next showing", head, kWhat);
		break;
	default:
		break;
	}
}

void OverlayFrame(int o)
{
	OverlayGlue& g = g_ovl[o];
	const UiBridge::Overlay ov = (UiBridge::Overlay)o;
	const LONG want = g_ovlWant[o];
	if (want >= 0)
	{
		g.option = want != 0;
		if (g.option && !g.active)
		{
			g.active = true;
			UiBridge::SetOverlayPosting(ov, g.owner.Server());   // the game's until the owner changes: no record goes out
			if (ov == UiBridge::kOvlArc) ProxyUiBridgeRt::RequestArrows();   // nothing when its listeners are there
			else
			{
				UiBridge::SetPathKeep(true);
				ProxyUiBridgeRt::RequestPath();
			}
		}
		InterlockedCompareExchange(&g_ovlWant[o], -1, want);   // a newer value is taken at the next frame
		if (g.option == g.owner.Server())   // e.g. off again before a change to on was made
			ProxyRtInt::Log("options: live: [Renderer] %s = %d applied: nothing to change: the %s draws %s", OverlayKey(o),
			                g.option ? 1 : 0, g.option ? "server" : "game", OverlayWhat(o));
	}
	if (!g.active) return;
	char why[8];
	if (!ProxyShellOverlay::CanHandOver(why, sizeof(why))) return;   // no server picture in this session: as the start left it
	const UiBridge::OverlaySeen s = UiBridge::GetOverlaySeen(ov);
	UiBridge::OverlayOwnerIn in;
	in.option = g.option;
	in.ready = OverlayReady(o);
	in.shown = s.shown;
	in.events = s.events;
	in.now = GetTickCount();
	const UiBridge::OverlayOwnerSay say = g.owner.Step(in);
	if (g.owner.Changed())
	{
		UiBridge::SetOverlayPosting(ov, g.owner.Server());
		ProxyShellOverlay::SetOption(ov == UiBridge::kOvlArc ? ProxyUiBridgeRt::kOverlayArc : ProxyUiBridgeRt::kOverlayPath,
		                             g.owner.Server());
	}
	if (say == UiBridge::kOwnStartNotReady) ++g.startBack;   // ticket 5732
	if (say != UiBridge::kOwnQuiet) OverlaySay(o, say);
	if (g.owner.Changed())
	{
		g.drawnAt = OverlayDrawn(o);
		g.shown = 0;
	}
	else if (g.owner.Server() && s.shown == 1)
		++g.shown;
	if (ov == UiBridge::kOvlPath && g.owner.Server()) ProxyShellOverlay::PathFrame();   // ticket 5803
	if (!g.option && !g.owner.Server())   // settled on the game: its listeners only count from here
	{
		g.active = false;
		if (ov == UiBridge::kOvlPath) UiBridge::SetPathKeep(false);
	}
}

// A boot with the option on (RequestArrows, RequestPath from proxy_shell.cpp): the server owns it from the start, as the
// start's server.cfg line and view bit say. A request made by OverlayFrame itself finds the overlay active.
void OverlayAtBoot(int o)
{
	if (g_ovl[o].active) return;
	g_ovl[o].active = g_ovl[o].option = true;
	g_ovl[o].owner.Start(true);
}

// Ticket 5731 (proxy_ui_bridge_rt.h WatchUnitsRefused): about twice a second, one look at one word, only after a switch on
volatile LONG g_refusedWatch = 0;
DWORD WINAPI UnitsRefusedThread(LPVOID serverPid);

void UnitsRefusedStep()
{
	static uint32_t s_frames = 0;
	if (!g_refusedWatch || (++s_frames % 30) != 0 || !MinimapOpenMain()) return;
	const VPShellOverlay* b = VPSHELL_OVERLAY(g_mmHdr);
	if (!(b->refused & VPREF_UNITS)) return;
	InterlockedExchange(&g_refusedWatch, 0);   // once per process: a refused switch is not tried again
	HANDLE t = CreateThread(NULL, 0, UnitsRefusedThread, (LPVOID)(ULONG_PTR)b->serverPid, 0, NULL);
	if (t)
	{
		CloseHandle(t);
		return;
	}
	ProxyRtInt::Log("LOUD: the refused switch's report thread could not start (error %lu): no report (ticket 5731)", GetLastError());
	ProxyLive::Refuse(Vp64Opt::kServerUnits, 1, "the server could not take the units over", "");
}

void MinimapFrameHook()
{
	ProxyCoreWake::OnFrame();  // ticket 5811 (K86): a lost wake-up of the EXE's game-core thread
	TurnStatusFrame();
	ProxyMinimapFog::FrameHook();
	OverlayFrame(UiBridge::kOvlArc);
	OverlayFrame(UiBridge::kOvlPath);
	MinimapLiveStep();
	UnitsRefusedStep();   // ticket 5731
	if (!g_mmProbe && !g_mmServer) return;
	if (g_mmPending && (++g_mmFrames % 60) == 0) MinimapTryWrite();
	if (g_mmServer) RouteFrame();
}

// This boot's run folder: the newest folder under the run root named for this process (ProxyLogic::RunFolderName:
// <date>-<time>-<pid>-<n>), as proxy_rt.cpp's ReadConfig/MakeRunFolder place it. "" when none is found.
std::string FindRunFolder(const ProxyLogic::Settings& s, const std::string& cfgIni)
{
	std::string root = s.runRoot;
	if (root == s.x64Dir + "\\run")
	{
		const std::string logs = ProxyLogic::UserLogsDir(root, cfgIni);
		if (!logs.empty()) root = logs + "\\run";
	}
	char tag[32];
	_snprintf_s(tag, sizeof(tag), _TRUNCATE, "-%lu-", GetCurrentProcessId());
	std::string best;
	std::vector<U8::Entry> es;
	if (!U8::List(root + "\\*", es)) return std::string();
	for (size_t i = 0; i < es.size(); ++i)
	{
		const std::string& name = es[i].name;
		if ((es[i].attributes & FILE_ATTRIBUTE_DIRECTORY) && ProxyLogic::IsRunFolderName(name) && name.find(tag) == 15 &&
		    name > best)
			best = name;
	}
	return best.empty() ? std::string() : root + "\\" + best;
}

// What the bridge's non-fatal reports share: the builds, the logs' tails, the options file, the mods.
void ReportFiles(ProxyReport::Input& in)
{
	const ProxyLogic::Settings& s = ProxyIniSettings();
	in.d33 = false;
	in.nonFatal = true;
	{
		char id[1024];
		ProxyBuildIdText(SelfModule(), id, sizeof(id));
		in.patch = id;
	}
	ProxyReport::Hashed h;
	h.label = "proxy";
	h.path = ModuleFile(SelfModule());
	in.hashes.push_back(h);
	h = ProxyReport::Hashed();
	h.label = "x64 DLL";
	h.path = s.x64Dll;
	in.hashes.push_back(h);
	h = ProxyReport::Hashed();
	h.label = "server.exe (server_exe)";
	h.path = s.serverExe;
	in.hashes.push_back(h);
	std::string cfgIni;
	std::wstring cfgIniW;
	if (ProxySession::ConfigIniPath(&cfgIniW)) cfgIni = U8::FromWide(cfgIniW);  // ticket 0920: was CP_ACP
	const std::string runDir = FindRunFolder(s, cfgIni);
	if (!s.logPath.empty()) in.tails.push_back(s.logPath);
	if (!runDir.empty())
	{
		in.runDir = runDir;
		std::vector<U8::Entry> es;
		U8::List(runDir + "\\*.log", es);
		for (size_t i = 0; i < es.size(); ++i)
		{
			const std::string p = runDir + "\\" + es[i].name;
			if (!(es[i].attributes & FILE_ATTRIBUTE_DIRECTORY) && _stricmp(p.c_str(), s.logPath.c_str()) != 0)
				in.tails.push_back(p);
		}
	}
	in.copies.push_back(s.iniPath);
	{
		wchar_t opt[1024];
		if (Vp64Opt::DefaultPath(opt, sizeof(opt) / sizeof(opt[0])) != Vp64Opt::kPathNone) in.copiesW.push_back(opt);
	}
	in.session.push_back(runDir.empty() ? "run folder: not found (the log tail may be missing)" : "run folder: " + runDir);
	if (!cfgIniW.empty())
	{
		if (!ProxyReport::ActivatedMods(cfgIniW, &in.mods, &in.modsWhy)) in.mods.clear();
	}
	else
		in.modsWhy = "the Documents folder could not be found";
}

// The D119 report of the non-fatal stage "uidraw" and the helper's popup (a stock-session popup: the game goes on).
void WriteUiDrawReport()
{
	const ProxyLogic::Settings& s = ProxyIniSettings();
	ProxyReport::Input in;
	in.stage = "uidraw";
	in.code = g_uidrawCode;
	in.details.push_back(g_uidrawDetail);
	// ticket 0487, D118
	in.details.push_back("non-fatal: the game goes on with the EXE's stock 1 MB / 4,096-command UI "
	                     "draw buffers; more than about 450 unit flags in view can crash it");
	in.summary = "The patch could not enlarge the game's interface drawing buffers (uidraw: " + in.code +
	             "); the game goes on, but many unit flags on screen may crash it.";
	if (ProxyRtInt::ServerAnswers()) in.stoppedPart = "the larger drawing buffers for the game's interface";   // ticket 5869
	{
		char line[400];
		ProxyUiDraw::StatusLine(line, sizeof(line));
		in.session.push_back(line);
	}
	ReportFiles(in);
	// Ticket 5414: the shared tail (proxy_report.h ReportNonFatal); the lines are the inline form's, no flush (as before).
	const ProxyReport::NonFatalSink sink = {"uidraw", "FAILED: ", LogLine, NULL, NULL};
	ProxyReport::ReportNonFatal(in, s.proxyDir, s.iniFound ? s.iniPath : std::string(), sink);
}

// Ticket 5731: the server refused the switch to ServerUnits = 1: its reason, the report without a popup (the options menu names
// it), then ProxyLive::Refuse. On a thread of its own: files are written (0487's rule).
DWORD WINAPI UnitsRefusedThread(LPVOID serverPid)
{
	const ProxyLogic::Settings& s = ProxyIniSettings();
	std::wstring cfgIniW;
	const std::string runDir = FindRunFolder(s, ProxySession::ConfigIniPath(&cfgIniW) ? U8::FromWide(cfgIniW) : std::string());
	std::string text;
	FILE* f = NULL;
	if (!runDir.empty() && U8::OpenFile(&f, runDir + "\\live-refused.txt", "rb") == 0 && f)
	{
		char b[4096];
		text.assign(b, fread(b, 1, sizeof(b), f));
		fclose(f);
	}
	Vp64Opt::Id id = Vp64Opt::kServerUnits;
	int value = 1;
	std::string why, detail;
	if (!ProxyLive::ParseRefused(text, (unsigned long)(ULONG_PTR)serverPid, &id, &value, &why, &detail))
	{
		why = "the server could not take the units over";
		detail = "the server's live-refused.txt is missing, or another server wrote it";
	}
	ProxyReport::Input in;
	in.stage = "live-refused";
	in.code = Vp64Opt::Definition(id).key;
	in.details.push_back(why);
	in.details.push_back(detail);
	in.details.push_back("non-fatal: the option was switched on in a running game, and the server refused it before it drew a unit; the "
	                     "game goes on and draws its units, and the options file is set back to 0");
	in.summary = "The patch could not switch on ServerUnits in the running game: " + why + "; the game goes on as before.";
	ReportFiles(in);
	std::wstring root, dir;
	std::vector<std::string> lines;
	std::string name;
	if (!ProxyReport::Root(&root))
		lines.push_back("report: FAILED: the Documents folder could not be found; no report");
	else if (ProxyReport::Write(in, root, &dir, &lines))
		name = U8::FromWide(dir.substr(dir.find_last_of(L"\\/") + 1));
	for (size_t i = 0; i < lines.size(); ++i) ProxyRtInt::Log("live-refused: %s", lines[i].c_str());
	ProxyLive::Refuse(id, value, why, name);
	ProxyRtInt::LogFlush();
	return 0;
}

void Init()
{
	if (InterlockedCompareExchange(&g_init, 1, 0) != 0) return;
	const ProxyLogic::Settings& s = ProxyIniSettings();
	UiBridge::Hooks h = { PostRecord, LogLine };
	UiBridge::SetHooks(h);
	UiBridge::Configure(s.uiBridge, s.uiBridge && s.uiBridgeTest);
	// Ticket 0865 (fork issue #9): the EXE-side whole-map fog for the server's fog; always (D255), one listener call per
	// HexFOWStateChanged, a record only for a whole-map one.
	UiBridge::ConfigureFog(true);
	// Ticket 0487: the UI draw buffers' growth, the bridge's frame hook.
	ProxyUiDraw::Hooks uh = { LogLine, UiDrawReportHook, NULL };
	ProxyUiDraw::SetHooks(uh);
	// One-off 9081 (the owner, in person, 2026-11-22): no longer an option; always on (its own checks still decide whether it
	// can be installed on this EXE build).
	ProxyUiDraw::Configure(1);
	// Ticket 4773: the combat hold's drop runs in the frame hook, after ProxyUiDraw's when that is on. Always set (the
	// drain is installed anyway for ProxyLiveReload below); it returns at its first test while no hold is held.
	// Ticket 5791: the draw lists the EXE leaves behind at a mod change are freed, between the two.
	ProxyDrawLists::Init(ProxyUiDraw::Enabled() ? ProxyUiDraw::OnFrame : NULL);
	// Ticket 5872: one look at the EXE's two buffer pools in each game, after it.
	ProxyPoolGuard::Init(ProxyDrawLists::FrameHook);
	ProxyCombatHold::Init(ProxyPoolGuard::FrameHook);
	// Ticket 4723 (MC #8210): the sound executor after the hold's drop, one chain in the plain slot (combat-choreography.md
	// 3.5.8 point 1); off until route S arms it, it returns at its first test.
	ProxySoundExec::Init(ProxyCombatHold::FrameHook);
	// Ticket 4727 (lead-0590 #8368): the effect player after the sound executor, the same chain; off until route S arms it.
	ProxyEffectPlayer::Init(ProxySoundExec::FrameHook);
	// Ticket 4783 (MC #8543): route S's common state last in the chain (the parts' steps first, then the server's question,
	// the arming and the answer); idle until the server asks, one test per frame and one section look every 60 frames.
	ProxyRouteS::Init(ProxyEffectPlayer::FrameHook);
	// Ticket 0727: the minimap's unexplored cells after route S's state (FixMinimapUnexplored; off: one test a frame).
	ProxyMinimapFog::Init(ProxyRouteS::FrameHook);
	// Ticket 5729: the minimap's listener in every session (one call per broadcast: at a load and on a UI request), so that
	// ServerMinimap can be switched on after the load's broadcast.
	// Ticket 5200 (epic 0377, R2): the composite's test switch minimap_probe; 0 (the product) = nothing of the probe here.
	g_mmProbe = ReadMinimapProbe();
	if (g_mmProbe)
	{
		ProxyRtInt::Log("LOUD: TEST ONLY: minimap_probe=%d (shell_composite.ini or VPSHELL_MINIMAP_PROBE, ticket 5200): the "
		                "bridge's MinimapTextureBroadcastEvent listener writes the handle and size into the main section for "
		                "the composite's probe", g_mmProbe);
	}
	UiBridge::SetMinimapHook(MinimapHook);
	UiBridge::ConfigureMinimap(true);
	// Ticket 5203: one frame hook in every case (0727's chain first; the minimap part is one flag test until the probe or
	// RequestMinimap turns it on).
	UiBridge::SetFrameHook(MinimapFrameHook);
	// Ticket 0586: the EXE's ice and coast waves after a live terrain change (proxy_livereload.h). Always set: it does
	// nothing until server.exe makes its section (live terrain on), and costs one section look every 60 frames until then.
	ProxyLiveReload::Hooks lh = { LogLine };
	ProxyLiveReload::SetHooks(lh);
	UiBridge::SetFrameLuaHook(ProxyLiveReload::OnFrame);
	// TEST ONLY: the live negative test of the loud failure (report + popup); never set by the product or the installer.
	char tf[160];
	const DWORD n = GetEnvironmentVariableA("VP64_UIDRAW_TEST_FAIL", tf, sizeof(tf));
	if (n > 0 && n < sizeof(tf) && ProxyUiDraw::Enabled()) ProxyUiDraw::FailForTest(tf);
	// Issue 4754: TEST ONLY, the positions-only install without the product option (4759).
	char v[8] = "";
	const DWORD np = GetEnvironmentVariableA("VPPROXY_TEST_UI_POSITIONS", v, sizeof(v));
	if (np > 0 && np < sizeof(v))
	{
		const bool on = strcmp(v, "1") == 0;
		ProxyRtInt::Log("LOUD: TEST ONLY: VPPROXY_TEST_UI_POSITIONS=%s: the bridge's unit positions %s (issue 4754; "
		                "never set by the product)", v, on ? "asked for" : "not asked for (only 1 turns them on)");
		if (on) UiBridge::ConfigurePositions(true);
	}
}

// ---- ticket 0300 part 2: the EXE's path tests through the DLL interfaces (path-models.md 7.1) -------------------------
// The same DLL calls the EXE's MovementPath placement makes (embark 0x768E50, disembark 0x5DEA50, attack 0x48B290 ->
// 0x6D8BF0, the cursor's swap test 0x6182B0), written from the knowledge base's description (D83), on the main thread
// inside the bridge's listener, through the context wrapper as proxy_leaderscene.cpp uses it. Every interface object
// taken here is released (Destroy). A test that cannot get its objects answers false, as the EXE's does.
extern "C" ICvGameContext1* DllGetGameContext();  // proxy_rt.cpp: after the boot, the context wrapper

template <class T> void Release(T*& p)
{
	if (p) p->Destroy();
	p = NULL;
}

struct PathEnv
{
	ICvGameContext1* ctx;
	ICvGame1* game;
	ICvMap1* map;
	ICvUnit1* unit;
	TeamTypes activeTeam;
	TeamTypes unitTeam;
};

// The attack test on plot p (0x6D8BF0): visible to the unit's team, then a war-declaring move, an enemy city, or a unit
// of a team at war with the unit's team together with CanMoveInto(p, MOVEFLAG_ATTACK).
bool AttackTest(PathEnv& e, ICvPlot1* p)
{
	if (!p || !p->IsVisible(e.unitTeam, false)) return false;
	if (e.unit->GetDeclareWarMove(p) != NO_TEAM) return true;
	if (p->IsEnemyCity(e.unit)) return true;
	ICvTeam1* team = e.ctx->GetTeam(e.unitTeam);
	if (!team) return false;
	bool hit = false;
	const int n = p->GetNumUnits();
	for (int i = 0; i < n && !hit; ++i)
	{
		ICvUnit1* v = p->GetUnitByIndex(i);
		if (!v) continue;
		ICvPlayer1* owner = e.game->GetPlayer(v->GetOwner());
		if (owner && team->IsAtWar(owner->GetTeam()) && e.unit->CanMoveInto(p, 1)) hit = true;
		Release(owner);
		Release(v);
	}
	Release(team);
	return hit;
}

void PathTests(const UiBridge::PathQuery& q, UiBridge::PathAnswer& a)
{
	PathEnv e;
	memset(&e, 0, sizeof(e));
	e.ctx = DllGetGameContext();
	if (!e.ctx || q.unitOwner < 0) return;
	e.game = e.ctx->GetGame();
	if (!e.game) return;
	const PlayerTypes active = e.game->GetActivePlayer();
	ICvPlayer1* player = NULL;
	if ((PlayerTypes)q.unitOwner == active && (player = e.game->GetPlayer(active)) != NULL)
		e.unit = player->GetUnit(q.unitId);
	Release(player);
	e.map = e.unit ? e.ctx->GetMap() : NULL;
	if (e.unit && e.map)
	{
		a.tested = true;
		e.activeTeam = e.game->GetActiveTeam();
		e.unitTeam = e.unit->GetTeam();
		if (q.count == 0)
		{
			ICvPlot1* c = e.map->GetPlot(q.mouseX, q.mouseY);
			if (c)
			{
				a.cursorSwap = e.unit->CanSwapWithUnitHere(c);
				a.cursorAttack = !a.cursorSwap && AttackTest(e, c);
			}
			Release(c);
		}
		else
		{
			ICvPlot1* prev = e.map->GetPlot(q.x[0], q.y[0]);
			for (int i = 1; i < q.count; ++i)
			{
				ICvPlot1* cur = e.map->GetPlot(q.x[i], q.y[i]);
				const bool last = i == q.count - 1;
				if (last) a.lastAttack = AttackTest(e, cur);
				if (!(last && a.lastAttack) && prev && cur && cur->IsRevealed(e.activeTeam, false))
				{
					const bool prevWater = prev->IsWater();
					a.embark[i] = (uint8_t)(((!prevWater && e.unit->CanEmbarkOnto(prev, cur, true)) ||
					                         (prevWater && e.unit->CanDisembarkOnto(prev, cur, true))) ? 1 : 0);
					// the first 20 land / water crossings are logged with their answer (live diagnosis, ticket 0300)
					static volatile LONG s_crossLogs = 0;
					const bool curWater = cur->IsWater();
					if (curWater != prevWater && InterlockedIncrement(&s_crossLogs) <= 20)
						ProxyRtInt::Log("ui bridge: path test: unit %d/%d, step (%d, %d) -> (%d, %d) %s: %s", q.unitOwner, q.unitId,
						                q.x[i - 1], q.y[i - 1], q.x[i], q.y[i], prevWater ? "water to land" : "land to water",
						                a.embark[i] ? "embark marker" : "no embark marker");
				}
				Release(prev);
				prev = cur;
			}
			Release(prev);
		}
	}
	Release(e.map);
	Release(e.unit);
	Release(e.game);
}

// The main thread and the install check, once the thread bound to the ui channel is known and something is on.
void Arm()
{
	const LONG tid = g_uiThread;
	if (!tid || (!UiBridge::Active() && !UiBridge::PositionsOn() && !UiBridge::ArrowsOn() && !UiBridge::PathOn() && !UiBridge::FogOn() && !UiBridge::MinimapOn())) return;   // Active: ui_bridge=1 or 0487's hook
	UiBridge::SetMainThread((uint32_t)tid);
	InterlockedExchange(&ProxyUiBridgeRt::g_on, 1);   // from here every Lua call of a DLL function on the main thread may install
}
}  // namespace

namespace ProxyUiBridgeRt
{
volatile long g_on = 0;

void OnStateRegistered(lua_State* L)
{
	Init();
	ProxyNameTrim::Install(L, LogLine);   // ticket 5860: names over 127 bytes are cut before the EXE's sends copy them
	uint32_t chan = 0;
	if (ProxyRtInt::ThreadChannel(chan) && chan == vpipc::kChannelUi)
		InterlockedExchange(&g_uiThread, (LONG)GetCurrentThreadId());
	if (!UiBridge::Active() && !UiBridge::PositionsOn() && !UiBridge::ArrowsOn() && !UiBridge::PathOn() && !UiBridge::FogOn() && !UiBridge::MinimapOn()) return;
	Arm();
	UiBridge::OnStateRegistered(L);   // the test table only (ui_bridge=1 ui_bridge_test=1)
}

void WatchUnitsRefused() { InterlockedExchange(&g_refusedWatch, 1); }

void RequestUnitPositions()
{
	Init();
	if (UiBridge::PositionsOn()) return;
	ProxyRtInt::Log("ui bridge: the unit option asks for the unit positions (issue 4754)");
	UiBridge::ConfigurePositions(true);
	Arm();   // when the ui thread is known already; else at the next registration
}

void RequestArrows()
{
	Init();
	OverlayAtBoot(UiBridge::kOvlArc);   // ticket 5729 (nothing for a switch in the running game)
	if (UiBridge::ArrowsOn()) return;
	ProxyRtInt::Log("ui bridge: the arc option asks for the arrows' end points (ticket 0199)");
	UiBridge::ConfigureArrows(true);
	Arm();   // when the ui thread is known already; else at the next registration
}

void RequestPath()
{
	Init();
	OverlayAtBoot(UiBridge::kOvlPath);   // ticket 5729 (nothing for a switch in the running game)
	if (UiBridge::PathOn()) return;
	ProxyRtInt::Log("ui bridge: the path option asks for the move-order path's nodes and the EXE's tests (ticket 0300)");
	UiBridge::SetPathTests(PathTests);
	UiBridge::ConfigurePath(true);
	Arm();   // when the ui thread is known already; else at the next registration
}

void RequestMinimap()
{
	Init();
	if (g_mmServer) return;
	ProxyRtInt::Log("ui bridge: the minimap option asks for the broadcast and route (a) (ticket 5203)");
	ProxyMinimapFog::EnableReader();   // its own line (on, or LOUD with the reason; then the EXE keeps its own minimap)
	g_mmServer = true;
	UiBridge::SetMinimapHook(MinimapHook);
	if (!UiBridge::MinimapOn()) UiBridge::ConfigureMinimap(true);
	Arm();   // when the ui thread is known already; else at the next registration
}

// Ticket 5729 (proxy_ui_bridge_rt.h).
int OverlayLive(int which, bool on, char* text, size_t cap)
{
	if (which < kOverlayMinimap || which > kOverlayPath) return 0;
	volatile LONG* const p = which == kOverlayMinimap ? &g_mmWant
	                       : &g_ovlWant[which == kOverlayArc ? UiBridge::kOvlArc : UiBridge::kOvlPath];
	InterlockedExchange(p, on ? 1 : 0);
	_snprintf_s(text, cap, _TRUNCATE, "to the game's main thread, which logs the applied line at its next frame in a game");
	return 2;
}

// Ticket 5834 (proxy_ui_bridge_rt.h). An overlay that is not stepped (inactive) has its option off.
bool OverlayNotInEffect(int which)
{
	if (which != kOverlayArc && which != kOverlayPath) return false;
	const OverlayGlue& g = g_ovl[which == kOverlayArc ? UiBridge::kOvlArc : UiBridge::kOvlPath];
	return g.active && g.owner.NotInEffect();
}

void OnLuaEntrySlow(lua_State* L)
{
	UiBridge::OnLuaEntry(L);
}

void OnUpdate()
{
	if (!g_init || (!UiBridge::Active() && !UiBridge::PositionsOn() && !UiBridge::ArrowsOn() && !UiBridge::PathOn() && !UiBridge::FogOn() && !UiBridge::MinimapOn())) return;
	UiBridge::OnUpdate();
	if (g_uidrawReport == 1 && InterlockedCompareExchange(&g_uidrawReport, 2, 1) == 1) WriteUiDrawReport();
	if ((++g_updates % 3600) == 0)
	{
		char line[1024];
		UiBridge::FormatStats(line, sizeof(line));
		ProxyRtInt::Log("%s; post failures %ld (after %u Updates)", line, g_postFailures, g_updates);
		if (ProxyUiDraw::Enabled())
		{
			char ud[400];
			ProxyUiDraw::StatusLine(ud, sizeof(ud));
			ProxyRtInt::Log("%s", ud);
		}
		if (g_mmServer)   // ticket 5203: route (a)'s counters
		{
			const UiBridge::MinimapRouteStats& st = g_route.Stats();
			ProxyRtInt::Log("minimap route (a): %s, steps %u (live %u), went live %u, box gen %u, box changes %u, pulses %u "
			                "(waited for the server %u, again in the pulse frame %u), live losses %u (the server's picture "
			                "behind %u), box reads not of the map's size %ld (map %d x %d), broadcasts written %u, "
			                "load gen %u, bit now %d", g_route.Cleared() ? "LIVE" : "not live", st.steps, st.liveSteps,
			                st.wentLive, st.boxGen, st.boxChanges, st.pulses, st.pulseWaits, st.rePulses, st.liveLosses,
			                st.picLags, ProxyMinimapFog::Test::ReaderNotMap(), g_mmMapW, g_mmMapH, g_mmWrites,
			                g_mmHaveBroadcast ? g_mmLast.gen : 0, ProxyShellMinimap::BitNow());
		}
		else   // ticket 5729: what the minimap's listener costs with the option off (D255)
		{
			static uint32_t s_kept = 0;
			if (g_mmKept != s_kept)
				ProxyRtInt::Log("minimap: the game draws its own; %u announcements of its texture kept for a switch in the running "
				                "game", g_mmKept);
			s_kept = g_mmKept;
		}
		for (int o = 0; o < UiBridge::kOvlCount; ++o)   // ticket 5729: the listeners left after a switch back to the game (D255)
		{
			static uint32_t s_events[UiBridge::kOvlCount] = {0, 0};
			const UiBridge::OverlaySeen os = UiBridge::GetOverlaySeen((UiBridge::Overlay)o);
			if (os.notPosted && os.events != s_events[o])
				ProxyRtInt::Log("%s: drawn by the %s; %u events seen, %u of them kept from the server (%u path updates not read)",
				                o == UiBridge::kOvlArc ? "arc" : "path markers", g_ovl[o].owner.Server() ? "server" : "game", os.events,
				                os.notPosted, os.skipped);
			if (g_ovl[o].startBack && os.events != s_events[o])   // ticket 5732
				ProxyRtInt::Log("%s: the server was not able to draw them at the start: handed back to the game %u time(s)",
				                o == UiBridge::kOvlArc ? "arc" : "path markers", g_ovl[o].startBack);
			s_events[o] = os.events;
		}
		if (ProxyMinimapFog::Test::Noted() > 0)   // ticket 0727: once a plot was set back to unexplored
		{
			char mf[600];
			ProxyMinimapFog::CountersLine(mf, sizeof(mf));
			ProxyRtInt::Log("%s", mf);
		}
		const ProxyLiveReload::Stats ls = ProxyLiveReload::GetStats();   // ticket 0586: once it has work
		if (ls.opens || ls.requests)
		{
			char lr[400];
			ProxyLiveReload::StatusLine(lr, sizeof(lr));
			ProxyRtInt::Log("%s", lr);
		}
	}
}
}  // namespace ProxyUiBridgeRt
