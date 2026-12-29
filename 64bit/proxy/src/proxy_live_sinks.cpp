// proxy_live_sinks.cpp - the product's sinks of the proxy's apply step (ticket 5670, part P). Hand-written.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Each sink hands one option's effective value to its feature's live entry point (proxy_live_apply.h says the rules; the
// entry points' own headers say what each does). All run on the thread that calls ICvGame1::Update, at the top of
// BeforeUpdate (LiveOptionsPoll, before ProxyPacing::OnUpdate), outside the live lock. The offline test
// (proxy/tests/options_boot) links proxy_live_apply.cpp with its own sinks instead of this file.
#include "proxy_live_apply.h"
#include "proxy_pacing.h"
#include "proxy_wheel.h"
#include "proxy_music_state.h"
#include "proxy_minimap_fog.h"
#include "proxy_pack.h"
#include "proxy_shell.h"
#include "proxy_brief_movement.h"
#include "proxy_ui_bridge_rt.h"   // ticket 5729
#include "proxy_route_s.h"        // ticket 5731
#include <windows.h>
#include <stdio.h>
#include <string>

namespace ProxyRtInt
{
void Log(const char* fmt, ...);  // proxy_rt.cpp
}

namespace ProxyShellOverlay
{
bool CanHandOver(char* why, size_t cap);  // proxy_shell.cpp (ticket 5729)
}

namespace
{
void KeeperLog(const char* line) { ProxyRtInt::Log("%s", line); }  // as proxy_rt.cpp's TitleLog

// Ticket 5729: an overlay that the game or the server draws (ProxyUiBridgeRt::kOverlay*).
int Overlay(int which, int value, char* text, size_t cap)
{
	char why[200];
	if (!ProxyShellOverlay::CanHandOver(why, sizeof(why)))
	{
		_snprintf_s(text, cap, _TRUNCATE, "nothing changes: %s: the game draws it, as after a start with this value", why);
		return ProxyLive::kApplied;
	}
	return ProxyUiBridgeRt::OverlayLive(which, value != 0, text, cap);
}
}  // namespace

namespace ProxyLive
{
int SinkAiUpdateTickMs(int value, const Vp64Opt::Options&, char* text, size_t cap)
{
	return ProxyPacing::LiveTick(value, text, cap) ? kApplied : kRefused;
}

// Options 2 and 4 are decided together (option 4 needs 2): each sink hands both values in force; the second of a revision
// that changed both finds them taken ("already run with").
int SinkAiSkipVisualDrain(int value, const Vp64Opt::Options& inForce, char* text, size_t cap)
{
	return ProxyPacing::LiveSkip(value, inForce.AiDrainUnordered(), text, cap) ? kApplied : kRefused;
}

int SinkAiDrainUnordered(int value, const Vp64Opt::Options& inForce, char* text, size_t cap)
{
	return ProxyPacing::LiveSkip(inForce.AiSkipVisualDrain(), value, text, cap) ? kApplied : kRefused;
}

int SinkEndTurnQuickTick(int value, const Vp64Opt::Options&, char* text, size_t cap)
{
	return ProxyPacing::LiveEndTurn(value != 0, text, cap) ? kApplied : kRefused;  // ticket 5645
}

int SinkPlotYieldsOneCrossing(int value, const Vp64Opt::Options&, char* text, size_t cap)
{
	return ProxyLiveEntry::LuaSweep(value != 0 ? 1 : 0, text, cap);
}

int SinkMaxFrameRate(int value, const Vp64Opt::Options&, char* text, size_t cap)
{
	return ProxyShell::CompositeLive("max_fps", value, text, cap) ? kApplied : kRefused;
}

int SinkModelCaptureStaging(int value, const Vp64Opt::Options&, char* text, size_t cap)
{
	return ProxyShell::CompositeLive("model_capture_staging", value != 0 ? 1 : 0, text, cap) ? kApplied : kRefused;
}

int SinkFixSmoothWheel(int value, const Vp64Opt::Options&, char* text, size_t cap)
{
	return ProxyWheel::SetLive(value != 0, text, cap) ? kApplied : kRefused;
}

// The war list belongs to the music's thread: handed over; its next poll logs the "applied" line (proxy_music_state.h).
int SinkWarSongsOnly(int value, const Vp64Opt::Options&, char* text, size_t cap)
{
	ProxyMusicState::SetWarSongsLive(value != 0);
	_snprintf_s(text, cap, _TRUNCATE, "to the music's thread: its next GetAtWarCount poll (about once a second in a game) "
	            "%s and logs the applied line", value ? "arms the extra and filters the current war list"
	                                                  : "disarms the extra and puts this session's dropped songs back");
	return kHanded;
}

// Ticket 5924: the music's two others, handed over the same way.
int SinkLeaderWarThemeAtWar(int value, const Vp64Opt::Options&, char* text, size_t cap)
{
	ProxyMusicState::SetLeaderThemeLive(value != 0);
	_snprintf_s(text, cap, _TRUNCATE, "to the music's thread: its next GetAtWarCount poll (about once a second in a game) "
	            "%s the extra and logs the applied line", value ? "arms" : "disarms");
	return kHanded;
}

int SinkFixMusicKeptSound(int value, const Vp64Opt::Options&, char* text, size_t cap)
{
	ProxyMusicState::SetKeptSoundLive(value != 0);
	_snprintf_s(text, cap, _TRUNCATE, "to the music's thread: its next GetAtWarCount poll (about once a second in a game) "
	            "%s the fix and logs the applied line", value ? "arms" : "disarms");
	return kHanded;
}

// The cap is read at each GetMoveRate answer: from the next walk (a walk already timed keeps its time, as at a start).
int SinkExperimentBriefMovement(int value, const Vp64Opt::Options&, char* text, size_t cap)
{
	ProxyBriefMovement::Configure(value != 0);
	_snprintf_s(text, cap, _TRUNCATE, "%s from the next walk's GetMoveRate answer",
	            value ? "every walk at most 0.5 s, air units at the game's rate" : "every walk at the game's rate");
	return kApplied;
}

int SinkFixMinimapUnexplored(int value, const Vp64Opt::Options&, char* text, size_t cap)
{
	return ProxyMinimapFog::SetLive(value != 0, text, cap) ? kApplied : kRefused;
}

int SinkServerMinimap(int value, const Vp64Opt::Options&, char* text, size_t cap)
{
	return Overlay(ProxyUiBridgeRt::kOverlayMinimap, value, text, cap);
}

int SinkServerPath(int value, const Vp64Opt::Options&, char* text, size_t cap)
{
	return Overlay(ProxyUiBridgeRt::kOverlayPath, value, text, cap);
}

int SinkServerArc(int value, const Vp64Opt::Options&, char* text, size_t cap)
{
	return Overlay(ProxyUiBridgeRt::kOverlayArc, value, text, cap);
}

// Ticket 5732: before a game is started or loaded, on the EXE's main thread (proxy_live_apply.h kLoadOptions).
int SinkServerFarmFields(int value, const Vp64Opt::Options&, char* text, size_t cap)
{
	return ProxyShell::FarmBeforeLoad(value != 0, text, cap) ? kApplied : kRefused;
}

// Ticket 5730: the proxy's two parts of ServerUnits = 1 (proxy_shell.cpp UnitLines and OnBoot): the Lua bridge's position
// listeners and the farm guard's tread filter, which reads its key from the environment every second. The server draws from
// the frame the composite drops the EXE's units in (srv_units_mode.h UnitHandOver); these two need not be exact to a frame.
// The listeners stay on after a switch off: they cost little and a switch back on finds them.
int SinkServerUnits(int value, const Vp64Opt::Options&, char* text, size_t cap)
{
	char why[200];
	if (!ProxyShellOverlay::CanHandOver(why, sizeof(why)))
	{
		_snprintf_s(text, cap, _TRUNCATE, "nothing changes: %s: the game draws its units, as after a start with this value", why);
		return kApplied;
	}
	if (value != 0)
	{
		ProxyUiBridgeRt::RequestUnitPositions();
		ProxyUiBridgeRt::WatchUnitsRefused();   // ticket 5731: the server may take the switch back while it opens
	}
	const bool tread = ProxyShell::SetTreadFilter(value != 0);
	_snprintf_s(text, cap, _TRUNCATE, "%s%s", value != 0 ? "the position listeners are on; the game draws its units until the server is ready"
	            : RefusedInProcess(Vp64Opt::kServerUnits, NULL, NULL, NULL) ? "the game draws its units: the server had refused them"
	                                                    : "the server hands the units back to the game at a moment without a fight",
	            tread ? "" : "; LOUD: the tread filter's key could not be set: the landships' tread effect stays as it was");
	return kApplied;
}

// Ticket 5731: nothing to switch here. Route S follows the server's trigger section (proxy_route_s.h): the server closes it
// at a moment without a fight (off), or opens a new one that asks again (on). Once route S is off for the process
// (NO ANSWER, a watchdog, a refused part) no question turns it on again, so the line says that.
int SinkServerCombat(int value, const Vp64Opt::Options& inForce, char* text, size_t cap)
{
	char why[200];
	const ProxyRouteS::State st = ProxyRouteS::CurrentState();
	if (!ProxyShellOverlay::CanHandOver(why, sizeof(why)))
		_snprintf_s(text, cap, _TRUNCATE, "nothing changes: %s: the game plays its fights, as after a start with this value", why);
	else if (inForce.ServerUnits() == 0)
		_snprintf_s(text, cap, _TRUNCATE, "nothing changes while ServerUnits = 0: the game plays the fights of the units it draws");
	else if (value != 0 && (st == ProxyRouteS::kDisarmed || st == ProxyRouteS::kNotArmed))
		_snprintf_s(text, cap, _TRUNCATE, "LOUD: the server's fights were turned off earlier in this session (route S: a line above "
		            "says why): switching them on does nothing before the next start of the game");
	else
		_snprintf_s(text, cap, _TRUNCATE, "%s", value != 0 ? "the server asks for the fights and takes them at a moment without a fight"
		                                                   : "the server gives the fights back to the game at a moment without a fight");
	return kApplied;
}

int SinkWindowTitlePrefix(const char* value, char* text, size_t cap)
{
	std::string t;
	const int r = ProxyPack::SetTitlePrefixLive(value ? value : "", KeeperLog, &t);
	_snprintf_s(text, cap, _TRUNCATE, "%s", t.c_str());
	return r == 2 ? kHanded : r == 1 ? kApplied : kRefused;
}

int NetworkGame() { return ProxyPacing::LiveNetworkGame(); }

// Ticket 5834: from the proxy's memory alone. Asked for the ids of kGivenUpOptions only.
WhyNot GivenUpNow(Vp64Opt::Id id)
{
	switch (id)   // ticket 5936: the four that do not need the server's picture
	{
	case Vp64Opt::kFixSmoothWheel:
		return ProxyWheel::RefusedAtStart() ? kWhyCannotRun : kInEffect;
	case Vp64Opt::kFixMinimapUnexplored:
		return ProxyMinimapFog::CurrentState() == ProxyMinimapFog::kRefused ? kWhyCannotRun : kInEffect;
	case Vp64Opt::kWarSongsOnly:
		return ProxyMusicState::WarSongsGivenUp() ? kWhyCannotRun : kInEffect;
	case Vp64Opt::kPlotYieldsOneCrossing:
		return ProxyLiveEntry::LuaSweepGivenUp() ? kWhySweep : kInEffect;
	default:
		break;
	}
	char noPicture[200];
	if (!ProxyShellOverlay::CanHandOver(noPicture, sizeof(noPicture))) return kWhyNoPicture;
	switch (id)
	{
	case Vp64Opt::kServerMinimap:
		return ProxyMinimapFog::ReaderState() == ProxyMinimapFog::kRefused ? kWhyMinimap : kInEffect;
	case Vp64Opt::kQuickCombatAnimations:
	case Vp64Opt::kAirAnimationMaxSeconds:
	case Vp64Opt::kFixHitlessCityStrike:
	case Vp64Opt::kAircraftDamageSmoke:
		return ProxyRouteS::GivenUp() != ProxyRouteS::kNotGivenUp ? kWhyFightOption : kInEffect;
	case Vp64Opt::kServerCombat:
		switch (ProxyRouteS::GivenUp())
		{
		case ProxyRouteS::kNotGivenUp: return kInEffect;
		case ProxyRouteS::kGivenPartRefused: return kWhyFightPart;
		case ProxyRouteS::kGivenNoAnswer: return kWhyFightNoAnswer;
		case ProxyRouteS::kGivenNotTaken: return kWhyFightServer;
		case ProxyRouteS::kGivenFightsLost: return kWhyFightsLost;
		default: return kWhyFightPartStopped;
		}
	case Vp64Opt::kServerPath:
		return ProxyUiBridgeRt::OverlayNotInEffect(ProxyUiBridgeRt::kOverlayPath) ? kWhyOverlay : kInEffect;
	case Vp64Opt::kServerArc:
		return ProxyUiBridgeRt::OverlayNotInEffect(ProxyUiBridgeRt::kOverlayArc) ? kWhyOverlay : kInEffect;
	default:
		return kInEffect;
	}
}
}  // namespace ProxyLive
