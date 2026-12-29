// srv_unit_moored.h - ShipsMoored, the unit extra that draws the ships in a city moored on the city plot's water side
// (epic 0455, issue 4984; option [Extras] ShipsMoored, id 25, visual addition, default 0 by D207). Written 2026-11-20 for
// this repository. SPDX-License-Identifier: GPL-3.0-or-later
//
// Stock draws no ship standing in a city (the DLL hides a unit that enters a city and a garrison at a load; extras-units.md
// 4981.2, 4980's c4 mask [L]). This extra asks the units seam to show each ship in a city and puts it on the plot's water
// side, the hull facing the look's way. Since ticket 5565 (fork #60) each ship of a city has its own tile seam: the line that
// runs out from a corner of the city's tile between two neighbour tiles, so its hull stays off the boats on the next tiles,
// and it keeps that place while it stays in the port. Design, the looks and the results:
// research/05-graphics-composition/extras-units.md section "4984" (the seams: 4984.13).
//
// Which units (IsPortShip): the sea domain (DOMAIN_SEA 0), not dead, not delayed death, on a plot whose centre is land in
// the height field (above its water level). A ship can stand on a land plot only in a city or, in VP (GLOBAL_PASSABLE_FORTS
// = 1), on a fort, a citadel or a feitoria used as a canal; the feed carries no city flag on a plot (PlotRecord flags bit 4
// is never set), so such a canal plot is treated as a port too (extras-units.md 4984.1). An embarked land unit is land
// domain and never taken. A foreign ship: the seam's fog filter keeps another team's unit only on a plot the active team
// sees now and never shows another team's invisible unit (a submarine), as the game's unit flags do (4983.2).
// Never: a unit held in a fight (lead-0042's contract). A walking ship (its scene plot is not its record's plot, or its
// scene root is more than 0.02 inner radii from the plot centre: lead-0042 #7810) is shown and, since ticket 5247, drawn
// at its scene root moved towards its slot by the walk fade (kMooredFadeShare): walking in it reaches its slot, not the
// plot centre; walking out (its record already on the next plot) it starts at the slot it was moored at, remembered from
// the frames before. No heading for a walking ship, except while it waits at its port for the walk's first position.
// Display only: reads the scene's tables and height field, never calls the DLL.
#pragma once
#include <stdint.h>
#include <memory>
#include <string>
#include <vector>

#include "srv_units_extras.h"

namespace srvextras {

// How a moored ship stands (the candidates, extras-units.md 4984.3; the owner's picks: (a) for value 1 since D381 of
// 2026-12-05, which replaced D250's (d), and (b) for value 2). The enum's numbers are not the option's values
// (MooredLookOfValue maps them).
enum class MooredLook
{
	BowToLand = 0,        // (a) the bow to the city, the stern to the sea, one ship per seam, at the unit's own art scale
	                      // (ShipsMoored = 1, D381)
	AlongShore = 1,       // (b) alongside: the hull parallel to an edge of the plot towards water, one ship per edge
	                      // (ShipsMoored = 2)
	OutToSea = 2,         // (c) the bow to the sea, one ship per seam (not offered, D250)
	BowToLandSmall = 3    // (d) as (a) at kMooredSmallScale (value 1 until D381; not offered since, tests only)
};

const int8_t kDomainSea = 0;
// The scale of look (d).
const float kMooredSmallScale = 0.8f;
// A scene root farther than this share of the inner radius from the plot centre is a walking ship (no root or heading).
const float kMooredWalkShare = 0.02f;
// Ticket 5247 (fork #60): a ship walking out of or into its port is drawn at its scene root plus w x (its slot - the port's
// centre), w = MooredFadeWeight(the scene root's distance from the port's centre): 1 at the centre (the ship at its slot),
// 0 at kMooredFadeShare inner radii (a neighbour plot's centre: 2 inner), linear between. So the first leg of a walk out runs
// straight from the slot to the next plot's centre, and the last leg of a walk in from the previous plot's centre to the
// slot, with no jump to the city's centre.
const float kMooredFadeShare = 2.0f;
// A weight below this is 0: a ship at rest on a neighbour plot (whose centre the height field puts a hair nearer than 2
// inner radii) is not moved, and its mooring is dropped (the last step is at most 0.02 x 1.6 inner, about one world unit).
const float kMooredFadeMin = 0.02f;
// Ticket 5565: the places a port offers, in the order they are taken (world angle from +x in degrees; the default camera
// looks north, so the south ones first). Looks a, c, d: the plot's six corners, whose rays are the seams between two
// neighbour tiles. Look b: the six edges, each towards one neighbour tile. A neighbour tile is water when the height field at
// its centre is at or below the water level. A ship takes the free place where it
// lies best (the rule below), on a tie a seam between two water tiles before one with land on a side, then this order; a
// place whose only water is a one-tile lake (six land neighbours) when there is no other; no water: no place.
const int kMooredPlaces = 6;
const float kMooredSeamDeg[kMooredPlaces] = {-90.0f, -30.0f, -150.0f, 30.0f, 150.0f, 90.0f};
const float kMooredEdgeDeg[kMooredPlaces] = {-60.0f, -120.0f, 0.0f, 180.0f, 60.0f, 120.0f};
// Tenths of the inner radius: the ship lies 6 .. kMooredSeamFar10 out along its seam (look b: 6 .. kMooredEdgeFar10 out from
// the centre) and up to kMooredShift10 across it either way; at a seam with land on one side kMooredInsetNear10 ..
// kMooredInsetFar10 into the water tile. Of the spots whose footprint is water, looks a, c, d take the smallest shift (it
// keeps the hull off the next tile's boat), then the nearest; look b the nearest, then the smallest shift.
const int kMooredSeamFar10 = 18;
const int kMooredEdgeFar10 = 14;
const int kMooredShift10 = 3;
const int kMooredInsetNear10 = 2;
const int kMooredInsetFar10 = 5;
// Two moored hulls (rectangles of the footprint's size) are clear of each other at this gap (share of the inner radius).
const float kMooredHullGap = 0.02f;
// The search by directions, for a ship that finds no place above: the extra tries these directions from the plot centre (world angle from +x in degrees, y north; the
// garrison's order: south first, the default camera looks north) and in each the distances kMooredNearShare,
// kMooredNearShare + kMooredStepShare, ... up to kMooredFarShare (shares of the inner radius; the plot's edge is at 1, its
// south corner at 1.155). It takes the nearest distance at which the whole row's footprint is water, the earlier
// direction on a tie.
const int kMooredSides = 7;
const float kMooredSideDeg[kMooredSides] = {-90.0f, -60.0f, -120.0f, 0.0f, 180.0f, 60.0f, 120.0f};
const float kMooredNearShare = 0.6f;
const float kMooredFarShare = 1.6f;
const float kMooredStepShare = 0.1f;
// A ship's footprint (shares of the inner radius, x the look's scale): the root and the points kMooredHalfLength along the
// hull and kMooredHalfBeam across it on either side; each must be water (the height field at or below its water level).
// Set from round r1 (extras-units.md 4984.6): a trireme at stock scale is about one inner radius long; with 0.35 / 0.15
// the along-the-shore look stood with its stern on the beach.
const float kMooredHalfLength = 0.5f;
const float kMooredHalfBeam = 0.2f;
// The distance between neighbouring ships' roots in a row (shares of the inner radius, x the look's scale): side by side
// (looks a, c, d) and end to end (look b).
const float kMooredBeamGap = 0.5f;
const float kMooredLengthGap = 1.1f;

// A ship this extra moors: sea domain, alive (no dead or delayed-death flag).
bool IsLiveShip(const SrvFeed::UnitRecord& r);

// One ship's mooring: its root and the yaw that turns it (the seam's heading: yaw = facing angle + 90 degrees, the module's
// yaw 150 - 60 d degrees with the front along local -y; unit-formations.md 11.2), its scale.
struct MooredSlot
{
	float x = 0, y = 0, yaw = 0, scale = 1;
	int side = -1;       // 0..5: the index into kMooredSeamDeg (look b: kMooredEdgeDeg); kMooredPlaces + k: found by the
	                     // search, direction k of kMooredSideDeg; -1: no water spot for this ship
	float share = 0;     // the distance from the plot centre, in inner radii
};
// A place for one more ship of the port at (cx, cy): the first free place (seam or edge) that fits, else the nearest spot of
// the search (offsets 0, +gap, -gap, +2 gap, ... along the shore at each direction and distance). others: the ships already
// moored, this port's (whose places 0..5 are taken; the first `own` of them) and those of ports near by; the new hull is
// clear of them all (MooredHullsClear). False: no place.
bool PlanMooredShip(const c5r::heightfield::HeightGrid& g, float cx, float cy, float inner, MooredLook look,
                    const std::vector<MooredSlot>& others, size_t own, MooredSlot& out);
// n ships of one port, one after the other by PlanMooredShip: out gets n slots (side -1: no place for that ship). When a ship
// finds none, the rule before ticket 5565 (MooredRowSearch) is asked, and its row is taken if it holds more ships. False
// (out empty) when no ship is placed.
bool PlanMooredRow(const c5r::heightfield::HeightGrid& g, float cx, float cy, float inner, int n, MooredLook look,
                   std::vector<MooredSlot>& out);
// The rule of 2026-11-20: all n ships side by side (look b: end to end) at the nearest distance and direction of
// kMooredSideDeg that holds the whole row on water; else each on its own at least one gap from the ships before it.
bool MooredRowSearch(const c5r::heightfield::HeightGrid& g, float cx, float cy, float inner, int n, MooredLook look,
                     std::vector<MooredSlot>& out);
// True when the two hulls (rectangles 2 kMooredHalfLength x 2 kMooredHalfBeam, by their scales) are kMooredHullGap apart.
bool MooredHullsClear(const MooredSlot& a, const MooredSlot& b, float inner);
// The footprint test of one ship at (x, y) whose hull points along the world angle hullRad, at scale s.
bool MooredFootOnWater(const c5r::heightfield::HeightGrid& g, float x, float y, float hullRad, float inner, float s);
// The facing (world angle, radians) and the hull's direction of a look on the side at world angle a (radians); the row's
// gap for the look (share of the inner radius, before the scale).
float MooredFacing(MooredLook look, float a);
float MooredGapShare(MooredLook look);
float MooredScale(MooredLook look);

// What the extra does for one unit (pure: the unit tests check it without a scene).
struct MooredChoice
{
	enum Kind
	{
		NotShip = 0,     // not a live ship on a port plot (IsLiveShip, its plot's centre on land): untouched
		Held,            // held in a fight: untouched
		Walking,         // shown if hidden, no root or heading
		NoWaterSide,     // a port ship with no water spot: left as stock has it (never shown: it would stand on land)
		Placed           // shown if hidden, placed at its slot
	};
	Kind kind = NotShip;
	bool show = false;
	bool root = false;
	MooredSlot slot;
};
// port: the unit is a live ship whose record plot's centre is land (the extra's frame plan); walking: AirBaseWalking's
// rule for this unit; slot: its slot in its port's row (null: no water spot for it).
MooredChoice ChooseMoored(const srvunits::UnitExtraUnit& u, bool port, bool walking, const MooredSlot* slot);
// Ticket 5247: the fade's weight for a scene root d world units from the port's centre (inner: the hex's inner radius):
// clamp(1 - d / (kMooredFadeShare x inner), 0, 1), 0 below kMooredFadeMin; 0 for a value that is not finite or inner <= 0.
float MooredFadeWeight(float d, float inner);

// The option's values (D250, the owner 2026-11-24; value 1 by D381, 2026-12-05, fork #60 "full size is fine"): 0 = off
// (the default, D207), 1 = look (a) BowToLand (the unit's own art scale; was look (d) BowToLandSmall at 0.8), 2 = look (b)
// AlongShore. Looks (c) and (d) are not offered to players (no value names them; MakeShipsMoored's fixed-look form keeps
// them for the tests). False (look untouched) for a value that names no look.
bool MooredLookOfValue(int value, MooredLook& look);
// The look's short name for the log ("look (a) BowToLand").
const char* MooredLookName(MooredLook look);

// The extra itself. id: its option row (Vp64Opt::kShipsMoored; the maker in UnitExtraMakers() passes it). The look is the
// option's value in force (MooredLookOfValue of Vp64Opt::Extra(o, id).value), read once in configure; a value that names no
// look fails configure (one line). The extra logs its look once, after its first frame ("units extra ShipsMoored: look
// (a) BowToLand (ShipsMoored = 1)").
std::unique_ptr<UnitExtra> MakeShipsMoored(Vp64Opt::Id id);
// The same with a fixed look, whatever the value (the unit tests and the scratch look switch of the live step; never the
// product's maker).
std::unique_ptr<UnitExtra> MakeShipsMoored(Vp64Opt::Id id, MooredLook look);

// Counts of a ShipsMoored made here (tests, and the extra's research numbers); false for another extra. Unit-frames, except
// frames, ports (port plots with a ship, per frame) and rows (port plots with more than one ship, per frame). planned (ticket
// 5565): places newly given; a ship that keeps its place is not counted again. faded (ticket
// 5247): unit-frames drawn off their scene root by the walk fade (walking in or out, w > 0); left: of those, ships whose
// record plot is no longer the port (walking out).
struct MooredCounts
{
	uint64_t frames = 0, ports = 0, rows = 0, ships = 0, shown = 0, placed = 0, walking = 0, held = 0, noWaterSide = 0;
	uint64_t faded = 0, left = 0, planned = 0;
};
bool MooredCountsOf(const UnitExtra& x, MooredCounts& out);
// The look a ShipsMoored made here uses (after configure for the value-driven form); false for another extra.
bool MooredLookOf(const UnitExtra& x, MooredLook& out);

}  // namespace srvextras
