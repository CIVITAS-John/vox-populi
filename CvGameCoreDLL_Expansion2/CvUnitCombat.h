/*	-------------------------------------------------------------------------------------------------------
	© 1991-2012 Take-Two Interactive Software and its subsidiaries.  Developed by Firaxis Games.  
	Sid Meier's Civilization V, Civ, Civilization, 2K Games, Firaxis Games, Take-Two Interactive Software 
	and their respective logos are all trademarks of Take-Two interactive Software, Inc.  
	All other marks and trademarks are the property of their respective owners.  
	All rights reserved. 
	------------------------------------------------------------------------------------------------------- */
#ifndef CVUNITCOMBAT_H
#define CVUNITCOMBAT_H

#pragma once

#include "CvUnit.h"
#include "CvPlot.h"

// Vox Deorum: listed rolls for each damage call of one forecast, from VoxDeorumRL/inference/damage_probe.h.
struct DamageProbe;

// Vox Deorum: the rolls that combat forecasts assume for random damage. Real combat draws its own.
struct SForecastRolls
{
	int iPer200; // 0 is the lowest roll, 100 the average, 200 the highest
	DamageProbe* pProbe; // Replaces the assumed roll of each damage call it lists, or NULL. The caller owns it.

	// Whether forecasts are ordinary average ones, so caches may keep them.
	bool IsAverage() const { return iPer200 == 100 && !pProbe; }
	// Returns the assumed roll for a random damage range.
	int GetRoll(int iRange) const;
};

extern SForecastRolls gForecastRolls;

// Vox Deorum: changes the assumed rolls until the scope ends. Each constructor leaves the other setting in place.
class ForecastRollScope
{
public:
	// Assumes one roll per 200 for every damage call.
	explicit ForecastRollScope(int iPer200);
	// Lists the rolls of single damage calls.
	explicit ForecastRollScope(DamageProbe* pProbe);
	// Restores the enclosing rolls.
	~ForecastRollScope();
private:
	// Only the original scope may restore the rolls.
	ForecastRollScope(const ForecastRollScope&);
	ForecastRollScope& operator=(const ForecastRollScope&);
	SForecastRolls m_previous;
};

// Combat controller for CvUnits
class CvUnitCombat
{
public:
	// Results from requesting an attack
	enum ATTACK_RESULT
	{
	    ATTACK_ABORTED		= 0,			// It was determined that the unit cannot make the attack, no attack was issued.
	    ATTACK_COMPLETED	= 1,			// The unit attacked and resolved the combat immediately
	    ATTACK_QUEUED		= 2				// The unit has queued the attack.  This may have occurred because the defender is busy or the attack is going to be visualized
	};

	enum ATTACK_OPTION
	{
	    ATTACK_OPTION_NONE	= 0,
	    ATTACK_OPTION_NO_DEFENSIVE_SUPPORT = 1
	};

	static void GenerateMeleeCombatInfo(CvUnit& kAttacker, CvUnit* pkDefender, CvPlot& kPlot, CvCombatInfo* pkCombatInfo);
	static void GenerateRangedCombatInfo(CvUnit& kAttacker, CvUnit* pkDefender, CvPlot& kPlot, CvCombatInfo* pkCombatInfo);
	static void GenerateRangedCombatInfo(CvCity& kAttacker, CvUnit* pkDefender, CvPlot& plot, CvCombatInfo* pkCombatInfo);
	static void GenerateAirCombatInfo(CvUnit& kAttacker, CvUnit* pkDefender, CvPlot& kPlot, CvCombatInfo* pkCombatInfo);
	static void GenerateAirSweepCombatInfo(CvUnit& kAttacker, CvUnit* pkDefender, CvPlot& kPlot, CvCombatInfo* pkCombatInfo);
	static void GenerateNuclearCombatInfo(CvUnit& kAttacker, CvPlot& plot, CvCombatInfo* pkCombatInfo);

	static bool ParadropIntercept(CvUnit& paraUnit, CvPlot& dropPlot);

	//returns damage times 100
	static int DoDamageMath(int iAttackerStrength100, int iDefenderStrength100, int iDefaultDamage100, int iMaxRandomDamage100, bool bIncludeRand, const CvSeeder& randomSeed, int iModifierPercent);
	static void ResolveCombat(const CvCombatInfo& kInfo, uint uiParentEventID = 0);

	static ATTACK_RESULT Attack(CvUnit& kAttacker, CvPlot& targetPlot, ATTACK_OPTION eOption);
	static ATTACK_RESULT AttackRanged(CvUnit& kAttacker, int iX, int iY, ATTACK_OPTION eOption);
	static ATTACK_RESULT AttackAir(CvUnit& kAttacker, CvPlot& targetPlot, ATTACK_OPTION eOption);
	static ATTACK_RESULT AttackAirSweep(CvUnit& kAttacker, CvPlot& targetPlot, ATTACK_OPTION eOption);
	static ATTACK_RESULT AttackCity(CvUnit& kAttacker, CvPlot& plot, ATTACK_OPTION eOption);
	static ATTACK_RESULT AttackNuclear(CvUnit& kAttacker, int iX, int iY, ATTACK_OPTION eOption);

	//	Return a ranged unit that will defend the supplied location against the attacker at the specified location.
	static CvUnit*		GetFireSupportUnit(PlayerTypes eDefender, int iDefendX, int iDefendY, int iAttackX, int iAttackY);
	static uint			ApplyNuclearExplosionDamage(CvPlot* pkTargetPlot, int iDamageLevel, CvUnit* pkAttacker = NULL);

protected:
	static void ResolveRangedUnitVsCombat(const CvCombatInfo& kCombatInfo, uint uiParentEventID);
	static void ResolveRangedCityVsUnitCombat(const CvCombatInfo& kCombatInfo, uint uiParentEventID);
	static void ResolveMeleeCombat(const CvCombatInfo& kCombatInfo, uint uiParentEventID);
	static void ResolveCityMeleeCombat(const CvCombatInfo& kCombatInfo, uint uiParentEventID);
	static void ResolveAirUnitVsCombat(const CvCombatInfo& kCombatInfo, uint uiParentEventID);
	static void ResolveAirSweep(const CvCombatInfo& kCombatInfo, uint uiParentEventID);
	static void ResolveNuclearCombat(const CvCombatInfo& kCombatInfo, uint uiParentEventID);

	static int GenerateNuclearExplosionDamage(CvPlot* pkTargetPlot, int iDamageLevel, CvUnit* pkAttacker, CvCombatMemberEntry* pkDamageArray, const int iMaxDamageMembers);
	static uint ApplyNuclearExplosionDamage(const CvCombatMemberEntry* pkDamageArray, int iDamageMembers, CvUnit* pkAttacker, CvPlot* pkTargetPlot, int iDamageLevel);

public:
	static void ApplyPostKillTraitEffects(CvUnit* pkWinner, CvUnit* pkLoser);
	static void ApplyPostCityCombatEffects(CvUnit* pkAttacker, CvCity* pkDefender, int iAttackerDamageInflicted);
	static void ApplyExtraUnitDamage(CvUnit* pkAttacker, const CvCombatInfo& kCombatInfo, uint uiParentEventID);
};

#endif // CVUNITCOMBAT_H
