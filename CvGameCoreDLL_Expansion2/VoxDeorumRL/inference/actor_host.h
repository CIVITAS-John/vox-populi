// Installed from simulator/include/replica/actor_host.h. Edit that source, then reinstall.

#pragma once

#ifdef VOX_SIMULATOR_GENERATED_HEADER
#include "replica/commands.h"
using PolicyContext = SimulatorContext;
#else
#include "policy_host.h"
#include "CvDangerPlots.h"
#include "CvDiplomacyAI.h"
#include "CvGrandStrategyAI.h"
#include "CvMinorCivAI.h"
#include "CvCorporationClasses.h"
#include "VoxTactical/CvTacticalOperationalValue.h"
#include "VoxTactical/CvTacticalOperationalLoop.h"
#include "../schema/MilitaryFlavors.h"
#endif

#include <map>
#include <set>

// Side facts at the root. Detached grading worlds supply the same fields as the live board.
struct ActorRelations
{
    std::map<i8, i8> teams, masters, minorAllies;
    std::set<i8> opponents;

    // Include teammates, master and vassal teams, then their allied minors.
    std::set<i8> Friends(i8 player) const
    {
        std::set<i8> friends;
        if (!teams.count(player)) return friends;
        const i8 own = teams.at(player);
        const i8 master = masters.count(own) ? masters.at(own) : -1;
        for (const auto& other : teams)
        {
            const i8 team = other.second;
            if (other.first != player && (team == own || (master >= 0 && team == master) ||
                (masters.count(team) && masters.at(team) == own))) friends.insert(other.first);
        }
        auto allies = friends;
        allies.insert(player);
        for (const auto& minor : minorAllies)
            if (allies.count(minor.second) && minor.first != player) friends.insert(minor.first);
        return friends;
    }
};

#ifdef VOX_SIMULATOR_GENERATED_HEADER
// Read relations even when grading a detached checkpoint.
inline ActorRelations ReadRelations(const WorldState& world)
{
    ActorRelations result;
    for (const auto& player : world.playersById) result.teams[player.first] = player.second.team;
    for (const auto& team : world.teamsById) result.masters[team.first] = team.second.vassalOf;
    result.minorAllies = world.minorAllies;
    return result;
}
#endif
