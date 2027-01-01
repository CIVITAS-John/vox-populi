// Installed from simulator/src/replica/commands/live_engagement.h. Edit that source, then reinstall.

#pragma once

#include "CvTacticalAI.h"
#include "CvDangerPlots.h"
#include "VoxTactical/CvTacticalSearchShared.h"
#include "CvGameCoreUtils.h"
#include "CvAStar.h"
#include <memory>
#include <set>

using i8 = signed char;
using u8 = unsigned char;
using i32 = int;
using u32 = unsigned int;

#include "unit_ref.h"
#include "policy_types.h"

// VP64 caller inputs. The movement gate and live objects must outlive the walk.
struct LiveEngagement
{
    PlayerTypes player;
    std::vector<UnitRef> participants;
    CvPlot* target;
    SearchIntent intent;
    eAggressionLevel aggression;
    STacticalFlavors flavors;
    bool distanceRelevant;
    bool returnToStart;
    int reserve;
    const STacticalMovementGate* movement = nullptr;
    u32 families = POLICY_ACTION_ALL;
    int operationId = -1;
    int battlefieldZoneId = 0;

    // Read the acting player.
    PlayerTypes Player() const { return player; }
    // Preserve the caller's participant order.
    const std::vector<UnitRef>& RequestParticipants() const { return participants; }
    // Return the live engagement center.
    int RequestTargetPlotIndex() const { return target ? target->GetPlotIndex() : -1; }
    // Supply the caller's search intent.
    SearchIntent RequestSearchPurpose() const { return intent; }
    // Supply the caller's aggression.
    eAggressionLevel RequestAggressionLevel() const { return aggression; }
    // Select the caller's distance rules.
    bool RequestTargetDistanceRelevant() const { return distanceRelevant; }
    // Require actors to finish on their starting plots when requested.
    bool RequestReturnToStartPositions() const { return returnToStart; }
    // Read the caller's movement reserve.
    int RequestSaveMovement() const { return reserve; }
    // Resolve a command operand on the live map.
    CvPlot* FindPlot(int index) const { return GC.getMap().plotByIndex(index); }
    // Resolve an actor without accepting a foreign unit with the same ID.
    CvUnit* FindUnit(UnitRef ref) const { return ref.owner == player ? GET_PLAYER(player).getUnit(ref.id) : nullptr; }
    // Read the live player's team for root sight.
    const CvPlayerAI* FindPlayer(PlayerTypes owner) const { return &GET_PLAYER(owner); }
};

// Use the flavors already resolved by the engagement caller.
inline STacticalFlavors RequestSearchFlavors(const LiveEngagement& request) { return request.flavors; }

namespace simulatorObservation {
// Test sight before speculative replay touches the target.
inline bool IsCurrentlyVisible(const LiveEngagement& request, int index)
{
    const CvPlot* plot = request.FindPlot(index);
    return plot && plot->isVisible(GET_PLAYER(request.player).getTeam());
}

// Restrict attack operands to enemies visible to the acting team at the root.
inline bool HasVisibleEnemy(const LiveEngagement& request, int index)
{
    const CvPlayerAI& self = GET_PLAYER(request.player);
    const CvPlot* plot = request.FindPlot(index);
    if (!plot || !plot->isVisible(self.getTeam())) return false;
    if (plot->isCity() && self.IsAtWarWith(plot->getOwner())) return true;
    for (int n = 0; n < plot->getNumUnits(); ++n)
    {
        const CvUnit* unit = plot->getUnitByIndex(n);
        if (unit && !unit->isDelayedDeath() && self.IsAtWarWith(unit->getOwner()) &&
            (MOD_VOX_TACTICAL_AIR_SEARCH && unit->getDomainType() == DOMAIN_AIR
                ? CvDangerPlots::IsAircraftDetected(unit, self.getTeam()) : !unit->isInvisible(self.getTeam(), false, false)))
            return true;
    }
    return false;
}
}

#include "node_walk.h"
