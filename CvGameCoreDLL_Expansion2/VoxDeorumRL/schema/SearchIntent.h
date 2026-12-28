// Installed from simulator/schema/shared/SearchIntent.h. Edit that source, then reinstall.

#ifndef VOX_RL_SEARCH_INTENT_H
#define VOX_RL_SEARCH_INTENT_H

#include "VoxRlTypes.h"
#include "VoxTactical/CvTacticalSearchIntent.h"

// Identifies the command behind a recorded search. Only Gather installs a stop scope.
enum VoxRlSearchCommandKind
{
    VOX_RL_SEARCH_COMMAND_NONE = 0,
    VOX_RL_SEARCH_COMMAND_GATHER = 1,
    VOX_RL_SEARCH_COMMAND_WITHDRAW = 2
};

static const char* const kSearchIntentNames[kSearchIntentCount] =
{
    "Unknown",
    "CityAssault",
    "Attrition",
    "ExploitFlanks",
    "Steamroll",
    "SurgicalStrikeSupport",
    "Hedgehog",
    "Counterattack",
    "Reinforce",
    "Gather",
    "ClearCamp",
    "ArmyContact",
    "RangedOpportunity",
    "BarbarianAttack",
    "BattleFriendly",
    "CityAttack",
    "CityDefense",
    "BattleNeutral",
    "BattleEnemy",
    "Withdraw"
};

// Returns a stable display name, treating unvalidated values as unknown.
inline const char* SearchIntentName(u8 intent)
{
    return intent < static_cast<u8>(kSearchIntentCount)
        ? kSearchIntentNames[intent]
        : kSearchIntentNames[kSearchIntentUnknown];
}

#endif
