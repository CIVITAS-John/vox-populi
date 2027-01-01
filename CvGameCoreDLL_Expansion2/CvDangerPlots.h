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
#include <new>
#include "CvEnums.h"

#if defined(_WIN64) || defined(__LP64__)
// A minimal vector for trivially copyable elements that keeps the first N elements inside the object and only
// allocates heap storage when it grows beyond that. clear() releases any heap storage again.
// Each player keeps three of these for every plot of the map. With std::vector, every list that was ever written
// kept its own small heap block for the rest of the game (hundreds of thousands of blocks on large maps), which
// fragments the 32-bit address space. Most lists are empty and most of the others hold a single entry, so with
// N = 1 the danger map needs no heap blocks for them and each plot entry keeps the size it had with std::vector.
// Elements are kept in insertion order, exactly as std::vector does.
template<typename T, unsigned int N>
class CvInlineVector
{
public:
	typedef T value_type;
	typedef T* iterator;
	typedef const T* const_iterator;
	typedef unsigned int size_type;

	CvInlineVector() : m_uSize(0), m_uCapacity(N) {}
	CvInlineVector(const CvInlineVector& other) : m_uSize(0), m_uCapacity(N) { append(other); }
	~CvInlineVector() { clear(); }

	CvInlineVector& operator=(const CvInlineVector& other)
	{
		if (this != &other)
		{
			clear();
			append(other);
		}
		return *this;
	}

	iterator begin() { return data(); }
	iterator end() { return data() + m_uSize; }
	const_iterator begin() const { return data(); }
	const_iterator end() const { return data() + m_uSize; }

	size_type size() const { return m_uSize; }
	bool empty() const { return m_uSize == 0; }

	void push_back(const T& value)
	{
		const T copy(value); // value may refer to an element that grow() moves
		if (m_uSize == m_uCapacity)
			grow(m_uCapacity * 2 > 4 ? m_uCapacity * 2 : 4);
		new (data() + m_uSize) T(copy);
		m_uSize++;
	}

	// removes all elements and frees any heap storage
	void clear()
	{
		if (isOnHeap())
			::operator delete(m_storage.pHeap);
		m_uSize = 0;
		m_uCapacity = N;
	}

private:
	bool isOnHeap() const { return m_uCapacity > N; }
	T* data() { return isOnHeap() ? m_storage.pHeap : reinterpret_cast<T*>(m_storage.auInline); }
	const T* data() const { return isOnHeap() ? m_storage.pHeap : reinterpret_cast<const T*>(m_storage.auInline); }

	void grow(size_type uNewCapacity)
	{
		T* pNew = static_cast<T*>(::operator new(uNewCapacity * sizeof(T)));
		T* pOld = data();
		for (size_type i = 0; i < m_uSize; i++)
			new (pNew + i) T(pOld[i]);
		if (isOnHeap())
			::operator delete(m_storage.pHeap);
		m_storage.pHeap = pNew;
		m_uCapacity = uNewCapacity;
	}

	void append(const CvInlineVector& other)
	{
		for (const_iterator it = other.begin(); it != other.end(); ++it)
			push_back(*it);
	}

	size_type m_uSize;
	size_type m_uCapacity; // N while the elements are stored inline
	union
	{
		T* pHeap;
		unsigned int auInline[(N * sizeof(T) + sizeof(unsigned int) - 1) / sizeof(unsigned int)];
	} m_storage;
};

// Stores all possible damage sources on a tile (terrain, improvements, cities, units)
typedef CvInlineVector<std::pair<PlayerTypes,int>, 1> DangerUnitVector;
typedef CvInlineVector<std::pair<PlayerTypes,int>, 1> DangerCityVector;
#else
#include "CvDangerList.h"
#endif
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

class CvTacticalPosition;
class CDangerCache;
struct SPlacedUnit;
struct CvDangerPlotContents
{
	CvDangerPlotContents()
	{
		m_pPlot = NULL;
		m_observerTeam = NO_TEAM;
		reset();
	}

	void reset()
	{
		m_bFlatPlotDamage = false;
		m_iImprovementDamage = 0;
		m_iFogCount = 0;

#if defined(_WIN64) || defined(__LP64__)
		//short lists live inside the plot entry, longer ones release their heap storage here
		m_apUnits.clear();
		m_apCities.clear();
		m_apCaptureUnits.clear();
#else
		//make sure the allocated size doesn't grow too much over time
		m_apUnits.clear(); if (m_apUnits.capacity() > 5) { m_apUnits.release(); m_apUnits.reserve(5); }
		m_apCities.clear(); //cities are fairly static so don't care to prune
		m_apCaptureUnits.clear(); if (m_apCaptureUnits.capacity() > 5) { m_apCaptureUnits.release(); }
#endif
	};

	// a tactical position, when given, supplies the tiles that predicted withdrawals moved enemy units to
	// the result never counts our interceptors. piAirDamage receives the part of it that they could stop
	int GetDanger(const CvUnit* pUnit, const SUnitIDValueContainer& extraUnitDamage, int iExtraDamage, AirActionType iAirAction, class CDangerCache* pCache = NULL, const CvTacticalPosition* plan = NULL, int* piAirDamage = NULL);
	int GetDanger(const CvCity* pCity, const CvUnit* pPretendGarrison, const SUnitIDValueContainer& extraUnitDamage, int iExtraSelfDamage = 0, const CvTacticalPosition* plan = NULL);
	std::vector<CvUnit*> GetPossibleAttackers(TeamTypes eTeamForVisibilityCheck) const;

	// should not normally be used if a city or unit is known, primarily for compatibility
	int GetDanger(bool bFixedDamageOnly);

	// just for internal use
	int GetAirUnitDamage(const CvUnit* pUnit, AirActionType iAirAction = AIR_ACTION_ATTACK);

	// ordered so that the entry has no padding inside it (40 bytes): one entry per plot for every player
	CvPlot* m_pPlot;
	int m_iImprovementDamage; //only one citadel can affect a unit at a time
	int m_iFogCount;
	DangerUnitVector m_apUnits;
	DangerCityVector m_apCities;
	DangerUnitVector m_apCaptureUnits; //for civilians
	bool m_bFlatPlotDamage;
	signed char m_observerTeam;
	CvUnit* GetAttacker(PlayerTypes owner, int id) const;

private: // Vox Deorum: keeps the shared danger calculations internal.
	friend class CvDangerPlots; // Vox Deorum: lets the danger map invoke traced calculations.

	// Vox Deorum: shares combat math with the traced calculation and compiles out the trace when unused.
	template<bool Trace>
	int GetUnitDanger(const CvUnit* pUnit, const SUnitIDValueContainer& extraUnitDamage, int iExtraDamage,
		AirActionType iAirAction, VoxRlStartingDangerTrace* pTrace, CDangerCache* pCache, const CvTacticalPosition* plan = NULL, int* piAirDamage = NULL);
	// Vox Deorum: keeps attacker contributions from the city calculation used for a garrison.
	template<bool Trace>
	int GetCityDanger(const CvCity* pCity, const CvUnit* pPretendGarrison, const SUnitIDValueContainer& extraUnitDamage,
		int iExtraSelfDamage, VoxRlStartingDangerTrace* pTrace, const CvTacticalPosition* plan = NULL,
		std::vector<std::pair<const CvUnit*, int> >* pGarrisonHits = NULL);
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
	// our interceptors reduce the danger from aircraft. a caller that passes piAirDamage gets the full danger instead, and the part
	// of it that ApplyAirCover can reduce
	int GetDanger(const CvPlot& pPlot, const CvUnit* pUnit, const SUnitIDValueContainer& unitDamageDealt, int iExtraDamage = 0, AirActionType iAirAction = AIR_ACTION_ATTACK, class CDangerCache* pCache = NULL, int* piAirDamage = NULL);
	int GetDanger(const CvCity* pCity, const CvUnit* pPretendGarrison = NULL, const SUnitIDValueContainer& unitDamageDealt = SUnitIDValueContainer());
	int GetDanger(const CvPlot& pPlot, bool bFixedDamageOnly);

	// the plot's threats with the units that a tactical position moved seen from their new tiles
	void GetPlannedContents(const CvPlot& plot, const CvTacticalPosition& plan, CDangerCache& cache, CvDangerPlotContents& contents) const;
	int GetPlannedDanger(const CvPlot& plot, const CvUnit* unit, const CvTacticalPosition& plan, int damage, CDangerCache& cache, CDangerCache* attacks, int* piAirDamage = NULL);
	// Vox Deorum: one source's damage on the plan, for observations
	static int GetPlannedSourceDanger(CvDangerPlotContents& source, const CvUnit* unit, const CvCity* city,
		const SUnitIDValueContainer& unitDamageDealt, int damage, const CvTacticalPosition& plan);

	// the most that interception can take off the danger from aircraft, in percent
	enum { MAX_AIR_COVER_CHANCE = 50 };
	static int GetInterceptableDamage(const CvUnit* pAttacker, int iDamage);
	static int ApplyAirCover(int iDanger, int iAirDamage, int iCoverChance);
	// a missile fired at a city hits its best defender, as in combat
	static const CvUnit* ApplyMissileToCity(const CvCity* pCity, const CvUnit* pMissile, int iMissileSelfDamage, const CvUnit* pPretendGarrison,
		std::vector<SPlacedUnit>& defenders, int& iGarrisonHPLeft, int& iDamage);

	std::vector<CvUnit*> GetPossibleAttackers(const CvPlot& Plot, TeamTypes eTeamForVisibilityCheck) const;
	// Vox Deorum: the known enemy units that can move onto the plot this turn, melee or ranged (the capture list)
	std::vector<CvUnit*> GetPossibleCapturers(const CvPlot& Plot) const;
	// how often plots that we cannot see count as a possible threat to this plot. each time adds a little danger
	int GetFogCount(const CvPlot& Plot) const;
	static bool IsAircraftDetected(const CvUnit* unit, TeamTypes team);
	std::vector<const CvUnit*> GetKnownAircraft() const;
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

	// the build turn and flags of the plots as one number for the savegame, or -1 if they were never built
	int GetStateForSave() const;

	int FinishUnitDanger(const CvPlot& Plot, const CvUnit* pUnit, const SUnitIDValueContainer& unitDamageDealt, int iExtraDamage, int iDanger, int iAirDamage, int* piAirDamage) const;

	bool ShouldIgnorePlayer(PlayerTypes ePlayer);
	bool ShouldIgnoreUnit(const CvUnit* pUnit, bool bIgnoreVisibility = false);
	bool ShouldIgnoreCity(const CvCity* pCity, bool bIgnoreVisibility = false);
	bool ShouldIgnoreCitadel(CvPlot* pCitadelPlot, bool bIgnoreVisibility = false);

	void AssignUnitDangerValue(const CvUnit* pUnit, CvPlot* pPlot);
	void AssignCityDangerValue(const CvCity* pCity, CvPlot* pPlot);

	PlayerTypes m_ePlayer;
	bool m_bDirty;
	int m_iTurnBuilt;

	// parts of the saved state: the flags, and the factor of the build turn. VP64 savegames use the same numbers
	enum { SAVED_DIRTY = 1, SAVED_VANISHED_UNITS = 2, SAVED_TURN = 4 };
	bool m_bVanishedUnitsPlaced; //whether the last rebuild put the vanished units on the plots
	int m_iStateFromSave; //the loaded state until the first rebuild uses it, otherwise -1
	int m_iTurnLoaded; //the game turn of the last load, otherwise -1

	vector<CvDangerPlotContents> m_DangerPlots; //not serialized!
	UnitSet m_aircraft; // derived from the current danger map, including remembered aircraft
	UnitSet m_knownUnits;
	UnitSet m_vanishedUnits;
};

FDataStream& operator>>(FDataStream&, CvDangerPlots&);
FDataStream& operator<<(FDataStream&, const CvDangerPlots&);

#endif //CIV5_PROJECT_CLASSES_H
