// srv_unit_damage_smoke.h - AircraftDamageSmoke, the unit extra that has a damaged aircraft trail smoke while it flies
// (epic 0455, ticket 4989; option [Extras] AircraftDamageSmoke, a visual addition, default 0). Written 2026-12-08 for this
// repository. SPDX-License-Identifier: GPL-3.0-or-later
//
// Design and results: research/05-graphics-composition/extras-units.md section "4989". The extra only decides WHICH units
// smoke (UnitOverride::smoke, a level per unit-frame); the units host starts, moves and stops one particle instance of the
// game's own VisEffect kDamageSmokeEffect per smoking unit, at the unit's drawn figure, in the trigger stream's extras
// particle scene (ticket 4790's particle route, opened for the extras' own instances only while render_particles = 0:
// every fight effect stays the EXE's as without the extra). The effect is read from the player's install at run time (D83).
//
// Which units (DamageSmokeChoice): an aircraft (domain air), alive (no dead or delayed-death flag), drawn this frame (stock
// lists it or an extra before this one shows it), at or below half its hit points (DamagedForSmoke: damage > 0, maxHP > 0,
// 2 x damage >= maxHP), and flying: an extra before this one flies it (UnitOverride::flying: AirInterceptPatrol,
// AirRebaseFlight, ticket 5196) or a fight holds it (an air strike: the smoke on its way home; the seam keeps a smoke-only
// override of a held unit and never its root or turn). A parked aircraft does not smoke (the Architect's "on its way home").
// Display only: reads the scene's tables, never calls the DLL; it sets no root, heading, scale or lift.
#pragma once
#include <stdint.h>
#include <memory>
#include <string>

#include "srv_units_extras.h"

namespace srvextras {

// The game's own fire-and-smoke trail of an aircraft (particle-only: one particle effect, no model, child or sound), the
// smaller of its two VisEffects (Transform Scale 2.5 against _01's 4.5) [C, the install's EffectData, read 2026-12-08].
const char* const kDamageSmokeEffect = "ART_DEF_VEFFECT_TRAIL_PLANE_DEATH_02";

// At or below half its hit points: damage > 0, maxHP > 0 and 2 x damage >= maxHP (VP aircraft: 100 HP, smoke from 50 damage).
bool DamagedForSmoke(int16_t damage, int16_t maxHP);

// What the extra does for one unit (pure: the unit tests check it without a scene). flying = the override's flying level as
// the extras before this one left it; shown = the override's show (an extra before this one lists a unit stock hides).
struct DamageSmokeChoice
{
	enum Kind
	{
		NotAircraft = 0,   // not domain air (or no record): untouched
		Dead,              // dead or delayed death: untouched (the EXE's own death effects)
		NotDrawn,          // neither stock nor an extra lists it: nothing drawn, no smoke
		Healthy,           // above half its hit points (or no maxHP): no smoke
		Parked,            // damaged, not flying, not held: no smoke
		Flying,            // damaged and flown by an extra: smoke
		Held               // damaged and held in a fight: smoke
	};
	Kind kind = NotAircraft;
	bool smoke = false;
};
DamageSmokeChoice ChooseDamageSmoke(const srvunits::UnitExtraUnit& u, bool flying, bool shown);

// The extra. id: its option row (Vp64Opt::kAircraftDamageSmoke; the maker in UnitExtraMakers() passes it).
std::unique_ptr<UnitExtra> MakeAircraftDamageSmoke(Vp64Opt::Id id);

// Counts of an AircraftDamageSmoke made here (tests, the research numbers); false for another extra. Unit-frames.
struct DamageSmokeCounts
{
	uint64_t frames = 0, aircraft = 0, dead = 0, notDrawn = 0, healthy = 0, parked = 0, flying = 0, held = 0;
};
bool DamageSmokeCountsOf(const UnitExtra& x, DamageSmokeCounts& out);

}  // namespace srvextras
