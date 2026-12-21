// Installed from simulator/include/execution/move_route_reasons.h. Edit that source, then reinstall.

#pragma once

namespace moveRouteReasons {

// Stable refusal reasons shared by execution and root move validation.
constexpr char kMissingMissionDestination[] = "the native movement mission destination does not exist";
constexpr char kNoFormationRoute[] = "native pathfinding found no route for the formation move";
constexpr char kShortFormationRoute[] = "the formation route ends before the destination this turn";
constexpr char kRefusedFormationRoute[] = "the route no longer satisfies the formation's checked movement";
constexpr char kMissingDestination[] = "the movement destination does not exist";
constexpr char kNoMovesLeft[] = "the moving unit has no moves left";
constexpr char kEnemyUnitAtDestination[] = "an enemy unit occupies the movement destination";
constexpr char kEnemyCityAtDestination[] = "an enemy city occupies the movement destination";
constexpr char kCannotEnterDestination[] = "the moving unit cannot enter the destination";
constexpr char kNoRouteThisTurn[] = "native pathfinding could not reach the destination";

} // namespace moveRouteReasons
