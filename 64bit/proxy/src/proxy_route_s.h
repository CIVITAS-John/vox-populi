// proxy_route_s.h - route S (D210) arms as one and falls back as one (ticket 4783, epic 0042; the MC's ruling #8543 on
// queue thread 0042). Hand-written. SPDX-License-Identifier: GPL-3.0-or-later
//
// The shell's three route S parts are the combat hold (proxy_combat_hold.h, 4773), the sound executor
// (proxy_sound_exec.h, 4723) and the effect player (proxy_effect_player.h, 4727). Each has its own checks and its own
// refusal. This module adds the rule over them: the three reach ONE common state before the first fight, decided once
// per EXE process (one proxy load), and the server takes route S only when that state is ARMED.
//
//   - The question: the server asks in its trigger section (vp_trigger.h R9: routeSAsk = its generation). On the first
//     question this module arms the sound executor and the effect player, waits until both readers are attached (at most
//     kAnswerMs of step time, 4730), then arms the hold and checks (does not write) the EXE's Combat bit (below). The hold comes last, so no hold
//     is ever taken while the OwnerEnd carrier (the sound executor) is not attached.
//   - Engaged only once taken (ticket 5238, fork #55; the reporter's analysis): ARMED is the shell's answer, not the
//     server's readiness. The server decides TAKEN (routeSTaken) only once its units renderer draws (SectionSink::pollRouteS
//     from UnitsHost::beginHead), seconds after its question on a load; a fight it gets before that is never started. So
//     the hold's take gate stays closed and the Combat bit as config.ini has it (stock fights) until the server's decision
//     for the generation asked is TAKEN_YES; then route S ENGAGES: the bit is cleared and the gate opened, in one frame.
//     A new generation (a load: the question asked again, or the section stopped) disengages: the gate closed, the bit
//     set back, a fight still held then released without the watchdog (no disarm); the next TAKEN_YES engages again.
//   - The answer: ARMED when all three answered armed; NOT_ARMED when any refused or did not answer in time, and then
//     NONE is armed (each part is disarmed again, the Combat bit is left or set back as config.ini has it). The answer is
//     published in the reader block for every generation the server asks (R9) and logged in ONE line that names each
//     part's answer and the build.
//   - Disarmed as one: the hold's watchdog (22 s from the server's start of a fight, on the clocks of proxy_fight_bounds.h since 5798; its outer bound from the take, or the
//     stalled-queue bound; but see the next point), a part that stops answering (no longer attached or active: a fault), or the server's NOT TAKEN (no answer at its first
//     fight) disarms all three for the rest of the EXE process: every held fight is released at once, the Combat bit is
//     set back, the answer turns DISARMED (the server then sends no record). One LOUD line names the cause and the
//     fights' event ids.
//   - One lost fight is not the session (ticket 5783; before it every drop by a bound disarmed: "a player never waits 22 s
//     twice"). A drop by the started or the outer bound lets only that fight go: one LOUD line, no report, no box, the
//     server's combat goes on. The next such drop disarms as one, with the report, unless BOTH a held fight was played to its
//     end since the last one let go AND kLossWindowMs of running time have passed since. So a server whose combat is broken is
//     disarmed at its second fight, however late that comes, and a player waits for a lost fight at most twice in any
//     kLossWindowMs. Two fights lost in one frame are two losses: disarmed. The stalled-queue bound (the server's whole queue
//     stands still) and every other cause disarm at once, as before. Running time = the gaps between two steps, each at most
//     kRunStepMs (a standstill of the main thread does not count, as for the hold's bounds, 5778); kept over a load.
//     The server is told which fight was let go (ticket 5794, vp_trigger.h R10): it ends that fight at once and draws its units
//     as the game has them. A late start or end of the lost fight names no hold, so it cannot end or disturb a later one, also
//     when the server never hears of it (an older one: it plays the fight to its own end). A disarm tells nothing.
//   - D118: a refusal, a missed answer or a disarm on a supported build (VpExeBuildProductReady) is a fault: the D118
//     report (stage "route-s", non-fatal, the helper's popup) is written ONCE per EXE process, never per fight. The
//     parts' own reports are routed here (their reasons go into it). On a build the patch does not support the line is
//     LOUD and no report is written (the patch's own unknown-build path reports that build).
//   - The Combat bit (the session keys of 4783): config.ini keeps Combat and Projectile ON (0368, D147: no product
//     default changes), so a session that is not armed plays every fight the stock way (the EXE's simulation, its own
//     timing, sounds and particles). ENGAGED (was ARMED before 5238) clears the Combat bit 0x800 of the app's DisableSystems mask
//     ([cam_app] + 0x940, the build table's cam_app); the EXE's simulation tests that bit at the start of each fight
//     (research/05-graphics-composition/combat-choreography.md 4.1 [C]), so from then on every visualised fight runs as
//     with Combat off (no simulation, no EXE combat sound or particle; the hold keeps its records until the server's
//     OwnerEnd). Disarm sets the bit back only when this module cleared it. When config.ini already has Combat off the
//     bit is left as it is (and NOT_ARMED then means fights as with Combat off, named in the line). Projectile 0x2000
//     is not written: the projectiles of a fight are launched by the simulation (effects-server.md 1.1).
//
// The product switch: [Renderer] ServerCombat (options id 28, default 1; MC #8627). With 0 the proxy writes no
// render_units_triggers=1 (proxy_shell.cpp UnitLines), the server never asks and this module stays idle: stock fights,
// one start-log line, no report. That is also the ruling's live forced refusal.
// TEST ONLY, compiled out of every product build (MC #8639): with /DVP64_ROUTE_S_TEST_REFUSE_BUILD (no builder of the
// repository defines it) VP64_TEST_ROUTE_S_REFUSE=hold|sound|effect makes that ONE part's arm answer "refused". The
// offline test makes each part refuse through its stand-ins instead.
//
// Parts: the core (Configure, Ask, Step, ServerDecision, HoldWatchdog, PartReport) works on a Parts of plain function
// pointers and is tested offline with the three real cores (proxy/tests/route_s/); the glue (Init, FrameHook, the
// section, the Combat bit through the build table, the report) is the only part that needs the proxy runtime.
//
// Toolchain: clang-cl -m32 with VC9 headers (the proxy's), C++03, no STL in the core.
#pragma once
#include <windows.h>
#include <stddef.h>
#include <stdint.h>

namespace ProxyRouteS
{
enum Part
{
	kHold = 0,
	kSound = 1,
	kEffect = 2,
	kPartCount = 3
};

enum State
{
	kIdle = 0,      // no question yet (the server has no trigger stream, or has not asked)
	kArming = 1,    // the sound executor and the effect player armed; waiting for both to attach
	kArmed = 2,     // all three armed and attached, the Combat bit cleared (or already off)
	kNotArmed = 3,  // a part refused or did not answer in time: none armed for this EXE process
	kDisarmed = 4   // was armed; disarmed as one for the rest of this EXE process
};

// The answer window (ticket 4730): the two readers attach at the frame after their arm, so the window counts STEP time,
// not wall time: each gap between two arming steps counts at most kStepGapMs. A load stall (the main thread blocked for
// seconds, no frame; W24's huge turn-350 save: 7.7 s between the question and the next frame) then uses up at most
// kStepGapMs of the window, and a part that never answers while frames run falls back after kAnswerMs of frames as
// before (at least kAnswerMs / kStepGapMs = 20 steps). The ARMED line and every NO ANSWER line name each part's answer
// time (wall and step time after the question) and the longest gap between steps.
const DWORD kAnswerMs = 5000;
const DWORD kStepGapMs = 250;   // a gap above this is a stall, not a frame: it counts as kStepGapMs
const int kMaxIds = 8;          // event ids named in the watchdog's line
// Ticket 5783, the rule for a lost fight (route-s-outer-bound.md 11.2 has the reasons in full):
// the first kLossesFirst losses of an EXE process are let go without a condition: the faults seen lost ONE fight and the next
// ones would have played, while a server that is broken shows it at its very next fight, 22 s later;
const long kLossesFirst = 1;
// a later one is let go only when at least kLossPlayedMin held fight was played to its end since the last loss (a server whose
// combat is broken plays none, however much time passes);
const long kLossPlayedMin = 1;
// ... and this much running time has passed since: a fault that comes back does so in a later burst of fights, within a few
// turns (late turns of big maps take some minutes), while the single losses seen so far were hours apart.
const DWORD kLossWindowMs = 10 * 60 * 1000;
const DWORD kRunStepMs = 1000;  // a gap between two steps counts at most this much (ProxyCombatHold::kStandstillMs's value)

// What the module does to the parts and the EXE. Every function runs on the EXE's main thread (the frame hook).
struct Parts
{
	void* ctx;
	bool (*arm)(void* ctx, int part);         // the part's SetServerFights(true); false = refused
	bool (*answering)(void* ctx, int part);   // the hold: active; the sound executor, the effect player: attached
	void (*disarm)(void* ctx, int part);      // the part's SetServerFights(false)
	void (*releaseHolds)(void* ctx);          // every hold dropped at the hold's next frame (ProxyCombatHold::ReleaseAll)
	// The EXE's Combat bit: off = true clears it (when set), false sets it back (only when this module cleared it).
	// Returns false when the bit cannot be read or written; text = what was done ("cleared", "already off in
	// config.ini", "set back", "left off").
	bool (*combat)(void* ctx, bool off, char* text, size_t textCap);
	// 5238: at the arming, the bit's field checked as combat(true) would check it, nothing written; false = it could not
	// be cleared (text: why), and route S is then not armed.
	bool (*combatCheck)(void* ctx, char* text, size_t textCap);
	// 5238: the hold's take gate (ProxyCombatHold::SetTakeGate): open only while engaged.
	void (*takeGate)(void* ctx, bool open);
	// 5783, both may be NULL (then 0, then nothing). fightsPlayed: the held fights the server played to their end so far
	// (ProxyCombatHold::FightsPlayed). endFight: the two readers end what a fight that is let go still sounds and shows.
	long (*fightsPlayed)(void* ctx);
	void (*endFight)(void* ctx, uint32_t eventId);
	// 5794, may be NULL (then nothing): the server is told that this fight, held for its generation gen, was let go
	// (vp_trigger.h R10: the glue's VPTrigGiveUp).
	void (*tellServer)(void* ctx, uint32_t gen, uint32_t eventId);
};

typedef void (*LogFn)(const char* line, bool loud);
typedef void (*ReportFn)(const char* check, const char* line);   // the D118 report: once per EXE process
typedef DWORD (*ClockFn)();                                      // ms, wraps: GetTickCount in the product

void SetSinks(LogFn log, ReportFn report, ClockFn clock);
// The parts and the EXE's build: steamBuild = 4390913 / 26577625 (0 = not a known build), label for the line, supported
// = VpExeBuildProductReady (a refusal is then a fault: the report).
void Configure(const Parts& parts, uint32_t steamBuild, const char* buildLabel, bool supported);

// The server's question for generation gen (!= 0): the first one starts the arming; later ones are answered with the
// state already decided.
void Ask(uint32_t gen);
// Once per frame on the main thread, after the parts' own frame hooks.
void Step();
// The server's decision (vp_trigger.h VPTrigRouteSTaken) for the generation asked, every frame: NO_ANSWER or REFUSED while
// armed or arming disarms as one; TAKEN_YES while armed engages (5238); UNDECIDED disengages. The glue passes UNDECIDED
// when the section has no question for its live generation (a new generation before its question, the server stopped).
void ServerDecision(uint32_t taken);
// 5238: engaged now (the server took route S for the current generation: the gate open, the Combat bit cleared).
bool Engaged();
// The hold's watchdog dropped the hold of eventId after afterMs since its take (ProxyCombatHold's watchdog sink; the
// main thread); started: by the fight's own bound after the server started it, else by the outer bound.
void HoldWatchdog(uint32_t eventId, DWORD afterMs, bool started);
// Ticket 5257: the same with the bound named (ProxyCombatHold's watchdog bound sink; the glue registers this one): bound =
// kWdOuter, kWdStarted or kWdStalled (ProxyCombatHold::WatchdogBound's values); stalledMs = for the stalled-queue bound, the
// time without a start or end of any hold. Route S's line names it: '(never started, the stalled-queue bound: no hold
// started or ended for N ms)'.
enum
{
	kWdOuter = 0,
	kWdStarted = 1,
	kWdStalled = 2
};
void HoldWatchdogBound(uint32_t eventId, DWORD afterMs, int bound, DWORD stalledMs);
// A part's own D118 report (its check and line), routed here: kept as that part's reason; the one report names it.
void PartReport(int part, const char* check, const char* line);

// ---- the Combat bit's rule (the glue resolves the field: the app's DisableSystems mask; a test's word offline) --------
// config.ini's [DisableSystems] as the EXE's config mask, read once at the proxy's start (ProxySession::ReadConfigIniMask:
// read = 1 read, 0 no config.ini = every bit set, -1 unreadable).
void SetIniMask(int read, uint32_t mask);
// off = true: read before write (the value found must equal config.ini's mask in the 24 known bits, else no write and
// false); the bit cleared when set; already clear = nothing written, true. off = false: set back only when this module
// cleared it (the value found at the arming). text = what was done. Main thread.
bool CombatBit(ULONG_PTR field, bool off, char* text, size_t cap);
// 5238: the check of CombatBit(field, true, ...) without the write: true when the bit could be cleared (or is already off
// as config.ini has it). Main thread.
bool CombatCheck(ULONG_PTR field, char* text, size_t cap);
// While armed: the bit cleared again when something set it (true when it did). Main thread.
bool CombatKeepOff(ULONG_PTR field);
bool CombatClearedByUs();

State CurrentState();
// Ticket 5834: why route S is off for the rest of this EXE process (kNotArmed, kDisarmed); kNotGivenUp in every other state.
// For the options menu (proxy_live_sinks.cpp); the lines in the log say it in full. Any thread.
enum GiveUp
{
	kNotGivenUp = 0,
	kGivenPartRefused = 1,  // a part, or the Combat bit, cannot work on this game
	kGivenNoAnswer = 2,     // a part did not answer in time
	kGivenNotTaken = 3,     // the server did not take route S
	kGivenFightsLost = 4,   // the hold's watchdog
	kGivenPartStopped = 5   // a part stopped answering, or the server's process ended
};
GiveUp GivenUp();
// Ticket 5869: what the report of `check` names as the part of the patch that stopped, in the player's words
// (ProxyReport::Input::stoppedPart). serverRuns: the 64-bit server was seen running just now. "" when it was not, or when
// the check is the server's own end: then it is not one part.
const char* StoppedPart(const char* check, bool serverRuns);
// Ticket 5928: the 64-bit server as route S's report thread finds it right before the writing.
enum ServerAt
{
	kServerRuns = 0,     // seen running (ServerRuns in the glue)
	kServerEnded = 1,    // its trigger section was open once and now it does not run: a call failed, the proxy shuts down,
	                     // the section was stopped, or its process ended; the game is about to end or is ending
	kServerNotSeen = 2   // the trigger section was never open (a part armed alone by its TEST switch): nothing known
};
// Ticket 5928: whether the report of `check` opens a box of its own (vp64helper popup). Not when the check is the server's
// own end (route-s-server-died) and not when the server has ended: the box of that end (server-death, dll-fatal,
// exe-crash) is the true one and follows, or the game is closing on purpose. report.txt is written either way.
bool OwnBox(const char* check, ServerAt server);
// The answer for the reader block: VPTRIG_ROUTES_* (vp_trigger.h) and the parts' bits (VPTRIG_PART_*, answered << 8).
uint32_t AnswerState();
uint32_t AnswerParts();
uint32_t SteamBuild();
// "route S: state armed, asks N, generations N, watchdogs N (fights let go N), part faults N, server not taken N, reports N,
// combat bit cleared"
void CountersLine(char* out, size_t cap);

#ifndef VP_ROUTE_S_OFFLINE
// ---- the glue (the proxy runtime) ------------------------------------------------------------------------------------
// proxy_ui_bridge_rt.cpp Init, after the three parts' Init: the sinks, the parts' report and watchdog sinks, the build,
// the TEST ONLY switch, the chain. Once per proxy load.
void Init(void (*existingFrameHook)());
// The frame hook the bridge calls: the chained hook first (the parts'), then the question, the step and the answer.
void FrameHook();
// proxy_rt.cpp Shutdown and DetachOnUnload (MC #8582 condition 3): the Combat bit back as it was found at the arming,
// when this module cleared it. True with one line for the log when it did something.
bool OnUnload(char* line, size_t cap);
#endif

namespace Test
{
void Reset();   // forgets everything (state, counters; sinks and parts stay)
long Reports();
long Watchdogs();
long Disarms();
long Engages();      // 5238: engagements (TAKEN_YES seen while armed)
long Disengages();   // 5238: disengagements (a new generation not taken yet)
const char* PartWhy(int part);   // the part's reason as reported ("" = none)
}  // namespace Test
}  // namespace ProxyRouteS
