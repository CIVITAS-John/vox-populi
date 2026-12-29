// srv_fight_seam.h - ticket 5978 (epic 0042): a fight across the east-west seam of a wrapping map (unit-combat-server.md
// 18.138, 18.146). Hand-written for this repository. SPDX-License-Identifier: GPL-3.0-or-later
//
// The plots on both sides of the seam lie a whole period apart in world x, and the fight's core knows no period: every place
// of a fight is first taken to the copy of the map nearest the attacker's centre. Pure functions; nothing moves on a map
// without wrapX (the EXE's wrap period can be non-zero there, so the period alone is no test).
#pragma once
#include <cmath>
#include <vector>

#include "c5r/heightfield/heightfield.h"
#include "c5r/unitanim/combat.h"
#include "c5r/units/placement.h"

namespace srvunits {

// The world distance between two copies of the map: its columns times a column step of plotCentre.
inline float SeamPeriod(const c5r::heightfield::HeightGrid& g)
{
	return (float)g.mapW * g.hexToWorld[0] * g.sx;
}
// The whole periods that take x to the copy nearest ref: 0 when that is x itself, without wrapX, and for a number not finite.
inline float SeamShift(float x, float ref, float period, bool wrapX)
{
	if(!wrapX || !std::isfinite(period) || period <= 0 || !std::isfinite(x) || !std::isfinite(ref))
		return 0.0f;
	const float k = std::round((ref - x) / period);
	return k == 0.0f ? 0.0f : k * period;
}
// A unit's placement input moved to the copy nearest ref BEFORE its places are computed (its root, or its plot's centre);
// the shift. Places computed there are bit for bit those of its slots there, which the walk home goes to; places computed
// in its own copy and moved afterwards can differ in the last digit, and a figure then arrives a frame later.
inline float SeamBringInput(c5r::units::PlacementInput& in, const c5r::heightfield::HeightGrid& g, float ref)
{
	float x = in.rootX, y = in.rootY;
	if(!in.hasRoot && !c5r::units::plotCentre(g, in.plotX, in.plotY, x, y).ok())
		return 0.0f;
	const float d = SeamShift(x, ref, SeamPeriod(g), g.wrapX);
	if(d != 0.0f)
	{
		in.hasRoot = true;
		in.rootX = x + d;
		in.rootY = y;
	}
	return d;
}
// A participant's places (its centre, its standing figures, its whole layout) taken to the copy nearest ref; the shift.
inline float SeamBring(c5r::unitanim::CombatUnitFigures& u, float ref, float period, bool wrapX)
{
	const float d = u.has_centre ? SeamShift(u.centre_x, ref, period, wrapX) : 0.0f;
	if(d != 0.0f)
	{
		u.centre_x += d;
		for(std::vector<float>* v : {&u.x, &u.layout_x})
			for(float& x : *v)
				x += d;
	}
	return d;
}
// Every participant but the attacker, by the attacker's centre (none known: nothing moves); how many moved.
inline int SeamBringFight(const c5r::unitanim::CombatUnitFigures& att, c5r::unitanim::CombatUnitFigures& def,
                          std::vector<c5r::unitanim::CombatUnitFigures>& others, float period, bool wrapX)
{
	if(!att.has_centre)
		return 0;
	int n = SeamBring(def, att.centre_x, period, wrapX) != 0.0f ? 1 : 0;
	for(c5r::unitanim::CombatUnitFigures& u : others)
		n += SeamBring(u, att.centre_x, period, wrapX) != 0.0f ? 1 : 0;
	return n;
}

}  // namespace srvunits
