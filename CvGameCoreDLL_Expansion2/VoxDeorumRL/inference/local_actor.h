// Installed from simulator/src/replica/tactical/local_actor.h. Edit that source, then reinstall.

#pragma once

#ifdef VOX_SIMULATOR_GENERATED_HEADER
#include "replica/actor_host.h"
#else
#include "actor_host.h"
#endif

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
        !unit.isInvisible(team, false, false);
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
