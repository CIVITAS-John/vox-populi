// srv_live_apply.h - the DLL thread's apply step of a live options change (ticket 5670 part S, D426 step 5;
// research/06-tooling-and-workflows/live-options.md 5.1 and 5.3). Hand-written.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// SrvLiveOptions::AtDllSafePoint (srv_options.cpp) takes a new revision on the DLL's thread before ICvGame1::Update and
// hands it here. This step compares the values the DLL-side consumers act on now with the revision's and calls only the
// consumers whose value changed, each of which brings its feature to the state a fresh start with the new value would
// have at this point and logs one line:
//   options: live: [Section] Key = v applied: <what it did> (ticket 5670)
// or a LOUD line when it cannot. The consumers (live-options.md 2.3):
//   [Performance] HiddenEmbarks        the DLL export VP64HiddenEmbarkControl called again (srv_hidden_embark.cpp)
//   [Extras] DeferAIDiplomacy          its state Extra() (with EnableGameplayChanges): VP64DeferAIDiplomacyControl
//                                      called again (srv_defer_ai_diplomacy.cpp) at the first safe point of the next
//                                      game turn (a game can start only at a turn's start: every AI turn of a turn sees
//                                      one value)
//   [Performance] GameEventsOneCrossing  the raise path of remote/srv_remote_lua.cpp, switched only while no args object
//                                      lives (between raises); else retried at the next safe point
//   [Extras] RoadConnectionAnyOwner    its state Extra() (with EnableVisualAdditions): the value the feed asks, and
//                                      every plot's connection bit taken again from the DLL (remote/srv_remote_feed.cpp)
// Network game (live-options.md 5.1): a consumer whose option is not kMpPictureOnly is not applied while a network game
// runs: one LOUD line, and it is applied at the first safe point outside a network game (the next start). A consumer
// that asks to be retried (GameEventsOneCrossing with an args object alive) is called again at the next safe point.
// The file is DLL-free (testable offline: server/tests/live_apply); the DLL-facing half is srv_live_apply_dll.cpp.
#pragma once
#include "vp64_options.h"
#include <string>
#include <vector>

class ICvGameContext1;

namespace SrvLiveApply
{
enum Consumer
{
	kHiddenEmbarks = 0,
	kDeferAIDiplomacy,
	kGameEventsOneCrossing,
	kRoadConnectionAnyOwner,
	kConsumers
};

// The option whose key the log names and whose Def::multiplayer decides the network hold.
Vp64Opt::Id OptionOf(Consumer c);
// The value the consumer acts on, from a set of values: HiddenEmbarks and GameEventsOneCrossing their own value (0/1);
// DeferAIDiplomacy and RoadConnectionAnyOwner their Extra() state (1 in effect, 0 not).
int ValueOf(Consumer c, const Vp64Opt::Options& o);

enum Result
{
	kApplied = 0,   // the feature now acts on the new value
	kCannot = 1,    // it never can in this process (the DLL lacks the export ...): LOUD, not tried again
	kRetry = 2      // not now (GameEventsOneCrossing between raises): tried again at the next safe point (LOUD once)
};
// True for a consumer applied only at the first safe point of a game turn after the one its change was seen in
// (DeferAIDiplomacy); with the turn not known (-1) it is applied at once.
bool AtNextTurn(Consumer c);

struct Step
{
	Consumer consumer;
	int value;   // the value to apply
	bool hold;   // a network game runs and the option is not picture-only
};
// Pure: the consumers whose value differs between `applied` (the value each acts on now, ValueOf's form) and `wanted`,
// in Consumer order. network: 1 a network game runs, 0 not, -1 not known (the safe side: as 1).
std::vector<Step> Choose(const int applied[kConsumers], const Vp64Opt::Options& wanted, int network);
// True when the option of c must be held in a network game (its Def::multiplayer is not kMpPictureOnly).
bool HeldInNetworkGame(Consumer c);

// What the dispatcher calls. Production: srv_live_apply_dll.cpp's ProductionHooks(); tests: fakes (SetHooksForTest).
struct Hooks
{
	int (*network)(ICvGameContext1* ctx);   // 1 network game, 0 not (single player, hot seat), -1 not known
	// Brings consumer c to `value` (the values in force `o` for its lines); *what = the line's text after "applied: " or
	// the reason for kCannot / kRetry
	// turn: the game turn of this safe point (-1 not known)
	Result (*apply)(Consumer c, int value, const Vp64Opt::Options& o, int turn, ICvGameContext1* ctx, std::string* what);
};
const Hooks& ProductionHooks();   // srv_live_apply_dll.cpp (a test defines its own)
void SetHooksForTest(const Hooks* h);   // NULL: the production hooks
// The network hold at the message (lead-5670's form, live-options.md 5.1; srv_options.cpp OnMessage): in `dec`, a decoded
// revision, every option (text options too) whose multiplayer field is not kMpPictureOnly and whose value differs from
// `base` (the newest revision before it) gets base's value and from-the-file mark back, so neither the DLL's side nor the
// renderer sees the change. names: "[S] K a -> b, ..." of the held ones (snprintf rules). Returns how many were held. Pure.
int HoldNetworkChanges(const Vp64Opt::Options& base, Vp64Opt::Options* dec, char* names, size_t cap);
// Tests: back to the state at process start (the next SrvLiveApplyDll takes its `before` as the values applied).
void ResetForTest();
// The value consumer c acts on now (-1 before the first SrvLiveApplyDll). DLL thread.
int AppliedValue(Consumer c);
}  // namespace SrvLiveApply

// The DLL's thread, right after AtDllSafePoint took revision `revision` (`before` its values before, `after` the values in
// force now) or, with nothing new, when SrvLiveApplyPending() says a held or retried consumer waits (before == after).
// ctx: the DLL's game context (NULL: not known; then every must-match consumer is held).
void SrvLiveApplyDll(const Vp64Opt::Options& before, const Vp64Opt::Options& after, int revision, int turn,
                     ICvGameContext1* ctx);
// A consumer waits (a network hold or a retry): the safe point calls SrvLiveApplyDll again. One load; any thread.
bool SrvLiveApplyPending();

// The consumers' entry points kept in their own files (srv_live_apply_dll.cpp calls them; srv_live_apply.h is their
// one declaration):
namespace SrvRemoteLua
{
int OneCrossingLive(int value, std::string* what);   // remote/srv_remote_lua.cpp: 0 applied, 1 cannot, 2 retry
}
void SrvSetRoadConnectionAnyOwner(bool on);           // srv_options.cpp: the value SrvRoadConnectionAnyOwner() answers
