// Installed from simulator/include/execution/move_route.h. Edit that source, then reinstall.

#pragma once

#include "move_route_reasons.h"

constexpr int kTacticalMoveFlags = CvUnit::MOVEFLAG_IGNORE_DANGER | CvUnit::MOVEFLAG_NO_STOPNODES |
    CvUnit::MOVEFLAG_ABORT_IF_NEW_ENEMY_REVEALED;

// Preserves the cached path and all of the fields GeneratePath uses to identify it.
struct SavedMovePath
{
    CvUnit& unit;
    CvPathNodeArray path;
    uint origin, destination, flags, turnSlice;

    // Copies the old cache so GeneratePath can still reuse a matching path.
    explicit SavedMovePath(CvUnit& actor)
        : unit(actor), path(actor.GetLastPath()), origin(actor.m_uiLastPathCacheOrigin),
          destination(actor.m_uiLastPathCacheDestination), flags(actor.m_uiLastPathFlags),
          turnSlice(actor.m_uiLastPathTurnSlice) {}

    // Restores the old cache even when a route is refused.
    ~SavedMovePath()
    {
        unit.m_kLastPath.swap(path);
        unit.m_uiLastPathCacheOrigin = origin;
        unit.m_uiLastPathCacheDestination = destination;
        unit.m_uiLastPathFlags = flags;
        unit.m_uiLastPathTurnSlice = turnSlice;
    }
};

// Checks the exact route without placing the unit, revealing plots, or recording contact steps.
template<class FormationOutput>
const char* ProbeMoveRoute(CvUnit& actor, const CvPlot* destination, const STacticalMovementGate* gate,
    bool forOfferedMove, SPath* path, FormationOutput saveFormation)
{
    using namespace moveRouteReasons;
    if (gate)
    {
        if (!destination) return kMissingMissionDestination;
        SavedMovePath saved(actor);
        if (!actor.GeneratePath(destination, kTacticalMoveFlags | gate->MoveFlags(actor), 0))
            return kNoFormationRoute;
        if (actor.GetPathEndFirstTurnPlot() != destination)
            return kShortFormationRoute;
        // Match CommitTacticalPath's route checks without recording the route for contact.
        const CvPathNodeArray& route = actor.GetLastPath();
        const char* refusal = nullptr;
        for (size_t i = 0; i < route.size(); ++i)
            if (!gate->Allows(actor, *route.GetPlotByIndex(static_cast<int>(i)), false))
            {
                refusal = kRefusedFormationRoute;
                break;
            }
        saveFormation(saved);
        return refusal;
    }

    if (!destination) return kMissingDestination;
    // The pathfinder checks entry against visible units. Use its visibility rule for offered moves.
    const bool checkEntry = !forOfferedMove || destination->isVisible(actor.getTeam());
    const char* refusal = !actor.canMove() ? kNoMovesLeft :
        destination->isEnemyUnit(actor.getOwner(), true, true) ? kEnemyUnitAtDestination :
        destination->isEnemyCity(actor) ? kEnemyCityAtDestination :
        checkEntry && !actor.canMoveInto(*destination) ? kCannotEnterDestination : nullptr;
    if (refusal) return refusal;
    // A copied decision binds its source's pathfinder to the staged board.
    SPath route = GC.GetPathFinder().GetPath(actor.plot(), destination, SPathFinderUserData(&actor, kTacticalMoveFlags));
    if (!route || route.vPlots.size() < 2U || route.vPlots.back().turns != 0)
        return kNoRouteThisTurn;
    if (path) *path = std::move(route);
    return nullptr;
}

// Offers only executable root routes, discarding all path output.
inline const char* OfferedMoveRoute(CvUnit& actor, const CvPlot* destination, const STacticalMovementGate* gate)
{
    return ProbeMoveRoute(actor, destination, gate, true, nullptr, [](SavedMovePath&) {});
}
