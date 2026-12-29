// srv_units_core.h - the CPU part of the server's unit scene (epic 0375, issue 4454): the tables, the allocator's feed,
// the fades, the cull, the colour / art style / era lookups and the UnitScene of a frame. Written 2026-11-15 for this
// repository (GPL-3.0-or-later). Design: research/05-graphics-composition/unit-server-scene.md sections 3, 5, 9, 10.
//
// No device here: srv_units_scene.cpp wraps it with the pre-check, the drawing renderer and the dump (SceneUnits), and the
// tests (server/tests/units/) drive it with synthetic batches. Every call on one thread (the render thread).
#pragma once
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "srv_units_scene.h"
#include "srv_units_seed.h"
#include "c5models/art.h"
#include "c5r/gamefs/gamefiles.h"
#include "c5r/heightfield/heightfield.h"
#include "c5r/units/units.h"

namespace srveffects { class TriggerStream; }   // srv_trigger_stream.h (ticket 5062, W107: the probe's triggerStream)

namespace srvunits {

// The scene's named statuses (note section 10; the allocator's four are counted here as the allocator reports them).
// Statuses after kFrameFailed were added by 4454 (2026-11-15, note 10): every input the scene cannot map is named.
enum class Status : uint8_t
{
	kPrecheckFailed = 0,   // a pre-check entry not Ok, the module's open failing, the database unreadable: D125's route
	kUnitRefused,          // prepare gave a unit a status other than Ok: that unit not drawn this frame
	kColourUnknown,        // a player's colour index has no PlayerColors row: that player's units not drawn
	kFeedOutOfOrder,       // a unit event's seq not above the last taken, a path index outside the batch, a table record
	                       // newer than the batch (the feed's CopyUnits contract): the event skipped
	kUnknownRemoval,       // (allocator) kind 14 for a key not held outside a load
	kKnownCreation,        // (allocator) kind 11 for a held key outside an era change
	kCombatHoldAmbiguous,  // (allocator) decision 14
	kAllocatorOutOfStep,   // (allocator) a dropped event or an event the rules cannot place
	kPlayerUnknown,        // a unit whose owner has no player record: not drawn
	kUnitTypeUnknown,      // a unit type index with no Units row: not drawn
	kPlayerArtUnknown,     // a player's civilization / art style / era index with no row: that player's units not drawn
	kSeedMissing,          // a listed unit the allocator holds no seed for: not drawn (never a seed of ours)
	kPlotUnknown,          // a unit plot outside the feed's grid (or no grid yet): not drawn
	kFrameFailed,          // prepare or draw returned a frame-level error: no units this frame, readiness cleared
	kReflectionMatrixMissing,   // (4455) render_units_passes=1 but no ShadowMatrix1 for the frame: no reflection pass
	kAnimFailed,           // (4456) the controller gave a unit a status other than Ok (unit-controller.md 5): no program, so
	                       // the module refuses its figures and it is not drawn; counted once per episode of the unit
	kAnimUnavailable,      // (4456) the controller cannot open on the database (string databases, bridge tables, Builds) or
	                       // refused a frame: D125's route at start (as PrecheckFailed), never figures of our choosing
	kCount
};
const char* statusName(Status s);
// The allocator's statuses as the scene counts them (kOk -> kCount: not a status).
Status statusOfSeed(SeedStatus s);

typedef std::function<void(const char* line)> LogFn;
class AnimFeed;   // srv_units_anim.h (issue 4456)

// The feed as the scene reads it (SrvFeed in server.exe, a fake in the tests).
struct FeedPort
{
	virtual ~FeedPort() {}
	virtual void copyUnits(std::vector<SrvFeed::UnitRecord>& out, uint32_t& unitTableGen) = 0;
	virtual void copyPlayers(std::vector<SrvFeed::PlayerRecord>& out) = 0;
	virtual bool unitDatabase(std::wstring& path, uint32_t& gen) = 0;
};
FeedPort& LiveFeedPort();   // SrvFeed::CopyUnits / CopyPlayers / GetUnitDatabase

// The database's type index -> Type maps (the DLL's type index = the table's ID column; Units, PlayerColors,
// Civilizations, Eras, ArtStyleTypes). load(): NotFound naming the table when one cannot be read.
struct Lookups
{
	std::map<int32_t, std::string> units, colours, civs, eras, artStyles;
	std::map<int32_t, std::string> minorCivs;   // issue 4460 (A1): MinorCivilizations (ID, Type), a city-state's art key
	// ---- issue 4469: the embarked art (unit-server-scene.md 3.2, the embarked row; unit-controller.md 17.3) ----
	// Civilizations ID -> the embarked graphic override the DLL gives a player of that civilization (CvPlayer::init: a
	// leader trait with EmbarkedAllWater -> ART_DEF_UNIT_U_POLYNESIAN_WAR_CANOE, else EmbarkedToLandFlatCost ->
	// ART_DEF_UNIT_U_DANISH_LONGBOAT; through Civilization_Leaders and Leader_Traits).
	std::map<int32_t, std::string> embarkOverride;
	int32_t lastEmbarkArtEra = -1;   // Defines LAST_EMBARK_ART_ERA (VP: 4); -1 = not read
	int32_t allWaterEra = -1;        // the lowest Eras ID of a technology with EmbarkedAllWaterPassage (VP: 3); -1 = none
	std::string embarkWhy;           // non-empty: the embarked art tables could not be read (then no embarked unit is drawn)
	// Issue 0439: ArtDefine_UnitInfos Type by srv_feed.h EmbarkArtHash24 (the feed's override hash, kind 21 a[3]); a
	// hash two Types share maps to "" (ambiguous: refused, never guessed). Empty when the table could not be read.
	std::map<uint32_t, std::string> artByHash24;
	std::string artHashWhy;          // non-empty: ArtDefine_UnitInfos could not be read (an override from the feed is refused)
	// Issue 4986 (hunk H1): Units ID -> AirInterceptRange (a NULL cell: 0), for the unit extras through UnitExtrasFrame;
	// read by load, optional there (a failure leaves airInterceptWhy set and the map empty).
	std::map<int32_t, int32_t> airInterceptRange;
	std::string airInterceptWhy;
	// Issue 4986 (MC #11389): UnitPromotions.Type of every promotion with AirInterceptRangeChange != 0 (none in VP; a mod's),
	// which the range above does not include; airInterceptPromotionsWhy: the column could not be read (not checked).
	std::vector<std::string> airInterceptPromotions;
	std::string airInterceptPromotionsWhy;
	bool load(c5m::TableSource& db, std::string& why);
	// Issue 4469: the embarked art tables (called by load; optional there: a failure leaves embarkWhy set, load succeeds).
	bool loadEmbark(c5m::TableSource& db, std::string& why);
	bool empty() const { return units.empty(); }
};

// Issue 4469: the art row the EXE draws for an embarked unit (unit-server-scene.md 3.2, the embarked row [C, the EXE's
// GameplayUnitEmbark handler read 2026-11-16; L at the water camera]): the owner's embarked graphic override when it has
// one (in every era); else ART_DEF_UNIT_TRANSPORT from the team's era LAST_EMBARK_ART_ERA on; else
// ART_DEF_UNIT_GALLEON when the team can embark across all water (a technology with EmbarkedAllWaterPassage); else
// ART_DEF_UNIT_GALLEY. The feed does not carry the team's all-water flag, so an era from allWaterEra up to
// LAST_EMBARK_ART_ERA is refused (false, `why` names it), never guessed; below allWaterEra no team holds such a technology
// (researching one moves the team's era to the technology's). `civilization` < 0 = no override (a city-state, the
// barbarians). False with `why` when the tables are missing.
bool EmbarkedRow(const Lookups& l, int32_t civilization, int32_t era, std::string& row, std::string& why);
// Issue 0439: the same with the inputs the feed read at the unit's embark (kind 21 a[3], srv_feed.h EmbarkArtBits). With
// kEmbarkArtRead set the EXE's rule runs on them in full: the override when it names an ArtDefine_UnitInfos Type (by
// its hash; a hash no Type has is an override that names no art define, which the EXE ignores; a hash two Types share
// is refused); else TRANSPORT from LAST_EMBARK_ART_ERA on; else GALLEON with the all-water passage, GALLEY without. Bits
// without kEmbarkArtRead: EmbarkedRow above (the database's override, the Renaissance gap refused).
bool EmbarkedRow(const Lookups& l, int32_t civilization, int32_t era, uint32_t bits, std::string& row, std::string& why);

// What one player gives its units (resolved from its PlayerRecord through the Lookups).
struct PlayerArt
{
	bool have = false;           // a player record exists
	bool colourOk = false, artOk = false;
	c5r::units::PlayerInput in;  // colour, art_style, era (valid where the flags say)
	std::string why;             // the first unknown index (for the LOUD line)
};

// One unit's visibility fade (note 3.2): from its last kUnitVisibility.
struct Fade
{
	bool have = false;           // a kUnitVisibility seen since the unit's creation
	bool visible = false;
	double t0Ms = 0;             // the drain time of that event (the frame clock)
	float blendMs = 0;           // blendTime (seconds in the event) x 1000
};
// The listed state and palette row 1 of a unit at time tMs: listed false = not drawn. No event: listed = flagVisible,
// (1, 0, 0). Visible, blend > 0: (0, 1, p), p = clamp((t - t0) / blend, 0, 1), staying (0, 1, 1) after (stock's row 1 of a
// unit that came into view, unit-renderer.md 10.3 [L]); visible, blend 0: (1, 0, 0) at once [I]. Hidden, blend > 0:
// (1, 0, p) while p < 1, then not listed; hidden, blend 0: not listed at once.
bool fadeState(const Fade& f, bool flagVisible, double tMs, float& from, float& to, float& p, bool& running);

// The camera of the cull and of the pass: vp = view x proj (row vectors), wrap = the wrap period (0: none).
struct CullCamera
{
	float vp[16] = {};
	float wrap = 0;
	bool valid = false;
};
// Issue 4457 / 4456: the cull camera of a frame (vp = view[0] x proj; valid = every element finite), as UnitsHost::beginFrame
// forms it; unitfeed calls the same function.
CullCamera CullOf(const UnitsCamera& cam);
// The box [x0, x1] x [y0, y1] x [z0, z1] is not entirely outside one clip plane of vp (conservative).
bool boxInView(const float vp[16], float x0, float y0, float z0, float x1, float y1, float z1);
// The cull's box per plot: the plot centre +- kCullRadius in x and y, z from 0 to kCullTop (the terrain's highest
// sample is 255 x sz = 51 world units at sz 0.2; a unit's figures stand within a plot and below 60 units over it) [I].
const float kCullRadius = 64.0f;
const float kCullTop = 160.0f;
// The hold table of decision 14 (a): issue 4462 (2026-11-16), the table that covers both paths' measurements
// (unit-formations.md 12.7.7 (1): 7 melee samples 3.76-4.94 s, 7 ranged 3.61-4.18 s, from the dying unit seen; stock
// path 12.7.6 (5) by 4453, product path by 4458). Was 4460's stock-path table, melee 4.6 s, ranged 3.7 s, band 0.4 s.
const double kHoldMeleeSec = 4.3, kHoldMeleeBandSec = 0.6;
const double kHoldRangedSec = 3.9, kHoldRangedBandSec = 0.35;

// Issue 4981: a unit extra's turn and scale of one listed unit, applied to its prepared plan (ApplyUnitXforms).
struct UnitXform
{
	bool heading = false;
	float yaw = 0;                // radians about +z (the placement's yaw)
	float scale = 1;
	float lift = 0;               // issue 4986 (H2): world units added to z after the turn and the scale
};

// One frame's lists: copies[k + 1] = the units drawn in wrap copy k (k = -1, 0, +1; a unit shows in copy k at x + k W).
struct BuiltFrame
{
	c5r::units::UnitScene copies[3];
	size_t listed = 0, culled = 0, notDrawn = 0;
	bool fading = false;          // a fade is running in this frame
	std::map<int64_t, UnitXform> xforms;   // issue 4981: by UnitKeyOf; empty without a unit extra
	std::vector<int64_t> smoke;            // ticket 4989: the listed (not culled) units an extra smokes (UnitOverride::smoke),
	                                       // by UnitKeyOf in table order; empty without such an extra
};

// Issue 4981: each prepared unit of `plan` with an entry in `xforms` turned to its yaw and scaled about its pivot (the
// placement's root, z the mean of its figures' z): every bone row triple of its palette blocks and the world rows of its
// material-87 draws, w -> P + s Rz(yaw - placement yaw) (w - P). Returns the units changed.
size_t ApplyUnitXforms(c5r::units::FramePlan& plan, const std::map<int64_t, UnitXform>& xforms);

// ---- epic 0040, issue 4755: the root position source exe (unit-server-scene.md 17) --------------------------------------
// In mode exe (server.cfg render_units_positions=exe, UnitsOptions::positionsExe) a unit's root is its newest kind-6 position
// record (SrvFeed::kUiMirror with flags 6: plot = the player, turn 0 a position / 1 an arrival, a[0] the unit id, a[1..3] x,
// y, z as float bits; contract 3.3, proxy-design.md 24.6); an arrival snaps it to its plot centre; a unit with no record
// stands at its plot, except a walking unit before its first position, which stands at the plot it left. A kind 12 opens a
// walk (the controller's `move`), its arrival record closes it (`arrive`, never in the move's frame). F9's rule: a walk with
// no position for kWalkQuietFrames drawn EXE frames (kWalkStartQuietFrames before its first one) is ended (`arrive`, the
// unit at its plot) and counted; a teleport or a rebase (kinds 13 / 30: the controller's `place`) ends it too. Frames are
// the composite's frame ids (the EXE's Present count), so the server and unitfeed count them alike.
// Ticket 0974 (unit-server-scene.md 17.8): before the walk's first position the bound counts game turns, never frames
// (0971's bound below): under AiSkipVisualDrain the EXE holds queue B, and with it an AI walk's first position, for a
// whole AI phase (up to 245 frames), so a frame bound ended the walk with the unit at its new plot ahead of its flag. A
// walk with no position is ended once a unit event of turn kHoldTeleportTurns or more after its newest kind 12 is taken;
// kWalkStartQuietFrames is left only for a walk with no game turn known (none since the start or a load).
// Ticket 5150 (unit-combat-server.md 18.x; 5139 (2c) [L]): F9's bounds count TIME, not drawn frames. At the AI phase's ~286
// drawn frames a second 30 frames were about 0.105 s, shorter than the EXE's own pauses inside one walk (the first position
// of a leg 0.164 s after its dispatch, an embark pause on its plot 0.1-0.4 s), so F9 ended walks the EXE still played. The
// quiet time is the sum, over the frames noted since the newest position (or the kind 12), of each frame's step capped at
// kWalkQuietDtCapMs (a stall, with no EXE frames and so no positions, counts as one capped step), restarted when the clock
// or the frame ids go back. kWalkQuietMs after a position (30 frames at 60 frames a second), kWalkStartQuietMs before the
// first one where 0974's turn bound does not apply (no game turn known, a leg's gap). A walk whose attacker's combat waits
// behind it (fightBehind: a combat record of this walk names the unit as its attacker) with no leg of it left before the
// fight (legs <= 1) ends kWalkFightQuietMs after its last position: the EXE starts RunCombatSim right after the walk's last
// position and posts no arrival before it [L, 5139's stock timeline], and the server's fight waits behind the walk (5066
// (a)) until F9 ends it, so the bound is its start; 500 ms there would start it later than at 30 frames at high rates. The
// clock is UnitsHost's frame clock (cam.nowMs), a bundle's recorded nowMs in unitfeed. With that, F9's end of a walk whose
// advance waits behind its fight (5151's moveAfterFight, under setArrivalKeepsAdvance) keeps its newest root as 5151's
// arrival does (counted quietKeptForAdvance): live F9, not an arrival, ends that walk. Off (setWalkQuietByTime(false)):
// main's frame bounds kWalkQuietFrames / kWalkStartQuietFrames and main's F9 end, byte for byte.
const int64_t kWalkQuietFrames = 30;
const int64_t kWalkStartQuietFrames = 120;
const double kWalkQuietMs = 500.0;
const double kWalkStartQuietMs = 2000.0;
const double kWalkFightQuietMs = 100.0;
const double kWalkQuietDtCapMs = 100.0;
// Ticket 0971 (pan-coherence.md 7.4 F-A, unit-server-scene.md 17.6): in mode exe a teleport or rebase (kinds 13 / 30) does
// not move the figure before the EXE does. The unit stays at its newest position (its last EXE root) or, without one, at
// the plot it stood on before the batch, until the EXE posts a position for it (the EXE moves its unit, and the flag with
// it, only when it dispatches queue B: under AiSkipVisualDrain once per AI phase). The hold also ends at an arrival record,
// the walk's F9 end, a creation, a removal and a load; a hide (kind 24, visible 0) and an embark or disembark (kind 21: no
// boat drawn on land) end it only when ticket 0973's queue does not take them (below). A teleport is not held while the
// unit is hidden at the teleport (ticket 0973: as drawn, the table before the batch with the batch's events before it; 0971
// read the table after the batch), or after an embark until the unit's next position. The bound (a teleport the EXE never
// shows) counts game turns, not frames: a hold ends once a unit event of turn kHoldTeleportTurns or more after its newest
// teleport is taken (the unit then at its plot, as before 0971).
const int32_t kHoldTeleportTurns = 2;
// Ticket 5802 (UnitsCore::setLateWalks): how long after a switch to mode exe a candidate's first position still opens its
// walk. A walk under way posts a position every EXE frame; the bridge's listeners go in at the first Lua call after a start
// with ServerUnits = 0 (the EUI flags call at each plot step), so the first position comes within a plot step [I]; a walk of
// 20 plots takes about 10 s [I].
const double kLateWalkWindowMs = 10000.0;
// Ticket 0973 (unit-server-scene.md 17.7): in mode exe the unit's visual events wait behind its teleport hold, as the EXE's
// queue B holds them behind the teleport records (under AiSkipVisualDrain for a whole AI phase). While a unit is held, a hide
// or show (kind 24), an embark or disembark (21), a death in combat (15) or a removal (14) is queued, and so is every later
// event of the unit (feed order) but a creation (11), a walk (12), a combat naming it (25 / 28) and a load (32), which give the
// queue back first. While events wait the unit is drawn as the EXE has it: the visible, embarked and dead bits it had before
// the first queued event, a removed unit from its last record (a "ghost", with its seed), its fade and embarked art unchanged;
// the controller gets none of them. The EXE's positions give the queue back step by step: one position per teleport it
// replays (the held teleports before the first queued event, then each queued teleport), each giving the events up to the
// next queued teleport; an arrival record, the bound (kHoldTeleportTurns game turns after the newest held or queued event),
// F9's end of a walk, a combat naming the unit and a kOverflow give the rest at once; a load drops it. Once a combat names a
// unit its later visual events pass for the rest of that hold (the fights take them as before). Off (setHoldVisuals(false)):
// 0971's rule, byte for byte.
// Ticket 5137 (unit-combat-server.md 18.x, fork #36): in mode exe a combat (25 / 28) that names a unit held by a teleport
// ends that hold at the combat's drain, with the unit at its newest held teleport's plot (kind 13's a[2], kind 30's a[3])
// and no root: the EXE dispatches the teleports before the combat in queue B, so stock fights from there, while the hold
// kept the figure at its stale EXE root (or the plot it left), and the fight's hold froze that view at the drain. A walk
// the unit opens after it (the winner's advance, kind 12 in the same drain) starts from that plot, as does a walk opened
// while held before the combat that has no position yet. The queued visual events are given as 0973's fight rule gives
// them. A newest plot of -1 (a NULL plot) leaves the unit at its record's plot. Known limit [I]: a combat queued behind
// another fight or a walk moves the figure at the drain, while stock moves it when queue B reaches the teleport. Off
// (setFightEndsTeleportHold(false)): main's rule, byte for byte.
// Ticket 5151 (unit-combat-server.md 18.x, 5138's draft (2)): in mode exe a kind 12 taken while the unit walks and a combat
// has named it (5225's legFought: the winner's advance in the same drain) continues the open walk, and the fight waits
// behind that walk (5066 (a)). The EXE plays the advance only after the fight, so at the arrival that ends the walk the
// unit stands where its walk arrived: the root is kept at the arrival's position (its x, y, z; the bridge's (0, 0), no known
// position: the newest root), not cleared to the record's plot (already the advance's end), and the fight starts there.
// The advance's own positions and arrival come after the fight (no walk open; 5219's coreless end gives its arrive).
// Counted arrivalsKeptForAdvance; an arrival with no position of a unit with no root keeps the snap (arrivalsSnappedNoPos).
// Off (setArrivalKeepsAdvance(false)): the rule before 5151, byte for byte.
// Ticket 5171 (unit-server-scene.md 17.7.6, fork #42): in mode exe an embark or disembark (kind 21) of a walking unit waits
// in the same queue until the EXE's walk reaches the plot it was posted on. The DLL posts the whole move in one call: the
// hops so far (kind 12), the embark on the last of them (pOldPlot, the event's plot), the rest (kind 12); the EXE plays the
// hops over 1.5-2.3 s and swaps the model on that plot. While it waits the unit keeps its drawn record (the embarked bit as
// before), its root follows every EXE position, and its later events (the next kind 12 with its path included) wait behind
// it in feed order. Given back by the EXE's arrival record: the EXE posts it (UnitMoveQueueChanged false) in the frame it
// swaps the model on that plot, after a pause there of 0.1-0.4 s with its walk at the plot [L, 17.7.6]; when the walk goes
// on behind the embark (a queued kind 12 or a later embark), the walk stays open (no arrive, the root kept), and a second
// embark of the same walk then waits for its own arrival. Without an arrival: once a position came within
// kEmbarkNearUnits of the plot's centre (cu::plotCentre) and a later one is more than kEmbarkPassUnits farther than the
// nearest so far (the walk left the plot: the EXE has swapped). Also given by F9's end of the walk, a teleport or rebase,
// a combat naming the unit, a creation, a kOverflow and the bound (0973's, kHoldTeleportTurns game turns after the newest
// queued event); dropped by a load. Not held: a unit whose newest position is already within kEmbarkReachUnits of the plot,
// a unit held by a teleport (0973's queue takes it), a unit a combat named during this walk. Off
// (setHoldWalkEmbarks(false)): main's rule, byte for byte. Counted apart from 0973's counters (PosCounters ew*).
// (Corrected 2026-12-03 by the live arms, 17.7.6: a release at the first position within kEmbarkReachUnits came 0.10-0.40 s
// before the EXE's swap, which waits at the plot; that rule is gone.)
const float kEmbarkReachUnits = 4.0f;
const float kEmbarkNearUnits = 32.0f;
const float kEmbarkPassUnits = 1.0f;
// Ticket 5237 (unit-server-scene.md 23.7): the figures stop when the EXE's root stops. Stock's root decelerates over about 3
// frames at a walk's end and STANDS about 14 frames before the EXE's arrival record (5225's stock arm, 23.5 [L]); the
// arrival record gave the arrive, so the server's figures ran on through those frames. In mode exe, per open walk: once
// its root has moved in this leg (a step of more than kRootStillUnits from the position before), kRootStillPositions
// positions in a row within kRootStillUnits of the one before, each in an EXE frame (frame mark) of its own, are a stop:
// AnimFeed::rootStopped gives the figures their arrive (1000) at once; the walk stays open (5065's ops, 5066 (a)'s fights
// and 5225's legs still wait for the arrival record, which then ends the walk without a second arrive). A later step of more
// than kRootStillUnits in the same open walk (the next leg of a re-ordered walk, the walk on after an embark's pause) gives
// the move again (AnimFeed::rootMoved). Only the EXE's position records decide (D242: no timer). Off (setWalkStops(false)):
// main's rule, byte for byte.
const float kRootStillUnits = 0.01f;
const uint32_t kRootStillPositions = 2;
// SrvFeed::kUiMirror's record kinds this scene takes (proxy_ui_bridge.h UiBridge::Kind 6 / 7).
const uint16_t kUiKindUnitPosition = 6, kUiKindFrameMark = 7;

struct PosCounters
{
	uint64_t positions = 0;       // kind-6 positions applied (mode exe)
	uint64_t arrivals = 0;        // kind-6 arrivals applied (mode exe)
	uint64_t inWalk = 0;          // of the positions, those of a unit with a walk open
	uint64_t noWalk = 0;          // of the positions, those of a unit with no walk open (teleports, quick moves)
	uint64_t beforeMove = 0;      // F7: a position whose seq is below its unit's last kind 12: counted, not applied (LOUD)
	uint64_t unknownUnit = 0;     // a kind-6 record of a unit the table does not hold: counted, not applied
	uint64_t bad = 0;             // a kind-6 record with a player outside 0..63 or a non-finite x, y or z: refused (LOUD)
	uint64_t outOfOrder = 0;      // a kind-6 / 7 record whose seq is not above the last one taken: skipped (LOUD)
	uint64_t ignoredOwn = 0;      // kind-6 records while the position source is own (not applied)
	uint64_t frameMarks = 0;      // kind-7 records seen
	uint64_t walks = 0;           // kind 12 that opened a walk (a kind 12 of a walking unit continues it: moves)
	uint64_t moves = 0;           // every kind 12 taken in mode exe
	uint64_t arrived = 0;         // walks ended by their arrival record (the controller's arrive)
	uint64_t arrivalsIdle = 0;    // arrival records of a unit with no walk open: a snap, no arrive
	uint64_t quietEnds = 0;       // walks ended by F9's rule (no position for kWalkQuietFrames / kWalkStartQuietFrames, or
	                              // ticket 0974: no first position for kHoldTeleportTurns game turns)
	uint64_t quietByTurn = 0;     // ticket 0974: of quietEnds, those ended by the turn bound (no first position)
	uint64_t quietByFight = 0;    // ticket 5150: of quietEnds, those ended by kWalkFightQuietMs (a combat waits behind)
	uint64_t quietKeptForAdvance = 0;   // ticket 5150: of quietEnds, walks whose advance waits behind the fight: root kept
	uint64_t placeEnds = 0;       // walks ended by a teleport or a rebase (kinds 13 / 30)
	uint64_t removeEnds = 0;      // walks ended by the unit's removal (kind 14)
	uint64_t loadEnds = 0;        // walks ended by a load (kind 32)
	uint64_t holdFrames = 0;      // unit-frames drawn at the plot a walking unit left, before its first position
	uint64_t loadsCleared = 0;    // loads that cleared the positions
	int64_t firstPosFramesMax = -1;   // the most drawn frames between a kind 12 and the walk's first position
	uint64_t firstPosOver2 = 0;   // walks whose first position came more than 2 drawn frames after the kind 12 (F7)
	uint64_t lastExeFrame = 0;    // the last kind-7 record's EXE frame (the bridge's drain number)
	// ticket 0971: the teleport hold (kHoldTeleportTurns)
	uint64_t teleHolds = 0;       // holds begun (a kind 13 / 30 of a unit not held)
	uint64_t teleRenewed = 0;     // kinds 13 / 30 of a unit already held (its bound counts from the newest)
	uint64_t teleNotHeld = 0;     // kinds 13 / 30 not held: hidden, after an embark, no root and no plot left, no turn
	uint64_t teleByPos = 0;       // holds ended by the unit's position record
	uint64_t teleByArrival = 0;   // ... by its arrival record (the unit at its plot)
	uint64_t teleByTurn = 0;      // ... by the bound (kHoldTeleportTurns game turns with no position)
	uint64_t teleByHide = 0;      // ... by a hide (kind 24 with visible 0)
	uint64_t teleByEmbark = 0;    // ... by an embark or disembark (kind 21)
	uint64_t teleByQuiet = 0;     // ... by F9's end of a walk begun while held
	uint64_t teleByGone = 0;      // ... by the unit's creation (11), removal (14) or a load (32)
	uint64_t teleByOther = 0;     // ... by a kind 13 / 30 that cannot be held (the unit hidden in the table, ...)
	uint64_t teleByFight = 0;     // ticket 5137: ... by a combat naming the unit (at its newest teleport's plot)
	uint64_t teleFrames = 0;      // unit-frames drawn held by a teleport (at its last root or the plot it left)
	int32_t lastTurn = -1;        // the newest game turn of a unit event taken (-1 none since the start or the load)
	// ticket 0973: the visual events behind the hold (setHoldVisuals)
	uint64_t visFrozen = 0;       // units whose visual state was frozen (the first event queued behind a hold)
	uint64_t visQueued = 0;       // events queued (every kind; the five below are of them)
	uint64_t visHides = 0, visShows = 0, visEmbarks = 0, visDeaths = 0, visRemovals = 0;   // kinds 24 (0 / 1), 21, 15, 14
	uint64_t visGiven = 0;        // queued events given back (to the scene's state and the controller): the six below
	uint64_t visByPos = 0;        // ... by the EXE's positions (step by step)
	uint64_t visByArrival = 0;    // ... by an arrival record
	uint64_t visByTurn = 0;       // ... by the bound
	uint64_t visByQuiet = 0;      // ... by F9's end of a walk
	uint64_t visByFight = 0;      // ... by a combat naming the unit (25 / 28)
	uint64_t visByOther = 0;      // ... by a creation (11), a walk (12), a teleport that cannot be held, a kOverflow
	uint64_t visDropped = 0;      // queued events dropped by a load
	uint64_t visFrozenFrames = 0; // unit-frames drawn with a frozen visual state (ghosts included)
	uint64_t visGhostFrames = 0;  // of them, unit-frames of a removed unit (its removal queued)
	// ticket 5171: a walking unit's embark or disembark behind its walk (setHoldWalkEmbarks)
	uint64_t ewHeld = 0;          // kind 21s that waited behind a walk (each queued 21)
	uint64_t ewNotHeld = 0;       // kind 21s of a walking unit whose newest position was already at the plot: passed
	uint64_t ewQueued = 0;        // events queued behind them (the 21s included)
	uint64_t ewGiven = 0;         // given back: the sum of the seven ewBy* below
	uint64_t ewByArrival = 0;     // ... by the EXE's arrival record (on the embark plot, or the walk's end)
	uint64_t ewWalkGoesOn = 0;    // of the arrivals that gave one, those after which the walk went on (it stayed open)
	uint64_t ewByPass = 0;        // ... by a position leaving the plot after it came within kEmbarkNearUnits (no arrival)
	uint64_t ewByQuiet = 0;       // ... by F9's end of the walk
	uint64_t ewByTurn = 0;        // ... by the bound (kHoldTeleportTurns game turns)
	uint64_t ewByFight = 0;       // ... by a combat naming the unit
	uint64_t ewByTeleport = 0;    // ... by a teleport or rebase of the unit
	uint64_t ewByOther = 0;       // ... by a creation or a kOverflow
	uint64_t ewDropped = 0;       // queued events dropped by a load
	uint64_t ewFrames = 0;        // unit-frames drawn with an embark waiting
	// ticket 5225: the walk's legs (setWalkLegs)
	uint64_t legEnds = 0;         // arrival records that ended a leg of an open walk with a later leg to play (no arrive)
	uint64_t legsMerged = 0;      // arrivals with legs left by the count that came on the table's plot: the walk ended (the
	                              // EXE played its kind 12s as one walk)
	// ticket 5151: the arrival of a walk whose advance (a kind 12 after a combat that named the walking unit) waits
	uint64_t arrivalsKeptForAdvance = 0;   // its root kept at the arrival's position (no snap to the record's plot)
	uint64_t arrivalsSnappedNoPos = 0;     // such arrivals with no position of a unit with no root: the snap, as before
	// ticket 5237: the figures stop with the EXE's root (setWalkStops)
	uint64_t rootStops = 0;       // open walks whose root stood (kRootStillPositions still positions after it moved)
	uint64_t rootStopsLeg = 0;    // of them, stops before a later leg (the walk's current facing, not the end facing)
	uint64_t rootResumes = 0;     // stood walks whose root moved again before their end (the next leg, a pause's end)
	// ticket 5802: walks under way at a switch of ServerUnits to 1 (setLateWalks)
	uint64_t lateCands = 0;       // units whose newest place event at the switches on so far was a kind 12 (could walk on)
	uint64_t lateWalks = 0;       // of them, walks opened at their first position after the switch (no kind 12 since)
	uint64_t lateExpired = 0;     // candidates dropped by kLateWalkWindowMs without a position
	uint64_t stopFramesMax = 0;   // the most drawn frames from a stop to the arrival record that ended its walk or leg
	uint64_t stopFramesSum = 0;   // their sum (with stopArrivals: the mean)
	uint64_t stopArrivals = 0;    // arrival records (walk or leg ends) of a stood walk
};

// Issue 4755: one move of a unit as the ledger keeps it (unitfeed prints it; F7 and F9 are read from it). kind 12 a walk,
// 13 a teleport, 30 a rebase. Frames are the last drawn frame id before the event was taken (-1 before the first frame).
struct WalkRecord
{
	int32_t owner = -1, id = -1;
	uint16_t kind = 0;
	uint32_t seq = 0;             // the kind 12 / 13 / 30
	int64_t frame = -1;
	uint32_t firstPosSeq = 0;     // the first kind-6 position after it (0: none)
	int64_t firstPosFrame = -1;
	uint32_t positions = 0;       // positions of the unit while this record was open
	uint32_t lastPosBeforeSeq = 0;    // the unit's newest position taken before the move (0: none since its creation / the load)
	int64_t lastPosBeforeFrame = -1;
	uint32_t moves = 1;           // kind 12s in this walk
	const char* end = "open";     // "arrival", "quiet", "place", "removed", "load", "next" (a teleport's record ends at the
	                              // unit's next move or teleport), "created", "open"
	uint32_t endSeq = 0;
	int64_t endFrame = -1;
};

// Ticket 0502 (unit-server-scene.md 18.3 [L]): a load's setup, the DLL's SetupGraphical calls that follow kLoadBegin
// (per unit Created or Embark(true), ShouldDimFlag, Fortify, SetDamage, Work, Visibility(false) + Garrison(true); player
// by player, 0 to 63). The EXE allocates every creation of the setup in feed order, however many drains the setup spans
// (two loads of the huge t350 save: 853 of 853 in feed order), so the allocator's frame grouping (and rule (e) with it)
// is off from kLoadBegin until the setup ends. It ends at the first unit event that is not a setup call (a move, a
// teleport, a removal, a combat, an era change, ...), at an event of a player below the setup's highest player so far,
// or at an event more than kLoadSetupGapSec after the setup's last one.
struct LoadSetup
{
	bool active = false;
	int32_t maxOwner = -1;        // the highest owner of a setup event so far
	double lastSec = 0;           // the drain time of the setup's last event
	uint64_t events = 0;          // setup events taken since kLoadBegin
};
const double kLoadSetupGapSec = 5.0;
// True when the unit event e (a kind IsUnitKind takes, or kind 28) at drain time tSec still belongs to an active setup
// (s is updated); false ends it (s.active false). kLoadBegin starts a setup (true).
bool LoadSetupGoesOn(LoadSetup& s, const SrvFeed::Event& e, double tSec);

struct CoreCounters
{
	uint64_t batches = 0, unitEvents = 0, tableCopies = 0, frames = 0, listed = 0, culled = 0, drawnUnits = 0;
	uint64_t combatNotes = 0;        // issue 4460: kinds 25 / 28 handed to the allocator (SeedAllocator::NoteCombat)
	uint64_t combatGameUnread = 0;   // of them, combats whose game flags were not read (kCombatGameRead clear): no hold
	uint64_t loadSetups = 0;         // ticket 0502: setups begun (kLoadBegin)
	uint64_t loadSetupEvents = 0;    // unit events applied inside a setup (frame grouping off)
	uint64_t byStatus[(int)Status::kCount] = {};
	// issue 4981: what the unit extras changed, in unit-frames (before the cull and the fog filter)
	uint64_t xShown = 0;             // hidden by stock, listed for an extra
	uint64_t xShowRefused = 0;       // a show refused (a dead unit, an invisible unit of another team)
	uint64_t xRoot = 0, xHeading = 0, xScaled = 0;
	uint64_t xFoot = 0;              // issue 4982: a foot radius given (FixUnitPlacement)
	uint64_t xBad = 0;               // an override the module let through outside its ranges: ignored for that unit
	uint64_t xHeld = 0;              // an override of a unit held in a fight: ignored (epic 0042's contract)
};

class UnitsCore
{
public:
	UnitsCore(FeedPort& port, LogFn log);
	~UnitsCore();

	// The database's lookups and the art resolver of the era-change test (null: era changes cannot be tested: LOUD).
	void setDatabase(const Lookups& l, const c5r::units::ArtResolver* art);
	bool haveDatabase() const { return !m_look.empty(); }

	// One drained batch at the frame clock tMs: tables, allocator (Apply per event in seq order), fades, checks.
	// True when the unit list may have changed.
	bool onBatch(const SrvFeed::Batch& b, double tMs);
	// The frame's lists at tMs (Advance on the allocator first). cam null or invalid: no cull, everything in copy 0.
	// frameId (issue 4755): the drawn frame's id (the composite's frame id), the clock of F9's rule in mode exe; < 0: the
	// last one + 1.
	void build(const CullCamera* cam, const c5r::heightfield::HeightGrid* grid, double tMs, BuiltFrame& out, int64_t frameId = -1);
	// Issue 4755: a drawn frame's id before its build (the host calls it for every frame, also one it does not build, so
	// that its frame stamps are unitfeed's, which builds every frame); the next build then takes it instead of frameId.
	// Ticket 5150: tMs is that frame's clock (the host's frame clock; build passes its own tMs), F9's clock in time.
	void noteFrame(int64_t frameId, double tMs);
	// Issue 4755: the root position source (false own, the default; true exe). Set before the first batch.
	void setPositionsExe(bool on);
	bool positionsExe() const { return m_posExe; }
	// Ticket 0973: the visual events behind the teleport hold (on by default; off: 0971's rule). Set before the first batch.
	void setHoldVisuals(bool on) { m_holdVisuals = on; }
	bool holdVisuals() const { return m_holdVisuals; }
	// Ticket 5137: a combat naming a teleport-held unit ends its hold at its newest teleport's plot (on by default; off:
	// main's rule). Set before the first batch. The rule: ticket 5137's paragraph above (after 0973's).
	void setFightEndsTeleportHold(bool on) { m_fightEndsHold = on; }
	bool fightEndsTeleportHold() const { return m_fightEndsHold; }
	// Ticket 5151: the arrival of a walk whose advance waits behind its fight keeps its root (on by default; off: the rule
	// before 5151). Set before the first batch. The rule: ticket 5151's paragraph above.
	void setArrivalKeepsAdvance(bool on) { m_arrivalKeepsAdvance = on; }
	bool arrivalKeepsAdvance() const { return m_arrivalKeepsAdvance; }
	// Ticket 5150: F9's bounds in time (kWalkQuietMs, kWalkStartQuietMs, kWalkFightQuietMs; on by default; off: main's frame
	// bounds byte for byte). Set before the first batch. The rule: ticket 5150's paragraph at kWalkQuietMs.
	void setWalkQuietByTime(bool on) { m_walkQuietByTime = on; }
	bool walkQuietByTime() const { return m_walkQuietByTime; }
	// Ticket 5171: a walking unit's embark behind its walk (on by default; off: main's rule). Set before the first batch.
	void setHoldWalkEmbarks(bool on) { m_holdWalkEmbarks = on; }
	bool holdWalkEmbarks() const { return m_holdWalkEmbarks; }
	// Ticket 5225: an arrival record ends one EXE walk (leg) of an open walk, not the walk, while a later kind 12 of that walk
	// is still to play (on by default; off: main's rule). Set before the first batch. The rule: kWalkLegs below.
	void setWalkLegs(bool on) { m_walkLegs = on; }
	bool walkLegs() const { return m_walkLegs; }
	// Ticket 5237: a walk's figures stop when the EXE's root stops (on by default; off: main's rule). Set before the first
	// batch. The rule: kRootStillUnits above.
	void setWalkStops(bool on) { m_walkStops = on; }
	bool walkStops() const { return m_walkStops; }
	// Ticket 5802 (live-options.md 6.8.3, 6.4): a walk under way when the position source turns exe (ServerUnits switched to 1
	// in a running game: UnitsHost::unpark). While parked the core takes the feed in mode own and keeps no walk, so a unit
	// whose walk the EXE still plays had no open walk at the switch: its figures stood and slid along the EXE's root. The
	// core keeps, in every mode, the units whose newest place event (11, 12, 13, 14, 30; 32 clears all) is a kind 12 and has
	// had no arrival record since. At the switch to exe those of them within kHoldTeleportTurns game turns of the newest turn
	// taken are the candidates; a candidate's first position record (not an arrival) within kLateWalkWindowMs of the switch's
	// first batch, with no place event of the unit since the switch, opens its walk as a kind 12 would (the controller's
	// `move`, AnimFeed::lateMove; its arrival or F9 ends it). On by default; off: main's rule (the tests' off row). A fault
	// fix (D255: no key).
	void setLateWalks(bool on) { m_lateWalks = on; }
	bool lateWalks() const { return m_lateWalks; }
	// Ticket 5502 (fork #60 again; unit-server-scene.md 24): a walking unit's drawn heading follows the root the frame draws.
	// buildList notes, per listed unit and frame, (1) the root an extra gave without a heading while the scene has the EXE's
	// root for the unit (a walk under way: ShipsMoored's fade out of and into a port), and (2) the yaw of an extra's heading.
	// AnimRunner::apply then samples the walk's tangent at (1) instead of the EXE's root (WalkFacings::track), and a walking
	// unit whose extra gave a heading on the frame just before and none now starts its drawn yaw there
	// (WalkFacings::extraHeadings). On by default; off: main's rule byte for byte (nothing noted, the EXE's root sampled).
	void setExtraRootTrack(bool on) { m_extraRootTrack = on; }
	bool extraRootTrack() const { return m_extraRootTrack; }
	// 5502: this frame's notes of the last buildList (false: none for the unit, or the switch off)
	bool trackRootOf(int32_t owner, int32_t id, float& x, float& y) const;
	bool extraYawOf(int32_t owner, int32_t id, float& yaw) const;
	bool stood(int32_t owner, int32_t id) const;   // ticket 5237: the unit's open walk has stood (its root stopped)
	size_t walkEmbarksWaiting() const;   // ticket 5171: events queued behind walk embarks now
	size_t walkEmbarkUnits() const;      // ticket 5171: units whose walk embark waits now
	size_t visualsWaiting() const;   // ticket 0973: events queued behind holds now (ticket 5171: walk embarks not counted)
	bool frozen(int32_t owner, int32_t id) const;   // ticket 0973: events of the unit wait behind its hold
	const PosCounters& posCounters() const { return m_pc; }
	size_t walksOpen() const;
	// The unit's root in mode exe: true with x, y, z when its newest record is a position (not snapped by an arrival).
	bool rootOf(int32_t owner, int32_t id, float& x, float& y, float& z) const;
	bool walking(int32_t owner, int32_t id) const;
	// Ticket 5176: the unit's open walk has had an EXE position since its kind 12 (false: no walk open, or none yet). Mode
	// exe only (mode own keeps no positions). Defined inline below, after UnitKeyOf.
	bool walkHasPos(int32_t owner, int32_t id) const;
	// Ticket 5219: for a unit with no walk open (mode exe), the EXE's position and arrival records taken since its last walk
	// ended, and the frame clock of its newest position (F9's posFrame). False: no walk has ended for it, or a walk is open.
	// The core keeps one walk per unit (a kind 12 while the walk is open continues it), so a kind 12 the feed held behind a
	// fight or a walk may be walked by the EXE after the core's walk has ended; AnimFeed reads these to end such a walk.
	bool exeSinceWalkEnd(int32_t owner, int32_t id, uint32_t& positions, uint32_t& arrivals, int64_t& posFrame) const;
	// Ticket 5515 (unit-server-scene.md 17.9.6): 5150's fightBehind for a walk the core does not hold. True when the core has
	// taken a combat record naming the unit as its attacker with a seq above sinceSeq (mode exe; any walk state: the record
	// is noted whatever setWalkQuietByTime says, and kept past the walk's end). AnimFeed passes the seq of its coreless walk's newest kind
	// 12: a combat after it waits behind that walk (5066 (a)), and no kind 12 of the walk is left before the fight (5150's
	// legs <= 1), so the walk's F9 end is the fight's start (kWalkFightQuietMs). Seqs only grow while m_pos lives (onBatch
	// skips a seq not above the last taken; a load clears m_pos). Defined inline below.
	bool fightBehindSince(int32_t owner, int32_t id, uint32_t sinceSeq) const;
	// The move ledger (off by default; unitfeed turns it on): every walk / teleport / rebase taken in mode exe, in order.
	void setLedger(bool on) { m_ledgerOn = on; }
	const std::vector<WalkRecord>& ledger() const { return m_ledger; }
	// The module's per-unit statuses of a prepared copy (UnitRefused LOUD once per (unit type, code), warnings once).
	void afterPrepare(const c5r::units::UnitScene& sc, const c5r::units::FramePlan& plan);
	// A frame-level failure of prepare / draw (kFrameFailed); clears tableReady-independent readiness in the host.
	void frameFailed(const std::string& why);

	void note(Status s, const std::string& onceKey, const char* fmt, ...);   // count + LOUD (once per key; "" = always,
	                                                                          // the first 20 then every 100th)
	const CoreCounters& counters() const { return m_c; }
	SeedCounters seedCounters() const { return m_alloc ? m_alloc->Counters() : SeedCounters(); }
	bool tableTaken() const { return m_tableTaken; }
	uint32_t lastSeq() const { return m_lastSeq; }
	size_t tableSize() const { return m_units.size(); }
	const std::vector<SrvFeed::UnitRecord>& table() const { return m_units; }   // issue 4460 (the table file)
	uint32_t tableGen() const { return m_tableGen; }
	const std::vector<SrvFeed::PlayerRecord>& players() const { return m_players; }
	PlayerArt playerArt(int32_t player) const;
	// issue 4460: a combat record as the allocator's hold model takes it (counts unread game flags)
	CombatNote combatNoteOf(const SrvFeed::CombatRecord& r);
	uint32_t width() const { return m_width; }
	bool seedOf(int8_t owner, int32_t id, uint32_t& seed) const;
	// issue 4456: the controller's input. Every unit event onBatch takes (after the allocator) is handed to `a` (null: none).
	// Issue 4755: also given the position source (AnimFeed::setPositionsExe) and, in mode exe, the arrivals (AnimFeed::arrive).
	void setAnimFeed(AnimFeed* a);
	// issue 4981: the unit extras (not owned; null: none, the build as before). onBatch hands them each batch after taking
	// it, build calls their beginFrame and unit() per table unit.
	void setExtras(UnitsExtras* x) { m_extras = x; }
	UnitsExtras* extras() const { return m_extras; }
	// Issue 4981 for epic 0042 (4774, its visual queue): a unit held by a fight. The seam hands the flag to the extras and
	// ignores every override of such a unit (an extra never moves a fighter). Nothing sets it yet.
	void setHeldInFight(int32_t owner, int32_t id, bool on);
	bool heldInFight(int32_t owner, int32_t id) const;
	const Lookups& lookups() const { return m_look; }
	// The table's record of (owner, id) (false: not held). Ticket 0973: a unit whose visual events wait behind its hold is
	// the record as drawn (the frozen visible / embarked / dead bits; a removed unit's last record while its removal waits).
	bool record(int32_t owner, int32_t id, SrvFeed::UnitRecord& out) const;
	// A record as the module's UnitInput, the fields build() gives it (type, plot, facing, seed (0 while the allocator holds
	// none), damage, max HP, flags; fade (1, 0, 0)). False when its owner, owner's art, unit type or plot is unknown.
	bool inputOf(const SrvFeed::UnitRecord& u, c5r::units::UnitInput& out) const;
	// Issue 4469: the embarked row of an embarked unit's owner (EmbarkedRow with its player record; with an art resolver
	// the row must exist). False with `why`: no record, the tables, the era window the feed cannot decide, no such row.
	bool embarkedRowOf(const SrvFeed::UnitRecord& u, std::string& row, std::string& why) const;

private:
	void takeTable(const char* why);
	bool artChanges(const SrvFeed::UnitRecord& u, int oldEra, int newEra);
	// issue 4755: the positions (mode exe)
	struct PosState
	{
		bool have = false;            // the newest record is a position (an arrival or a snap clears it)
		float x = 0, y = 0, z = 0;
		uint32_t seq = 0;             // the newest position's seq
		int64_t posFrame = -1;        // F9's clock: the first frame noted after the newest position (or the walk's kind 12)
		bool fresh = false;           // a position (or the kind 12) came since the last noted frame: noteFrame sets posFrame
		double quietMs = 0;           // ticket 5150: F9's clock in time: the capped steps of the frames noted after posFrame's
		bool fightBehind = false;     // ticket 5150: a combat record taken during this walk names the unit as its attacker
		uint32_t fightBehindSeq = 0;  // ticket 5515: the seq of the newest combat record naming the unit as its attacker (0
		                              // none), walking or not: fightBehindSince
		int64_t moveFrame = -1;       // the frame stamp of the walk's kind 12 (the last noted frame before it)
		bool walking = false;
		bool walkHasPos = false;      // a position came since the walk's kind 12
		uint32_t moveSeq = 0;         // the unit's last kind 12
		int32_t fromPlot = -1;        // the plot the unit stood on before the walk's first kind 12 (the table before it)
		int32_t moveTurn = -1;        // ticket 0974: the game turn of the walk's newest kind 12 before its first position (-1
		                              // none known: the frame bound kWalkStartQuietFrames)
		int ledger = -1;              // the open ledger record (index), -1 none
		// ticket 0971: the teleport hold (kHoldTeleportTurns)
		bool held = false;            // a kind 13 / 30 the EXE has not shown: drawn at the root (have) or heldPlot
		int32_t heldPlot = -1;        // the plot it stood on before the batch of its first held teleport (used without a root)
		int32_t heldTurn = -1;        // the game turn of its newest held teleport (the bound)
		int32_t telePlot = -1;        // ticket 5137: the plot of its newest held teleport (kind 13 a[2], 30 a[3]; -1 none)
		int32_t fightPlot = -1;       // ticket 5137: the plot a combat ended its hold at, for the next walk's start (-1 none)
		bool moveAfterFight = false;  // ticket 5151: a kind 12 continued this walk after a combat named it (the advance)
		bool noHold = false;          // an embark or disembark since its last position: teleports are not held
		int32_t noHoldTurn = -1;      // the game turn of that embark (noHold also ends kHoldTeleportTurns after it)
		// ticket 0973: the visual events behind the hold
		std::vector<SrvFeed::Event> queue;   // feed order; non-empty: the unit is frozen (m_frozen)
		uint32_t owedFront = 0;       // held teleports before the queue's front the EXE has not shown (one position each)
		int32_t visTurn = -1;         // the newest game turn of a held teleport or a queued event (the queue's bound)
		uint8_t drawnFlags = 0;       // while frozen: the kVisualBits as the EXE has them
		bool ghost = false;           // its removal (14) waits: drawn from ghostRec
		SrvFeed::UnitRecord ghostRec = {};
		bool ghostSeedOk = false;     // the seed the allocator held before the removal
		uint32_t ghostSeed = 0;
		bool fought = false;          // a combat named it during this hold: its visual events pass
		bool gone = false;            // its queued removal was given: erased at the next safe point (eraseGone)
		// ticket 5171: the queue waits behind the walk's embark (its front is a kind 21), not behind a teleport hold
		bool embHold = false;
		int32_t embPlot = -1;         // the front 21's plot (pOldPlot)
		bool embTgt = false;          // embX, embY hold that plot's centre
		float embX = 0, embY = 0;
		float embBest = -1;           // the nearest a position came so far (-1 none)
		bool walkFought = false;      // a combat named the unit during its open walk: its embarks pass
		std::map<uint32_t, std::vector<int32_t>> paths;   // the path plots of each queued kind 12 (by seq)
		// ticket 5225: the EXE walks (legs) of the open walk whose arrival record has not come: one per kind 12 taken
		uint32_t legs = 0;
		bool legGap = false;          // ticket 5225: a leg ended and the next has had no position yet
		bool legFought = false;       // ticket 5225: a combat named the unit during its open walk: later kind 12s are not legs
		// ticket 5237: the root's stop (kRootStillUnits)
		bool legMoved = false;        // the root moved in this leg (a step of more than kRootStillUnits)
		uint32_t still = 0;           // positions in a row within kRootStillUnits of the one before, after legMoved
		uint64_t stillMark = 0;       // the EXE frame (PosCounters::lastExeFrame) of the newest of them
		bool stood = false;           // the stop was given (AnimFeed::rootStopped); a step gives the move again
		int64_t stoodFrame = -1;      // the drawn frame stamp of the stop
		// ticket 5219: the EXE's position and arrival records of the unit, and their counts when its last walk ended
		uint32_t exePositions = 0, exeArrivals = 0, positionsAtEnd = 0, arrivalsAtEnd = 0, walkEnds = 0;
	};
	// ticket 0973: the record bits a frozen unit keeps (visible, embarked, dead, delayed death)
	static const uint8_t kVisualBits = c5r::units::kFlagVisible | c5r::units::kFlagEmbarked | c5r::units::kFlagDead |
	                                   c5r::units::kFlagDelayedDeath;
	enum VisQueue { kVisPass = 0, kVisQueued = 1, kVisQueuedBehind = 2 };   // kVisQueuedBehind: posEvent still runs (13 / 30)
	VisQueue queueVisual(const SrvFeed::Event& e, bool seedOk, uint32_t seed, const SrvFeed::Batch& b);
	// ticket 5171: the walk-embark queue
	bool m_holdWalkEmbarks = true;
	bool m_walkLegs = true;           // ticket 5225
	bool m_walkStops = true;          // ticket 5237
	bool m_extraRootTrack = true;     // ticket 5502
	struct TrackRoot
	{
		float x = 0, y = 0;
	};
	std::map<int64_t, TrackRoot> m_trackRoots;   // ticket 5502: this frame's extra roots of walking units (no heading)
	std::map<int64_t, float> m_extraYaws;        // ticket 5502: this frame's extra headings
	void rootStep(int64_t key, PosState& s, float x, float y, uint32_t seq);   // ticket 5237: an in-walk position's step
	void stopArrival(PosState& s);    // ticket 5237: an arrival of a stood walk (the stop's frames counted)
	void legEnd(int64_t key, PosState& s, uint32_t seq);   // ticket 5225: an arrival that ends a leg; the walk goes on
	bool arrivalAtTablePlot(const SrvFeed::UnitRecord& r, float x, float y, PosState& s);   // ticket 5225
	bool nearTablePlot(const SrvFeed::UnitRecord& r, float x, float y) const;               // ticket 5225 / 5237
	c5r::heightfield::HeightGrid m_geo;   // the last build's grid geometry (hexToWorld, scale, size; one height sample)
	bool m_geoOk = false;
	float m_wrap = 0;                 // the last build's cull camera wrap period (0 none)
	uint64_t m_ewLineAt = 0;          // the walk-embark counters' sum at the last turn line
	void noteGeometry(const CullCamera* cam, const c5r::heightfield::HeightGrid* grid);
	bool embTarget(PosState& s);      // the front 21's plot centre into embX, embY (false: no geometry, plot unknown)
	float embDistance(const PosState& s, float x, float y) const;
	void embarkReach(int64_t key, PosState& s, float x, float y);   // a position of a unit whose embark waits
	size_t embStep(const PosState& s) const;   // the front embark and the events behind it up to the next embark
	bool embarkArrival(int64_t key, PosState& s, uint32_t seq);     // an arrival record of a unit whose embark waits
	uint64_t& ewOf(uint64_t& visBy);  // the walk-embark counter of a 0973 release reason
	void giveFront(int64_t key, PosState& s, size_t n, uint64_t& by);
	// gives the unit's queued events: all, or (atPosition) the step one EXE position shows; `by` counts them
	void giveVisuals(int64_t key, PosState& s, uint64_t& by, bool atPosition);
	void giveQueued(int64_t key, PosState& s, const SrvFeed::Event& e);
	// the onBatch switch's own state per event (fades, embarked art); prior: the unit's visible flag before it (-1 unknown)
	void visualEffect(const SrvFeed::Event& e, double tMs, int8_t prior);
	void eraseGone();                 // ticket 0973: the states whose queued removal was given
	bool m_holdVisuals = true;
	bool m_fightEndsHold = true;      // ticket 5137
	bool m_arrivalKeepsAdvance = true;   // ticket 5151
	void fightEndsHold(int64_t key, PosState& s);   // ticket 5137: a combat named the held unit
	std::set<int64_t> m_frozen;      // ticket 0973: units with events queued (ghosts included)
	std::vector<int64_t> m_goneKeys;
	std::map<int64_t, SrvFeed::UnitRecord> m_batchPrev;   // ticket 0973: per unit of this batch, its record before the event
	                                                      // being taken (the drawn record before the batch, then its events)
	double m_nowMs = 0;               // ticket 0973: the frame clock of the batch being taken (the last one in noteFrame)
	uint64_t m_visLineAt = 0;         // ticket 0973: the visual counters' sum at the last turn line
	void posEvent(const SrvFeed::Event& e, const std::map<int64_t, int32_t>& oldPlots);
	void posRecord(const SrvFeed::Event& e);
	void endWalk(int64_t key, PosState& s, const char* why, uint32_t seq, bool giveArrive);
	void closeLedger(PosState& s, const char* end, uint32_t seq);
	void openLedger(int64_t key, PosState& s, uint16_t kind, uint32_t seq);
	void posLine(bool loud, const char* fmt, ...);
	// ticket 0971: ends a unit's teleport hold, counted in `by`; the unit at its plot (have cleared) unless keepRoot. Ticket
	// 0973: visBy non-null: the unit's queued visual events are given too, counted there (null: the caller gives them)
	void endHold(int64_t key, PosState& s, uint64_t& by, bool keepRoot, uint64_t* visBy);
	// ticket 0971: a unit event of game turn `turn` was taken: holds kHoldTeleportTurns behind it end, a line per new turn
	void noteTurn(int32_t turn);
	// F9's end of a walk (ticket 0974: one function for the frame bound and the turn bound): arrive, the unit at its plot
	void quietEnd(int64_t key, PosState& s);
	uint64_t m_holdLineAt = 0;        // ticket 0971: the hold counters' sum at the last turn line
	// ticket 5802 (setLateWalks)
	void notePlace(const SrvFeed::Event& e);
	void openLateWalk(int64_t key, PosState& s, const SrvFeed::UnitRecord& r, uint32_t seq);
	bool m_lateWalks = true;
	std::map<int64_t, int32_t> m_lastWalked;   // units whose newest place event is a kind 12 with no arrival since: its turn
	std::set<int64_t> m_lateCand;     // the candidates of the last switch to exe
	double m_lateT0 = -1;             // the clock of the first batch after that switch (-1: none yet)
	int32_t m_anyTurn = -1;           // the newest game turn of a unit event taken (any mode)
	bool m_posExe = false;
	std::map<int64_t, PosState> m_pos;
	PosCounters m_pc;
	uint32_t m_lastUiSeq = 0;
	int64_t m_frameId = -1;           // the last build's frame id (the stamp of what onBatch takes after it)
	bool m_haveFrame = false;
	bool m_frameNoted = false;        // noteFrame ran since the last build
	bool m_walkQuietByTime = true;    // ticket 5150
	double m_noteMs = 0;              // ticket 5150: the clock of the last noted frame (m_haveNoteMs)
	bool m_haveNoteMs = false;
	void buildList(const CullCamera* cam, const c5r::heightfield::HeightGrid* grid, double tMs, BuiltFrame& out);
	bool m_ledgerOn = false;
	std::vector<WalkRecord> m_ledger;
	uint64_t m_posLines = 0;
	FeedPort& m_port;
	LogFn m_log;
	AnimFeed* m_anim = nullptr;
	UnitsExtras* m_extras = nullptr;   // issue 4981
	std::set<int64_t> m_fightHeld;     // issue 4981 (set by epic 0042)
	// The scene's own plot and root of a unit (issue 4755's rule: mode exe, the newest position, or the plot a walking unit
	// left before its first position; ticket 0971: a unit held by a teleport at its newest position or the plot it left;
	// px, py -1 for a plot outside the grid). kRootFree: neither; kRootWalkHold: held at the plot a walk left;
	// kRootTeleportHold: held by a teleport (at its root or its plot).
	enum RootHold { kRootFree = 0, kRootWalkHold = 1, kRootTeleportHold = 2 };
	RootHold sceneRoot(const SrvFeed::UnitRecord& u, int64_t key, int32_t& px, int32_t& py, bool& hasRoot, float& rx, float& ry,
	                   float& rz) const;
	// the extras' override of one unit (show kept only for a unit stock hides and may be shown); false: an override
	// outside its ranges (counted xBad; the caller drops it)
	bool extraOverride(const SrvFeed::UnitRecord& u, int64_t key, bool stockListed, UnitOverride& ov);
	std::unique_ptr<SeedAllocator> m_alloc;
	Lookups m_look;
	const c5r::units::ArtResolver* m_art = nullptr;
	std::vector<SrvFeed::UnitRecord> m_units;      // sorted by (owner, id)
	std::vector<SrvFeed::PlayerRecord> m_players;  // by player index (player -1 = no record)
	std::map<int64_t, Fade> m_fades;               // key = owner << 32 | id
	std::map<int64_t, uint32_t> m_embarkArt;        // issue 0439: kind 21 a[3] of the unit's last embark (key as m_fades)
	uint32_t m_tableGen = 0, m_lastSeq = 0, m_width = 0, m_height = 0;
	bool m_tableTaken = false, m_haveGen = false;
	LoadSetup m_loadSetup;                         // ticket 0502
	CoreCounters m_c;
	std::set<std::string> m_once;
	uint64_t m_statusLogged[(int)Status::kCount] = {};
};

// ---- the environment of the module (install, mods, database copy, EXE) and the host with its pre-check ----------------
struct Env
{
	c5r::gamefs::GameFiles gf;
	std::unique_ptr<c5m::TableSource> db;
	std::wstring exe, install;
	// Ticket 5801: a second connection of its own to the same database, for a thread that reads while another uses `db`; may
	// be empty (a test's environment: the opener then makes a whole second one). Any thread.
	std::function<std::unique_ptr<c5m::TableSource>(std::string& why)> dbAgain;
};
// Opens an environment over the unit database `dbPath` (called on the render thread and on the pre-check's worker: each
// call makes its own objects). False: why names the input.
typedef std::function<bool(const std::wstring& dbPath, Env& out, std::string& why)> EnvOpener;
// server.exe's: GameFiles of o.install with the MODS folders (or o.mods) as extra loose roots, SqliteTables of dbPath.
EnvOpener LiveEnvOpener(const UnitsOptions& o);
typedef std::function<double()> ClockFn;   // the frame clock in ms (QpcToMs(Qpc()) in server.exe)

class AnimRunner;   // srv_units_anim.h (ticket 5062: the probe's animRunner)
// What the tests see of the host behind SceneUnits (dynamic_cast from MakeSceneUnitsWith's result).
class UnitsHostProbe
{
public:
	virtual ~UnitsHostProbe() {}
	virtual UnitsCore& core() = 0;
	virtual const BuiltFrame& lastBuilt() const = 0;
	virtual bool precheckRunning() const = 0;
	virtual bool precheckPassed() const = 0;
	virtual void waitPrecheck() = 0;              // joins a running pre-check and evaluates it (as poll() does)
	virtual size_t precheckEntries() const = 0;
	virtual uint64_t passDraws() const = 0;       // module draw() calls that returned Ok
	virtual uint64_t dumpsWritten() const = 0;    // queued for the TEST files' worker (ticket 5054)
	// Ticket 5054: waits (at most 10 s) until the TEST files' worker has written every file queued so far (the dump, the
	// table, the c5anim), then says its failures as the next second line would. True when written.
	virtual bool waitTestFiles() { return true; }
	virtual uint64_t prepares() const = 0;        // UnitRenderer::prepare calls (4455: one per copy and frame)
	virtual uint64_t reflectionDraws() const = 0; // reflection-pass draw() calls that returned Ok
	virtual uint64_t maskDraws() const { return 0; }   // ticket 4785: mask-pass draw() calls that returned Ok
	// Issue 4981: the unit extras (server.exe's factory passes MakeUnitsExtras(), SrvOptions() and ServerUnits = 1): null
	// keeps the scene as before; a module with no extra in effect after configure is dropped (no per-unit call).
	virtual void attachExtras(std::unique_ptr<UnitsExtras> x, const Vp64Opt::Options& o, bool unitsAreOurs) = 0;
	virtual UnitsExtras* extras() const = 0;
	// Ticket 5062: the unit animation controller of the current database (null: not open, or render_units_anim 0).
	virtual const AnimRunner* animRunner() const { return nullptr; }
	// Ticket 5062 (W107): the trigger stream of the current database (null: not open; its routes() count the hits' routes).
	virtual srveffects::TriggerStream* triggerStream() { return nullptr; }
};
std::unique_ptr<SceneUnits> MakeSceneUnitsWith(const UnitsOptions& o, FeedPort& port, EnvOpener env, LogFn log, ClockFn clock);

inline int64_t UnitKeyOf(int32_t owner, int32_t id) { return ((int64_t)owner << 32) | (uint32_t)id; }
// Ticket 5176 (UnitsCore::walkHasPos): PosState::walkHasPos of an open walk
inline bool UnitsCore::walkHasPos(int32_t owner, int32_t id) const
{
	auto it = m_pos.find(UnitKeyOf(owner, id));
	return it != m_pos.end() && it->second.walking && it->second.walkHasPos;
}
// Ticket 5237 (UnitsCore::stood)
inline bool UnitsCore::stood(int32_t owner, int32_t id) const
{
	auto it = m_pos.find(UnitKeyOf(owner, id));
	return it != m_pos.end() && it->second.walking && it->second.stood;
}
// Ticket 5219 (UnitsCore::exeSinceWalkEnd)
inline bool UnitsCore::exeSinceWalkEnd(int32_t owner, int32_t id, uint32_t& positions, uint32_t& arrivals, int64_t& posFrame) const
{
	auto it = m_pos.find(UnitKeyOf(owner, id));
	if(it == m_pos.end() || it->second.walking || it->second.walkEnds == 0)
		return false;
	positions = it->second.exePositions - it->second.positionsAtEnd;
	arrivals = it->second.exeArrivals - it->second.arrivalsAtEnd;
	posFrame = it->second.posFrame;
	return true;
}
// Ticket 5515 (UnitsCore::fightBehindSince)
inline bool UnitsCore::fightBehindSince(int32_t owner, int32_t id, uint32_t sinceSeq) const
{
	auto it = m_pos.find(UnitKeyOf(owner, id));
	return it != m_pos.end() && it->second.fightBehindSeq > sinceSeq;
}
// The kinds the scene takes as unit events (11-25, 29-31 units, 32 load, 33 era; 26-28 city kinds are 0042's).
bool IsUnitKind(uint16_t kind);

// The pass camera of the scene pass for wrap copy k (cb1, unit-draws.md 3; note section 7): r3 / r11 the eye, r4-r7 the
// rows of Translation(k wrap, 0, 0) x view x proj, r8.x the water level, r9 / r10 the terrain's DistanceFog block at the
// same eye (c5r::terrain::distanceFogBlock). eye = camWorld's row 3 when finite and not all 0, else the inverse of view's.
bool passCamera(const UnitsCamera& cam, int k, float waterLevel, c5r::units::PassCamera& out);

}  // namespace srvunits
