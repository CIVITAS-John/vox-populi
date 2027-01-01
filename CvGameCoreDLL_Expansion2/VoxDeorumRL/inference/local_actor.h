// Installed from simulator/src/replica/tactical/local_actor.h. Edit that source, then reinstall.

#pragma once

#ifdef VOX_SIMULATOR_GENERATED_HEADER
#include "replica/actor_host.h"
#else
#include "actor_host.h"
#endif

#include <algorithm>

namespace localTokens {

// Observation can name foreign units, unlike the walk's command operands.
inline const CvUnit* ActorUnit(UnitRef ref)
{
    return GET_PLAYER(static_cast<PlayerTypes>(ref.owner)).getUnit(ref.id);
}

// Resolve a city by owner as well as local ID.
inline CvCity* ActorCity(CityRef ref)
{
    return GET_PLAYER(static_cast<PlayerTypes>(ref.owner)).getCity(ref.id);
}

// Current sight also covers tiles whose permanent reveal bit has yet to catch up.
inline bool KnownPlot(const CvPlot& plot, TeamTypes team)
{
    return plot.isVisible(team, false) || plot.isRevealed(team, false);
}

// Team sight still conceals invisible units.
inline bool VisibleUnit(const CvUnit& unit, TeamTypes team)
{
    return unit.plot() && !unit.isDelayedDeath() && unit.plot()->isVisible(team, false) &&
        (MOD_VOX_TACTICAL_AIR_SEARCH && unit.getDomainType() == DOMAIN_AIR
            ? CvDangerPlots::IsAircraftDetected(&unit, team) : !unit.isInvisible(team, false, false));
}

// Answers whether a unit has any ability to intercept aircraft, whatever its activity, plot and spent interceptions.
inline bool HasInterception(const CvUnit& unit)
{
    return unit.GetAirInterceptRange() > 0 && unit.GetNumInterceptions() > 0 && unit.getInterceptChance() > 0;
}

// Returns a unit's interception chance in percent at the given hit points, before the attacker's evasion.
inline int InterceptionChance(const CvUnit& unit, int hitPoints)
{
    return std::max(0, std::min(100, unit.getInterceptChance() * hitPoints / std::max(1, unit.GetMaxHitPoints())));
}

// Returns the interceptions a unit can still make this turn after those the plan has used up.
inline int InterceptionsLeft(const CvUnit& unit, int used)
{
    return std::max(0, unit.GetNumInterceptions() - unit.getMadeInterceptionCount() - used);
}

// Read the old owner's plunder modifier before a speculative capture.
inline int CaptureModifier(const PolicyContext& context, CityRef ref, const CvCity& city)
{
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    return context.FindCity(ref)->capturePlunderModifier;
#else
    return city.getCapturePlunderModifier();
#endif
}

// Read the acting player's native danger contents for one plot.
inline const CvDangerPlotContents* ActorDanger(const PolicyContext& context, PlayerTypes player, int plot)
{
#ifdef VOX_SIMULATOR_GENERATED_HEADER
    return context.DangerContents(player, plot);
#else
    return &CvTacticalOperationalLoop::DangerContents(player, *context.FindPlot(plot));
#endif
}

} // namespace localTokens
