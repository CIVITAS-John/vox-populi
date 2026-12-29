// real_sources.h - ticket 5834: vp64_menu_test.cpp built with VP64_MENU_REAL_SOURCES links the product's apply step
// (proxy_live_apply.cpp), its sinks (proxy_live_sinks.cpp), the core of the fights' common state (proxy_route_s.cpp,
// VP_ROUTE_S_OFFLINE) and the overlays' owner (proxy_ui_bridge.cpp OverlayOwner) in place of the stand-ins of ProxyLive. This
// file has the stand-ins one level below: the features the sinks call, and the fights' three parts.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "proxy_pacing.h"
#include "proxy_wheel.h"
#include "proxy_music_state.h"
#include "proxy_minimap_fog.h"
#include "proxy_pack.h"
#include "proxy_shell.h"
#include "proxy_brief_movement.h"
#include "proxy_ui_bridge.h"
#include "proxy_ui_bridge_rt.h"
#include "proxy_route_s.h"
#include "vp_trigger.h"

namespace
{
int g_net = 0;
bool g_refuse = false;   // every feature that can refuse a value does
// ticket 5936: what the features say of themselves
bool g_refuseTitle = false, g_picture = true, g_wheelRefused = false, g_warSongsGivenUp = false, g_sweepGivenUp = false;
ProxyMinimapFog::State g_fog = ProxyMinimapFog::kActive, g_reader = ProxyMinimapFog::kActive;
UiBridge::OverlayOwner g_owner[UiBridge::kOvlCount];
UiBridge::OverlayOwnerIn g_ownerIn[UiBridge::kOvlCount];

int Feature(char* text, size_t cap)
{
	_snprintf_s(text, cap, _TRUNCATE, g_refuse ? "0x1234: the stand-in refuses" : "the stand-in takes it");
	return g_refuse ? 0 : 1;
}
}  // namespace

namespace ProxyPacing
{
int LiveTick(int, char* t, size_t c) { return Feature(t, c); }
int LiveSkip(int, int, char* t, size_t c) { return Feature(t, c); }
int LiveEndTurn(bool, char* t, size_t c) { return Feature(t, c); }  // ticket 5645
int LiveNetworkGame() { return g_net; }
}  // namespace ProxyPacing
namespace ProxyWheel
{
int SetLive(bool, char* t, size_t c) { return Feature(t, c); }
bool RefusedAtStart() { return g_wheelRefused; }
}
namespace ProxyMinimapFog
{
int SetLive(bool, char* t, size_t c) { return Feature(t, c); }
State CurrentState() { return g_fog; }
State ReaderState() { return g_reader; }
}
namespace ProxyMusicState
{
void SetWarSongsLive(bool) {}
void SetLeaderThemeLive(bool) {}
void SetKeptSoundLive(bool) {}
bool WarSongsGivenUp() { return g_warSongsGivenUp; }
}
namespace ProxyBriefMovement { void Configure(bool) {} }
namespace ProxyPack
{
int SetTitlePrefixLive(const std::string&, TitleLogFn, std::string* text)
{
	*text = g_refuseTitle ? "the stand-in refuses" : "the stand-in takes it";
	return g_refuseTitle ? 0 : 1;
}
}  // namespace ProxyPack
namespace ProxyShell
{
int CompositeLive(const char*, int, char* t, size_t c) { return Feature(t, c); }
bool SetTreadFilter(bool) { return true; }
int FarmBeforeLoad(bool, char* t, size_t c) { return Feature(t, c); }
}  // namespace ProxyShell
namespace ProxyShellOverlay { bool CanHandOver(char* w, size_t c) { _snprintf_s(w, c, _TRUNCATE, "0x1234: the stand-in's reason"); return g_picture; } }
namespace ProxyLiveEntry
{
int LuaSweep(int, char* t, size_t c) { return Feature(t, c); }
bool LuaSweepGivenUp() { return g_sweepGivenUp; }
}
namespace ProxyUiBridgeRt
{
void RequestUnitPositions() {}
void WatchUnitsRefused() {}
int OverlayLive(int which, bool on, char* text, size_t cap)
{
	g_ownerIn[which == kOverlayArc ? UiBridge::kOvlArc : UiBridge::kOvlPath].option = on;   // taken at the next frame
	_snprintf_s(text, cap, _TRUNCATE, "to the stand-in's frame");
	return 2;
}
bool OverlayNotInEffect(int which)
{
	return which != kOverlayMinimap && g_owner[which == kOverlayArc ? UiBridge::kOvlArc : UiBridge::kOvlPath].NotInEffect();
}
}  // namespace ProxyUiBridgeRt

namespace
{
namespace RS = ProxyRouteS;

// ---- the fights' three parts
bool g_partRefuses[RS::kPartCount], g_partSilent[RS::kPartCount], g_bitRefuses = false;
DWORD g_rsNow = 1000;
long g_played = 0;
DWORD RsClock() { return g_rsNow; }
void RsLog(const char* line, bool) { ProxyRtInt::Log("%s", line); }
void RsReport(const char*, const char*) {}
bool PartArm(void*, int p) { return !g_partRefuses[p]; }
bool PartAnswers(void*, int p) { return !g_partSilent[p]; }
void PartNothing(void*, int) {}
void PartRelease(void*) {}
bool PartBit(void*, bool, char* t, size_t c) { _snprintf_s(t, c, _TRUNCATE, "stand-in"); return true; }
bool PartBitCheck(void*, char* t, size_t c) { _snprintf_s(t, c, _TRUNCATE, "stand-in"); return !g_bitRefuses; }
void PartGate(void*, bool) {}
long PartPlayed(void*) { return g_played; }

void FightFrames(int n)
{
	for (int i = 0; i < n; ++i)
	{
		g_rsNow += 16;
		RS::Step();
	}
}

// A process of its own: the server has asked, and (armed) taken the fights.
void Fights(bool take)
{
	RS::Test::Reset();
	RS::SetSinks(RsLog, RsReport, RsClock);
	const RS::Parts p = {NULL, PartArm, PartAnswers, PartNothing, PartRelease, PartBit, PartBitCheck, PartGate, PartPlayed, NULL, NULL};
	RS::Configure(p, 26577625, "the test's build", true);
	RS::Ask(1);
	FightFrames(3);
	if (take) RS::ServerDecision(VPTRIG_TAKEN_YES);
}

void AllParts()
{
	for (int p = 0; p < RS::kPartCount; ++p) g_partRefuses[p] = g_partSilent[p] = false;
	g_bitRefuses = false;
}

void OverlayFrames(int o, int n)
{
	for (int i = 0; i < n; ++i)
	{
		g_ownerIn[o].now += 16;
		g_owner[o].Step(g_ownerIn[o]);
	}
}
}  // namespace
