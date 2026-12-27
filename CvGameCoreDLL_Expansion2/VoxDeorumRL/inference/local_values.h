// Installed from simulator/include/replica/local_values.h. Edit that source, then reinstall.

#pragma once

#include "actor_host.h"

#include <map>
#include <set>

// Protects both grades and the city token against temporarily depressed native economic values.
double GradeCityValue(int economicValue, int population, int oneBasedEra);

// Converts the empire's military value into typical units per city.
double TacticalCityUnits(double armyValue, double typicalWorth, int cityCount);

// Capture needs the old city's terms even after ownership changes.
struct CaptureTerms
{
    int population;
    int gameTurnAcquired;
    int capturePlunderModifier;
};

// The facts that decide whether a unit type is a civilian and what that civilian is worth.
struct UnitPriceFacts
{
    int combat;
    int rangedCombat;
    int nukeDamageLevel;
    int power;
    int productionCost;
    bool trade;
    bool spaceshipPart;
    bool greatPerson;
    bool founder;
    // The acting player's extra cost for the unit class when its class rules make the class eligible, else 0.
    double founderExtraCost;
};

// Classifies a native unit entry by the same rules as the frozen grade.
bool IsPricedCivilian(const CvUnitEntry& type);

// Reports whether a type is an ordinary civilian: no combat, ranged combat, nuclear damage, or positive power.
bool IsPricedCivilian(const UnitPriceFacts& facts);

// Returns a civilian's full worth, or 0 for a military type. Trade units and spaceship parts are zero. Great People
// are gradeGreatPersonValueMultiple typical military units, or that many Workers without one. Founders use the
// acting player's extra cost, then the raw cost, then the Worker. Other civilians use their positive raw cost.
double CivilianWorth(const UnitPriceFacts& facts, double typicalWorth, double workerCost);

// Returns a type's base worth for valuation, which prices the Atomic Bomb at its revised power.
double ValuationBaseWorth(int power, int productionCost, int nukeDamageLevel);

// Returns a unit's full price from current values, without a scoring reference. The acting player decides the
// upgrade premium of its own ready units, and the extra cost for all founders.
double CurrentUnitWorth(const CvUnit& unit, i8 actingPlayer, double typicalWorth, double workerCost);

// Returns the raw cost of one Worker from the current class defaults, or 0 when none provides one.
double CurrentWorkerCost();

// Returns the current value of the player's living military roster units, the army part of the gold scale.
// Optionally retains full-health prices for the same root's unit tokens.
double CurrentUnitBase(i8 player, const std::set<UnitRef>& roster, std::map<UnitRef, double>* prices = 0);

// Prices the current roster without frozen scoring inputs.
double CurrentGoldScale(i8 player, const std::set<UnitRef>& roster);

// Returns the grade's ground base: groundUnitWeight per military unit plus watched land weight.
double GradeGroundBase(u32 units, double land);

// Returns the yield one kill pays the attacker under approximation A4, with the game-speed percent applied; the
// branch's victory instant yield pays it, and the local token adapter forecasts gold from it.
int KillYield(const CvUnit& attacker, const CvUnit& defender, YieldTypes yield);

// Returns native acquireCity's capture gold for a conquered city at the given rolls of CAPTURE_GOLD_RAND1 and
// CAPTURE_GOLD_RAND2; a major captor receives it when positive.
int CaptureGold(const CaptureTerms& lost, int captorPlunderModifier, int roll1, int roll2);

// Returns the capture gold a major captor receives, averaged over the rolls.
double ExpectedCaptureGold(const CaptureTerms& lost, int captorPlunderModifier);

// Returns native receiveGoody's gold reward for one draw of GOODY_GOLD_RAND_AMOUNT, with its scaling (A18).
int GoodyGold(const CvPlayerAI& player, const CvUnit* unit, int draw);

// Answers whether a unit that ends a move on a goody hut claims it, as native doGoody decides.
bool CanClaimGoody(const CvUnit& unit);

// Returns the gold a unit expects from popping a goody hut on a plot, as the branch pays it (A18).
double ExpectedGoodyGold(const CvUnit& unit, const CvPlot& plot);

// Returns the gold native CvUnit::pillage pays for an improvement at an era and a pillage change percent, averaged
// over its roll.
double AveragePillageGold(const CvImprovementEntry& improvement, int era, int pillageChange);

// Returns the gold an owner loses when its improvement is pillaged: the native pillage average at the owner's era
// with no pillage change. The pillage loss grade charge and the tiles.pillage_loss input both use it.
double PillageLossGold(PlayerTypes owner, const CvImprovementEntry& improvement);

// Returns the gold a unit's player receives when the unit clears a barbarian camp on a plot.
double ExpectedCampGold(const CvUnit& unit, const CvPlot& plot);

// Native payout shared with CvPlayerTrade::PlunderTradeRoute and extracted by plunder-and-pillage.json.
int VoxPlunderTradeRouteGold(int iDomainModifier, int iPlundererEra, bool bHighSeaRaider);

// Returns the gold a plunderer takes from one trade route through the extracted native arithmetic: the base plunder gold
// with the route domain's modifier, scaled by the game speed's instant yield percent and the plunderer's era (at least
// one), and tripled for a high-seas raider. The branch's plunder effect, the grade's route-loss charge, and the trade
// tokens all read this formula. Needs the bound game rules.
int TradeRoutePlunderGold(DomainTypes routeDomain, int plundererEra, bool highSeaRaider);

// Map native personality to the actor and grade flavor scale.
u8 GradeFlavorFromPersonality(int value);

// Returns whether a plot holds a strategic or luxury resource that the team has revealed. Ground weights it with
// the evaluated player's team, and the local token adapter marks it with the acting team.
bool IsGroundResource(const PolicyContext& rules, const CvPlot& plot, TeamTypes team);

// Returns whether a plot holds a bonus resource that the team has revealed. Ground weights it on workable plots.
bool IsGroundBonus(const PolicyContext& rules, const CvPlot& plot, TeamTypes team);
