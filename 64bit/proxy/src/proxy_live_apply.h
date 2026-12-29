// proxy_live_apply.h - the proxy's apply step of a live options change (ticket 5670, part P; D426 step 5). Hand-written.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Ticket 5668 built the one path of a live change: LiveOptionsPoll (proxy_options.cpp) reads VP64Options.ini once a second
// on the thread that calls ICvGame1::Update and makes a new revision of the values in force when one changed. This file is
// the proxy's ONE apply step (research/06-tooling-and-workflows/live-options.md 5.1, 5.2): right after a revision is made,
// on that thread and outside the live lock, ProxyLiveApply compares the values each proxy feature runs with against the
// new revision and calls only the changed options' consumers, each through an entry point that is safe for the thread its
// feature runs on (the sinks below). The rule for every option (the ticket's acceptance): after the change the feature's
// state is the one a fresh start with that value would have reached at that point.
//
// The options it applies (the proxy's group A; section 2.3): [Performance] AiUpdateTickMs, AiSkipVisualDrain,
// AiDrainUnordered, PlotYieldsOneCrossing, MaxFrameRate, ModelCaptureStaging, EndTurnQuickTick; [Extras] FixSmoothWheel, WarSongsOnly,
// LeaderWarThemeAtWar, FixMusicKeptSound, ExperimentBriefMovement, FixMinimapUnexplored; [Shell] WindowTitlePrefix.
// An extra is applied by its effective value (Vp64Opt::Extra: its category switch, its own line and the extra it needs), so a
// change of EnableBugfixes or EnableVisualAdditions is a change of each of its members here. [Renderer] WhiteFogMask is not applied live (5.2 says why).
//
// Lines in vpproxy.log, one per option and revision (5.1):
//   options: live: [S] K = v applied: <what the feature did> (ticket 5670)
//   options: live: [S] K = v handed over: <to which thread; that thread logs its own "applied" line> (ticket 5670)
//   options: LOUD: live: [S] K = v NOT applied: <why>; the feature keeps <old> until the next start of the game (ticket 5670)
//   options: LOUD: live: [S] K = v held: <a network game runs>; the feature keeps <old> ... (ticket 5670)
// Network game (5.1, the design note's 4.4): an option whose Def::multiplayer is not kMpPictureOnly is held while a network
// or hot seat game runs (the DLL's CvPreGame, asked once per apply that needs it; an unanswered question counts as a
// network game, the safe side). A held option keeps the value its feature runs with; it is tried again at the next
// revision made outside such a game, else it takes effect at the next start (the file stays the source of truth).
// A value a feature refused is not tried again until the file gives another value.
//
// Toolchain: clang-cl -m32 with VC9 headers (the proxy's), C++03. The offline test (proxy/tests/options_boot) links this
// file with its own sinks; the product's sinks are proxy_live_sinks.cpp.
#pragma once
#include <stddef.h>
#include <string>   // ticket 5731
#include "vp64_options.h"

// The apply step: from LiveOptionsPollAt (proxy_options.cpp) after LiveOptionsPoll made revision `revision` from `before`
// (the revision in force until now) to `after`. The thread that calls ICvGame1::Update; never under the live lock.
void ProxyLiveApply(const Vp64Opt::Options& before, const Vp64Opt::Options& after, unsigned revision);

namespace ProxyLive
{
enum Result
{
	kRefused = 0,  // the feature could not take the value (text: why); it keeps the one it runs with
	kApplied = 1,  // the feature runs with the value from now on (text: what it did)
	kHanded = 2    // handed to the thread the feature runs on, which logs its own "applied" line (text: to whom)
};

// The whole-number options this step applies, in the order it applies them (the pacing options first: option 4 needs 2).
const Vp64Opt::Id kOptions[] = {Vp64Opt::kAiUpdateTickMs,      Vp64Opt::kAiSkipVisualDrain,   Vp64Opt::kAiDrainUnordered,
                                Vp64Opt::kPlotYieldsOneCrossing, Vp64Opt::kMaxFrameRate,       Vp64Opt::kModelCaptureStaging,
                                Vp64Opt::kFixSmoothWheel,      Vp64Opt::kWarSongsOnly,        Vp64Opt::kExperimentBriefMovement,
                                Vp64Opt::kFixMinimapUnexplored,
                                // ticket 5729 (group C: who draws it, the EXE or the server)
                                Vp64Opt::kServerMinimap,       Vp64Opt::kServerPath,          Vp64Opt::kServerArc,
                                Vp64Opt::kServerUnits,         // ticket 5730
                                Vp64Opt::kServerCombat,        // ticket 5731: after the units, whose fights they are
                                Vp64Opt::kLeaderWarThemeAtWar, Vp64Opt::kFixMusicKeptSound,   // ticket 5924
                                Vp64Opt::kEndTurnQuickTick};   // ticket 5645: after AiUpdateTickMs, which it needs
const int kOptionCount = sizeof(kOptions) / sizeof(kOptions[0]);

// The value a feature runs with for option id: Extra(o, id).value for an extra, the line's value otherwise.
int EffectiveValue(const Vp64Opt::Options& o, Vp64Opt::Id id);
// True when an option of this multiplayer field is held while a network game runs (everything but kMpPictureOnly).
bool HeldInNetworkGame(unsigned char multiplayer);

// ---- the sinks: one per option. Defined by proxy_live_sinks.cpp in the product (each calls its feature's live entry
// point), by the offline test otherwise. Called on the apply's thread. value = the option's effective value; inForce =
// the values the proxy's features run with from now on (a held or refused option keeps its old value there: the pacing
// sinks read the companion options from it). text (cap bytes): one clause, what was done or why not. Returns a Result.
int SinkAiUpdateTickMs(int value, const Vp64Opt::Options& inForce, char* text, size_t cap);
int SinkAiSkipVisualDrain(int value, const Vp64Opt::Options& inForce, char* text, size_t cap);
int SinkAiDrainUnordered(int value, const Vp64Opt::Options& inForce, char* text, size_t cap);
int SinkPlotYieldsOneCrossing(int value, const Vp64Opt::Options& inForce, char* text, size_t cap);
int SinkMaxFrameRate(int value, const Vp64Opt::Options& inForce, char* text, size_t cap);
int SinkModelCaptureStaging(int value, const Vp64Opt::Options& inForce, char* text, size_t cap);
int SinkFixSmoothWheel(int value, const Vp64Opt::Options& inForce, char* text, size_t cap);
int SinkWarSongsOnly(int value, const Vp64Opt::Options& inForce, char* text, size_t cap);
int SinkExperimentBriefMovement(int value, const Vp64Opt::Options& inForce, char* text, size_t cap);
int SinkFixMinimapUnexplored(int value, const Vp64Opt::Options& inForce, char* text, size_t cap);
int SinkServerMinimap(int value, const Vp64Opt::Options& inForce, char* text, size_t cap);   // ticket 5729
int SinkServerPath(int value, const Vp64Opt::Options& inForce, char* text, size_t cap);      // ticket 5729
int SinkServerArc(int value, const Vp64Opt::Options& inForce, char* text, size_t cap);       // ticket 5729
int SinkServerUnits(int value, const Vp64Opt::Options& inForce, char* text, size_t cap);     // ticket 5730
int SinkServerCombat(int value, const Vp64Opt::Options& inForce, char* text, size_t cap);    // ticket 5731
int SinkLeaderWarThemeAtWar(int value, const Vp64Opt::Options& inForce, char* text, size_t cap);   // ticket 5924
int SinkFixMusicKeptSound(int value, const Vp64Opt::Options& inForce, char* text, size_t cap);     // ticket 5924
int SinkEndTurnQuickTick(int value, const Vp64Opt::Options& inForce, char* text, size_t cap);      // ticket 5645
int SinkWindowTitlePrefix(const char* value, char* text, size_t cap);
// The network question: 1 = a network or hot seat game runs, 0 = neither, -1 = it could not be asked (held: the safe side).
int NetworkGame();

// A new boot of the options (OptionsBoot -> LiveStop): forgets the values the features ran with; the next apply takes the
// revision before it (the new boot's) as them.
void Restart();

// ---- ticket 5732: the options taken before the next game is started or loaded (live-options.md 6.5) ------------------
// An option whose two sides (the EXE and the server) cannot change over in a running game keeps the value the running game
// was loaded with, and takes the file's value in the step before ICvGame1::Init or ::Read is forwarded
// (proxy_options.cpp LiveOptionsBeforeLoad). ProxyLiveApply never touches these. Other options of the table's group "from
// the next load" are not listed: their features take the value by themselves.
// Each must be picture only in a network game: this step asks no network question, and the server's hold
// (SrvLiveOptions::OnMessage) would keep the old value on its side alone.
const Vp64Opt::Id kLoadOptions[] = {Vp64Opt::kServerFarmFields};
const int kLoadOptionCount = sizeof(kLoadOptions) / sizeof(kLoadOptions[0]);
// The sinks of kLoadOptions: the EXE's side of the option, switched before the game is loaded. Called on the EXE's main
// thread; also with the old value, to put it back when the server could not be told. kApplied or kRefused.
int SinkServerFarmFields(int value, const Vp64Opt::Options& inForce, char* text, size_t cap);
// For the options menu. True when the option is one of kLoadOptions. Then *running is the value the running game has; the
// file's value (LiveOptionsValues) is the chosen one, and where they differ it counts from the next game started or
// loaded. Any thread.
bool RunningGameValue(Vp64Opt::Id id, int* running);

// ---- ticket 5731: a live value the server refused (live-options.md 6.6; today [Renderer] ServerUnits = 1) -------------
// The server takes a switch on back when its opening fails before it has drawn a unit; the game goes on as it was. The proxy
// (proxy_ui_bridge_rt.cpp) then calls Refuse once, on a thread of its own.
// For the options menu. True once a live value of id was refused in this process; the entry stays until the process ends and
// the same value is refused again with the same sentence. *value: the refused value. *why: one sentence for the player.
// *report: the name of the report's folder under <Documents>\...\VP64\reports, "" when none was written. Any thread; each
// pointer may be NULL.
bool RefusedInProcess(Vp64Opt::Id id, int* value, std::string* why, std::string* report);
// Keeps the entry, says it LOUD, and only then writes the option's line back (LiveOptionsSet: a revision of its own, which the
// menu sees; a file that gives 0 already is not written and makes none). Any thread, not under the live lock.
void Refuse(Vp64Opt::Id id, int value, const std::string& why, const std::string& report);

// ---- ticket 5834: on in the options file, but not in effect (live-options.md 4.2 `ineffect`, 4.7) ----------------------
// For the options menu: true when the game does not use the value that `now` (LiveOptionsValues) gives for the option, because
//   - the feature could not take it in the running game (the LOUD "NOT applied" line; kept here until the file gives another
//     value or the process ends), or
//   - the value waits, because options like this one do not change during a network or hot seat game (the "held" line; ticket
//     5936; kept until the option's next change made outside one, or the process ends), or
//   - the function was given up earlier in this process, or this start cannot run it (ticket 5936): the sources below, each
//     asked anew, so the answer ends with the state.
// False for the value that RefusedInProcess names (the menu says that one by itself). Nothing is asked of the server, written
// or logged. The EXE's main thread; a plain answer without objects, so that a Lua C function may ask.
enum Ends
{
	kEndsAtStart = 1,  // not before the next start of the game
	kEndsItself = 2    // it can end at any moment, without a change of the file
};
struct Ineffect
{
	int running;      // the value whose behaviour the game has now
	Ends ends;
	const char* why;  // one sentence for the player; constant text
};
bool NotInEffect(Vp64Opt::Id id, const Vp64Opt::Options& now, Ineffect* out);
// The same for a text option (ticket 5936; today [Shell] WindowTitlePrefix after a refusal). running (cap bytes, at least
// Vp64Opt::kMaxTextBytes + 1): the text in use; out->running is 0.
bool TextNotInEffect(Vp64Opt::TextId id, const Vp64Opt::Options& now, char* running, size_t cap, Ineffect* out);
// A number that is another one when an answer of the two may have changed without a new revision. Cheap: once per frame.
unsigned NotInEffectMark();

// The causes, each with its one sentence (proxy_live_apply.cpp kWhyNot).
enum WhyNot
{
	kInEffect = 0,
	kWhyNotTakenLive,      // a feature refused the value in the running game
	// ticket 5936
	kWhyHeld,              // the value waits: a network or hot seat game ran when it was changed
	kWhyNoPicture,         // the options of the server's picture: this start cannot show it
	kWhyMinimap,           // ServerMinimap: the explored area cannot be read
	kWhyCannotRun,         // FixSmoothWheel, FixMinimapUnexplored, WarSongsOnly: a check failed at the start or since
	kWhySweep,             // PlotYieldsOneCrossing: a sweep failed
	kWhyFightOption,       // the options of the patch's fights: ServerCombat has one of the five causes below
	kWhyFightPart,         // ServerCombat: ProxyRouteS::GiveUp, in its order
	kWhyFightNoAnswer,
	kWhyFightServer,
	kWhyFightsLost,
	kWhyFightPartStopped,
	kWhyOverlay,           // ServerPath, ServerArc: the server cannot draw it now
	kWhyNotCount
};
// The options whose function can be given up after it was switched on, and the source: why it does not run now although it is
// on, else kInEffect. Defined by proxy_live_sinks.cpp in the product, by an offline test otherwise.
const Vp64Opt::Id kGivenUpOptions[] = {
    // ticket 5936: not of the server's picture
    Vp64Opt::kFixSmoothWheel, Vp64Opt::kFixMinimapUnexplored, Vp64Opt::kWarSongsOnly, Vp64Opt::kPlotYieldsOneCrossing,
    // of the server's picture: every option that does nothing without it (GivenUpNow asks that first for each of them)
    Vp64Opt::kServerCombat, Vp64Opt::kServerPath, Vp64Opt::kServerArc,
    Vp64Opt::kServerRenderer, Vp64Opt::kBakedTileCameraRadius, Vp64Opt::kServerUnits, Vp64Opt::kServerFarmFields,
    Vp64Opt::kServerMinimap, Vp64Opt::kServerCities, Vp64Opt::kServerLandmarks, Vp64Opt::kModelStore,
    Vp64Opt::kTerrainFactor2Grid, Vp64Opt::kRenderFrameJobs,
    Vp64Opt::kFixUnknownWonderBase, Vp64Opt::kFixUnitPlacement, Vp64Opt::kFixAirBases, Vp64Opt::kFixPillageAtOnce,
    Vp64Opt::kFixFieldsOverRoads, Vp64Opt::kFixHitlessCityStrike,
    Vp64Opt::kVisibleAreaOutline, Vp64Opt::kGarrisonVisible, Vp64Opt::kPerimeterGarrisons, Vp64Opt::kShipsMoored,
    Vp64Opt::kAirInterceptPatrol, Vp64Opt::kAirRebaseFlight, Vp64Opt::kAircraftDamageSmoke, Vp64Opt::kWonderPlacement,
    Vp64Opt::kQuickCombatAnimations, Vp64Opt::kAirAnimationMaxSeconds,
    Vp64Opt::kRoadLayout, Vp64Opt::kRoadJunction, Vp64Opt::kRoadJitter, Vp64Opt::kRoadClearance,
    Vp64Opt::kRoadConnectionLook, Vp64Opt::kRailConnectionLook, Vp64Opt::kRoadConnectionAnyOwner};
WhyNot GivenUpNow(Vp64Opt::Id id);

// <run folder>/live-refused.txt, written by the server with the process id serverPid. False: not that server's, not an option
// of the table, or a line is missing.
bool ParseRefused(const std::string& text, unsigned long serverPid, Vp64Opt::Id* id, int* value, std::string* why,
                  std::string* detail);

}  // namespace ProxyLive

// Ticket 5732: the step before a game is started or loaded. now, revision: the newest values read from the file. For every
// option of kLoadOptions whose value differs from the running game's: its sink (the EXE's side), then one `post` for all of
// them, which tells the server that a load begins and that it is to take them at this load (the server takes none without
// it). Both sides change or neither: when a sink refuses or the post fails, the sinks already called get the old value back,
// one LOUD line names the option and the value both sides keep, and the next load tries again. Nothing differs: nothing is
// called or posted. The EXE's main thread, not under the live lock. Returns the number of options that changed.
typedef bool (*ProxyLiveLoadPost)(char* why, size_t cap);
int ProxyLiveBeforeLoad(const Vp64Opt::Options& now, unsigned revision, ProxyLiveLoadPost post, const char* trigger);

// A feature's live entry point whose file has no header of its own to carry it (the others are in the feature's header:
// proxy_pacing.h, proxy_wheel.h, proxy_music_state.h, proxy_minimap_fog.h, proxy_pack.h, proxy_shell.h).
namespace ProxyLiveEntry
{
// proxy_lua.cpp: [Performance] PlotYieldsOneCrossing (the sweep of ticket 5242). A ProxyLive::Result.
int LuaSweep(int on, char* text, size_t cap);
// Ticket 5936, for the options menu: a sweep failed in this process, so none is made until the next start. Reads one counter.
bool LuaSweepGivenUp();
}  // namespace ProxyLiveEntry

namespace ProxyLive
{
// ---- for the offline test --------------------------------------------------------------------------------------------
namespace Test
{
void Reset();               // forgets the values the features run with (the next apply takes `before` as them)
long Applies();             // ProxyLiveApply calls that found something to do
long Applied();             // sink results kApplied
long Handed();              // kHanded
long Refused();             // kRefused (logged)
long Held();                // options held by a network game (logged)
long NetworkAsked();        // NetworkGame() calls
int InForce(Vp64Opt::Id id);           // the effective value the step last handed to (or kept for) option id; -999 before
const char* TitleInForce();            // the same for WindowTitlePrefix ("" before)
}  // namespace Test
}  // namespace ProxyLive
