// srv_units_anim.h - 0374's unit animation controller fed from the server's unit scene (epic 0375, issue 4456; decision 6).
// Written 2026-11-16 for this repository (GPL-3.0-or-later). Design: research/05-graphics-composition/unit-server-scene.md
// section 6 (as built); the controller, its input and its file form: unit-controller.md 1-4 (c5r::unitanim, read only).
//
// Two pieces, both on the render thread (and in server/tools/unitfeed, which links the same code: D137 rule A):
//   AnimFeed    the feed's unit events as the scene took them (UnitsCore::onBatch hands every taken event) mapped to the
//               controller's timeline events (unit-controller.md 3, unchanged in form: c5r::unitanim::TimelineEvent), closed
//               into one TimelineFrame per drawn frame with dt = the scene's frame clock step (decision 6), seq = the
//               controller's frame count (1, 2, ...), exe_frame = the composite's frame id (a redraw of one frame id gives
//               two frames with the same exe_frame), present_time = the frame clock in s.
//   AnimRunner  the controller (ActionBridge, ClipGraphFactory, the unit string databases) on the scene's environment; its
//               programs go to the drawing renderer through ControllerPose (units.h PoseSource); per-unit statuses other
//               than Ok are the scene's AnimFailed (counted once per unit episode, LOUD once per unit type and code).
// The mapping (unit-controller.md 3; choices of this scene marked [I] in the note's section 6):
//   the table when the controller starts  create per unit (in table order)
//   11 created          create (fields from the table after its batch); a held key: remove + create (era change, S3)
//   12 moved            move <facing> <path length>, then arrive <facing> in the same frame: position mode own places the
//                       unit at its destination at once (decision 5), so 0042's walk and arrival do not exist yet [I].
//                       Mode exe (issue 4755): move only; arrive <facing> at the EXE's arrival record (or F9's rule), in a
//                       later frame (unit-server-scene.md 17); between them `turn <facing> <left|right>` where the walk's
//                       heading from the EXE's position deltas changes direction (issue 4772, unit-server-scene.md 19)
//   13 teleported       place <plot> <facing>;   30 rebased: place <to plot> <facing>
//   14 destroyed        remove (the scene stops listing it at once; the queued death visuals are 0042's) [I]
//   15 died in combat   destroyed 1;   16 damage <damage> <previous>;   17 fortify <0|1>;   21 embark <0|1> (a key not
//   held: create);   22 garrison <0|1>;   24 visibility <bit 0> <blend s>;   31 reset;   19 action paradrop;
//   20 action activate;   18 action work <Builds.Type> (a[2] -1, the work stop, has no event: counted, 14.3)
//   32 load begin       remove every held unit;   23, 25-29, 33: no event (25 / 28 are 0042's; 33 changes the player row)
// A unit whose create cannot be formed (its record gone by the frame's end, an unknown type, owner or plot) is not held:
// its later events are dropped and counted (the timeline reader refuses events for units it does not hold).
// Issue 4774 (epic 0042, route S; unit-combat-server.md 6): the fights. AnimFeed takes the combat records (25 / 28) in the
// DLL's order, adds them to its fight clock (srv_units_fights.h) and holds a fighter's waiting ops (srv_units_queue.h) until
// its fight ends; the clock's player is the runner's (setRunner): the 4775 core (CombatRun) stepped against this
// controller's figures (ControllerFeedback), its events appended to the same timeline frame. The runner sets the scene's
// 'held in a fight' field (UnitsCore::setHeldInFight), always steps a fighter (a fighter the cull leaves out would never
// play its clip and the fight would run to its limit), and draws a held unit from its view (HoldView).
// Where 4772 and 4774 meet (unit-combat-server.md 6.4): a unit a fight names is drawn from its view (fillFigures applies the
// walk facings first, the view over them), and its open walk gives no sample and no turn until the hold ends; an arrive
// the hold gives back is applied in its release frame, never deferred (a deferred one would be held again by a next fight).
// Issue 4724 (unit-combat-server.md 6.5): the fights' figure motion (4776). The runner's placement source (fightPlacement,
// set on the drawing renderer by the host) is 4776's FightPlacement over the module's own placement; the fight player
// gives each fight's units start positions (combatPositions on the frame's height field, setGrid, with the unit's
// formation, ZOffsets and drawn input as its last placement request had them), rebuilds the fight's FightMotion from the
// run's result as it grows and sets it per frame; at the fight's end the final FightMotion keeps its clock running for the
// walk back, and the unit's frozen view is kept until its figures stand in their slots (returning()).
#pragma once
#include <cmath>        // 5978
#include <deque>        // 5506
#include <functional>   // 0685
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "srv_units_core.h"
#include "srv_units_fights.h"   // issue 4774
#include "srv_units_queue.h"    // issue 4774
#include "c5r/unitanim/bridge.h"
#include "c5r/unitanim/controller.h"
#include "c5r/unitanim/controller_pose.h"
#include "c5r/unitanim/driver.h"
#include "c5r/unitanim/motion.h"   // issue 4724
#include "c5r/unitanim/quick_combat.h"   // ticket 0796
#include "c5r/unitanim/timeline.h"

namespace srveffects { class AnimTriggerTap; }   // issue 4722 (server/src/effects/srv_trigger_tap.h)

namespace srvunits {

// Issue 4724: the fights' figure motion, counted (AnimRunner::motionCounters).
const double kReturnLimit = 10.0;   // seconds after a fight's end: a walk back still running is ended (counted)
struct MotionCounters
{
	uint64_t positioned = 0;     // fights started with start positions for every side (the core times its approach)
	uint64_t noPositions = 0;    // fights started without (no grid, no formations, a unit side not placed the frame before)
	uint64_t positionFails = 0;  // combatPositions or the city's plot centre refused (LOUD; the fight runs without positions)
	uint64_t builds = 0;         // FightMotion builds (each growth of a run's result, and the final one)
	uint64_t buildFails = 0;     // FightMotion::build refused (LOUD; the unit is placed as by the module)
	uint64_t returns = 0;        // units that walked back after a fight's end
	uint64_t settled = 0;        // of them: every figure back in its slot
	uint64_t notDrawn = 0;       // of them: not placed in the frame before (nothing to show: released at once)
	uint64_t returnLimit = 0;    // of them: still walking kReturnLimit s after the end (ended)
	uint64_t stopped = 0;        // of them: stopped by the unit's next fight, a removal or a move in mode exe
	uint64_t residualWalks = 0;  // ticket 4742: of them, units a placement still moved after the fight's end (the walk
	                             // home inside the fight left a gap: walk_home off, the limit cut it, a victory figure,
	                             // a living count or a root / facing that differs from the core's after the fight)
	// issue 4726: the other participants (the interceptor, the damage members that are units)
	uint64_t othersWith = 0;     // taken with their figures (the controller holds them)
	uint64_t othersWithout = 0;  // the controller does not hold them (culled before, not created, refused): no figures
	uint64_t othersUnplaced = 0; // with figures but not placed the frame before: they fight in their slots (no motion)
	// ticket 5079: unit sides not placed the frame before (culled, so the hold had no view of them) whose start positions
	// came from the controller's input of the unit (unplaced_from_table), and those for which that input could not be made
	uint64_t sidesFromTable = 0;
	uint64_t sidesFromTableFailed = 0;   // sides and other participants
	uint64_t othersFromTable = 0;        // the other participants (interceptor, unit damage members) the same way
};

struct AnimCounters
{
	uint64_t frames = 0, events = 0, creates = 0, removes = 0;
	uint64_t droppedNotHeld = 0;      // events for a unit the controller does not hold (its create could not be formed)
	uint64_t createsNotFormed = 0;    // creates skipped: the record gone by the frame's end, or type / owner / plot unknown
	uint64_t workStops = 0;           // kind 18 with build -1: no timeline event (unit-controller.md 14.3)
	uint64_t workUnknown = 0;         // kind 18 with a build index that has no Builds row: no event, counted
	uint64_t redraws = 0;             // a frame whose frame id is not above the last one (a redraw, a new composite)
	uint64_t playerChanges = 0;       // a player row changed after its first frame (era): given to the controller live
	uint64_t resyncs = 0;             // closes that followed the table after a kOverflow
	uint64_t arrives = 0;             // issue 4755 (mode exe): arrive events given (the EXE's arrival, or F9's rule)
	uint64_t arrivesDeferred = 0;     // issue 4755: arrives carried to the next frame because their unit's move was in this one
	// issue 4772 (mode exe): the walk's heading from the EXE's position deltas
	uint64_t turns = 0;               // turn events given (the heading left the unit's facing by more than kWalkTurnDeg)
	uint64_t turnsRight = 0;          // of them, clockwise (right = 1)
	uint64_t walkSamples = 0;         // walk roots that gave a heading (a step of kWalkMinStep or more from the last one)
	uint64_t walkJumps = 0;           // walk steps longer than kWalkMaxStep: not a heading (the wrap seam, a jump), start again
	uint64_t walksNoHeading = 0;      // walks that ended with no heading at all (a single record, an arrival right after the move)
	// issue 4774: the fights
	uint64_t combats = 0;             // combat records taken (kinds 25 / 28)
	uint64_t combatsBad = 0;          // a combat event whose record is not in its batch: skipped (the core says so LOUD)
	uint64_t combatsRefused = 0;      // records the fight clock refused (seq order, kind): no fight, nothing held
	uint64_t fightEvents = 0;         // timeline events the fights made
	uint64_t ownerEnds = 0;           // OwnerEnd records of fights (not of clip instances)
	uint64_t gone = 0;                // fights ended because a fighter's removal passed (a broken hold)
	uint64_t clockRefusals = 0;       // frames the fight clock refused (cannot happen: the frame seq increases)
	// issue 4783 (W33 #8801): the EXE's event ids that came after their combat record was drained (Batch::lateResults)
	uint64_t lateResults = 0;         // late results taken
	uint64_t lateToRecord = 0;        // of them, set in a record not yet added to the clock (taken, no frame since)
	uint64_t lateToFight = 0;         // ... set in a fight of the clock (queued or playing: FightClock::setOwner Applied)
	uint64_t lateNoFight = 0;         // ... for no fight held (Quick Combat, not visualised, ended, or already known)
	uint64_t ownerZeroEnds = 0;       // a fight's OwnerEnd sent with its event id still unknown (LOUD; the shell cannot pass it)
	// issue 4739: the controller follows the table at each close for the units the frame touched (AnimFeed::close)
	uint64_t recreated = 0;           // a unit the table lists and the controller did not hold, created again
	uint64_t rereads = 0;             // a held unit whose embarked bit differs from the table's, removed and created again
	uint64_t retriesWaiting = 0;      // closes where a unit whose create was not formed waited for its record to change
	uint64_t returnsFreed = 0;        // ticket 5066 (b): kept walk-back views freed by a kind 12 given back at the fight's end
	// ticket 5066 (a) (mode exe, AnimFeed::setFightAfterWalk): the mover's combat waits behind its open walk
	uint64_t fightWalkHeld = 0;       // combat records put behind an open walk (counted again when held again)
	uint64_t fightWalkBehind = 0;     // later ops of a waiting combat's units put behind it (feed order)
	uint64_t fightWalkDropped = 0;    // waiting combats and ops behind them dropped by a load
	// ticket 5794: the fights the shell let go (AnimFeed::giveUpFights): ids taken; of them ended while playing, while queued
	// in the clock, while waiting behind a walk; ids dropped unmatched (a load, or more than kGivenUpKept kept)
	uint64_t givenUp = 0, givenUpPlaying = 0, givenUpQueued = 0, givenUpWalk = 0, givenUpDropped = 0;
	// ticket 5065 (mode exe, AnimFeed::setOrdersAfterWalk): a walking unit's work and fortify ops wait for its walk's end
	uint64_t afterWalkHeld = 0;       // ops put behind an open walk
	uint64_t afterWalkReleased = 0;   // ops given back at the walk's end (arrive, place, the unit's removal or creation)
	uint64_t afterWalkNoWalk = 0;     // of them, given back because no walk of the unit opened (its kind 12 was dropped)
	// ticket 5165 (AnimFeed::setMoveEndStands): arrives of a held unit whose record had no facing 0-5 at the arrival, given
	// with the unit's last facing (or as Idle without one) instead of dropped into droppedNotHeld
	uint64_t arrivesNoFacing = 0;
	// ticket 5176 (mode exe, AnimFeed::setMoveWaitsFirstPos): a walk's move waits for the walk's first EXE position;
	// movesHeld = movesGiven + movesByFight + movesByOrder + movesDropped + movesWaiting()
	uint64_t movesHeld = 0;      // move events kept at their kind 12 (the unit's walk had no EXE position yet)
	uint64_t movesGiven = 0;     // given at the close that saw the walk's first position
	uint64_t movesByFight = 0;   // given before a fight that names the unit (main's order: the move, then the fight)
	uint64_t movesByOrder = 0;   // given before a later event of the unit that reaches the controller (main's order)
	uint64_t movesDropped = 0;   // dropped: the walk ended with no position (arrival / F9, place, removal, creation, load)
	// ticket 5219 (mode exe, AnimFeed::setCorelessWalkEnds): walks the feed opened for a unit the core was not walking (a
	// kind 12 held behind a fight or a walk, given back after the core's walk had ended), and how they ended
	uint64_t corelessWalks = 0;     // opened so
	uint64_t corelessArrived = 0;   // ended by an EXE arrival of the unit since the core's walk ended
	uint64_t corelessQuiet = 0;     // ended by F9's rule on the unit's positions since then (no arrival; ticket 5506: in time)
	uint64_t corelessQuietByFight = 0;   // ticket 5515: of corelessQuiet, those ended at kWalkFightQuietMs (a combat behind)
	uint64_t corelessAdopted = 0;   // the core opened a walk for the unit meanwhile: that walk's end gives the arrive
	// ticket 5802 (mode exe, UnitsCore::setLateWalks): walks under way when the controller starts or the units are taken over
	uint64_t startWalks = 0;        // the core's open walks at the controller's start: a move after the unit's create
	uint64_t startWalksHeld = 0;    // of them, moves kept for the walk's first position (5176's hold, counted in movesHeld too)
	uint64_t startWalksSkipped = 0; // not given: the unit not created, its root stands (5237), or no facing
	uint64_t lateMoves = 0;         // moves of walks the core opened at a position after the controller's start (lateMove)
	// ticket 5222 (unit-controller.md 21): the route's work given again after the arrive of a walk whose kind 12 carried
	// SrvFeed::kEventHeadRoute (the units totals line's route_work=)
	uint64_t routeWorkAgain = 0;
	// ticket 5461 F1 (civilian-work-pose.md 3): the kept work given right after a create from the table (the controller's
	// start after a load, an overflow's resync, 4739's table follow) (the units totals line's work_restored=)
	uint64_t workRestored = 0;
	// ticket 5465 F2 (civilian-work-pose.md 5): the activate hold. A unit given `action activate` (kind 20, 1990) keeps its
	// later ops (the DLL's ResetAnimationState of the same call first) until its figure 0 has played 1990 and stopped, the
	// clip was never seen within kActivateGraceSec, or the bound kActivateBoundSec (the units totals line's activate=)
	uint64_t activateHolds = 0;     // holds opened (kind 20 given to a held unit)
	uint64_t activateHeldOps = 0;   // ops that waited in a hold
	uint64_t activateEnded = 0;     // holds ended by the clip's end (1990 seen, then not)
	uint64_t activateNoClip = 0;    // ended with no 1990 seen within the grace (the art has none, or no controller)
	uint64_t activateBound = 0;     // ended by the bound
	uint64_t activateByEvent = 0;   // ended by a creation of the unit or a load (the ops given first)
	// ticket 5098 (AnimFeed::setAdvanceAfterRunStop): the advance a fight walked waits for the attacker's run stop
	uint64_t advanceWaits = 0;       // advances held at their fight's end (a kind 13 / 30 into the combat's plot)
	uint64_t advanceHeldOps = 0;     // later ops of such a unit that waited behind its advance
	uint64_t advanceAfterStop = 0;   // waits ended by the run stop's end (1440 seen, then not)
	uint64_t advanceNoStop = 0;      // ended with no 1440 seen within the grace (no stop asked, or no controller)
	uint64_t advanceBound = 0;       // ended by the bound
	uint64_t advanceByEvent = 0;     // ended by a load, a creation or removal of the unit, or a new fight naming it
	// ticket 5237 (mode exe, UnitsCore::setWalkStops): a walk's figures stop when the EXE's root stops, before its arrival
	uint64_t stands = 0;            // arrive events given at a root's stop (the walk stays open)
	uint64_t standsDropped = 0;     // stops not given: no open walk here, a fight or a walk back holds the unit, its move
	                                // still kept (5176), no facing
	uint64_t resumes = 0;           // move events given again when a stood walk's root moved on (its kept moves, or a move)
	uint64_t arrivesStood = 0;      // of arrives, those whose event the stand already gave (no second arrive event)
	uint64_t movesWhileStood = 0;   // kind 12 moves of a stood walk kept until its root moves (given by the resume)
	// ticket 5196 (hunk H3, AnimFeed::flying): the flight clip of the units an extra flies
	uint64_t flightMoves = 0;       // move events given when a unit's flight began (1400)
	uint64_t flightArrives = 0;     // arrive events given when it ended (1000)
	uint64_t flightNoFacing = 0;    // of them, given as action run / idle (no facing known)
	uint64_t flightWaits = 0;       // changes not given in a close: the controller does not hold the unit, or a fight or a
	                                // walk back has its figures (asked again at the next frame)
	uint64_t flightForgot = 0;      // flying units forgotten with no event: held in a fight (the fight owns the figures), or
	                                // removed in a close with no create after it (lead-0042 #35749 point 2)
	// ticket 5470 (AnimFeed::setSwapWaitsBehind): the attacker's marked model swap (its kind 21 after its combat)
	uint64_t swapsMarked = 0;        // marked swaps taken
	uint64_t swapsHeldWalk = 0;      // of them, kept behind the attacker's open walk (no walk end)
	uint64_t swapsHeldFight = 0;     // kept by the fights' hold (kHoldSwap) until the unit's fights ended
	uint64_t swapsApplied = 0;       // applied (remove + create) in a close
	uint64_t swapFollowSkipped = 0;  // closes where the table follow (4739) left a unit whose marked swap waits
	uint64_t swapsDropped = 0;       // units removed (kind 14) while their marked swap waited: the wait forgotten
	uint64_t swapsStale = 0;         // waits forgotten by the table follow because no queue holds the swap any more (not
	                                 // expected: every queue gives its ops back or a load clears both)
};

// ---- Issue 4772 (epic 0042): the walk's facing in mode exe (unit-server-scene.md 19) -------------------------------------
// World axes of the EXE's position records and of the placement: +x east, +y north. DirectionTypes d (0 NE, 1 E, 2 SE,
// 3 SW, 4 W, 5 NW) points along the world heading 60 - 60 d degrees (the placement's yaw 150 - 60 d is that heading + 90:
// the models face -y, unit-formations.md 11.2).
// A walking unit (mode exe, from its `move` to its `arrive` or `place`) faces the hex direction of its root's movement: per
// drawn frame the step from the walk's last sample to the newest position record (UnitsCore::rootOf) is taken when it is at
// least kWalkMinStep long (shorter steps accumulate), refused as a jump when longer than kWalkMaxStep (the sample starts
// again there), and when the step's heading leaves the unit's facing by more than kWalkTurnDeg the unit turns to the
// direction nearest to it: a `turn <d> <left|right>` event (right: clockwise, the heading falls). The walk's first sample has
// no step; before its first turn the unit keeps the facing its last create / arrive / place / turn gave it. The `arrive`
// gives the record's (end) facing as before (issue 4755). Quick movement (kinds 13, no walk) never turns.
const float kWalkTurnDeg = 30.0f;     // half the 60-degree step between directions: the nearest direction [I: 19.1]
const float kWalkMinStep = 1.0f;      // world units (a plot is about 58 across; a walk moves about 2.2 per EXE frame [L 4755])
const float kWalkMaxStep = 256.0f;    // world units (about 4.4 plots in one drawn frame)
// The DirectionTypes value whose heading is nearest to (dx, dy) (a tie, exactly between two, goes to the counter-clockwise
// one: (0, 1), north, gives 5); -1 for a zero or non-finite vector.
int WalkDirection(float dx, float dy);
// The signed angle in degrees from facing d's heading to (dx, dy), in (-180, 180] (positive: counter-clockwise, left).
float WalkOffsetDeg(int facing, float dx, float dy);

// ---- Ticket 0685 (epic 0673): the walk's turn over time (unit-server-scene.md 19.6) -----------------------------------
// The facing rule above is kept (the same events, the same discrete facing for the placement). Each unit also has a drawn
// yaw (radians, the placement's convention: facingYaw) that follows its facing's yaw over time instead of jumping: per
// drawn frame it moves towards it by 2 pi x rate x dt, the short way (exactly 180 degrees: the turn event's side), rate in
// turns per second = (TurnFacingRateMin + 0.5 x (TurnFacingRateMax - TurnFacingRateMin)) / 2 pi of the unit's first
// member, the facing rates read as radians per second (EXE defaults 15 / 20: 17.5 rad/s, 60 degrees in 60 ms). Stock turns
// a walking formation 120 degrees in 1-2 frames and 60 in 2 at 30 fps (unit-server-scene.md 19.9 [L]); which rate the
// EXE uses is not established [I]. (19.6's first rate, TurnRate at 0.75 turns per second, was 5-8 times too slow.) It turns
// when a walk's `turn` and an `arrive` change the facing (also before the walk's first step); a create or a `place`
// (teleport) sets it at once. Drawn by 4981's rigid turn about the root (MergeWalkTurns, ApplyUnitXforms). Off
// (C5_RENDER_UNITS_WALK_TURN=0 in the server's environment): the facing snaps, issue 4772's frames.
const float kWalkTurnRateDefault = 17.5f / 6.28318530717958647692f;   // turns per second: TurnFacingRate 15 / 20 at 0.5
const double kWalkTurnMaxDt = 0.1;          // seconds: a longer frame step (a stall, a load) turns by this much
// (TurnFacingRateMin + 0.5 (Max - Min)) / 2 pi turns per second (the facing rates in radians per second);
// kWalkTurnRateDefault when that is not finite or not above 0
float WalkTurnRate(float facingRateMin, float facingRateMax);

// The drawn side of the rule: per unit the facing the timeline gave it (create, arrive, place, turn) and whether a walk is
// open (`move` applied, no arrive / place / create / remove since), followed from the frames in order. AnimRunner holds
// one and applies it in fillFigures; the tests drive it directly (no install needed).
class WalkFacings
{
public:
	void follow(const c5r::unitanim::TimelineFrame& f);
	// Ticket 5176: after follow, each frame: the units whose walk's move AnimFeed keeps for the walk's first EXE position
	// (AnimFeed::heldWalkUnits) are drawn as walking units, with the facing they had (the EXE's unit stands facing where it
	// did until its walk), not with the record's end facing; the move, or the walk's arrive / place / removal, takes over.
	void holdWalks(const std::vector<int64_t>& keys);
	// true with the facing a walking unit is drawn with (its last turn's, else the one it had before the walk)
	bool facing(int32_t player, int32_t id, int& facing) const;
	// Ticket 5508 (CombatParams::walk_home_turned, unit-combat-server.md 18.121): at a fight's end, a unit whose survivors
	// walked home to their turned slots keeps that turned heading, as stock's does [L W348]: `yaw` is drawn at once, until
	// the unit's next event that gives it a facing or a walk (create, move, turn, arrive, place, remove); its facing is the
	// nearest of the six. 5591 (18.133): any yaw, since a target off the line lies between two facings; the placement is
	// laid at it (UnitInput::has_yaw), not turned to it (drawnYaw), so that a fight's end and the next fight's start use it
	// too. False (nothing kept): a unit not followed, or a yaw that is not finite.
	bool keepTurned(int64_t key, float yaw);
	// 5508: the facing a unit keeps from its fight (keepTurned); false: none
	bool kept(int64_t key, int& facing) const;
	// 5591: the kept yaw where it is not that facing's own; false: none
	bool keptYaw(int64_t key, float& yaw) const;
	size_t walking() const;
	// every walking unit of sc drawn with its walk facing; 5508: a unit standing with a kept fight facing (keepTurned) with
	// that one (5591: and its yaw); the others keep the build's (the record's) facing
	void apply(c5r::units::UnitScene& sc) const;
	// 5591: the kept headings alone (apply ends with it). Called again after the held views: a unit whose fight has just
	// ended keeps its view, and with it the facing from before the fight, until its figures stand in their slots; laid at
	// that facing they would run back to the old slots and then jump to the kept ones
	void applyKept(c5r::units::UnitScene& sc) const;
	void clear()
	{
		m_h.clear();
		m_turnYaws.clear();
	}

	// 0685: after follow, each frame: every unit's drawn yaw towards its facing's yaw by dt seconds (clamped to
	// [0, kWalkTurnMaxDt]) at rateOf(key) turns per second (no function, or a value not above 0: kWalkTurnRateDefault).
	// turnYaws() then holds the units drawn at a yaw other than their facing's this frame. Off: nothing turns.
	void advance(double dt, const std::function<float(int64_t)>& rateOf);
	void setTurnOn(bool on);
	bool turnOn() const { return m_turnOn; }
	// 0783 (unit-server-scene.md 19.13): before advance, each frame: every walking unit's root (rootOf: the root the frame
	// draws, false when it has none) is sampled as 4772's AnimFeed samples it (a step of kWalkMinStep or more, a jump over
	// kWalkMaxStep starts the sample again); the step's heading is the walk's tangent, and while the unit walks advance
	// turns its drawn yaw towards the tangent's yaw (heading + 90 degrees, the placement's convention) instead of its
	// facing's, so the formation turns along the EXE's curved root path (stock's arc) at most at the unit's rate. The
	// discrete facing and its events are unchanged. Off (setCurveOn(false), C5_RENDER_UNITS_WALK_CURVE=0): 0685's frames.
	void track(const std::function<bool(int64_t, float&, float&)>& rootOf);
	// Ticket 5502 (unit-server-scene.md 24): after follow and holdWalks, before track, each frame (AnimRunner::apply calls
	// it only while UnitsCore::extraRootTrack is on): extraYawOf(key, yaw) gives the heading an extra drew the unit with this
	// frame, walkRoot(key) whether the EXE's root of its walk is known now. A walking unit whose extra gave a heading on the
	// frame just before and none now, with its walk's root known, starts its drawn yaw at that heading and keeps it until its
	// walk's first tangent (track), from which advance turns it at its rate: no snap from an extra's heading (a moored ship's,
	// a garrison's) to the facing it had before the walk. A heading two or more frames old is never taken.
	void extraHeadings(const std::function<bool(int64_t, float&)>& extraYawOf, const std::function<bool(int64_t)>& walkRoot);
	void setCurveOn(bool on) { m_curveOn = on; }
	bool curveOn() const { return m_curveOn; }
	// 0783: the drawn yaw of a unit whose drawn yaw is not its facing's this frame (turning, or on the walk's tangent);
	// false otherwise. facing: the facing that yaw belongs to (the placement must have been laid at it)
	bool drawnYaw(int64_t key, int& facing, float& yaw) const;
	// key (UnitKeyOf) -> the drawn yaw of every unit still turning this frame
	const std::map<int64_t, float>& turnYaws() const { return m_turnYaws; }
	// 0685: the facing (0..5) a unit's drawn yaw turns towards; false for a unit not followed or without a facing
	bool target(int64_t key, int& facing) const;
	// 0685 (diagnostic, unit-server-scene.md 19.9): "facing F side S walking W yaw Y goal G turning T" (degrees), or
	// "not followed"
	std::string describe(int64_t key) const;
	struct TurnCounters
	{
		uint64_t turns = 0;           // turns started (the drawn yaw left its facing's)
		uint64_t turnFrames = 0;      // frames a unit was drawn turned (the sum over units)
		double turnMsMax = 0;         // the longest finished turn, from its first frame to the frame it reached the facing
		uint64_t tanSamples = 0;      // 0783: walk root steps that set a unit's tangent
		uint64_t tanFrames = 0;       // 0783: frames a walking unit was drawn on its tangent (the sum over units)
		uint64_t handOvers = 0;       // 5502: walks whose drawn yaw started at an extra's last heading (extraHeadings)
	};
	const TurnCounters& turnCounters() const { return m_tc; }

private:
	struct Heading
	{
		int8_t facing = -1;
		bool walking = false;
		bool hasYaw = false;          // 0685: the drawn yaw below is set
		float yaw = 0;                // 0685: radians, the placement's convention
		int8_t side = 0;              // 0685: +1 left (counter-clockwise), -1 right, 0 the short way (the last turn's)
		bool turning = false;
		double turnMs = 0;
		bool hasSample = false;       // 0783: the walk's last root sample (sx, sy)
		float sx = 0, sy = 0;
		bool hasTan = false;          // 0783: the walk's tangent yaw (the placement's convention) is set
		float tanYaw = 0;
		bool xHad = false;            // 5502: an extra gave the unit a heading in the last frame (xYaw)
		float xYaw = 0;
		bool xHold = false;           // 5502: the drawn yaw starts at that heading and is kept until the walk's first tangent
		bool kept = false;            // 5508: standing at the turned heading its fight gave it (keepTurned)
		float keptYaw = 0;            // 5591: that heading; the facing's own yaw when it is one of the six
	};
	std::map<int64_t, Heading> m_h;
	bool m_turnOn = true;
	bool m_curveOn = true;   // 0783
	std::map<int64_t, float> m_turnYaws;
	TurnCounters m_tc;
};

// 0685: the units of b that walkFacings draws turned this frame, merged into b.xforms for ApplyUnitXforms (4981's rigid
// turn about the root): a unit drawn at facing f (the placement's yaw facingYaw(f)) turns to its drawn yaw; an extra's
// own heading composes (its yaw + the drawn yaw - facingYaw(f)). A unit whose drawn facing is not the turn's target (a
// fight's view, a record changed at rest) is left as placed. Returns the units merged.
// 0783: with placedYaw true the runner's placement (MotionPlacement) already lays the figures at the drawn yaw, so only
// an extra's own heading is composed (an entry with heading); no entry is made for the walk's yaw alone.
size_t MergeWalkTurns(const WalkFacings& walkFacings, BuiltFrame& b, bool placedYaw);
size_t MergeWalkTurns(const WalkFacings& walkFacings, BuiltFrame& b);
// Ticket 5502: AnimRunner::apply's step between holdWalks and advance (the tests call it too). 0783's track on the root the
// frame draws: with UnitsCore::extraRootTrack on, first wf.extraHeadings on the core's notes of the last build, then track
// on the root an extra drew a walking unit at without a heading (UnitsCore::trackRootOf), else the EXE's root
// (UnitsCore::rootOf). Off: track on UnitsCore::rootOf only, main's step.
void TrackWalkRoots(WalkFacings& wf, const UnitsCore& core);


class AnimRunner;   // below

// Issue 4774: the fight clock's player as AnimFeed drives it: the events its start / advance made since the last take
// (in order), and the clip instances of the figures of the units named.
class AnimFightPlayer : public FightPlayer
{
public:
	virtual void takeEvents(std::vector<c5r::unitanim::TimelineEvent>& out) = 0;
	virtual void figures(const std::set<std::pair<int32_t, int32_t>>& units, std::vector<FigureInstance>& out) = 0;
	// LOUD texts since the last take (a fight at its limit, the core's notes: a missing clip, no hit trigger)
	virtual void takeLoud(std::vector<std::string>& out) { (void)out; }
};

// Issue 4774: one fight's end as AnimFeed keeps it (the trigger stream 4795 and the proxy's hold 4773 take OwnerEnd).
struct FightEndRecord
{
	OwnerEnd end;
	int64_t exeFrame = -1;            // the frame id of the timeline frame it closed in
	uint64_t frameSeq = 0;            // that frame's seq
	size_t released = 0;              // held ops given back by it
};

class AnimFeed
{
public:
	// Builds (ID -> Type) for kind 18's argument; may be empty (then every work event is counted workUnknown).
	void setBuilds(const std::map<int32_t, std::string>& b) { m_builds = b; }
	// Every unit event UnitsCore::onBatch took (seq order, after the batch's table copy). Ignored until start().
	void take(const SrvFeed::Event& e, const SrvFeed::Batch& b);
	// Issue 4783: a batch's late combat results (UnitsCore::onBatch hands Batch::lateResults on). Applied at the next
	// close, before the fight clock's frame: a record taken and not yet added gets the id in place; a fight the clock holds
	// gets it through FightClock::setOwner (its later trigger records and its OwnerEnd carry it). Ignored until start().
	void lateResults(const std::vector<SrvFeed::LateCombatResult>& v);
	// Ticket 5794 (research route-s-outer-bound.md 12): EXE event ids of fights the shell let go (vp_trigger.h R10): the EXE is
	// finished with them, its queue has moved on. At the next close, before anything is routed, each such fight ends: playing
	// or queued in the clock (FightClock::giveUp; a playing one's figures go idle), or still waiting behind a walk (5066 (a):
	// the combat leaves that walk's queue, the ops behind it are examined again). Its held ops come back in the DLL's order
	// in that close, so the DLL's own ops say what becomes of its units. An id no fight has is kept (its record or its late
	// result may still come) until a fight has it, a load, or kGivenUpKept newer ids; the EXE's ids only rise within a game,
	// so a kept id never names a later fight. Nothing here can fail a frame or disarm anything. Ignored until start() and
	// without a fight player.
	static constexpr size_t kGivenUpKept = 8;
	void giveUpFights(const std::vector<uint32_t>& eventIds);
	size_t givenUpKept() const { return m_givenUp.size(); }
	// kOverflow (events dropped, the table re-copied): at the next close the held set follows the table (removes of units
	// gone, creates of units not held), counted resyncs.
	void resync() { if(m_started) m_resync = true; }
	// Issue 4755: the position source. Own (false, the default): kind 12 gives `move` and `arrive` in one frame (0375's
	// mapping). Exe (true): kind 12 gives `move` only; arrive() gives the `arrive` (UnitsCore calls it at the unit's arrival
	// record or F9's rule), never in the frame of the unit's move: such an arrive waits for the next frame.
	void setPositionsExe(bool on) { m_posExe = on; }
	bool positionsExe() const { return m_posExe; }
	// Ticket 5066 (rule A, W117; unit-combat-server.md 18.42): the fighter's walks around its fight as stock, mode exe only
	// (render_units_fight_after_walk; 1 default). (b): a kind 12 the hold gives back at a fight's end (the winner's advance,
	// a withdrawal) frees the unit's view kept for its walk back, so its figures walk from where they stand to the slots of
	// the EXE's walk (the core's plot left, then its positions) instead of gliding back to the fight's plot under the kept
	// view and snapping at the return's end. (a): the mover's combat record (kind 25 or 28 whose attacker unit's walk is open,
	// or whose attacker a fight names with a kind 12 held behind it) waits in ticket 5065's hold behind that walk, as the
	// EXE's queue runs RunCombatSim behind the unit's move records; so the fight starts on the plot the walk reached. While it
	// waits, every later op naming one of its units waits behind it in feed order (the attacker's walk ends pass: arrive,
	// teleport, rebase, removal, creation), and its other units keep the view of the frame before (a defender that dies in
	// the same drain stays drawn until its fight). The table holds kinds 25 and 28 while on. Off: the rule before 5066, byte
	// for byte.
	void setFightAfterWalk(bool on);
	bool fightAfterWalk() const { return m_fightAfterWalk; }
	// Ticket 5470 (player report 5463; research unit-combat-server.md 18.109): the winner's disembark after its fight. In one
	// drain the DLL posts an embarked attacker's water walk (kind 12), its combat, the defender's death, the advance's
	// disembark (kind 21, before setXY) and the advance (kind 12). UnitsCore::onBatch hands the kind 21 of a unit this
	// feed holds on as 4469's model swap (a creation of a held key); when the unit was the attacker of a combat earlier in
	// the same batch it calls takeSwap instead of take. On (the default), the swap is marked: holdBehindWalks keeps it behind
	// the attacker's open walk in feed order (it is no end of that walk, unlike other creations), the fights' hold keeps it
	// (kHoldSwap) until the unit's fights end, and the table follow (4739) leaves the unit alone while the swap waits
	// (counted swapFollowSkipped), so the boat walks, fights from where the walk arrived, and is swapped to the land figures
	// after the fight, before the advance's move, as stock's queue B plays it. The wait never outlives its op: the unit's
	// removal (kind 14) forgets it (swapsDropped), a load or start() clears all, and the table follow drops an entry whose
	// swap no queue holds any more (swapsStale). Known limit: a kind 21 in a later batch than its combat is not marked
	// (main's path). Off: takeSwap is take, the rule before 5470 byte for byte. A fault fix (D255:
	// no player, host or options-file key); the tests' off row sets it.
	void takeSwap(const SrvFeed::Event& e, const SrvFeed::Batch& b);
	void setSwapWaitsBehind(bool on) { m_swapWaitsBehind = on; }
	bool swapWaitsBehind() const { return m_swapWaitsBehind; }
	size_t swapsWaiting() const { return m_swapWaiting.size(); }   // ticket 5470: units whose marked swap waits now
	void arrive(int32_t owner, int32_t id);
	// Ticket 5802 (UnitsCore::setLateWalks): the core opened the walk of a unit that walks on from before a switch to mode exe
	// (no kind 12 of it since): a move op as a kind 12 with no path would give (the record's facing at the close, dest = the
	// table's plot), in feed order after the ops taken so far. Ignored until start(): the start gives every walk the core
	// holds open its move after the creates (close; counted startWalks), which is also where a kind 12 taken before the
	// start, and dropped by take(), gets its move.
	void lateMove(int32_t owner, int32_t id, int32_t destPlot);
	// Ticket 5237 (UnitsCore::setWalkStops; srv_units_core.h kRootStillUnits): the EXE's root of the unit's open walk has
	// stopped. At this close's end (before the walk's turns) the figures get an `arrive` (1000): lastLeg with the record's end
	// facing, otherwise (a later leg of a re-ordered walk is still to play) with the facing the walk has now. The walk stays
	// open: the ops behind it (5065, 5066 (a)) wait for its end as before, and its arrive (the EXE's arrival record) then
	// gives no second arrive event when the facing is the same. Not given (standsDropped): no open walk, a fight names the
	// unit, it walks back after a fight, its move is still kept (5176), no facing. A kind 12 of a stood walk keeps its move
	// (movesWhileStood) until the root moves.
	void rootStopped(int32_t owner, int32_t id, bool lastLeg);
	// Ticket 5237: the stood walk's root moved again (the next leg, the walk on after a pause): its kept moves, or a move with
	// the record's facing, at this close's end.
	void rootMoved(int32_t owner, int32_t id);
	// Ticket 5196 (hunk H3; extras-units.md 4986.0, 5196): the flight level an extra gives a unit (UnitOverride::flying), told
	// by UnitsCore::buildList for every table unit of each build while an extra is in effect (or a unit still flies). The level
	// last given to the controller is kept per unit; on a change, at the end of the next close (after its creates and the
	// table follow, before the walks' stops and turns): `move` (1400, the airplane machine's flight) with the unit's facing
	// when it starts to fly, `arrive` (1000, parked) when it stops. Without a facing (none given, no record facing 0-5):
	// `action run` / `action idle` for every figure. A change for a unit the controller does not hold, or whose figures a
	// fight or a walk back has, waits (asked again next frame). held: the unit is held in a fight (UnitsCore::heldInFight):
	// its level is forgotten with no event (the fight owns its figures; a flight after the fight starts again with a move).
	// A create of a flying unit (the table follow, an embark swap) gives the move again after it in the same close; a
	// removal with no create in its close, and start(), forget it. Ignored until start().
	void flying(int32_t owner, int32_t id, bool on, bool held);
	size_t flyingUnits() const { return m_flying.size() + m_flightWant.size(); }   // given flying, or a change asked
	bool givenFlying(int32_t owner, int32_t id) const { return m_flying.count(UnitKeyOf(owner, id)) != 0; }
	// The controller starts: the next close() creates every unit of the table first; events taken so far are dropped.
	void start();
	bool started() const { return m_started; }
	// Ticket 5461 (civilian-work-pose.md 5, the live order): the kept work (m_workKept) handed from the AnimFeed a new
	// database replaces to the new one. Live, the load's setup is taken before the host sees the load's database, and
	// UnitsHost::startDatabase makes a new AnimFeed after it: without the hand-over the start restored nothing.
	std::map<int64_t, int32_t> takeWorkKept() { return std::move(m_workKept); }
	void keepWorkFrom(std::map<int64_t, int32_t>&& kept) { m_workKept = std::move(kept); }
	// One drawn frame at the frame clock tMs (after UnitsCore::build). out = the frame's timeline events and step; players
	// = the owners whose PlayerInput the controller must be given (first seen or changed) before applying it.
	// Ticket 5819: the next closes are frames behind a leader's screen: the fight clock is not stepped, so nothing starts, goes
	// on or ends (a step of 0 would still start a waiting fight); records are taken and held as ever. The caller's clock stands.
	void setStand(bool on) { m_stand = on; }
	void close(const UnitsCore& core, double tMs, int64_t frameId, c5r::unitanim::TimelineFrame& out,
	           std::vector<c5r::units::PlayerInput>& players);
	const AnimCounters& counters() const { return m_c; }
	bool holds(int32_t owner, int32_t id) const { return m_held.count(UnitKeyOf(owner, id)) != 0; }
	size_t held() const { return m_held.size(); }
	size_t walksOpen() const { return m_walks.size(); }   // issue 4772
	// Ticket 5065 (shared with 5066): true while the unit's walk is open in mode exe, from its kind 12 to its arrive (the
	// EXE's arrival or F9's rule), a place (kinds 13 / 30), or the unit's removal or creation. Always false in mode own.
	bool walkOpen(int32_t owner, int32_t id) const { return m_posExe && m_walks.count(UnitKeyOf(owner, id)) != 0; }
	// Ticket 5065 (rule A, W118): the hold behind an open walk. The EXE's queue holds a unit's later records behind its held
	// move record, so stock plays them after the walk (an automated worker's MOVE_TO and BUILD post kind 12 and kind 18 in
	// one DLL call: it runs, then works). Before 5065 the controller took them at once: the worker played its tool or idle
	// clip while the EXE's positions slid it along the path, and the arrive's idle then ended the work. Every op taken
	// passes holdBehindWalks() at the start of close(), before any routing (the fights' hold included): in mode exe an op
	// whose kind is in the table and whose unit's walk is open waits, in feed order, until the walk ends (arrive, place,
	// the unit's removal or creation, a load; F9's rule ends a walk by an arrive); the ops come back first at the next
	// close (in seq order). A unit with ops waiting and no open walk (its kind 12 opened none) and no fight naming it gets
	// them back at the close's end. Mode own: no walk is open, nothing waits.
	// The table: kinds held behind a walk (empty: the rule before 5065, byte for byte). 5065: kinds 17 and 18 under
	// setOrdersAfterWalk (render_units_orders_after_walk, default on); 5066 adds the mover's combat records under its knob.
	void holdAfterWalk(uint16_t kind, bool on);
	bool holdsAfterWalk(uint16_t kind) const { return m_afterWalkKinds.count(kind) != 0; }
	bool holdsAnyAfterWalk() const { return !m_afterWalkKinds.empty(); }
	void setOrdersAfterWalk(bool on);   // kinds 18 (work) and 17 (fortify)
	bool ordersAfterWalk() const;
	size_t afterWalkWaiting() const;    // ops waiting behind open walks now
	// Ticket 5165 (fork #34's update; research unit-combat-server.md 18.84): a walk's arrive for a held unit whose record
	// has no facing 0-5 at the arrival still ends the move's run: `arrive` with the facing the timeline last gave the
	// unit (create, arrive, place, turn), or `action idle` without one (both request 1000, the request every walk ends
	// with), and the walk ends as at any arrive (its facing, the ops behind it). Counted in arrivesNoFacing. A unit with no
	// record (it left the table: its removal or a load is in the batch) is dropped as before.
	// Off: dropped and counted in droppedNotHeld, the figures left on the move's 1400 and the walk left open (the rule
	// before 5165, byte for byte). Default on; a fault fix (D255: no player, host or options-file key).
	void setMoveEndStands(bool on) { m_moveEndStands = on; }
	bool moveEndStands() const { return m_moveEndStands; }
	// Ticket 5176 (fork #34; research unit-combat-server.md 18.89): in mode exe the EXE walks a unit only when it plays the
	// walk's queue-B record, and its unit stands at its plot until then (an AI walk at the tail of a burst: seconds). So a
	// move (1400) whose unit's walk has had no EXE position yet (UnitsCore::walking and not walkHasPos at the close) is
	// kept in the walk (which opens at the kind 12 as before: 5065's and 5066 (a)'s holds are unchanged); the figures keep
	// what they play. The kept events, exactly main's, are given at the first close whose walk has a position (not while a
	// fight names the unit or it walks back), before a fight that names the unit (fightsFrame), or before a later event of
	// the unit that reaches the controller (so the controller sees main's order); every other end of the walk (the arrival
	// or F9's end with no position, a place, a removal, a creation, a load) drops them in endWalk and comes as on main. A
	// move given back by a hold (released) is never kept. While kept, WalkFacings::holdWalks draws the unit as walking (the
	// facing it had, not the record's end facing). Mode own: no positions, nothing kept.
	// Off: the move at its kind 12 (the rule before 5176, byte for byte). Default on; a fault fix (D255: no player, host or
	// options-file key).
	void setMoveWaitsFirstPos(bool on) { m_moveWaitsFirstPos = on; }
	bool moveWaitsFirstPos() const { return m_moveWaitsFirstPos; }
	// Ticket 5219 (fork #49; research unit-combat-server.md 18.96): in mode exe the core keeps one walk per unit (a kind 12
	// while its walk is open continues it), but this feed may hold a later kind 12 of the unit (behind its waiting combat,
	// 5066 (a), then the fights' hold) and open a walk for it only after the core's walk has ended at the first walk's EXE
	// arrival; no arrive then ever reaches that walk, and a combat waiting behind it never starts (the EXE waits behind that
	// held combat: the AI turn stops until the shell's outer bound disarms route S). On: such a walk (opened while
	// UnitsCore::walking is false) takes the EXE's records the core counted for the unit since its walk ended
	// (UnitsCore::exeSinceWalkEnd): an arrival ends it as an arrive does (at the next close, or at once when it came first);
	// positions with no arrival end it by F9's frame rule (no position for kWalkQuietFrames frames after one; since ticket
	// 5506 for kWalkQuietMs of time, setCorelessQuietByTime below); a core walk
	// opened for the unit meanwhile takes it over (its arrival or F9's end gives the arrive). Nothing ends it on a clock of
	// its own: it follows the EXE's records (D242). Off: the rule before 5219, byte for byte. Default on; a fault fix (D255:
	// no player, host or options-file key).
	void setCorelessWalkEnds(bool on) { m_corelessWalkEnds = on; }
	bool corelessWalkEnds() const { return m_corelessWalkEnds; }
	// Ticket 5506 (research unit-server-scene.md 17.9.5): the F9 end of such a walk counts TIME, as 5150 made the core's F9
	// count it (srv_units_core.h, the paragraph at kWalkQuietMs). The frame rule (kWalkQuietFrames drawn frames after the
	// unit's newest position) was about 0.105 s at the AI phase's ~286 drawn frames a second, shorter than the EXE's own pauses
	// inside one walk (a leg's first position 0.164 s after its dispatch, an embark pause 0.1-0.4 s), and 1.0 s at 31 frames a
	// second. On: the walk ends once more than kWalkQuietMs of this feed's quiet clock has passed since the frame the newest
	// position was first drawn in (UnitsCore::exeSinceWalkEnd's posFrame). The quiet clock is the sum of the close clock's
	// (tMs: UnitsHost's frame clock, the bundle's recorded nowMs in unitfeed) steps, each capped at kWalkQuietDtCapMs (a stall
	// counts as one capped step), kept per close frame id for the last 2 x kWalkQuietMs; it restarts when the clock or the
	// frame ids go back (a posFrame older than the restart counts from it). The core is not read for its own quiet time
	// (PosState::quietMs is private to it): this clock counts the closes, which UnitsHost makes once per built frame on the
	// same clock as the core's noteFrame. Off: the frame rule, byte for byte. Default on; a fault fix (D255: no player, host or
	// options-file key). Mode exe only, as the walk end it times; still no clock of its own beyond the EXE's records (D242).
	void setCorelessQuietByTime(bool on) { m_corelessQuietByTime = on; }
	bool corelessQuietByTime() const { return m_corelessQuietByTime; }
	// Ticket 5515 (research unit-server-scene.md 17.9.6): 5150's fight bound for such a walk. Under setCorelessQuietByTime,
	// a coreless walk with a combat behind it ends kWalkFightQuietMs (100 ms), not kWalkQuietMs, after the frame its newest
	// position was first drawn in, as the core's F9 ends a walk whose fightBehind is set (srv_units_core.h, the paragraph at
	// kWalkQuietMs): the EXE starts RunCombatSim right after the walk's last position and posts no arrival before it [L, 5139],
	// and the combat waits behind the walk (5066 (a)) until F9 ends it, so the bound is the fight's start. "A combat behind
	// it": the core has taken a combat record naming the unit as its attacker after the walk's newest kind 12
	// (UnitsCore::fightBehindSince with Walk::moveSeq; that also stands for 5150's legs <= 1). Off: 5506's rule byte for byte
	// (kWalkQuietMs for every coreless walk). The frame rule (setCorelessQuietByTime(false)) is unchanged either way.
	// Default on; a fault fix (D255: no player, host or options-file key).
	void setCorelessFightQuiet(bool on) { m_corelessFightQuiet = on; }
	bool corelessFightQuiet() const { return m_corelessFightQuiet; }
	// Ticket 5219, the second cause (beta 7's live record, event 28407; unit-combat-server.md 18.96 "The second record"):
	// close() runs holdBehindWalks() before fightsFrame()'s applyLate(), so a combat that waits behind a walk in this close
	// (5066 (a)) has its record COPIED into m_afterWalkCombats while its m_combats entry stays until the close's end. A late
	// event id (16.10) taken in the same close then went into the m_combats copy only (counted lateToRecord) and the waiting
	// copy kept kCombatReturnedKnown clear: its fight later started and ended with owner 0, which the shell cannot match, so
	// its hold ran to the outer bound and route S disarmed. On: the id goes into every copy of the record (the m_combats
	// entry and the waiting one). Off: the rule before this fix, byte for byte. Default on; a fault fix (D255: no key). No
	// clock of its own: only the id the EXE already returned (D242).
	void setLateEveryCopy(bool on) { m_lateEveryCopy = on; }
	bool lateEveryCopy() const { return m_lateEveryCopy; }
	// Ticket 5465 F2 (civilian-work-pose.md 5; user report 5461 (2)): CvUnit::DoSpreadReligion (and a prophet's kill build
	// with spreads left) posts GameplayUnitActivate and at once GameplayUnitResetAnimationState in one DLL call, as stock's
	// EXE plays the activate clip and resets after it. Before 5465 both reached the controller in one frame and the reset
	// re-created the unit before a frame of 1990 was drawn. On: a kind 20 given to a held unit opens its activate hold; every
	// later op of the unit (feed order) waits in it, but a creation of the unit and a load, which give the waiting ops first
	// and end it; combat records (25, 28) pass. Each close, before the frame's ops, the hold asks whether figure 0 plays
	// 1990 (Controller::playing, 4782; or the query of setPlayingQuery): seen once and then no longer, never seen within
	// kActivateGraceSec, or kActivateBoundSec after the activate, it gives its ops back first in that close (counted
	// activateEnded / activateNoClip / activateBound; the bound LOUD once). Off: the rule before 5465, byte for byte.
	// Default on; a fault fix (D255: no player, host or options-file key).
	static constexpr double kActivateGraceSec = 1.0;
	static constexpr double kActivateBoundSec = 10.0;
	static constexpr int32_t kActivateCode = 1990;
	void setActivateHolds(bool on) { m_activateHolds = on; }
	bool activateHolds() const { return m_activateHolds; }
	// Tests: the playing query in place of the runner's controller (owner, id, figure, code)
	void setPlayingQuery(std::function<bool(int32_t, int32_t, uint16_t, int32_t)> q) { m_playingQuery = std::move(q); }
	size_t activatesOpen() const { return m_activates.size(); }   // ticket 5465: open holds now
	// Ticket 5098 (research unit-combat-server.md 18.67 gap (1)): a melee ship's advance comes as a teleport (kind 13; a
	// rebase, kind 30, is taken alike) that the fights' hold keeps behind its combat. CombatParams::ship_stock_melee walks the
	// ship into the combat's plot inside the fight and asks its run stop (1000: the 1440 clip) in the fight's last step, and
	// the hold gave the teleport back in that frame: the controller's Place (create: every figure back to its default state)
	// wiped the stop in the frame it began (stock: the stop at End +0.08 at the dead ship's plot). On: at a fight's end
	// (Natural or Limit) the given-back kind 13 / 30 of the fight's attacker into the combat's plot with a seq after the
	// combat's (the advance the adapter gave the core as its end home, AnimFeed::heldMoveDest) waits; the ops given back
	// before it pass now in their order, the unit's later ops (given back after it, or taken while it waits) wait behind it
	// in feed order. Each close, after the fights' step, the wait asks whether figure 0 plays 1440 (Controller::playing, 4782,
	// or the query of setPlayingQuery): seen once and then no longer, never seen within kRunStopGraceSec, or kRunStopBoundSec
	// after the end, it gives its ops back first in that close (counted advanceAfterStop / advanceNoStop / advanceBound; the
	// bound LOUD once). A load, a creation or removal of the unit, or a fight that names it again gives them first at once
	// (advanceByEvent). Off: the rule before 5098, byte for byte. Default on; a parity fix (D255: no player, host or
	// options-file key).
	static constexpr double kRunStopGraceSec = 0.5;
	static constexpr double kRunStopBoundSec = 2.0;   // EmitterParams::runStopTail's window: the stop's sounds end there
	static constexpr int32_t kRunStopCode = 1440;
	void setAdvanceAfterRunStop(bool on) { m_advanceAfterRunStop = on; }
	bool advanceAfterRunStop() const { return m_advanceAfterRunStop; }
	size_t advancesWaiting() const { return m_advanceWaits.size(); }   // ticket 5098: units whose advance waits now
	// Ticket 5465 F2b: a kind 20 taken (not yet closed) or an open hold of the unit (the core holds its removal behind it)
	bool activateOpen(int32_t owner, int32_t id) const;
	size_t movesWaiting() const;   // ticket 5176: move events kept now
	void heldWalkUnits(std::vector<int64_t>& out) const;   // ticket 5176: the units (UnitKeyOf) whose move is kept now
	// Issue 4774: the fights run on this runner's controller (its FightPlayer, its view of held units); null: none. Without
	// a player the combat records are counted and nothing is held (the scene as before 4774).
	void setRunner(AnimRunner* r);
	// Issue 4774: the same with any player (tests); view: the held units' view the drawing side applies (may be null).
	void setFightPlayer(AnimFightPlayer* p);
	// Ticket 4988 ([Extras] AirAnimationMaxSeconds): the air fights' cap in real seconds (FightClock::setAirCap; 0 = none,
	// the default). Kept here and given to every clock this feed makes (setRunner / setFightPlayer), the current one too.
	void setAirCap(double seconds);
	double airCap() const { return m_airCap; }
	const UnitHold& hold() const { return m_hold; }
	HoldView& view() { return m_view; }
	// Ticket 0987: the destination plot of the unit's kind 12, 13 (teleport) or 30 (rebase) the fights' hold keeps, when its
	// seq is after afterSeq (the winner's advance behind its combat; a melee ship's comes as a teleport); -1: none
	int32_t heldMoveDest(int32_t owner, int32_t id, uint32_t afterSeq) const;
	const FightClock* fights() const { return m_clock.get(); }
	// Ticket 5731: combats taken from the feed that the clock does not have yet: behind their unit's open walk (5066 (a)), or
	// of a batch whose frame has not closed. One may count twice for a moment: only zero or not is asked.
	size_t combatsWaiting() const { return m_afterWalkCombats.size() + m_combats.size(); }
	// Ticket 5806: a fight plays, is queued in the clock, waits behind a walk, or has come since the last close: the fights
	// need the next frame even when it gets no picture (the strategic view).
	bool fightWaits() const;
	// Issue 4774: the fights' ends of the last close() and of every close so far (the file form: unitfeed's fights.tsv).
	const std::vector<FightEndRecord>& lastFightEnds() const { return m_lastEnds; }
	const std::vector<FightEndRecord>& fightEnds() const { return m_allEnds; }
	int64_t lastFrameId() const { return m_frameId; }   // issue 4722: the frame id of the last close()
	// issue 4722: the clip instances' ends (ClipEnded) of the last close(), for the trigger stream (not in fightEnds())
	const std::vector<OwnerEnd>& lastClipEnds() const { return m_lastClipEnds; }
	void keepFightEnds(bool on) { m_keepEnds = on; }   // m_allEnds is filled only when on (unitfeed)
	// Issue 4774: LOUD texts of the last close (a refused fight, a hold's overflow); the runner logs them through the core.
	const std::vector<std::string>& lastLoud() const { return m_loud; }
	// Ticket 5117 (1): one plain line per fight's own end in the last close (every fight and every end reason: Natural,
	// Limit, Refused with its text, Gone, Reset), outside the AnimFailed note's first-20-then-every-100th limit: the seq, the
	// EXE's event id, the reason, the record's kind, the frames from its add to its end, whether it waited behind a fight
	// of one of its units, and both sides with their types and, at the end, the controller's hold of each (not held,
	// failed with its code). Log only: the scene says them; nothing else reads them.
	// Ticket 5118 (acceptance 4): the same list carries one plain line per art swap of a held unit in the close (a create of a
	// held key, the Embark's model swap or the table follow of 4739, whose art row or embarked bit differs from the one it
	// replaces): 'units: art swap (5118): unit 0/1001 UNIT_WARRIOR: the land row -> ART_DEF_UNIT_GALLEY (embarked 0 -> 1;
	// the Embark's model swap, frame N)'.
	const std::vector<std::string>& lastFightEndLines() const { return m_endLines; }
	// Issue 4724: units whose fight has ended and whose view is kept while their figures walk back (AnimRunner::returning);
	// the ops that pass for them meanwhile go into the view (a move in mode exe, a removal: the walk back stops there).
	bool keptForReturn(int32_t owner, int32_t id) const { return m_returning.count(std::make_pair(owner, id)) != 0; }
	// Issue 4729: every unit kept for its walk back (the view relists it after the build, so the controller must draw it)
	const std::set<std::pair<int32_t, int32_t>>& returningUnits() const { return m_returning; }
	// Ticket 5066 (a): every unit whose view is kept for a combat waiting behind a walk (relisted and drawn the same way)
	const std::set<std::pair<int32_t, int32_t>>& waitingFightUnits() const { return m_preFrozen; }

private:
	struct Op
	{
		uint16_t kind = 0;
		int32_t owner = -1, id = -1, a2 = 0, a3 = 0, pathLen = 0;
		uint32_t seq = 0;          // issue 4774: the event's seq (0 for an arrive)
		uint16_t flags = 0;        // ticket 5222: the event's EventFlagBits (kind 12's kEventHeadRoute)
		int32_t dest = -1;         // issue 4774: kind 12, the path's last plot
		int32_t combat = -1;       // issue 4774: kinds 25 / 28, the index in m_combats
		bool released = false;     // issue 4774: given back by the hold this frame (not held again)
		bool fightWait = false;    // ticket 5066 (a): waits behind a walk as (or behind) a mover's combat
		bool afterStop = false;    // ticket 5098: a fight's walked advance, given back at its end: waits for the run stop
		bool swap = false;         // ticket 5470: a kUnitCreated that is the attacker's marked model swap (takeSwap)
	};
	// issue 4772: a walk's heading state (mode exe), from its move to its arrive / place / the unit's removal or creation
	struct Walk
	{
		bool haveLast = false;        // a sample taken
		float lastX = 0, lastY = 0;   // the walk's last sample (the root a heading was last measured from)
		bool headed = false;          // a step gave a heading (counted walksNoHeading at the end when false)
		std::vector<c5r::unitanim::TimelineEvent> heldMoves;   // ticket 5176: move events waiting for the first position
		bool coreless = false;        // ticket 5219: opened while the core had no walk of the unit (no arrive asked yet)
		uint32_t moveSeq = 0;         // ticket 5515: the seq of the newest kind 12 given to (or kept in) this walk (0 none)
		// ticket 5237 (rootStopped / rootMoved)
		int8_t stopWanted = 0;        // 1: a stop on the last leg asked, 2: on an earlier leg (given at the close's end)
		bool resumeWanted = false;    // a move asked again (given at the close's end)
		bool stood = false;           // the stand's arrive was given; its facing:
		int8_t stoodFacing = -1;
	};
	void walkStops(const UnitsCore& core, c5r::unitanim::TimelineFrame& out);   // ticket 5237
	// ticket 5802: at the start's close, after the creates: a move for every walk the core holds open
	void startWalks(const UnitsCore& core, c5r::unitanim::TimelineFrame& out, std::set<int64_t>& movedNow);
	// ticket 5196 (flying): the units given `move` for a flight; the changes asked since the last close (true: fly)
	std::set<int64_t> m_flying;
	std::map<int64_t, bool> m_flightWant;
	std::set<int64_t> m_flightGone;   // flying units removed in this close (a create after it gives the move again)
	void flights(const UnitsCore& core, c5r::unitanim::TimelineFrame& out);   // the close's end
	// issue 4774
	struct CombatIn
	{
		SrvFeed::CombatRecord rec;
		std::vector<SrvFeed::CombatMember> members;
		int32_t cityPlot = -1;   // ticket 5062: the attacking city's plot (kind 28's a[3] - 1; -1 not known)
		bool resumed = false;    // ticket 0742: given back after its wait behind a walk (5066 (a)): FightClock::add's resumed
	};
	void fightsFrame(const UnitsCore& core, c5r::unitanim::TimelineFrame& out);
	void endFights(const std::vector<OwnerEnd>& ends, const UnitsCore& core, int64_t frameId, uint64_t frameSeq,
	               std::vector<Op>& released);
	static HeldOp heldOf(const Op& o);
	static Op opOf(const HeldOp& h);
	AnimFightPlayer* m_player = nullptr;
	AnimRunner* m_runner = nullptr;
	std::unique_ptr<FightClock> m_clock;
	double m_airCap = 0;   // ticket 4988 (setAirCap)
	UnitHold m_hold;
	HoldView m_view;
	std::vector<CombatIn> m_combats;
	std::vector<SrvFeed::LateCombatResult> m_late;   // issue 4783: applied at the next close
	void applyLate();                                // issue 4783
	std::vector<std::pair<uint32_t, bool>> m_givenUp;   // ticket 5794: (event id, its 'no fight' line was said)
	void givenUpWaiting();   // ticket 5794: of m_givenUp, the combats behind a walk
	void givenUpInClock(std::vector<OwnerEnd>& ends, c5r::unitanim::TimelineFrame& out);   // ... the clock's fights
	void forgetGivenUp(const char* why);
	std::vector<FightEndRecord> m_lastEnds, m_allEnds;
	std::vector<OwnerEnd> m_lastClipEnds;   // issue 4722
	bool m_keepEnds = false;
	std::vector<std::string> m_loud;
	// ticket 5117 (1): what the end line of a fight names, taken when the clock adds it (the defender's type while its
	// removal is still held), dropped at its end; the end lines of the last close
	struct FightNote
	{
		std::string kind, attacker, defender, behind;
		int32_t ao = -1, au = -1, dob = -1, du = -1;
		int32_t plot = -1;   // ticket 5098: the combat's plot (CombatRecord::plot)
		int64_t addFrame = -1;
	};
	std::map<uint32_t, FightNote> m_fightNotes;
	std::vector<std::string> m_endLines;
	std::string sideText(const UnitsCore& core, int32_t owner, int32_t unit, int32_t city) const;
	std::string heldText(int32_t owner, int32_t unit) const;
	void noteFight(const UnitsCore& core, const SrvFeed::CombatRecord& rec, bool attackerBehind, bool defenderBehind);
	std::set<std::pair<int32_t, int32_t>> m_returning;   // issue 4724: views kept for the walk back
	int64_t m_frameId = -1;
	uint32_t m_lastTakenSeq = 0;   // issue 4774
	// why: when not formed, the first test that refused (issue 4739: the LOUD line of a create not formed names it)
	bool createOf(const UnitsCore& core, int32_t owner, int32_t id, c5r::unitanim::TimelineEvent& ev, std::string* why = nullptr);
	void push(c5r::unitanim::TimelineFrame& out, c5r::unitanim::EventKind k, int32_t owner, int32_t id);
	void endWalk(int64_t key);                                                        // issue 4772
	void walkHeadings(const UnitsCore& core, c5r::unitanim::TimelineFrame& out);     // issue 4772
	std::vector<Op> m_ops;
	std::map<int64_t, int8_t> m_face;   // issue 4772: the facing the timeline gave each held unit (create, arrive, place, turn)
	std::map<int64_t, Walk> m_walks;    // issue 4772: the open walks (mode exe)
	// ticket 5065: the table of kinds held behind a walk (default: 17 and 18); per walking unit the ops behind its walk
	// (feed order); at the walk's end (endWalk) they move to m_afterWalkBack, which goes first at the next close
	std::set<uint16_t> m_afterWalkKinds{SrvFeed::kUnitFortify, SrvFeed::kUnitWork, SrvFeed::kUnitCombat, SrvFeed::kCityCombat};
	std::map<int64_t, std::vector<Op>> m_afterWalkOps;
	std::vector<Op> m_afterWalkBack;
	void holdBehindWalks();   // ticket 5065: the first step of close()
	// ticket 5066 (a): a waiting combat's record (by seq: Op.combat indexes m_combats, which each close clears); per unit of
	// a waiting combat the walk keys whose queues its later ops wait in (every one: a unit two waiting combats name may wait
	// behind two walks, W125); the units whose view was taken for a waiting combat (released when no waiting combat names
	// them and no fight owns them); kind 12s the fights' hold keeps per unit
	std::map<uint32_t, CombatIn> m_afterWalkCombats;
	std::map<int64_t, std::set<int64_t>> m_fightTaint;
	bool taintedQueue(int64_t unitKey, int64_t& walkKey) const;   // a walk key of the unit's whose queue still waits
	std::set<std::pair<int32_t, int32_t>> m_preFrozen;
	std::vector<std::pair<int32_t, int32_t>> m_freezeNow;
	std::set<int64_t> m_fightHeldMoves;
	std::map<int64_t, std::pair<int32_t, uint32_t>> m_fightHeldDest;   // ticket 0987: its last such kind 12 (dest plot, seq)
	bool holdCombatsAfterWalk() const;
	void fightersOf(const SrvFeed::CombatRecord& rec, const std::vector<SrvFeed::CombatMember>& members,
	                std::vector<std::pair<int32_t, int32_t>>& out) const;
	void untaint(int64_t walkKey);              // the queue of walkKey went back: its units' later ops pass again
	void giveBackAfterWalk(std::vector<Op>& back);   // the close's end: back first in m_ops, the combats re-attached
	void preFrozenFrame();                      // ticket 5066 (a): after the fights' ops, views no waiting combat needs
	std::set<int64_t> m_held;
	// issue 4739: per held unit the embarked bit of the input it was created with (or its last embark event); per unit
	// whose create was not formed, the table record's seq it was refused at (tried again only when the record changes)
	std::map<int64_t, bool> m_heldEmbarked;
	std::map<int64_t, std::string> m_heldRow;   // ticket 5118: the art row of that input ("" the land row), for the swap line
	struct ArtBefore                            // ticket 5118: a held unit's bound art before a remove + create
	{
		bool have = false, embarked = false;
		std::string row;
	};
	ArtBefore artBefore(int64_t key) const;
	// ticket 5118: after a remove + create of a held unit, the swap line when its art changed (why null: named by the bit)
	void swapLine(const UnitsCore& core, int32_t owner, int32_t id, const ArtBefore& b, const char* why);
	uint64_t m_artSwaps = 0;
public:
	uint64_t artSwaps() const { return m_artSwaps; }   // ticket 5118: the swap lines given (held units whose art changed)
private:
	std::map<int64_t, uint32_t> m_unformed;
	std::map<int32_t, std::string> m_builds;
	std::string workArgument(int32_t build) const;   // the work action's argument for a build index (unknown: the hammer)
	// ticket 5222 (unit-controller.md 21): per held unit the build of its last kind 18 with a build, kept while its kind 12s
	// carry kEventHeadRoute; erased by the stop (-1), a fortify, an unmarked kind 12, the unit's removal or creation. The
	// arrive of a marked walk gives it again (Action Work) after the arrive. m_routeWalk: the units whose last kind 12 carried
	// kEventHeadRoute (an unmarked kind 12, a fortify, a removal or creation erases it); a kind 18 after a plain move is no
	// route's work (5065's order after a walk)
	std::map<int64_t, int32_t> m_routeBuild;
	std::set<int64_t> m_routeWalk;
	void routeWorkAfterArrive(int32_t owner, int32_t id, c5r::unitanim::TimelineFrame& out);
	// ticket 5461 F1 (civilian-work-pose.md 1.1, 3): per unit the build of its last kind 18 with a build, kept from every
	// event take() sees, also before the controller starts (the load's setup: CvUnit::setupGraphical posts the work of a
	// unit mid-build, and nothing else will until the build ends). Erased by the stop (-1), a fortify on, an embark, the
	// unit's removal or creation (a new creation's own setup posts its work again); cleared by kLoadBegin. A create from
	// the table (the start, a resync, 4739's table follow) gives it right after the create (workRestored).
	std::map<int64_t, int32_t> m_workKept;
	void keepWork(const SrvFeed::Event& e);
	// ticket 5465 F2 (setActivateHolds): per unit its open activate hold (the frame time of its kind 20, whether 1990 was
	// seen playing, the ops waiting in feed order); the units whose kind 20 was taken and not yet closed (activateOpen)
	struct ActivateHold
	{
		double t0Ms = 0;
		bool seen = false;
		std::vector<Op> ops;
	};
	std::map<int64_t, ActivateHold> m_activates;
	std::set<int64_t> m_activateTaken;
	bool m_activateHolds = true;
	bool m_activateBoundLoud = false;
	std::function<bool(int32_t, int32_t, uint16_t, int32_t)> m_playingQuery;
	bool playingNow(int32_t owner, int32_t id, int32_t code = kActivateCode) const;   // 5098: the code asked
	void holdBehindActivates(double tMs);   // after fightsFrame, before the frame's ops
	// ticket 5098 (setAdvanceAfterRunStop): per unit its waiting advance (the frame time of its fight's end, whether 1440
	// was seen playing, the advance and the unit's later ops in feed order)
	struct AdvanceWait
	{
		double t0Ms = 0;
		bool seen = false;
		std::vector<Op> ops;
	};
	std::map<int64_t, AdvanceWait> m_advanceWaits;
	bool m_advanceAfterRunStop = true;
	bool m_advanceBoundLoud = false;
	void holdBehindRunStops(double tMs);   // after fightsFrame, before holdBehindActivates
	std::map<int32_t, std::string> m_playerKey;   // the last PlayerInput given per player (colour|style|era)
	bool m_started = false, m_startPending = false, m_haveFrame = false, m_resync = false;
	bool m_posExe = false;   // issue 4755
	bool m_fightAfterWalk = true;   // ticket 5066 (setFightAfterWalk)
	bool m_swapWaitsBehind = true;  // ticket 5470 (setSwapWaitsBehind)
	std::map<int64_t, uint32_t> m_swapWaiting;   // ticket 5470: per unit its marked swaps taken and not yet applied (a load
	                                             // clears it, the unit's removal erases it)
	bool swapQueued(int64_t key) const;          // ticket 5470: a marked swap of the unit waits in a walk's queue or m_ops
	bool m_moveEndStands = true;    // ticket 5165 (setMoveEndStands)
	bool m_moveWaitsFirstPos = true;   // ticket 5176 (setMoveWaitsFirstPos)
	bool m_corelessWalkEnds = true;    // ticket 5219 (setCorelessWalkEnds)
	bool m_lateEveryCopy = true;       // ticket 5219, the second cause (setLateEveryCopy)
	void endCorelessWalks(const UnitsCore& core, int64_t frameId);   // ticket 5219: the start of close()
	// ticket 5506 (setCorelessQuietByTime): the quiet clock. noteQuietClock runs at every close in mode exe (before
	// endCorelessWalks); corelessQuietMs is the time since posFrame's first close
	bool m_corelessQuietByTime = true;
	bool m_corelessFightQuiet = true;   // ticket 5515 (setCorelessFightQuiet)
	std::deque<std::pair<int64_t, double>> m_quietClock;   // (a close's frame id, m_quietSumMs at that id's first close)
	double m_quietSumMs = 0;       // the capped steps since the clock's (re)start
	double m_quietLastMs = 0;      // the clock of the last close (m_quietHaveMs)
	bool m_quietHaveMs = false;
	void noteQuietClock(double tMs, int64_t frameId);
	double corelessQuietMs(int64_t posFrame) const;
	// ticket 5176: the close's start: kept moves of walks that now have a position, or whose unit a fight in m_ops names
	void giveHeldMoves(const UnitsCore& core, c5r::unitanim::TimelineFrame& out, std::set<int64_t>& movedNow);
	static const uint16_t kOpArrive = 0xFF01;   // issue 4755: an Op that is no feed kind (arrive())
	double m_lastMs = 0;
	bool m_stand = false;   // ticket 5819
	double m_gap = 0;   // ticket 5798: the last closed frame's whole step, seconds (TimelineFrame::dt has at most 0.2 s of it)
	int64_t m_lastFrameId = 0;
	AnimCounters m_c;
};

// The controller on the scene's environment. Every call on one thread.
class AnimRunner
{
public:
	AnimRunner();
	~AnimRunner();
	// files: the install with the mods (the scene's Env); db: its database (bridge tables, Builds); art: the scene's resolver
	// (outlives the runner). False with why: the string databases, the bridge's tables or Builds cannot be read.
	bool open(const c5r::gamefs::GameFiles& files, c5m::TableSource& db, c5r::units::ArtResolver& art, std::string& why);
	bool isOpen() const { return m_open; }
	const std::map<int32_t, std::string>& builds() const { return m_builds; }
	// One frame: players first, then Controller::apply, then every program into the pose source. A frame-level refusal
	// (a non-finite or negative dt): false, why. Per-unit statuses are noted in `core` (AnimFailed).
	bool apply(const c5r::unitanim::TimelineFrame& f, const std::vector<c5r::units::PlayerInput>& players, UnitsCore& core,
	           std::string& why);
	// Issue 4468: the same with the frame's drawn set (the units the scene lists this frame, every wrap copy): the
	// controller steps every held unit's clock and machine but builds programs (and so the pose source's and the figure
	// lines') for the drawn units only (controller.h apply(frame, drawn); unit-controller.md 18). null = every unit.
	bool apply(const c5r::unitanim::TimelineFrame& f, const std::vector<c5r::units::PlayerInput>& players, UnitsCore& core,
	           const std::set<c5r::unitanim::Controller::UnitKey>* drawn, std::string& why);
	c5r::units::PoseSource* pose();
	// The figure lines of one unit for .c5units (the dump and unitfeed): every figure whose program is one sample, as the
	// driver writes them (unit-controller.md 14.2); a figure that blends has no line (.c5units cannot hold a blend).
	void figuresOf(int32_t player, int32_t id, std::vector<c5r::units::FigureInput>& out) const;
	// Also (issue 4772): a walking unit (its `move` applied, no `arrive` / `place` / `create` / `remove` since) is drawn with
	// the facing its last `turn` gave it, before its first turn the facing its last create / arrive / place gave it (the
	// facing it had before the walk), instead of the record's (end) facing; every other unit keeps the build's facing. The
	// walk is followed from the frames apply() took, so the server and unitfeed (both call fillFigures after apply) agree.
	void fillFigures(c5r::units::UnitScene& sc) const;
	// issue 4772: the walk facings apply() follows (WalkFacings above)
	const WalkFacings& walkFacings() const { return m_walkFacings; }
	// 0685: the walking units turned this frame into b.xforms (MergeWalkTurns on this runner's walk facings); after
	// fillFigures, before ApplyUnitXforms. Returns the units merged.
	// 0783: when this runner's placement source is in use (fightPlacement made it) the figures are laid at the drawn yaw
	// there, and only an extra's own heading is composed here
	size_t mergeWalkTurns(BuiltFrame& b) const { return MergeWalkTurns(m_walkFacings, b, m_motionPlace != nullptr); }
	const c5r::unitanim::Controller& controller() const { return m_ctl; }
	// ticket 5298: the pose module behind pose() (its clip cache's counts for the slow frames' line); null before open()
	const c5r::units::ModulePose* poseModule() const { return m_module.get(); }
	// ticket 5298: the same, for the drawing renderer's worker (OpenRun) to warm before the controller's first frame
	c5r::units::ModulePose* poseModule() { return m_module.get(); }
	// ticket 5298: Controller::warmMembers on this runner's controller (the worker, before the controller's first frame)
	size_t warmMembers(const c5r::units::UnitArt& art) { return m_open ? m_ctl.warmMembers(art) : 0; }
	// ticket 5347: Controller::startClips on this runner's controller (the same caller and moment as warmMembers)
	size_t startClips(const c5r::units::UnitArt& art, std::vector<std::vector<std::string>>& out)
	{
		if(!m_open)
		{
			out.assign(art.members.size(), std::vector<std::string>());
			return 0;
		}
		return m_ctl.startClips(art, out);
	}
	// ticket 5347 (unit-controller.md 23.1): the last apply()'s time (QPC ms): before the controller's apply (players, walk
	// facings, the fights' sets and flags, motions), the controller's apply (its parts: Controller::lastTimes), after it
	// (the trigger tap, the programs handed to the pose source, the statuses)
	struct ApplyTimes
	{
		double pre_ms = 0, ctl_ms = 0, post_ms = 0;
	};
	const ApplyTimes& lastTimes() const { return m_times; }
	size_t programs() const { return m_ctl.programs().size(); }
	// Issue 4468: clip durations read ahead (the pre-check's thread) into the graph factory (ClipGraphFactory::seed);
	// returns how many it took. clipLazyReads: the clips the factory read itself since open().
	size_t seedClipDurations(const c5r::unitanim::ClipGraphFactory::Durations& d) { return m_graphs ? m_graphs->seed(d) : 0; }
	size_t clipLazyReads() const { return m_graphs ? m_graphs->lazyReads() : 0; }
	size_t blendPrograms() const { return m_blends; }
	// Issue 4774: the fight clock's player on this controller (CombatRun + ControllerFeedback; AnimFeed::setRunner).
	AnimFightPlayer& fightPlayer();
	// Issue 4774: the feed whose fights run here (AnimFeed::setRunner): apply() sets the core's 'held in a fight' field from
	// its hold, steps every unit a fight names and logs its LOUD texts through the core; fillFigures draws a held unit from
	// its view.
	void attachFeed(AnimFeed* feed) { m_feed = feed; }
	// Issue 4774: the combat tables (ArtDefine_UnitMemberCombats / ...CombatWeapons) read at open(); when they could not be
	// read every fight is refused with this text (the units are drawn as before).
	const std::string& combatTablesWhy() const { return m_combatWhy; }
	// 4783 (W33, C1; MC #8906): the strike rule the tables allow (combatStrikeRule), "" when they could not be read
	std::string combatStrikeRule() const { return m_combatOk ? c5r::unitanim::combatStrikeRule(m_combatInfo) : std::string(); }
	// Issue 4722: the trigger stream's tap (null: no stream, the scene as before), not owned.
	void setTriggerTap(srveffects::AnimTriggerTap* t) { m_tap = t; }
	// Ticket 5731: the fights' tables as the database gave them. A tap's fightArt writes the effects' projectile speeds into
	// them, per unit type and for every later fight; after a switch of ServerCombat to 0 the fights run as after a start with
	// 0. Only while no fight is held.
	void restoreCombatTables() { m_combatTables = m_combatTablesLoaded; }
	const c5r::unitanim::CombatArtTables& combatTables() const { return m_combatTables; }   // ticket 5731: the tests' read
	// Ticket 4737 (rule A, W43): CombatParams::charge_any for the fights this runner starts (true, the default again since
	// ticket 4743 W81, MC #11142: every approaching RunCharge attacker charges, exe-audio.md 13.3; false, the default from
	// 4743 W46 to W81: the 4775 rush-only rule). The host's render_test_units_charge_any; the player's from a bundle's
	// render_config (absent: false, recorded before 4737).
	void setChargeAny(bool v) { m_chargeAny = v; }
	bool chargeAny() const { return m_chargeAny; }
	// Ticket 4735 (rule A, W45): CombatParams::turn_first for the fights this runner starts (true, the default: a figure of a
	// fight whose figures stand turns to face the opponent first, playing the run; false: no turn, the rule before 4735).
	// The host's render_test_units_turn_first; the player's from a bundle's render_config (absent: false, before 4735).
	void setTurnFirst(bool v) { m_turnFirst = v; }
	bool turnFirst() const { return m_turnFirst; }
	// Ticket 4744 (rule A, W49): CombatParams::fight_drawn_figures for the fights this runner starts (true, the default: only
	// the figures a unit's placement draws stand in its fight; false: every held figure, the rule before 4744). The host's
	// render_units_fight_drawn_figures; the player's from a bundle's render_config (absent: false, before 4744).
	void setFightDrawnFigures(bool v) { m_fightDrawn = v; }
	bool fightDrawnFigures() const { return m_fightDrawn; }
	// Tickets 4745 + 4747 (rule A, W53): CombatParams::reform_first for the fights this runner starts (true, the default: a
	// unit whose ReformBeforeCombat names its side re-lays its figures facing the opponent before anyone strikes; false: the
	// rule before 4745). The host's render_test_units_reform_first; the player's from a bundle's render_config (absent: false).
	void setReformFirst(bool v) { m_reformFirst = v; }
	bool reformFirst() const { return m_reformFirst; }
	// Ticket 4742 (rule A, W54): CombatParams::walk_home for the fights this runner starts (true, the default: the survivors
	// walk home inside the fight with their run clip, the fight's OwnerEnd at the last arrival; false: the walk after the
	// fight's end, the rule before 4742). The host's render_test_units_walk_home_in_fight; the player's from a bundle's
	// render_config (absent: false).
	void setWalkHome(bool v) { m_walkHome = v; }
	bool walkHome() const { return m_walkHome; }
	// Ticket 4748 (rule A, W59): CombatParams::city_in_place for the fights this runner starts (true, the default: a melee
	// attacker on a city strikes from where its figures stand; false: it approaches the city's centre first, the rule
	// before 4748). The host's render_test_units_city_in_place; the player's from a bundle's render_config (absent: false).
	void setCityInPlace(bool v) { m_cityInPlace = v; }
	bool cityInPlace() const { return m_cityInPlace; }
	// Ticket 4746 (rule A, W57): CombatParams::ready_after_move for the fights this runner starts (true, the default: a
	// waiting figure enters combat ready 1600 only after a movement, stock's state 2; false: every waiting figure requests
	// 1600, the rule before 4746). The host's render_test_units_ready_after_move; the player's from a bundle's render_config
	// (absent: false).
	void setReadyAfterMove(bool v) { m_readyAfterMove = v; }
	bool readyAfterMove() const { return m_readyAfterMove; }
	// Ticket 4750 (rule A, W61): CombatParams::defend_from_stance for the fights this runner starts (true, the default: a
	// non-answering defender's figure takes stock's phase-2 stance, 1450, before bombard defend; false: 1280 at once, the
	// rule before 4750). The host's render_test_units_defend_from_stance; the player's from a bundle's render_config
	// (absent: false).
	void setDefendFromStance(bool v) { m_defendFromStance = v; }
	bool defendFromStance() const { return m_defendFromStance; }
	// Ticket 5050 (rule A, W65): CombatParams::reform_ends_at_arrival and attack_from_stance for the fights this runner
	// starts (true, the default since 5050 W74, MC #10667 / #10726: phase 1 ends at the last reforming figure's arrival /
	// an attacker's first Ready takes stock's phase-2 stance 1450 first; false: the rules before 5050). The host's
	// render_test_units_reform_ends_at_arrival / render_test_units_attack_from_stance; the player's from a bundle's
	// render_config (absent: false, a bundle recorded before 5050).
	void setReformEndsAtArrival(bool v) { m_reformEndsAtArrival = v; }
	bool reformEndsAtArrival() const { return m_reformEndsAtArrival; }
	void setAttackFromStance(bool v) { m_attackFromStance = v; }
	bool attackFromStance() const { return m_attackFromStance; }
	// Ticket 5057 (rule A, W85): CombatParams::rush_ride_through and defender_waits_first_landing for the fights this
	// runner starts (true, the default, MC #11162: a rush rider lands its hit at its arrival and rides on / the type 2
	// defender waits for the attacker's first landing, stock's behaviour; false: today's route S). The host's
	// render_units_rush_ride_through / render_units_defender_waits_first_landing; the player's from a bundle's
	// render_config (absent: false, a bundle recorded before 5057).
	void setRushRideThrough(bool v) { m_rushRideThrough = v; }
	bool rushRideThrough() const { return m_rushRideThrough; }
	void setDefenderWaitsFirstLanding(bool v) { m_defenderWaitsFirstLanding = v; }
	bool defenderWaitsFirstLanding() const { return m_defenderWaitsFirstLanding; }
	// Ticket 5053 (rule A, W112, design W72 18.26 (d)): CombatParams::death_by_variant and end_after_dying for the fights
	// this runner starts (true, the default since the MC's word of 2026-11-25: a dying figure lasts the death clip its
	// machine plays / the standing figures wait for the dying and a defender leaves 1280 with a shuffle; false: the rules
	// before 5053).
	// The host's render_test_units_death_by_variant / render_test_units_end_after_dying; the player's from a bundle's
	// render_config (absent: false, a bundle recorded before 5053).
	void setDeathByVariant(bool v) { m_deathByVariant = v; }
	bool deathByVariant() const { return m_deathByVariant; }
	void setEndAfterDying(bool v) { m_endAfterDying = v; }
	bool endAfterDying() const { return m_endAfterDying; }
	// Ticket 5059 (rule A, W100): CombatParams::victory_needs_word for the fights this runner starts (true, the default,
	// lead-0042 GO #11696: victory only for a member whose EnableActions carry the word Victory, as stock; none in VP, so
	// no victory pose or vox; false: today's route S, the machine's 1800 alone). The host's render_units_victory_word;
	// the player's from a bundle's render_config (absent: false, a bundle recorded before 5059).
	void setVictoryNeedsWord(bool v) { m_victoryNeedsWord = v; }
	bool victoryNeedsWord() const { return m_victoryNeedsWord; }
	// Ticket 5067 S1 (rule A, W122): CombatParams::type2_phase2 for the fights this runner starts (true, the default since
	// the MC's word #12907: stock's 0.665 s phase 2 before a type 2 fight's charge; false: no phase 2 in a charge fight,
	// route S before 5067). The host's render_units_type2_phase2; the player's from a bundle's render_config (absent: false).
	void setType2Phase2(bool v) { m_type2Phase2 = v; }
	bool type2Phase2() const { return m_type2Phase2; }
	// Ticket 0743 (rule A, W137): CombatParams::melee_reach for the fights this runner starts (true, the default: stock's
	// melee reach and nearest target, unit-combat-server.md 18.44; false: every approach ends MoveRadius short, the rule
	// before 0743). The host's render_units_melee_reach; the player's from a bundle's render_config (absent: false).
	void setMeleeReach(bool v) { m_meleeReach = v; }
	bool meleeReach() const { return m_meleeReach; }
	// Ticket 5061 (rule A, W139): CombatParams::defender_step for the fights this runner starts (true, the default: in a
	// type 2 fight the defender's figures step to stock's reach of the attackers from the first landing on,
	// unit-combat-server.md 18.45; false: the defender strikes from where it stands, the rule before 5061). The host's
	// render_units_defender_step; the player's from a bundle's render_config (absent: false).
	void setDefenderStep(bool v) { m_defenderStep = v; }
	bool defenderStep() const { return m_defenderStep; }
	// Ticket 5069 (rule A, W177): CombatParams::walk_home_nearest for the fights this runner starts (true, the default:
	// the survivors walk home to their places by stock's pairing, unit-combat-server.md 18.50; false: rank i -> place i,
	// the rule before 5069). The host's render_units_walk_home_nearest; the player's from a bundle's render_config
	// (absent: false).
	void setWalkHomeNearest(bool v) { m_walkHomeNearest = v; }
	bool walkHomeNearest() const { return m_walkHomeNearest; }
	// Ticket 0849 (rule A, W192): CombatParams::type2_foot_end_after_dying for the fights this runner starts (true, the
	// default: a type 2 fight's foot attackers wait for the last dying figure, unit-combat-server.md 18.52; false: they
	// walk home after the last landing, the rule before 0849). The host's render_units_type2_foot_end_after_dying; the
	// player's from a bundle's render_config (absent: false).
	void setType2FootEndAfterDying(bool v) { m_type2FootEndAfterDying = v; }
	bool type2FootEndAfterDying() const { return m_type2FootEndAfterDying; }
	// Ticket 5073 (rule A, W197): CombatParams::rush_defender_makes_way for the fights this runner starts (true, the
	// default: a mounted attack's defender makes way in phase 3, ticket 5073 Design; false: it waits for the first
	// landing, the rule before 5073). The host's render_units_rush_defender_makes_way; the player's from a bundle's
	// render_config (absent: false).
	void setRushDefenderMakesWay(bool v) { m_rushDefenderMakesWay = v; }
	bool rushDefenderMakesWay() const { return m_rushDefenderMakesWay; }
	// Ticket 5077 (rule A, W207): CombatParams::rider_stand_by_shuffle for the fights this runner starts (true, the default:
	// a type 2 rider leaves its run by the shuffle, research unit-combat-server.md 18.59; false: the stand straight from the
	// run, the rule before 5077). The host's render_units_rider_stand_by_shuffle; the player's from a bundle's
	// render_config (absent: false).
	void setRiderStandByShuffle(bool v) { m_riderStandByShuffle = v; }
	bool riderStandByShuffle() const { return m_riderStandByShuffle; }
	// Ticket 5159 (rule A; [Extras] FixHitlessCityStrike): CombatParams::hitless_city_strike_lands for the fights this
	// runner starts (true, the default: a hitless 1160 lands at the member's 1100 moments, 5121; false: stock's hold to the
	// limit, research unit-combat-server.md 18.83). The host's render_units_hitless_city_strike; the player's from a
	// bundle's render_config (absent: true).
	void setHitlessCityStrike(bool v) { m_hitlessCityStrike = v; }
	bool hitlessCityStrike() const { return m_hitlessCityStrike; }
	// Ticket 5062 (rule A, W98): a city's own ranged strike names CombatParams::city_effect, the era's projectile VisEffect
	// as stock (Eras.CityBombardEffectTag of the city owner's current era, the DLL's CvCity::GetCityBombardEffectTag; read
	// at open, the era from the core's player record): the effect routes then fly it as a CityVolley and start its
	// ProjectileEnd child, and the EXE plays both VisEffects' SoundEffects (the shot and the miss; research
	// unit-combat-server.md 18.37). True, the default: render_units_trigger_city_shot 1; false: no name, the rule before
	// 5062 byte for byte (the player's from a bundle's render_config, absent: false). Only a city ATTACKER is named: a
	// city's answer in a melee keeps its empty name here (route CityDefence; ticket 5063 names it, setCityAnswer). The era comes from useCore's
	// player records (no core, or the era not known: no name, counted).
	void setCityShot(bool v) { m_cityShot = v; }
	bool cityShot() const { return m_cityShot; }
	void useCore(const UnitsCore* core) { m_eraCore = core; }
	// The tag of an era (EraTypes, the Eras table's ID) as read at open; "" when not known (no Eras table, no row, NULL).
	const std::string& cityBombardTag(int32_t era) const;
	size_t cityBombardTags() const { return m_cityTags.size(); }
	uint64_t cityShotsNamed() const { return m_cityShotsNamed; }      // fights started with a city_effect (5062)
	uint64_t cityShotsUnnamed() const { return m_cityShotsUnnamed; }  // a city attacker left unnamed: era or tag unknown
	const std::string& lastCityShot() const { return m_lastCityShot; }
	// Ticket 5062 (W107): the attacking city's centre. With the switch on, a city attacker's side is placed at its plot's
	// centre (Fight::attackerCityPlot, kind 28's a[3] from the DLL thread) so that the volley has its origin and the
	// routes fly it; no plot known (a recording before 5062, outside the grid) or a centre refused: no centre, the rule
	// before 5062, counted, and one plain line (takeCityLines). Off: never placed (the rule before 5062 byte for byte).
	uint64_t cityCentres() const { return m_cityCentres; }        // city attackers placed at their plot's centre
	uint64_t cityNoCentre() const { return m_cityNoCentre; }      // city attackers left without (no plot, centre refused)
	std::vector<std::string> takeCityLines() { std::vector<std::string> v; v.swap(m_cityLines); return v; }
	// Ticket 5117 (4), 5102's S5102-B: the controller's dead-entry repairs (ControllerOptions::repair_dead_entry), one line
	// per (machine, state, path, value) per controller (Controller::takeDeadEntryLines, a pass-through); the scene says them
	// beside takeCityLines' and counts deadEntryRepairs() on its units 1s line (anim_dead_entry). Logging only.
	// Ticket 5118: the follow lines of setDrawnArtFollowsBound come after the controller's, said the same way (plain).
	std::vector<std::string> takeDeadEntryLines()
	{
		std::vector<std::string> v = m_ctl.takeDeadEntryLines();
		v.insert(v.end(), m_followLines.begin(), m_followLines.end());
		m_followLines.clear();
		return v;
	}
	size_t deadEntryRepairs() const { return m_ctl.deadEntryRepairs(); }
	// Ticket 5118 (unit-combat-server.md 18.100): the drawn art follows the controller's bound art. A unit the controller holds
	// is drawn (fillFigures, after the hold's view) with the art row and the embarked bit of the input the controller bound
	// at its last create (Controller::unitInput), not with the record's, 0973's or the view's, when they differ: the
	// controller's figures are made of that art, and the EXE too draws the model it last built until its Embark record
	// replays. With HiddenEmbarks = 1 the DLL's record changes its embarked bit with no event; a unit whose hide waited behind
	// 0971's teleport hold (0973) is still listed with its old art, the fight that names it freezes that row in its view
	// (HoldView), and the flushed Embark, given by the fight, re-creates the controller's figures with the new art before the
	// fight starts (a create is not a kind the fights' hold keeps): the old row over the new figures for the whole fight,
	// 'figure 2 of 2 (ART_DEF_UNIT_TRANSPORT)' or ClipNotFound in the 4780 soak (test_scene_units heldembark_*). True (the default, a fault fix, D255: no player or host key, stock's behaviour); false: the
	// rule before 5118 byte for byte. One plain line per unit when its drawn art starts to follow (an episode ends when the
	// two agree again or the unit leaves the controller); drawnArtFollows() counts the unit-copies that followed.
	void setDrawnArtFollowsBound(bool v) { m_followBound = v; }
	bool drawnArtFollowsBound() const { return m_followBound; }
	uint64_t drawnArtFollows() const { return m_followCount; }
	// 0685 (diagnostic): with C5_RENDER_UNITS_WALK_LOG=1 (read at open) one line per move / turn / arrive / place / remove
	// of a followed unit and per turning unit per frame; the scene says them with the frame's QPC time. Off: nothing.
	std::vector<std::string> takeWalkLines() { std::vector<std::string> v; v.swap(m_walkLines); return v; }
	// Ticket 5068 (rule A, W176): CombatParams::attacker_step for the fights this runner starts (true, the default: in a
	// type 2 fight every attacking figure charges in phase 3, those without a strike to a rank behind the strikers,
	// unit-combat-server.md 18.49; false: only the figures holding a strike move, the rule before 5068). The host's
	// render_units_attacker_step; the player's from a bundle's render_config (absent: false).
	void setAttackerStep(bool v) { m_attackerStep = v; }
	bool attackerStep() const { return m_attackerStep; }
	// Ticket 0883 (rule A): CombatParams::attacker_step_hold for the fights this runner starts (true, the default: after
	// the first landing a type 2 attacking figure with an own figure close in front keeps a rank behind, stock's;
	// unit-combat-server.md 18.57; false: every such figure closes in to the reach, the rule before 0883). The host's
	// render_units_attacker_step_hold; the player's from a bundle's render_config (absent: false).
	void setAttackerStepHold(bool v) { m_attackerStepHold = v; }
	bool attackerStepHold() const { return m_attackerStepHold; }
	// Ticket 5978 (a parity fix, D255: no options-file key): true, the default: a fight across the seam of a wrapping map has
	// its places taken to the attacker's copy of the map (srv_fight_seam.h), and each unit of it is placed there and
	// drawn at its own root; false: the rule before 5978 (the attackers run the long way round, nobody hits). The host's
	// render_units_fight_across_seam; the player's from a bundle's render_config (absent: false).
	void setFightAcrossSeam(bool v) { m_fightAcrossSeam = v; }
	bool fightAcrossSeam() const { return m_fightAcrossSeam; }
	uint64_t fightsAcrossSeam() const { return m_fightsAcrossSeam; }   // fights with a participant taken over the seam
	// Ticket 0886 step 2 (rule A, W202): CombatParams::answerer_holds for the fights this runner starts (true, the
	// default: an attacker that can answer, stock's types 1 and 4, strikes from where it stands and a type 4 defender's
	// figures come to it, unit-combat-server.md 18.54; false: such an attacker runs up under melee_reach, the rule before
	// 0886). The host's render_units_answerer_holds; the player's from a bundle's render_config (absent: false).
	void setAnswererHolds(bool v) { m_answererHolds = v; }
	bool answererHolds() const { return m_answererHolds; }
	// Ticket 5596: CombatParams::striker_own_target for the fights this runner starts (true, the default: the library's;
	// unit-combat-server.md 18.125). No host key, bundle key or env var: only test_scene_units' fogattack_root_s_off arms
	// (the test-only hold-end-off shape, main's numbers) set false.
	void setStrikerOwnTarget(bool v) { m_strikerOwnTarget = v; }
	bool strikerOwnTarget() const { return m_strikerOwnTarget; }
	// Ticket 5079 (rule A): a unit side of a fight that was not placed in the frame before its fight starts (culled by the
	// camera in the frame the hold named it, so the hold took no view of it and the renderer never placed it: an attacker
	// that comes from off screen) takes its start positions from the controller's input of the unit (plot, facing, seed,
	// damage) and its art (formation and ZOffsets), as a placement of it would have recorded them (research
	// unit-combat-server.md 18.56). True, the default: such a fight has figure motion as one that was on screen; false:
	// both sides without positions (the core's fixed approach, no motion), the rule before 5079. The host's
	// render_units_unplaced_from_table; the player's from a bundle's render_config (absent: false).
	void setUnplacedFromTable(bool v) { m_unplacedFromTable = v; }
	bool unplacedFromTable() const { return m_unplacedFromTable; }
	// Ticket 5063 (rule A, W187): a city DEFENDER answers a melee attack with its own volley, as stock (unit-combat-
	// server.md 18.38, 18.51): the fight names CombatParams::city_effect by the defending owner's era (the 5062 tag and
	// era look-up) and takes CombatParams::city_answer; the routes fly the volley as the city's own strike (CityVolley,
	// 0742's launches). True, the default: render_units_trigger_city_answer 1; false: no name for a city defender and
	// city_answer off, the rule before 5063 byte for byte (the player's from a bundle's render_config, absent: false). A
	// ranged attack is not named (stock's city answers none). The era not known or its tag NULL: no name, counted.
	void setCityAnswer(bool v) { m_cityAnswer = v; }
	bool cityAnswer() const { return m_cityAnswer; }
	uint64_t cityAnswersNamed() const { return m_cityAnswersNamed; }      // melee fights on a city named (5063)
	uint64_t cityAnswersUnnamed() const { return m_cityAnswersUnnamed; }  // ... left unnamed: era or tag unknown
	uint64_t cityAnswersAimed() const { return m_cityAnswersAimed; }      // W190: named, no start positions, aimed (18.51.3)
	uint64_t cityAnswersNoPositions() const { return m_cityAnswersNoPositions; }  // ... and not aimed (not flown)
	const c5m::StringDatabase* strings() const { return m_strings.get(); }   // issue 4728: the stream's bone poser
	// Ticket 0796 (Quick Combat Animations T1, D270 V2; quick_combat.h): every fight this runner starts plays at the rule's
	// rates (the run-up at q.pre_rate, the first strike to its landing plus q.react at 1x, the rest at q.rate): the fight
	// clock, the choreography and the fighters' clip clocks together. Off (q.rate <= 1, the default): every fight at real
	// time, the rule before 0796 byte for byte. The scene's UnitsOptions::quickCombat (render_test_units_quick_combat).
	void setQuickCombat(const c5r::unitanim::QuickCombat& q) { m_quick = q; }
	const c5r::unitanim::QuickCombat& quickCombat() const { return m_quick; }

	// ---- Issue 4724: the fights' figure motion (4776) ----
	// The drawing renderer's placement source: FightPlacement over the module's own placement (makeModulePlacement of the
	// same install), made at the first call; the formation table for the start positions is read from the same install
	// (FormationTable::load, the module's rule). Null when the formations cannot be read (motionWhy() says why): the host
	// then keeps the module's own placement and fights run without positions.
	c5r::units::PlacementSource* fightPlacement(const c5r::gamefs::GameFiles& files, const std::wstring& installRoot);
	const std::string& motionWhy() const { return m_motionWhy; }
	// The frame's height field (the host, before apply): the fights that start in this frame are positioned on it.
	void setGrid(const c5r::heightfield::HeightGrid* g) { m_grid = g; }
	// A unit whose fight ended and whose figures still walk back (placed in the last frame, not yet all in their slots,
	// under kReturnLimit s since the end). AnimFeed keeps its view meanwhile.
	bool returning(int32_t player, int32_t id) const;
	// Ends a unit's walk back now (AnimFeed: its removal or its move in mode exe passed).
	void stopReturn(int32_t player, int32_t id);
	// The unit's motion: its clock (seconds from its fight's start) and whether its fight has ended. False: none.
	bool motionOf(int32_t player, int32_t id, double& t, bool& ended) const;
	const MotionCounters& motionCounters() const { return m_mc; }

private:
	srveffects::AnimTriggerTap* m_tap = nullptr;   // issue 4722
	friend class ControllerFightPlayer;   // issue 4774 (srv_units_anim.cpp)
	friend class MotionPlacement;         // issue 4724 (srv_units_anim.cpp)
	struct Motion
	{
		std::shared_ptr<const c5r::unitanim::FightMotion> motion;
		double t = 0;              // seconds from the fight's start
		bool ended = false;        // the fight ended: the walk back
		bool settled = false;      // a placement found every figure in its slot
		uint64_t tSeq = 0;         // the frame seq whose step t already holds
		uint64_t placedSeq = 0;    // the frame seq of its last placement (0: never)
		bool walked = false;       // ticket 4742: a placement after the fight's end still moved a figure (residualWalks)
		float seamX = NAN;         // ticket 5978: the attacker's centre, whose copy of the map the motion is in (NAN: no rule)
	};
	void setMotion(int32_t player, int32_t id, std::shared_ptr<const c5r::unitanim::FightMotion> m, double t, bool ended, float seamX);
	void dropMotion(int32_t player, int32_t id);
	bool returningKey(int64_t key) const;
	std::map<int64_t, Motion> m_motions;                         // issue 4724: per unit
	std::map<int64_t, c5r::units::PlacementInput> m_placeIn;     // issue 4724: the last drawn placement input of a fighter
	struct PlaceTrace                                            // ticket 5063 (W191, research 18.51.4): a unit's last
	{                                                            // placement request, for the line of a named answer
		uint64_t seq = 0;                                        // without start positions (the follow-up's trigger data)
		bool named = false;                                      // the hold named it then (m_fightFlags)
		bool art = false;                                        // the request carried its art
	};
	std::map<int64_t, PlaceTrace> m_placeTrace;                  // ticket 5063 (W191): per unit key
	// Ticket 5079 (diagnostic, C5_RENDER_UNITS_LIST_TRACE=1, read at open; off: nothing kept, nothing said): each unit's
	// place in the frames' drawn sets (the build's lists after the cull and the fog filter), added to 5063's line of a
	// named answer without start positions, to tell why its attacker was not placed (research 18.51.4's open item)
	struct ListTrace
	{
		uint64_t drawnSeq = 0;   // the last frame whose drawn set held it (0: none seen)
		uint64_t lostSeq = 0;    // the last frame in which it left the drawn set (0: never)
		std::string lostWhy;     // the table's word on it in that frame (listState)
		uint64_t namedSeq = 0;   // the frame the hold last named it (0: not named)
	};
	bool m_listTraceOn = false;
	std::map<int64_t, ListTrace> m_listTrace;
	std::set<int64_t> m_lastDrawn;
	const UnitsCore* m_listCore = nullptr;                       // the core of the last apply (the line's table read)
	std::string listState(int64_t key) const;                    // the table's word on a unit now (ticket 5079)
	std::unique_ptr<c5r::units::PlacementSource> m_modulePlace;  // issue 4724
	std::unique_ptr<c5r::unitanim::FightPlacement> m_fightPlace; // issue 4724
	std::unique_ptr<c5r::units::PlacementSource> m_motionPlace;  // issue 4724: the source the renderer calls
	c5r::units::FormationTable m_formations;                     // issue 4724
	bool m_motionTried = false;                                  // issue 4724
	std::string m_motionWhy;                                     // issue 4724
	const c5r::heightfield::HeightGrid* m_grid = nullptr;        // issue 4724: this frame's (setGrid)
	uint32_t m_width = 0;                                        // issue 4724: the map's width (plot index -> x, y)
	uint64_t m_seq = 0;                                          // issue 4724: the last applied frame's seq
	std::vector<std::string> m_motionLoud;                       // issue 4724: logged at the next apply
	MotionCounters m_mc;                                         // issue 4724
	AnimFeed* m_feed = nullptr;           // issue 4774
	std::set<int64_t> m_fightFlags;       // issue 4774: the units whose 'held in a fight' field this runner set
	c5r::unitanim::CombatArtTables m_combatTables;   // issue 4774
	c5r::unitanim::CombatArtTables m_combatTablesLoaded;   // ticket 5731: as loadCombatTables gave them (restoreCombatTables)
	bool m_combatOk = false;              // issue 4774
	c5r::unitanim::CombatTablesInfo m_combatInfo;   // 4783 (W33, C1)
	std::string m_combatWhy;              // issue 4774
	c5r::unitanim::ClipGraphFactory::Durations m_fightDurs;   // issue 4774: clip durations the fights asked for
	std::unique_ptr<AnimFightPlayer> m_fightPlayer;           // issue 4774
	bool m_chargeAny = true;                                  // ticket 4737 (setChargeAny); true again since 4743 W81
	bool m_turnFirst = true;                                  // ticket 4735 (setTurnFirst)
	bool m_fightDrawn = true;                                 // ticket 4744 (setFightDrawnFigures)
	bool m_reformFirst = true;                                // tickets 4745 + 4747 (setReformFirst)
	bool m_walkHome = true;                                   // ticket 4742 (setWalkHome)
	bool m_cityInPlace = true;                                // ticket 4748 (setCityInPlace)
	bool m_readyAfterMove = true;                             // ticket 4746 (setReadyAfterMove)
	bool m_defendFromStance = true;                           // ticket 4750 (setDefendFromStance)
	bool m_reformEndsAtArrival = true;                        // ticket 5050 (setReformEndsAtArrival; on since W74)
	bool m_attackFromStance = true;                           // ticket 5050 (setAttackFromStance; on since W74)
	bool m_rushRideThrough = true;                            // ticket 5057 (setRushRideThrough)
	bool m_defenderWaitsFirstLanding = true;                  // ticket 5057 (setDefenderWaitsFirstLanding)
	bool m_deathByVariant = true;                             // ticket 5053 (setDeathByVariant; on, MC 2026-11-25)
	bool m_endAfterDying = true;                              // ticket 5053 (setEndAfterDying; on, MC 2026-11-25)
	bool m_meleeReach = true;                                 // ticket 0743 (setMeleeReach; on)
	bool m_defenderStep = true;                               // ticket 5061 (setDefenderStep; on)
	bool m_victoryNeedsWord = true;                           // ticket 5059 (setVictoryNeedsWord)
	bool m_type2Phase2 = true;                                // ticket 5067 S1 (setType2Phase2; on, MC #12907)
	bool m_cityShot = true;                                   // ticket 5062 (setCityShot)
	bool m_walkHomeNearest = true;                            // ticket 5069 (setWalkHomeNearest; on)
	bool m_type2FootEndAfterDying = true;                     // ticket 0849 (setType2FootEndAfterDying; on)
	bool m_rushDefenderMakesWay = true;                       // ticket 5073 (setRushDefenderMakesWay; on)
	bool m_riderStandByShuffle = true;                        // ticket 5077 (setRiderStandByShuffle; on)
	bool m_hitlessCityStrike = true;                          // ticket 5159 (setHitlessCityStrike; on)
	const UnitsCore* m_eraCore = nullptr;                     // ticket 5062 (useCore): the city owner's era
	std::vector<std::string> m_cityTags;                      // ticket 5062: Eras.CityBombardEffectTag by ID ("" = NULL)
	uint64_t m_cityShotsNamed = 0, m_cityShotsUnnamed = 0;    // ticket 5062
	std::string m_lastCityShot;                               // ticket 5062
	uint64_t m_cityCentres = 0, m_cityNoCentre = 0;           // ticket 5062 (W107)
	std::vector<std::string> m_cityLines;                     // ticket 5062 (W107): plain lines, the scene says them
	bool m_walkLog = false;                                   // 0685 (diagnostic): C5_RENDER_UNITS_WALK_LOG=1
	std::vector<std::string> m_walkLines;                     // 0685 (diagnostic): the scene says them
	bool m_attackerStep = true;                               // ticket 5068 (setAttackerStep; on)
	bool m_attackerStepHold = true;                           // ticket 0883 (setAttackerStepHold; on)
	bool m_fightAcrossSeam = true;                            // ticket 5978 (setFightAcrossSeam; on)
	uint64_t m_fightsAcrossSeam = 0;                          // ticket 5978
	bool m_answererHolds = true;                              // ticket 0886 (setAnswererHolds; on)
	bool m_strikerOwnTarget = true;                           // ticket 5596 (setStrikerOwnTarget; on)
	bool m_unplacedFromTable = true;                          // ticket 5079 (setUnplacedFromTable; on)
	std::vector<c5r::units::PlayerInput> m_lastPlayers;       // ticket 5079: the last apply's player rows (art resolve)
	// ticket 5079: a unit's placement input from the controller's input and its art, as MotionPlacement records a drawn one
	bool tableInput(int32_t owner, int32_t id, c5r::units::PlacementInput& in, std::string& why);
	bool m_cityAnswer = true;                                 // ticket 5063 (setCityAnswer; on)
	uint64_t m_cityAnswersNamed = 0, m_cityAnswersUnnamed = 0;   // ticket 5063
	uint64_t m_cityAnswersNoPositions = 0;                       // ticket 5063 (W190): named answers without start positions, not aimed
	uint64_t m_cityAnswersAimed = 0;                             // ticket 5063 (W190): ... aimed at the centres (answerAim)
	bool m_open = false;
	std::unique_ptr<c5r::units::GameFilesProvider> m_provider;
	std::unique_ptr<c5m::StringDatabase> m_strings;
	std::unique_ptr<c5r::units::ModulePose> m_module;
	std::unique_ptr<c5r::unitanim::ControllerPose> m_pose;
	std::unique_ptr<c5r::unitanim::ResolverArtSource> m_art;
	std::unique_ptr<c5r::unitanim::ClipGraphFactory> m_graphs;
	c5r::unitanim::BridgeTables m_tables;
	std::unique_ptr<c5r::unitanim::ActionBridge> m_bridge;
	c5r::unitanim::Controller m_ctl;
	std::map<int32_t, std::string> m_builds;
	std::set<int64_t> m_failed;   // units whose failure was counted (an episode ends when the unit is Ok or gone)
	size_t m_blends = 0;
	ApplyTimes m_times;   // ticket 5347
	WalkFacings m_walkFacings;   // issue 4772
	std::map<int64_t, float> m_walkRates;   // 0685: a unit's turn rate (turns per second) by UnitKeyOf, read once
	uint64_t m_walkYawPlaced = 0;           // 0783: placements turned to a walk's drawn yaw (MotionPlacement)
	c5r::unitanim::QuickCombat m_quick;     // ticket 0796 (setQuickCombat; off)
	void followBound(c5r::units::UnitInput& u) const;    // ticket 5118: fillFigures' step for one unit
	bool m_followBound = true;                            // ticket 5118 (setDrawnArtFollowsBound; on)
	mutable uint64_t m_followCount = 0;                   // ticket 5118: unit-copies drawn with the bound art
	mutable std::set<int64_t> m_following;                // ticket 5118: units in a follow episode (one line each)
	mutable std::vector<std::string> m_followLines;       // ticket 5118: taken by takeDeadEntryLines
public:
	uint64_t walkYawPlaced() const { return m_walkYawPlaced; }   // 0783
};

// The timeline as a file (TEST ONLY render_test_units_anim, and unitfeed's timeline.c5anim): the frames applied so far,
// players by their first record, scene "-" (every unit is a create event), seed 0, mode free.
class AnimRecord
{
public:
	void add(const c5r::unitanim::TimelineFrame& f, const std::vector<c5r::units::PlayerInput>& players);
	bool dirty() const { return m_dirty; }
	size_t frames() const { return m_tl.frames.size(); }
	// writeTimelineFile into path.tmp, then a replacing rename. False with why (the writer's refusal or the file).
	bool write(const std::wstring& path, std::string& why);

private:
	c5r::unitanim::Timeline m_tl;
	std::set<int32_t> m_players;
	bool m_dirty = false;
};

}  // namespace srvunits
