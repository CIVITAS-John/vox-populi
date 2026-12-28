#pragma once

#ifndef CIV5_TACTICAL_SEARCH_INTENT_H
#define CIV5_TACTICAL_SEARCH_INTENT_H

// Why the tactical AI runs one search. Unknown means that the caller gave no purpose.
// BattleFriendly, BattleNeutral, and BattleEnemy split a unit fight by the territory of the
// target tactical zone: our team's territory, neutral territory, or enemy territory.
// City attacks and city defense have intents of their own.
enum SearchIntent
{
    kSearchIntentUnknown = 0,
    kSearchIntentCityAssault = 1,
    kSearchIntentAttrition = 2,
    kSearchIntentExploitFlanks = 3,
    kSearchIntentSteamroll = 4,
    kSearchIntentSurgicalStrikeSupport = 5,
    kSearchIntentHedgehog = 6,
    kSearchIntentCounterattack = 7,
    kSearchIntentReinforce = 8,
    kSearchIntentGather = 9,
    kSearchIntentClearCamp = 10,
    kSearchIntentArmyContact = 11,
    kSearchIntentRangedOpportunity = 12,
    kSearchIntentBarbarianAttack = 13,
    kSearchIntentBattleFriendly = 14,
    kSearchIntentCityAttack = 15,
    kSearchIntentCityDefense = 16,
    kSearchIntentBattleNeutral = 17,
    kSearchIntentBattleEnemy = 18,
    kSearchIntentWithdraw = 19,
    kSearchIntentCount = 20
};

#endif //CIV5_TACTICAL_SEARCH_INTENT_H
