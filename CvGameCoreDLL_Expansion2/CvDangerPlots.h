/*	-------------------------------------------------------------------------------------------------------
	© 1991-2012 Take-Two Interactive Software and its subsidiaries.  Developed by Firaxis Games.  
	Sid Meier's Civilization V, Civ, Civilization, 2K Games, Firaxis Games, Take-Two Interactive Software 
	and their respective logos are all trademarks of Take-Two interactive Software, Inc.  
	All other marks and trademarks are the property of their respective owners.  
	All rights reserved. 
	------------------------------------------------------------------------------------------------------- */
#pragma once

#ifndef CIV5_DANGER_PLOTS_H
#define CIV5_DANGER_PLOTS_H

#include <vector>
#include <set>
#include "CvEnums.h"

// Stores all possible damage sources on a tile (terrain, improvements, cities, units)
typedef std::vector<std::pair<PlayerTypes,int>> DangerUnitVector;
typedef std::vector<std::pair<PlayerTypes,int>> DangerCityVector;
typedef std::set<std::pair<PlayerTypes,int>> UnitSet;

// Vox Deorum: an optional sink for the native starting danger forecast.
class VoxRlStartingDangerTrace;

//todo: return more information on top of the total danger
//might help to make better decisions in tactical AI
//alternatively: try to check whether attacks are mutually exclusive b/c of units blocking each other
//unfortunately MOD_COMBATAI_TWO_PASS_DANGER doesn't really work well if blocking units move ...
//wild idea: run a reverse tactsim for the enemy first and use that to find our most endangered units
struct UnitDangerEstimate
{
	int iTotalDamage;
	int iMeleeAttacks;
	int iRangedAttacks;
	int iWorstSingleAttack;
};

struct CvDangerPlotContents
{
	CvDangerPlotContents()
	{
		m_pPlot = NULL;
		reset();
	}

	void reset()
	{
		m_bFlatPlotDamage = false;
		m_iImprovementDamage = 0;
		m_iFogCount = 0;

		//make sure the allocated size doesn't grow too much over time
		m_apUnits.clear(); if (m_apUnits.capacity() > 5) { DangerUnitVector().swap(m_apUnits); m_apUnits.reserve(5); }
		m_apCities.clear(); //cities are fairly static so don't care to prune
		m_apCaptureUnits.clear(); if (m_apCaptureUnits.capacity() > 5) { DangerUnitVector().swap(m_apCaptureUnits); }
	};

	int GetDanger(const CvUnit* pUnit, const SUnitIDValueContainer& extraUnitDamage, int iExtraDamage, AirActionType iAirAction);
	int GetDanger(const CvCity* pCity, const CvUnit* pPretendGarrison, const SUnitIDValueContainer& extraUnitDamage, int iExtraSelfDamage = 0);
	std::vector<CvUnit*> GetPossibleAttackers(TeamTypes eTeamForVisibilityCheck) const;

	// should not normally be used if a city or unit is known, primarily for compatibility
	int GetDanger(bool bFixedDamageOnly);

	// just for internal use
	int GetAirUnitDamage(const CvUnit* pUnit, AirActionType iAirAction = AIR_ACTION_ATTACK);

	CvPlot* m_pPlot;
	bool m_bFlatPlotDamage;
	int m_iImprovementDamage; //only one citadel can affect a unit at a time
	DangerUnitVector m_apUnits;
	DangerCityVector m_apCities;
	DangerUnitVector m_apCaptureUnits; //for civilians
	int m_iFogCount;

private: // Vox Deorum: keeps the shared danger calculations internal.
	friend class CvDangerPlots; // Vox Deorum: lets the danger map invoke traced calculations.

	// Vox Deorum: shares combat math with the traced calculation and compiles out the trace when unused.
	template<bool Trace>
	int GetUnitDanger(const CvUnit* pUnit, const SUnitIDValueContainer& extraUnitDamage, int iExtraDamage,
		AirActionType iAirAction, VoxRlStartingDangerTrace* pTrace);
	// Vox Deorum: keeps attacker contributions from the city calculation used for a garrison.
	template<bool Trace>
	int GetCityDanger(const CvCity* pCity, const CvUnit* pPretendGarrison, const SUnitIDValueContainer& extraUnitDamage,
		int iExtraSelfDamage, VoxRlStartingDangerTrace* pTrace);
	// Vox Deorum: identifies the one attacker that contributes interception or air sweep damage.
	template<bool Trace>
	int GetAirDanger(const CvUnit* pUnit, AirActionType iAirAction, VoxRlStartingDangerTrace* pTrace);
};

//++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//  CLASS:      CvDangerPlots
//!  \brief		Used to calculate the relative danger of a given plot for a player
//
//!  Key Attributes:
//!  - Replaces the AI_getPlotDanger function in CvPlayerAI
//++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
class CvDangerPlots
{
	// Vox Deorum: the operational loop splits a unit's danger by threat from the plot contents.
	friend class CvTacticalOperationalLoop;
public:
	CvDangerPlots(void);
	~CvDangerPlots(void);

	void Init(PlayerTypes ePlayer);
	void Uninit();

	void UpdateDanger();
	int GetDanger(const CvPlot& pPlot, const CvUnit* pUnit, const SUnitIDValueContainer& unitDamageDealt, int iExtraDamage = 0, AirActionType iAirAction = AIR_ACTION_ATTACK);
	int GetDanger(const CvCity* pCity, const CvUnit* pPretendGarrison = NULL, const SUnitIDValueContainer& unitDamageDealt = SUnitIDValueContainer());
	int GetDanger(const CvPlot& pPlot, bool bFixedDamageOnly);

	std::vector<CvUnit*> GetPossibleAttackers(const CvPlot& Plot, TeamTypes eTeamForVisibilityCheck) const;
	// Vox Deorum: the known enemy units that can move onto the plot this turn, melee or ranged (the capture list)
	std::vector<CvUnit*> GetPossibleCapturers(const CvPlot& Plot) const;
	bool IsKnownAttacker(const CvUnit* pUnit) const;
	bool AddKnownAttacker(const CvUnit* pUnit);
	const UnitSet& GetVanishedUnits() const { return m_vanishedUnits; }

	void SetDirty();
	bool IsDirty() const { return m_bDirty; }

	// Vox Deorum: narrow capture reads of stored danger state. They never
	// trigger a refresh and never mutate the cache.
	PlayerTypes GetObserver() const { return m_ePlayer; }
	int GetTurnBuilt() const { return m_iTurnBuilt; }
	const UnitSet& GetKnownUnits() const { return m_knownUnits; }

	template<typename DangerPlots, typename Visitor>
	static void Serialize(DangerPlots& dangerPlots, Visitor& visitor);
	void Read(FDataStream& kStream);
	void Write(FDataStream& kStream) const;

protected:

	void AddFogDanger(CvPlot* pOrigin, TeamTypes eEnemyTeam, int iRange, bool bCheckOwnership);
	void UpdateDangerInternal(const PlotIndexContainer& plotsToIgnoreForZOC, bool bTurnChange, bool bWarChange);
	bool UpdateDangerSingleUnit(const CvUnit* pUnit, bool bIgnoreVisibility, const PlotIndexContainer& plotsToIgnoreForZOC);

	bool ShouldIgnorePlayer(PlayerTypes ePlayer);
	bool ShouldIgnoreUnit(const CvUnit* pUnit, bool bIgnoreVisibility = false);
	bool ShouldIgnoreCity(const CvCity* pCity, bool bIgnoreVisibility = false);
	bool ShouldIgnoreCitadel(CvPlot* pCitadelPlot, bool bIgnoreVisibility = false);

	void AssignUnitDangerValue(const CvUnit* pUnit, CvPlot* pPlot);
	void AssignCityDangerValue(const CvCity* pCity, CvPlot* pPlot);

	PlayerTypes m_ePlayer;
	bool m_bDirty;
	int m_iTurnBuilt;
	vector<CvDangerPlotContents> m_DangerPlots; //not serialized!
	UnitSet m_knownUnits;
	UnitSet m_vanishedUnits;
};

FDataStream& operator>>(FDataStream&, CvDangerPlots&);
FDataStream& operator<<(FDataStream&, const CvDangerPlots&);

#endif //CIV5_PROJECT_CLASSES_H
