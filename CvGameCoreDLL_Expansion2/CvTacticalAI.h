/*	-------------------------------------------------------------------------------------------------------
	© 1991-2012 Take-Two Interactive Software and its subsidiaries.  Developed by Firaxis Games.  
	Sid Meier's Civilization V, Civ, Civilization, 2K Games, Firaxis Games, Take-Two Interactive Software 
	and their respective logos are all trademarks of Take-Two interactive Software, Inc.  
	All other marks and trademarks are the property of their respective owners.  
	All rights reserved. 
	------------------------------------------------------------------------------------------------------- */
#pragma once

#ifndef CIV5_TACTICAL_AI_H
#define CIV5_TACTICAL_AI_H

#include "CvAStar.h"

// For army movement, search intents and air combat
#include "CvAIOperation.h"
#include "VoxTactical/CvTacticalSearchIntent.h"
#if defined(MOD_IPC_CHANNEL)
#include "VoxDeorumRL/schema/SearchIntent.h" // Vox Deorum: command kinds of recorded searches
#endif
#include "VoxTactical/CvTacticalAirSearch.h"

class FDataStream;

//for tactical combat
enum eAggressionLevel { AL_NONE, AL_LOW, AL_MEDIUM, AL_HIGH, AL_BRAVEHEART };
extern const unsigned char TACTICAL_COMBAT_MAX_TARGET_DISTANCE;
extern const short TACTICAL_COMBAT_IMPOSSIBLE_SCORE;

// STL "find_if" predicate
class UnitIDMatch
{
public:
	UnitIDMatch(int iUnitID)
		: m_iMatchingUnitID(iUnitID)
	{}

	bool operator()(int element) const
	{
		return (element == m_iMatchingUnitID);
	}

private:
	int m_iMatchingUnitID;
};

// Object stored in the list of current move units (m_CurrentMoveUnits)
class CvTacticalUnit
{
public:
	CvTacticalUnit(int iID)
		: m_iID(iID),
		m_iAttackStrength(0),
		m_iHealthPercent(0),
		m_iMovesToTarget(0),
		m_iExpectedTargetDamage(0),
		m_iExpectedSelfDamage(0),
		m_iAttackPriority(0),
		m_pInterceptor(NULL)
	{
	}

	bool operator<(const CvTacticalUnit& unit) const
	{
		return m_iAttackPriority > unit.m_iAttackPriority;
	}

	int GetID() const
	{
		return m_iID;
	};

	void SetHealthPercent(int curHitPoints, int maxHitPoints)
	{
		ASSERT(maxHitPoints != 0);
		m_iHealthPercent = curHitPoints * 100 / maxHitPoints;
		UpdatePriority();
	}
	int GetHealthPercent() const
	{
		return m_iHealthPercent;
	};
	void SetAttackStrength(int iAttackStrength)
	{
		m_iAttackStrength = iAttackStrength;
		UpdatePriority();
	};
	int GetAttackStrength() const
	{
		return m_iAttackStrength;
	};
	void SetExpectedTargetDamage(int iExpectedDamage)
	{
		m_iExpectedTargetDamage = iExpectedDamage;
	};
	int GetExpectedTargetDamage() const
	{
		return m_iExpectedTargetDamage;
	};
	void SetExpectedSelfDamage(int iExpectedDamage)
	{
		m_iExpectedSelfDamage = iExpectedDamage;
	};
	int GetExpectedSelfDamage() const
	{
		return m_iExpectedSelfDamage;
	};
	void SetMovesToTarget(int iMoves)
	{
		m_iMovesToTarget = iMoves;
	};
	int GetMovesToTarget() const
	{
		return m_iMovesToTarget;
	};

	void SetInterceptor(CvUnit* pInterceptor)
	{
		m_pInterceptor = pInterceptor;
	}
	CvUnit* GetInterceptor() const
	{
		return m_pInterceptor;
	};

	// Derived
	int GetAttackPriority() const
	{
		return m_iAttackPriority;
	}

private:
	void UpdatePriority() { m_iAttackPriority = m_iAttackStrength * m_iHealthPercent; }

	int m_iID;
	int m_iAttackStrength; //combat strength values are scaled x100 and exceed SHRT_MAX
	short m_iHealthPercent;
	short m_iMovesToTarget;
	short m_iExpectedTargetDamage;
	short m_iExpectedSelfDamage;
	int m_iAttackPriority;
	CvUnit* m_pInterceptor;
};

// Object stored in the list of current move cities (m_CurrentMoveCities)
class CvTacticalCity
{
public:
	CvTacticalCity()
	{
		m_iID = 0;
		m_iExpectedTargetDamage = 0;
	}

	bool operator<(const CvTacticalCity& city) const
	{
		return (GetExpectedTargetDamage() > city.GetExpectedTargetDamage());
	}

	// Accessors
	void SetID(int iID)
	{
		m_iID = iID;
	};
	int GetID() const
	{
		return m_iID;
	};
	void SetExpectedTargetDamage(int iExpectedDamage)
	{
		m_iExpectedTargetDamage = iExpectedDamage;
	};
	int GetExpectedTargetDamage() const
	{
		return m_iExpectedTargetDamage;
	};

private:
	int m_iID;
	int m_iExpectedTargetDamage;
};

//a simple wrapper around std::vector so we can log/break on certain units being added (in a central place)
class CTacticalUnitArray
{
public:
	CTacticalUnitArray() : m_eCurrentMoveType(AI_TACTICAL_MOVE_NONE) {}

	std::vector<CvTacticalUnit>::const_iterator begin() const { return m_vec.begin(); }
	std::vector<CvTacticalUnit>::const_iterator end() const { return m_vec.end(); }
	std::vector<CvTacticalUnit>::iterator begin() { return m_vec.begin(); }
	std::vector<CvTacticalUnit>::iterator end() { return m_vec.end(); }
	std::vector<CvTacticalUnit>::size_type size() const { return m_vec.size(); }
	std::vector<CvTacticalUnit>::reference operator[](std::vector<CvTacticalUnit>::size_type _Pos) { return m_vec[_Pos]; }
	std::vector<CvTacticalUnit>::iterator erase(std::vector<CvTacticalUnit>::const_iterator _Where) { return m_vec.erase(_Where); }
	CvTacticalUnit& back() { return m_vec.back(); }
	void push_back(const CvTacticalUnit& unit);
	void clear() { m_vec.clear(); }
	void setCurrentTacticalMove(AITacticalMove move) { m_eCurrentMoveType = move; }
	AITacticalMove getCurrentTacticalMove() const { return m_eCurrentMoveType; }

private:
	std::vector<CvTacticalUnit> m_vec;
	AITacticalMove m_eCurrentMoveType;
};

//++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//  CLASS:      CvTacticalTarget
//!  \brief		A target of opportunity for the tactical AI this turn
//
//!  Key Attributes:
//!  - Arises during processing of CvTacticalAI::FindTacticalTargets()
//!  - Targets are reexamined each turn (so shouldn't need to be serialized)
//++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
class CvTacticalTarget
{
public:
	CvTacticalTarget()
	{
		Clear();
	};
	void Clear()
	{
		m_eTargetType = AI_TACTICAL_TARGET_NONE;
		m_iTargetX = INVALID_PLOT_COORD;
		m_iTargetY = INVALID_PLOT_COORD;
		m_iZoneID = -1;
		m_pUnit = NULL;
		m_iAuxData = 0;
		m_eLastAggLvl = AL_NONE;
	};
	inline bool operator<(const CvTacticalTarget& target) const
	{
		return (m_iAuxData > target.m_iAuxData);
	}
	inline AITacticalTargetType GetTargetType() const
	{
		return m_eTargetType;
	}
	void SetTargetType(AITacticalTargetType eTargetType)
	{
		m_eTargetType = eTargetType;
	}
	inline int GetTargetX() const
	{
		return m_iTargetX;
	}
	inline void SetTargetX(int iValue)
	{
		m_iTargetX = iValue;
	}
	inline int GetTargetY() const
	{
		return m_iTargetY;
	}
	inline void SetTargetY(int iValue)
	{
		m_iTargetY = iValue;
	}

	inline int GetDominanceZone() const
	{
		return m_iZoneID;
	};
	inline void SetDominanceZone(int iZone)
	{
		m_iZoneID = iZone;
	};

	bool IsTargetValidInThisDomain(DomainTypes eDomain) const;

	//if we already tried with a high agg level, no point in trying again with a lower level
	//chance that we have more units for an attack later in the turn is also slim
	void SetLastAggLevel(eAggressionLevel lvl) { m_eLastAggLvl = lvl; }
	eAggressionLevel GetLastAggLevel() const { return m_eLastAggLvl; }

	inline CvUnit* GetUnitPtr() const
	{
		return m_pUnit;
	}
	inline void SetUnitPtr(CvUnit* pUnit)
	{
		m_pUnit = pUnit;
	}

	// Stores required damage for offensive targets
	// For defensive items used to SORT targets in priority order
	//    Set to the weight for defensive bastions
	//    Set to the danger for cities to be garrisoned
	inline int GetAuxIntData() const
	{
		return m_iAuxData;
	}
	inline void SetAuxIntData(int iAuxData)
	{
		m_iAuxData = iAuxData;
	}

private:
	AITacticalTargetType m_eTargetType;
	int m_iTargetX;
	int m_iTargetY;
	CvUnit* m_pUnit;
	int m_iAuxData;
	int m_iZoneID;
	eAggressionLevel m_eLastAggLvl;
};

//++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//  CLASS:      CvFocusArea
//!  \brief		Location of a temporary focus of attention (like around a barbarian camp)
//
//!  Key Attributes:
//!  - Used to add dominance zones for short duration tactical strikes
//++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
struct CvFocusArea
{
	template<typename FocusArea, typename Visitor>
	static void Serialize(FocusArea& focusArea, Visitor& visitor);

	int m_iX;
	int m_iY;
	int m_iRadius;
	int m_iLastTurn;
};

FDataStream& operator<<(FDataStream&, const CvFocusArea&);
FDataStream& operator>>(FDataStream&, CvFocusArea&);

// A combat army prepared during the operation moves and held until the operational loop finishes.
struct SOperationalPreparedArmy
{
	PlayerTypes eOwner;
	int iOperation;
	int iArmy;
	AIOperationState eStage;
	const CvPlot* pObjective;
	// Keep the muster and deployment goal with the waypoint that was prepared for them.
	const CvPlot* pMuster;
	const CvPlot* pGoal;
	CvPlot* pWaypoint;
	SAIOperationMoveStart start;
	// The prepared March corridor, from the formation center to the goal.
	vector<CvPlot*> vMarchCorridor;
};

struct STacticalMovementGate;
struct STacticalExecutionReport; // Vox Deorum: optional replay facts

//++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//  CLASS:      CvTacticalAI
//!  \brief		A player's AI to control units as they fight out battles
//
//!  Key Attributes:
//!  - Handed units to control by the operational AI
//!  - Handles moves for these units until dead or objective completed
//++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
class CvTacticalAI
{
	// The operational loop runs the turn through its own copies of these routines
	friend class CvTacticalOperationalLoop;
public:
	CvTacticalAI(void);
	~CvTacticalAI(void);
	void Init(CvPlayer* pPlayer);
	void Uninit();

	// Serialization routines
	template<typename TacticalAI, typename Visitor>
	static void Serialize(TacticalAI& tacticalAI, Visitor& visitor);
	void Read(FDataStream& kStream);
	void Write(FDataStream& kStream) const;

	// Public turn update routines
	void Update();
	void CleanUp();

	// temporary focus of attention
	void AddFocusArea(CvPlot* pPlot, int iRadius, int iDuration);
	void DeleteFocusArea(CvPlot* pPlot);
	void DropOldFocusAreas();
	bool IsInFocusArea(const CvPlot* pPlot) const;
	// Vox Deorum: exposes active focus areas to campaign recording capture.
	const std::vector<CvFocusArea>& GetFocusAreas() const { return m_focusAreas; }

	// Knowledge of other civs' vision
	void UpdateVisibility();
	void UpdateVisibilityFromUnits(CvPlot* pPlot);
	void UpdateVisibilityFromBorders(CvPlot* pPlot);

	// For air units
	bool ShouldRebase(CvUnit* pUnit) const;

	// Public logging
	FILogFile* GetLogFile();
	void LogTacticalMessage(const CvString& strMsg);

	// Other people want to know this too
	const vector<CvTacticalTarget>& GetTacticalTargets() const { return m_AllTargets; }
	CvTacticalAnalysisMap* GetTacticalAnalysisMap() { return &m_tacticalMap; }

	// Operational AI support functions
	void PlotArmyMovesEscort(CvArmyAI* pThisArmy);
	void PlotArmyMovesCombat(CvArmyAI* pThisArmy);
	void AddCurrentTurnUnit(CvUnit* pUnit);

	void UnitProcessed(int iID);
	// Vox Deorum: the ID the unit has now: its replacement's when UnitProcessed upgraded it this turn, otherwise iID itself
	int GetUpgradedUnitID(int iID) const;
	// Records that a finished plan told a deferred garrison to hold, so it gets no opportunity attack later
	void MarkDeferredGarrisonHeld(int iID);
private:

	void RecruitUnits();

	// Internal turn update routines - commandeered unit processing
	void FindTacticalTargets();
	// Classifies enemy city and unit targets for the opening scan and live discovery.
	bool ClassifyEnemyTarget(const CvPlot& kPlot, CvTacticalTarget& target, bool bObservedOnly, bool* pHasDefender = NULL) const;
	void PrioritizeNavalTargetsAndAddToMainList();
	void ProcessDominanceZones();
	void AssignGlobalHighPrioMoves();
	void AssignGlobalMidPrioMoves();
	void AssignGlobalLowPrioMoves();
	void AssignBarbarianMoves();

	// Routines to manage identifying and implementing tactical moves
	void ExecuteCaptureCityMoves();
	void PlotGrabGoodyMoves();
	void PlotMovesToSafety(bool bCombatUnits);
	void PlotOperationalArmyMoves();
	// Vox Deorum: reports a native invocation when the operation has finished its work for this turn.
	void ReportOperationResult(CvAIOperation& kOperation, bool bAlreadyMoved, bool bProgressed);
	void PlotPillageMoves(AITacticalTargetType eTarget, bool bImmediate);
	void PlotPlunderTradeUnitMoves(DomainTypes eDomain);
	void PlotBlockadeMoves();
	void PlotCivilianAttackMoves();
	void ExecuteCivilianAttackMoves(AITacticalTargetType eTargetType);
	void PlotHealMoves(bool bFirstPass);
	void PlotBarbarianAttacks();
	void PlotBarbarianCampDefense();
	void PlotBarbarianRoaming();

///------------------------------
//	unify these?
///------------------------------
	void PlotGarrisonMoves(int iNumTurnsAway);
	// Finishes the garrisons that PlotGarrisonMoves left to the zone searches and the searches did not finish
	void PlotDeferredGarrisonMoves();
	void PlotBastionMoves(int iNumTurnsAway);
	void PlotGuardImprovementMoves(int iNumTurnsAway);
//--------------------------------

	void PlotAirPatrolMoves();

	void PlotAttritionAttacks(CvTacticalDominanceZone* pZone);
	void PlotExploitFlanksMoves(CvTacticalDominanceZone* pZone);
	void PlotSteamrollMoves(CvTacticalDominanceZone* pZone);
	void PlotSurgicalCityStrikeMoves(CvTacticalDominanceZone* pZone);
	void PlotHedgehogMoves(CvTacticalDominanceZone* pZone);
	void PlotCounterattackMoves(CvTacticalDominanceZone* pZone);
	void PlotWithdrawMoves(CvTacticalDominanceZone* pZone);
	void PlotReinforcementMoves(CvTacticalDominanceZone* pTargetZone);

	void PlotEmergencyPurchases(CvTacticalDominanceZone* pZone);

	void PlotNavalEscortMoves();
	void ReviewUnassignedUnits();

	// Operational AI support functions
	bool CheckForEnemiesNearArmy(CvArmyAI* pArmy);
	void ExecuteGatherMoves(CvArmyAI* pArmy, CvPlot* pTurnTarget);

	// Routines to process and sort targets
	void UpdateTargetScores();
	void SortTargetListAndDropUselessTargets();
	void DumpTacticalTargets();

	void ClearCurrentMoveUnits(AITacticalMove eNewMove);
	int ExtractTargetsForZone(CvTacticalDominanceZone* pZone /* Pass in NULL for all zones */);
	CvTacticalTarget* GetFirstZoneTarget(AITacticalTargetType eType, eAggressionLevel threshold = AL_BRAVEHEART);
	CvTacticalTarget* GetNextZoneTarget(eAggressionLevel threshold = AL_BRAVEHEART);

	// Routines to execute a mission
	void ExecuteBarbarianCampMove(CvPlot* pTargetPlot);
	void ExecuteBarbarianTheft();
	bool ExecutePillage(CvPlot* pTargetPlot);
	void ExecutePlunderTradeUnit(CvPlot* pTargetPlot);
	void ExecuteParadropPillage(CvPlot* pTargetPlot);
	void ExecuteLandingOperation(CvPlot* pTargetPlot);
	// The optional gate carries an army's movement restrictions.
	bool ExecuteSpotterMove(const vector<CvUnit*>& vUnits, CvPlot* pTargetPlot, STacticalMovementGate* pGate = NULL);
	bool ExecuteAttackWithUnits(CvPlot* pTargetPlot, eAggressionLevel eAggLvl, SearchIntent eSearchIntent);
	bool ExecuteAttackWithCities(CvUnit* pDefender);
	bool PositionUnitsAroundTarget(const vector<CvUnit*>& vUnits, CvPlot* pTarget, SearchIntent eSearchIntent);
	void ExecuteAirSweep(CvPlot* pTargetPlot);
	void ExecuteAirAttack(CvPlot* pTargetPlot);
	void ExecuteMovesToSafestPlot(CvUnit* pUnit);
	void ExecuteHeals(bool bFirstPass);
	void ExecuteBarbarianRoaming();
	// bWithdraw lets army units use the FindSafestPlotInReach fallback.
	int ExecuteMoveToPlot(CvUnit* pUnit, CvPlot* pTarget, bool bSetProcessed = true, int iFlags = 0,
		STacticalMovementGate* pGate = NULL, bool bWithdraw = false);
	void ExecuteNavalBlockadeMove(CvPlot* pTarget);
	void ExecuteAirPatrolMoves();
	bool ExecuteDestroyEnemyUnits(CvTacticalTarget& kTarget, eAggressionLevel aggLvl, SearchIntent eSearchIntent);
	void ExecuteWithdrawMoves();
	void ExecuteEscortEmbarkedMoves(const std::vector<CvUnit*>& vTargets);

	// Internal low-level utility routines
	CvUnit* FindUnitForThisMove(AITacticalMove eMove, CvPlot* pTargetPlot, int iNumTurnsAway=0);
	bool FindUnitsWithinStrikingDistance(CvPlot *pTargetPlot, const vector<int>* pExtraUnits = NULL); // pExtraUnits adds army units to the candidates
	bool FindUnitsForHarassing(CvPlot* pTarget, int iNumTurnsAway, int iMinHitpoints, int iMaxHitpoints, DomainTypes eDomain, bool bMustHaveMovesLeft, bool bAllowEmbarkation, int iMaxNumUnits=3, bool bPlunderTradeRoute=false, const set<int>* pAllowedUnitIDs=NULL);
	bool FindParatroopersWithinStrikingDistance(CvPlot *pTargetPlot, bool bCheckDanger);
	bool FindEmbarkedUnitsAroundTarget(CvPlot *pTargetPlot, int iMaxDistance, const vector<int>* pExtraUnits = NULL); // pExtraUnits adds eligible army units
	bool FindCitiesWithinStrikingDistance(CvPlot* pTargetPlot);
	CvPlot* FindAirTargetNearTarget(CvUnit* pUnit, CvPlot* pApproximateTargetPlot);

	int GetRecruitRange() const;

	void FindAirUnitsToAirSweep(CvPlot* pTarget);
	void AppendAirPatrolUnits(vector<CvUnit*>& units) const;

	// piGarrisonDamage, when given, receives the garrison damage of every counted attack on a city target
	int ComputeTotalExpectedDamage(const CvTacticalTarget& target, int* piGarrisonDamage = NULL);
	// pSourcePlot is the plot the attacker is assumed to fire from, NULL for its own
	bool IsExpectedToDamageWithRangedAttack(CvUnit* pAttacker, CvPlot* pTarget, int iMinDamage=0, const CvPlot* pSourcePlot=NULL);

	bool MoveToEmptySpaceNearTarget(CvUnit* pUnit, CvPlot* pTargetPlot, DomainTypes eDomain, int iMaxTurns, bool bMustBeSafePath = false);

	CvPlot* FindBestBarbarianLandTarget(CvUnit* pUnit);
	CvPlot* FindBestBarbarianSeaTarget(CvUnit* pUnit);
	CvPlot* FindBarbarianExploreTarget(CvUnit* pUnit);
	CvPlot* FindNearbyTarget(CvUnit* pUnit, int iMaxTurns, bool bOffensive);
	bool IsHighPriorityCivilianTarget(CvTacticalTarget* pTarget);

	// Logging functions
	CvString GetLogFileName(const CvString& playerName) const;

	// Class data - some of it only temporary, does not need to be persisted
	CvPlayer* m_pPlayer;

	CvTacticalAnalysisMap m_tacticalMap;
	std::list<int> m_CurrentTurnUnits;
	// Garrisons PlotGarrisonMoves left to the zone searches this turn, and whether a finished plan told them to hold
	std::map<int, bool> m_DeferredGarrisons;
	// Vox Deorum: units UnitProcessed upgraded this turn, from the old unit's ID to its replacement's
	std::map<int, int> m_UpgradedUnits;
	std::vector<CvTacticalUnit> m_CurrentAirSweepUnits;
	std::vector<CvTacticalUnit> m_CurrentAirPatrolUnits;
	CTacticalUnitArray m_CurrentMoveUnits;
	std::vector<CvTacticalCity> m_CurrentMoveCities;

	// Lists of targets for the turn
	vector<CvTacticalTarget> m_AllTargets;
	// Enemy and camp targets saved for the operational loop before some are suppressed, with the identity of each enemy.
	vector<pair<CvTacticalTarget, IDInfo> > m_OperationalTargets;
	// Armies prepared this turn that the operational loop still has to move.
	vector<SOperationalPreparedArmy> m_PreparedArmies;
	vector<CvTacticalTarget*> m_ZoneTargets; //pointers only!
	vector<CvTacticalTarget> m_NavalBlockadePoints;

	// Targeting ranges (pulled in from GlobalAIDefines.XML)
	int m_iRecruitRange;
	int m_iLandBarbarianRange;
	int m_iSeaBarbarianRange;

	// Dominance zone info
	int m_eCurrentTargetType;
	int m_iCurrentTargetIndex;

	std::vector<CvFocusArea> m_focusAreas;
};

FDataStream& operator>>(FDataStream&, CvTacticalAI&);
FDataStream& operator<<(FDataStream&, const CvTacticalAI&);

enum CLOSED_ENUM eUnitMoveEvalMode { EM_INITIAL, EM_INTERMEDIATE, EM_FINAL };
// MS_AIR is an aircraft or missile that acts from its base without occupying a plot (VOX_TACTICAL_AIR_SEARCH)
enum CLOSED_ENUM eUnitMovementStrategy { MS_NONE,MS_FIRSTLINE,MS_SECONDLINE,MS_THIRDLINE,MS_SUPPORT,MS_EMBARKED,MS_AIR }; //we should probably differentiate between regular ranged and siege ranged ...
// A_AIRSWEEP is an air sweep against the best interceptor covering a target plot, or against the aircraft and anti-air units
// around it when none does (VOX_TACTICAL_AIR_SEARCH)
enum CLOSED_ENUM eUnitAssignmentType { A_INITIAL, A_MOVE, A_MELEEATTACK, A_MELEEKILL, A_RANGEATTACK, A_RANGEKILL, A_FINISH,
							A_BLOCKED, A_PILLAGE, A_CAPTURE, A_MOVE_FORCED, A_RESTART, A_MELEEKILL_NO_ADVANCE, A_MOVE_SWAP,
							A_MOVE_SWAP_REVERSE, A_MOVE_DOUBLE, A_USE_POWER, A_FINISH_TEMP, A_HEAL, A_WAIT, A_AIRSWEEP, A_AIRPATROL };

struct STacticalAssignment
{
public:
	eUnitAssignmentType eAssignmentType;
	int iUnitID;
	short iTotalScore;
	short iFromPlotIndex;
	short iToPlotIndex;
	short iRemainingMoves;
	eUnitMovementStrategy eMoveType;

	SUnitIDValueContainer unitDamage; //just in case of attack, not set in constructor
	SUnitIDValueContainer unitHealing; //just in case of attack, not set in constructor
	int iCityDamage; //potential damage dealt to garrisoned unit
	int iSelfDamage; //only relevant for melee ...
	int iDamagedCityId; //city we damaged
	// An air strike an interceptor may stop. Its damage goes into the position's uncertain record,
	// so no kill, air or ground, relies on it.
	bool bUncertain;
	// Only the air planner reads this: the aircraft may be left with less than the margin, because the target or the swept
	// interceptor can roll high or because an interception could kill it.
	enum { MIN_AIR_SURVIVAL_HP = 3 };
	bool bUnsafeAirAttack;
	//a melee attack on a defender that will certainly withdraw: where the attacker ends up.
	//a possible capture roll leaves either tile valid
	enum Escape { NONE, STAY, ADVANCE, EITHER };
	Escape escape;
	PlayerTypes escapeOwner; //the withdrawing defender
	int escapeID;
	short iEscapePlotIndex; //the only plot the defender can retreat to, or -1 when the plan does not predict one
	bool revealed; //the escape also brought new enemies into view
	// Vox Deorum: what this attack's forecast asks of support placement, read by CheckSupportTiming
	SCombatNeighborhood::SupportTiming eSupportTiming;
	// Vox Deorum: for observations of a melee attack on a unit that survives support and has a legal retreat: the
	// withdrawal chance in percent, the support damage a retreat leaves dealt, and the chance in percent that the
	// attacker then advances
	short iWithdrawChance;
	short iWithdrawSupport;
	short iWithdrawAdvance;
	//the guaranteed endpoint for placement and movement scoring
	bool advances() const { return escape == ADVANCE || eAssignmentType == A_MELEEKILL; }
	//a separate reveal still makes a restart count as progress
	bool escapeOnly() const { return escape != NONE && !revealed; }
	// For an uncertain strike that kills if it lands, the chance (in 1/10000) it adds that the target is dead
	short iUncertainKillChance;

	STacticalAssignment() : eAssignmentType(A_BLOCKED), iUnitID(-1), iTotalScore(0), iFromPlotIndex(0), iToPlotIndex(0),
		iRemainingMoves(0), eMoveType(MS_NONE), unitDamage(SUnitIDValueContainer()), unitHealing(SUnitIDValueContainer()),
		iCityDamage(0), iSelfDamage(0), iDamagedCityId(0), bUncertain(false), bUnsafeAirAttack(false), escape(NONE), escapeOwner(NO_PLAYER), escapeID(-1), iEscapePlotIndex(-1), revealed(false), eSupportTiming(SCombatNeighborhood::SUPPORT_STANDING), iWithdrawChance(0), iWithdrawSupport(0), iWithdrawAdvance(0), iUncertainKillChance(0), iPlotScore(0), iBonusScore(0), iDamageDelta(0), iOldPlotScore(0), iRankBonus(0) {}

	STacticalAssignment(int iFromPlot, int iToPlot, int iUnitID_, int iRemainingMoves_, eUnitMovementStrategy eMoveType_, eUnitAssignmentType eType_, int iOldPlotScore_)
	{
		eAssignmentType = eType_;
		iUnitID = iUnitID_;
		iFromPlotIndex = iFromPlot;
		iToPlotIndex = iToPlot;
		iRemainingMoves = iRemainingMoves_;
		eMoveType = eMoveType_;
		iOldPlotScore = iOldPlotScore_;

		iCityDamage = 0;
		iSelfDamage = 0;
		iDamagedCityId = -1;
		bUncertain = false;
		bUnsafeAirAttack = false;
		escape = NONE;
		escapeOwner = NO_PLAYER;
		escapeID = -1;
		iEscapePlotIndex = -1;
		revealed = false;
		eSupportTiming = SCombatNeighborhood::SUPPORT_STANDING;
		iWithdrawChance = 0;
		iWithdrawSupport = 0;
		iWithdrawAdvance = 0;
		iUncertainKillChance = 0;
		iRankBonus = 0;

		unitDamage = SUnitIDValueContainer();
		unitHealing = SUnitIDValueContainer();

		SetImpossible();
	}

	void init(int iFromPlot, int iToPlot, int iUnitID_, int iRemainingMoves_, eUnitMovementStrategy eMoveType_, eUnitAssignmentType eType_, int iOldPlotScore_)
	{
		VALIDATE_OBJECT();
		eAssignmentType = eType_;
		iUnitID = iUnitID_;
		iFromPlotIndex = iFromPlot;
		iToPlotIndex = iToPlot;
		iRemainingMoves = iRemainingMoves_;
		eMoveType = eMoveType_;
		iOldPlotScore = iOldPlotScore_;

		iCityDamage = 0;
		iSelfDamage = 0;
		iDamagedCityId = -1;
		bUncertain = false;
		bUnsafeAirAttack = false;
		escape = NONE;
		escapeOwner = NO_PLAYER;
		escapeID = -1;
		iEscapePlotIndex = -1;
		revealed = false;
		eSupportTiming = SCombatNeighborhood::SUPPORT_STANDING;
		iWithdrawChance = 0;
		iWithdrawSupport = 0;
		iWithdrawAdvance = 0;
		iUncertainKillChance = 0;
		iRankBonus = 0;

		unitDamage.clear();
		unitHealing.clear();

		SetImpossible();
	}

	int Score() const { return iTotalScore; }
	// Hold estimates are already in score points. Sweep and trade bonuses use damage points.
	// Rank bonuses guide exploration and never enter the plan score.
	int RankScore() const { return iTotalScore + iRankBonus * (eAssignmentType == A_FINISH_TEMP && eMoveType == MS_AIR ? 1 : 10); }
	int GetRankBonus() const { return iRankBonus; }
	void SetRankBonus(int iBonus) { iRankBonus = ClampShort(iBonus); }
	bool IsAcceptable() const { return iDamageDelta != TACTICAL_COMBAT_IMPOSSIBLE_SCORE; }
	static short ClampShort(int v)
	{
		if (v > SHRT_MAX) return SHRT_MAX;
		if (v < SHRT_MIN) return SHRT_MIN;
		return (short)v;
	}
	void SetScore(int iPlotScore_, int iBonusScore_, int iDamageDelta_)
	{
		iPlotScore = ClampShort(iPlotScore_);
		iBonusScore = ClampShort(iBonusScore_);
		iDamageDelta = ClampShort(iDamageDelta_);
		iTotalScore = ClampShort(iPlotScore - iOldPlotScore + (iBonusScore + iDamageDelta) * 10);
	}
	void SetScore(const STacticalAssignment* other)
	{
		iPlotScore = other->iPlotScore;
		iBonusScore = other->iBonusScore;
		iDamageDelta = other->iDamageDelta;
		iTotalScore = ClampShort(iPlotScore - iOldPlotScore + (iBonusScore + iDamageDelta) * 10);
	}
	void AddScore(int iPlotScoreChange, int iBonusScoreChange, int iDamageDeltaChange)
	{
		ASSERT(iDamageDelta != TACTICAL_COMBAT_IMPOSSIBLE_SCORE);
		iPlotScore = ClampShort(iPlotScore + iPlotScoreChange);
		iBonusScore = ClampShort(iBonusScore + iBonusScoreChange);
		iDamageDelta = ClampShort(iDamageDelta + iDamageDeltaChange);
		iTotalScore = ClampShort(iPlotScore - iOldPlotScore + (iBonusScore + iDamageDelta) * 10);
	}
	void AddScore(const STacticalAssignment* other)
	{
		ASSERT(iDamageDelta != TACTICAL_COMBAT_IMPOSSIBLE_SCORE);
		iPlotScore = ClampShort(iPlotScore + other->iPlotScore);
		iBonusScore = ClampShort(iBonusScore + other->iBonusScore);
		iDamageDelta = ClampShort(iDamageDelta + other->iDamageDelta);
		iTotalScore = ClampShort(iPlotScore - iOldPlotScore + (iBonusScore + iDamageDelta) * 10);
	}
	void SetImpossible()
	{
		SetScore(0, 0, TACTICAL_COMBAT_IMPOSSIBLE_SCORE);
	}
	int GetPlotScore() const { return iPlotScore; }
	int GetBonusScore() const { return iBonusScore; }
	int GetDamageDelta() const { return iDamageDelta; }
	int GetOldPlotScore() const { return iOldPlotScore; }
	void wipe()
	{
		SUnitIDValueContainer().swap(unitDamage);
		SUnitIDValueContainer().swap(unitHealing);
	}

	bool operator==(const STacticalAssignment& rhs) const;

protected:
	short iPlotScore;
	short iBonusScore;
	short iDamageDelta;
	short iOldPlotScore;
	short iRankBonus; // see RankScore()
};

// Applies a movement gate's rules inside the tactical search.
struct STacticalStopScope
{
	// Installs and restores the gate for one synchronous search.
	explicit STacticalStopScope(const STacticalMovementGate* pGate);
	~STacticalStopScope();

	// Returns whether the search may place this unit here.
	static bool Allows(int iUnit, int iPlot);

	// Ships and embarked recruits may share a legal starting tile.
	static bool UsesEmbarked();

	// Carries route flags into the search's existing reachable-plot calculation.
	static int MoveFlags(const CvUnit& unit);

private:
	const STacticalStopScope* pPrevious;
	const STacticalMovementGate* pGate;
};

struct RequestCommandUnitRecord; // Vox Deorum: records the army limits for a Gather participant.

// Movement rules an order adds to a tactical plan. The search and the execution both ask them.
struct STacticalMovementGate
{
	// Allows destruction through the movement interface.
	virtual ~STacticalMovementGate() {}

	// Checks the new stop before an order is committed.
	virtual bool Allows(const CvUnit& unit, const CvPlot& plot, bool bEndpoint = true) const = 0;
	// Returns the corridor limits for this participant.
	virtual int MoveFlags(const CvUnit& unit) const = 0;
#if defined(MOD_IPC_CHANNEL)
	// Vox Deorum: reports the army limits behind Gather stops.
	virtual VoxRlSearchCommandKind GetCommandRules(const vector<CvUnit*>& units, vector<RequestCommandUnitRecord>& commandUnits) const = 0;
#endif
	// A retry can use the same gate after the army has changed.
	virtual void BeginSearch() const {}
	// Applies live destination rules when search chooses the stops.
	virtual bool AllowsSearchStop(int /*iUnit*/, int /*iPlot*/) const { return true; }
	// Applies route flags when search chooses the stops.
	virtual int SearchMoveFlags(const CvUnit& /*unit*/) const { return 0; }
	// Validates the cached path and records its first-turn tiles if this order watches for contact.
	bool CommitTacticalPath(const CvUnit& unit);
	// Asks whether the command must yield after an indivisible action.
	virtual bool AfterAction() = 0;
	// Reports a yield already recorded during this command.
	virtual bool HasYielded() const { return false; }

private:
	// Offers storage for the path currently being executed when the order watches for contact.
	virtual vector<int>* RouteForContactCheck() { return NULL; }
};

#if defined(MOD_IPC_CHANNEL)
// Vox Deorum: one accepted plan a teacher search reports beside its winner. The rank is one-based
// and the score is the completed position's total before support placement.
struct STacticalSearchCandidate
{
	vector<STacticalAssignment> vAssignments;
	int iRank;
	int iScore;
};
#endif

struct SComboMove
{
	const STacticalAssignment* aPtr;
	const STacticalAssignment* bPtr;

	STacticalAssignment aLocal;
	STacticalAssignment bLocal;

	bool aIsLocal;
	bool bIsLocal;

	SComboMove() : aPtr(NULL), bPtr(NULL), aIsLocal(false), bIsLocal(false) {}

	STacticalAssignment& a()
	{
		if (!aIsLocal)
		{
			aLocal = *aPtr;   // copy only when needed
			aIsLocal = true;
		}
		return aLocal;
	}

	STacticalAssignment& b()
	{
		if (!bIsLocal)
		{
			bLocal = *bPtr;
			bIsLocal = true;
		}
		return bLocal;
	}

	const STacticalAssignment& getA() const
	{
		return aIsLocal ? aLocal : *aPtr;
	}

	const STacticalAssignment& getB() const
	{
		return bIsLocal ? bLocal : *bPtr;
	}

	bool hasA() const
	{
		return aPtr != NULL;
	}

	bool hasB() const
	{
		return bPtr != NULL;
	}

	// Ranked by RankScore, which equals Score for every row but an air sweep
	bool operator<(const SComboMove& rhs) const {
		return getA().RankScore() + (hasB() ? getB().RankScore() : 0) > rhs.getA().RankScore() + (rhs.hasB() ? rhs.getB().RankScore() : 0);
	}
	bool operator==(const SComboMove& rhs) const { return getA() == rhs.getA() && hasB() == rhs.hasB() && (!hasB() || getB() == rhs.getB()); }
	bool addMove(const STacticalAssignment& move);

	struct PrEvalOrder
	{
		bool operator() (const SComboMove& lhs, const SComboMove& rhs)
		{
			int lhsScore = !lhs.hasB() ? lhs.getA().RankScore() : lhs.getA().RankScore() + lhs.getB().RankScore();
			int rhsScore = !rhs.hasB() ? rhs.getA().RankScore() : rhs.getA().RankScore() + rhs.getB().RankScore();
			return lhsScore > rhsScore;
		}
	};
};

struct STacticalUnit
{
	int iUnitID;
	int iPlotIndex; // the plot the unit stands in
	eUnitMovementStrategy eMoveType;

	//convenience constructor
	STacticalUnit(int iUnitID_ = 0, int iPlotIndex_ = -1, eUnitMovementStrategy eMoveType_ = MS_NONE) : iUnitID(iUnitID_), iPlotIndex(iPlotIndex_), eMoveType(eMoveType_) {}
};

struct SUnitStats
{
	int iUnitID;
	int iPlotIndex;
	int iAttacksLeft;
	int iMovesLeft;
	int iImportanceScore;
	int iSelfDamage; //melee units take damage when attacking
	int iMaxMoves;
	eUnitAssignmentType eLastAssignment;
	eUnitMovementStrategy eMoveStrategy;
	const CvUnit* pUnit;
	// The ship carrying an MS_AIR unit, or -1 for a city base or any other unit
	int iCarrierID;
	// The unit could only be admitted because its carrier may move first
	bool bNeedsCarrierMove;
	// Index of the interchangeable aircraft group, or -1 for a unit that is not MS_AIR or has acted
	int iAirGroup;
	// A missile whose base is about to be lost, so firing it costs nothing
	bool bBaseEndangered;
	// The unit stays on its planned tile when told to end its turn.
	bool bCommitsToTurnEnd;

	//convenience constructor - do not use pUnit here because it's initialized last! (pUnit_ is ok)
	SUnitStats(const CvUnit* pUnit_, int iImportance, eUnitMovementStrategy eMoveStrategy_) :
		iUnitID(pUnit_->GetID()), iPlotIndex(pUnit_->plot()->GetPlotIndex()), iAttacksLeft(pUnit_->getNumAttacks() - pUnit_->getNumAttacksMadeThisTurn()),
		iMovesLeft(pUnit_->getMoves()), iImportanceScore(iImportance), iSelfDamage(0), iMaxMoves(pUnit_->maxMoves()), eLastAssignment(A_INITIAL), eMoveStrategy(eMoveStrategy_), pUnit(pUnit_),
		iCarrierID(-1), bNeedsCarrierMove(false), iAirGroup(-1), bBaseEndangered(false), bCommitsToTurnEnd(false) { }
	//use with caution, this may lead to an inconsistent state
	SUnitStats(const CvUnit* pUnit_, int iUnit, int iPlot, int iAttacks, int iMoves, int iImportance, eUnitMovementStrategy eMoveStrategy_) :
		iUnitID(iUnit), iPlotIndex(iPlot), iAttacksLeft(iAttacks), iMovesLeft(iMoves), iImportanceScore(iImportance), iSelfDamage(0), iMaxMoves(pUnit_->maxMoves()),
		eLastAssignment(A_INITIAL), eMoveStrategy(eMoveStrategy_), pUnit(pUnit_), iCarrierID(-1), bNeedsCarrierMove(false), iAirGroup(-1), bBaseEndangered(false), bCommitsToTurnEnd(false) {}

	bool operator<(const SUnitStats& rhs) const { return iImportanceScore > rhs.iImportanceScore; } //sort descending by default
};

struct SPathFinderStartPos
{
	int iUnitID;
	int iPlotIndex;
	int iMovesLeft;
	PlotIndexContainer freedPlots;
	PlannedEnemyContainer plannedEnemies; //enemies the plan has moved; reach differs with them
	// Borrow only for a synchronous lookup. Container copies always own the
	// complete ordered list, independent of the position's CoW storage.
	struct LookupOnly {};

	SPathFinderStartPos(const SUnitStats& startpoint, const PlotIndexContainer& noZocPlots, const PlannedEnemyContainer& moved) :
		iUnitID(startpoint.iUnitID), iPlotIndex(startpoint.iPlotIndex), iMovesLeft(startpoint.iMovesLeft), freedPlots(noZocPlots), plannedEnemies(moved), borrowedFreedPlots(NULL) {}

	SPathFinderStartPos(const SUnitStats& startpoint, const PlotIndexContainer& noZocPlots, const PlannedEnemyContainer& moved, LookupOnly) :
		iUnitID(startpoint.iUnitID), iPlotIndex(startpoint.iPlotIndex), iMovesLeft(startpoint.iMovesLeft), plannedEnemies(moved), borrowedFreedPlots(&noZocPlots) {}

	SPathFinderStartPos(const SPathFinderStartPos& other) :
		iUnitID(other.iUnitID), iPlotIndex(other.iPlotIndex), iMovesLeft(other.iMovesLeft), freedPlots(other.GetFreedPlots()), plannedEnemies(other.plannedEnemies), borrowedFreedPlots(NULL) {}

	SPathFinderStartPos& operator=(const SPathFinderStartPos& other)
	{
		if (this != &other)
		{
			plannedEnemies = other.plannedEnemies;
			freedPlots = other.GetFreedPlots();
			iUnitID = other.iUnitID;
			iPlotIndex = other.iPlotIndex;
			iMovesLeft = other.iMovesLeft;
			borrowedFreedPlots = NULL;
		}
		return *this;
	}

	const PlotIndexContainer& GetFreedPlots() const
	{
		return borrowedFreedPlots ? *borrowedFreedPlots : freedPlots;
	}

	bool operator==(const SPathFinderStartPos& rhs) const
	{
		return (iUnitID == rhs.iUnitID) && (iPlotIndex == rhs.iPlotIndex) && (iMovesLeft == rhs.iMovesLeft) && (GetFreedPlots() == rhs.GetFreedPlots()) &&
			(plannedEnemies == rhs.plannedEnemies);
	}

	bool operator<(const SPathFinderStartPos& rhs) const
	{
		//unit id is primary feature
		if (iUnitID < rhs.iUnitID)
			return true;
		if (iUnitID > rhs.iUnitID)
			return false;
		//equal unit, check plot
		if (iPlotIndex < rhs.iPlotIndex)
			return true;
		if (iPlotIndex > rhs.iPlotIndex)
			return false;
		//equal plot, check moves
		if (iMovesLeft < rhs.iMovesLeft)
			return true;
		if (iMovesLeft > rhs.iMovesLeft)
			return false;
		const PlotIndexContainer& leftPlots = GetFreedPlots();
		const PlotIndexContainer& rightPlots = rhs.GetFreedPlots();
		//no good way to compare this ...
		if (leftPlots.size() < rightPlots.size())
			return true;
		if (leftPlots.size() > rightPlots.size())
			return false;
		for (size_t i = 0; i < leftPlots.size(); i++)
		{
			if (leftPlots[i] < rightPlots[i])
				return true;
			if (leftPlots[i] > rightPlots[i])
				return false;
		}
		//then the moved enemies
		if (plannedEnemies.size() != rhs.plannedEnemies.size())
			return plannedEnemies.size() < rhs.plannedEnemies.size();
		for (size_t i = 0; i < plannedEnemies.size(); i++)
		{
			if (plannedEnemies[i].iPlotIndex != rhs.plannedEnemies[i].iPlotIndex)
				return plannedEnemies[i].iPlotIndex < rhs.plannedEnemies[i].iPlotIndex;
			if (plannedEnemies[i].pUnit != rhs.plannedEnemies[i].pUnit)
				return plannedEnemies[i].pUnit < rhs.plannedEnemies[i].pUnit;
		}

		return false;
	}

private:
	const PlotIndexContainer* borrowedFreedPlots;
};

// specialized hash function for unordered_map keys
struct SPathFinderStartPosHash
{
	void hash_combine(size_t& hash, const size_t& extra) const
	{
		hash ^= extra + 0x9e3779b9 + (hash << 6) + (hash >> 2);
	}

	std::size_t operator() (const SPathFinderStartPos& key) const
	{
		const PlotIndexContainer& plots = key.GetFreedPlots();
		std::size_t h0 = plots.size();

		hash_combine(h0, tr1::hash<int>()(key.iUnitID));
		hash_combine(h0, tr1::hash<int>()(key.iPlotIndex));
		hash_combine(h0, tr1::hash<int>()(key.iMovesLeft));

		for(vector<int>::const_iterator i = plots.begin(); i!=plots.end(); ++i)
			hash_combine(h0, tr1::hash<int>()(*i));
		for (size_t i = 0; i < key.plannedEnemies.size(); ++i)
			hash_combine(h0, tr1::hash<int>()(key.plannedEnemies[i].iPlotIndex));

		return h0;
	}
};

struct SIntPairHash
{
	void hash_combine(size_t& hash, const size_t& extra) const
	{
		hash ^= extra + 0x9e3779b9 + (hash << 6) + (hash >> 2);
	}

	std::size_t operator() (const pair<int, int>& key) const
	{
		std::size_t h0 = tr1::hash<int>()(key.first);
		hash_combine(h0, tr1::hash<int>()(key.second));
		return h0;
	}
};

typedef tr1::unordered_map<SPathFinderStartPos, ReachablePlots, SPathFinderStartPosHash> TCachedMovePlots;
typedef tr1::unordered_map<pair<int, int>, vector<int>, SIntPairHash> TCachedRangeAttackPlots; // (unit:plot) -> plots
typedef tr1::unordered_map<int, unsigned short> TUnitFlagLookup;
// Distances by plot index (land, sea). An empty table means use straight-line distance.
typedef vector<pair<int, int> > TCachedDistanceToTargetPlots;

//forward
class CvTacticalPosition;
struct SPlacementNeighbors;
class CvTactPosStorage;

class CvTacticalPlot
{
public:
	enum eTactPlotDomain { TD_LAND, TD_SEA, TD_BOTH };

	CvTacticalPlot(const CvPlot* plot=NULL, PlayerTypes ePlayer=NO_PLAYER, const vector<const CvUnit*>& allOurUnits= vector<const CvUnit*>());

	const CvPlot* getPlot() const { return pPlot; }
	int getPlotIndex() const { return pPlot ? pPlot->GetPlotIndex() : -1; }
	bool isChokepoint() const { return pPlot ? pPlot->IsChokePoint() : false; }
	int getNumAdjacentEnemies(eTactPlotDomain eDomain) const { return aiEnemyCombatUnitsAdjacent[eDomain]; }
	void setNumAdjacentEnemies(eTactPlotDomain eDomain, int iValue) { aiEnemyCombatUnitsAdjacent[eDomain]=static_cast<unsigned char>(iValue); }
	int getNumAdjacentFriendlies(eTactPlotDomain eDomain, int iIgnoreUnitPlot, const SPlacementNeighbors* pNeighbors = NULL) const;
	int getNumAdjacentFriendliesEndTurn(eTactPlotDomain eDomain, const SPlacementNeighbors* pNeighbors = NULL) const;
	// whether CvTacticalPosition::getPlacedUnits has any unit in this plot
	bool hasSimUnit() const { return nUnitsHere > 0; }

	bool isEnemy(eTactPlotDomain eDomain = TD_BOTH) const { return aiEnemyDistance[eDomain]==0; }
	bool isEnemyCity() const { return isEnemy() && pPlot->isCity(); }
	bool isEnemyCivilian() const { return bEnemyCivilianPresent; }
	//escorts leave with a withdrawing defender
	void removeEscorts() { bEnemyCivilianPresent = false; pSecondEnemyCombatUnit = NULL; }
	//an enemy combat unit that a predicted withdrawal moves onto this plot
	void addEnemyDefender(CvUnit* pUnit);
	//a stacked enemy combat unit that died without its neighbor on this plot
	void removeEnemyUnit(const CvUnit* pUnit);
	//the enemy combat unit stacked under getEnemyUnit, or NULL
	CvUnit* getStackedEnemyUnit() const { return pFirstEnemyCombatUnit != NULL ? pSecondEnemyCombatUnit : NULL; }

	bool isEdgePlot() const { return bEdgeOfTheKnownWorld; }
	int GetAdjacentImprovementDamage() const { return nAdjacentEnemyImprovementDamage; }
	void SetAdjacentImprovementDamage(int iValue) { nAdjacentEnemyImprovementDamage = iValue; }
	bool isVisibleToEnemy() const { return bIsVisibleToEnemy; }
	// These values describe the real plot for the searching player, independent of simulated moves.
	bool isFriendlyCitadel() const { return bFriendlyCitadel; }
	bool isRevealedCamp() const { return bRevealedCamp; }
	int getHostileImprovementDamage() const { return iHostileImprovementDamage; }
	int getCityProximityBonus() const { return nCityProximityBonus; }
	bool hasTradeStep() const { return bHasTradeStep; }
	bool isBlockedByNonSimUnit(eTactPlotDomain eDomain = TD_BOTH, bool bMustBeFriendly = false) const;
	void addNonSimFriendlyUnit(const CvUnit* pUnit);

	bool hasFriendlyCombatUnit() const;

	void resetVolatileProperties();
	//update fictional state
	void friendlyUnitMovingIn(CvTacticalPosition& currentPosition, const STacticalAssignment& assignment);
	void friendlyUnitMovingOut(CvTacticalPosition& currentPosition, const STacticalAssignment& assignment);
	bool removeEnemyUnitIfPresent(bool bMovingIn = false);

	unsigned char getEnemyDistance(eTactPlotDomain eDomain = TD_BOTH) const;
	void setEnemyDistance(eTactPlotDomain eDomain, int iDistance);
	unsigned char getRangedAttackEnemyDistance(eTactPlotDomain eDomain = TD_BOTH) const;
	void setRangedAttackEnemyDistance(eTactPlotDomain eDomain, int iDistance);
	bool checkEdgePlotsForSurprises(const CvTacticalPosition& currentPosition, vector<int>& landEnemies, vector<int>& seaEnemies);
	bool isEnemyCombatUnit() const { return pFirstEnemyCombatUnit != NULL || pSecondEnemyCombatUnit != NULL; }
	CvUnit* getEnemyUnit() const { return pFirstEnemyCombatUnit != NULL ? pFirstEnemyCombatUnit : pSecondEnemyCombatUnit; }
	// Whether at least one defender is committed on this tile.
	bool isCombatEndTurn() const { return aiFriendlyCombatUnitsEndTurn[TD_BOTH] > 0; }
	// Number of committed defenders of the given domain on this tile.
	int getCombatUnitsEndTurn(eTactPlotDomain eDomain) const { return aiFriendlyCombatUnitsEndTurn[eDomain]; }
	bool IsSimUnitBlocking(eTactPlotDomain tactDomain) const { return bSimUnitBlocking[tactDomain]; }
	void changeNeighboringUnitCount(CvTacticalPosition& currentPosition, eUnitMovementStrategy moveType, eTactPlotDomain unitDomain, int iChange) const;
	void addCombatUnitEndTurn(CvTacticalPosition& currentPosition, eTactPlotDomain unitDomain);
	void changeAdjacentEndTurnCount(CvTacticalPosition& currentPosition, eTactPlotDomain unitDomain, int iChange) const;
	void SetSimUnitBlocking(eTactPlotDomain tactDomain) { bSimUnitBlocking[tactDomain] = true; }

	int getNumVisiblePlotsRange2() const { return (int)nVisiblePlotsNearEnemyRange2; }
	int getNumVisiblePlotsRange3() const { return (int)nVisiblePlotsNearEnemyRange3; }
	void setNumVisiblePlotsRange2(int count) { nVisiblePlotsNearEnemyRange2 = (unsigned char)count; }
	void setNumVisiblePlotsRange3(int count) { nVisiblePlotsNearEnemyRange3 = (unsigned char)count; }

	bool hasCoverFromOtherUnits(const CvTacticalPosition& currentPosition, const SPlacementNeighbors* pNeighbors = NULL) const;

protected:
	const CvPlot* pPlot; //null if invalid
	CvUnit* pFirstEnemyCombatUnit; //there may also be enemy cities without garrison!
	CvUnit* pSecondEnemyCombatUnit; //there may also be enemy cities without garrison!
	// how many simulated units are in this plot. The position lists the units themselves, so a plot owns no
	// memory and copying the plot table is one block copy.
	unsigned char nUnitsHere;
	unsigned char nCombatUnitsHere;

	unsigned char aiEnemyDistance[3]; //distance to attack targets, not civilians. recomputed every time an enemy is killed or discovered
	unsigned char aiEnemyCombatUnitsAdjacent[3]; //recomputed every time an enemy is killed or discovered
	unsigned char aiRangedAttackEnemyDistance[3];

	unsigned char aiFriendlyCombatUnitsAdjacent[3]; //for flanking. set initially and updated every time a unit moves
	unsigned char aiFriendlyCombatUnitsAdjacentEndTurn[3]; //ranged units need cover. updated every time a unit finishes

	unsigned char nVisiblePlotsNearEnemyRange2; //what can we see from here
	unsigned char nVisiblePlotsNearEnemyRange3; //what can we see from here

	//set once and not changed afterwards
	unsigned char bfBlockedByNonSimCombatUnit; //bitfield per domain
	//avoid these
	bool bIsVisibleToEnemy:1;
	//this is updated if the civilian is captured
	bool bEnemyCivilianPresent:1;
	//when a new plot is created we don't know its status yet
	bool bEdgeOfTheKnownWorldUnknown : 1;
	//neighboring plot is not part of sim and invisible, updated after adding a newly visible plot
	bool bEdgeOfTheKnownWorld : 1;
	// Fixed when the plot joins the search.
	bool bFriendlyCitadel : 1;
	bool bRevealedCamp : 1;
	bool bHasTradeStep : 1;
	unsigned char nCityProximityBonus;
	//updated after pillage
	unsigned char nAdjacentEnemyImprovementDamage;
	//updated on turn end
	unsigned char aiFriendlyCombatUnitsEndTurn[3];
	bool bSimUnitBlocking[3];
	int iHostileImprovementDamage;
};

//forward
class CvSupportPosition;
class CvSupportPosStorage;

struct SDefendStats
{
	int iDefenderPlot;
	int iDefenderPrevDamage;
	size_t damageHash;
	int iDanger;

	SDefendStats(int iDefenderPlot_, int iDefenderPrevDamage_, const SUnitIDValueContainer& unitDamageDealt_, int iDanger_)
	{
		iDefenderPlot = iDefenderPlot_;
		iDefenderPrevDamage = iDefenderPrevDamage_;
		damageHash = unitDamageDealt_.GetHash();
		iDanger = iDanger_;
	}
};

struct SAttackStats
{
	int iAttackerPlot;
	int iDefenderId;
	int iPrevSelfDamage;
	int iPrevUnitDamage;
	int iPrevCityDamage;
	int iUnitDamageDealt;
	int iCityDamageDealt;
	int iAttackerDamageTaken;

	SAttackStats(int iAttackerPlot_, int iDefenderId_, int iPrevSelfDamage_, int iPrevUnitDamage_, int iPrevCityDamage_, int iUnitDamageDealt_, int iCityDamageDealt_, int iAttackerDamageTaken_)
	{
		iAttackerPlot = iAttackerPlot_;
		iDefenderId = iDefenderId_;
		iPrevSelfDamage = iPrevSelfDamage_;
		iPrevUnitDamage = iPrevUnitDamage_;
		iPrevCityDamage = iPrevCityDamage_;
		iUnitDamageDealt = iUnitDamageDealt_;
		iCityDamageDealt = iCityDamageDealt_;
		iAttackerDamageTaken = iAttackerDamageTaken_;
	}
};

struct DefendKey
{
	int iDefenderId;
	int iPlotId;
	int iPrevDamage;
	size_t iDamageHash;
	PlannedEnemyContainer moved; //danger follows these defenders

	bool operator==(const DefendKey& rhs) const
	{
		return iDefenderId == rhs.iDefenderId &&
			iPlotId == rhs.iPlotId &&
			iPrevDamage == rhs.iPrevDamage &&
			iDamageHash == rhs.iDamageHash &&
			moved == rhs.moved;
	}
};

struct DefendKeyHash
{
	size_t operator()(const DefendKey& k) const
	{
		size_t h = (size_t)k.iDefenderId;

		h ^= (size_t)k.iPlotId + 0x9e3779b9 + (h << 6) + (h >> 2);
		h ^= (size_t)k.iPrevDamage + 0x9e3779b9 + (h << 6) + (h >> 2);
		h ^= k.iDamageHash + 0x9e3779b9 + (h << 6) + (h >> 2);
		h ^= (size_t)k.moved.size() + 0x9e3779b9 + (h << 6) + (h >> 2);
		for (size_t i = 0; i < k.moved.size(); ++i)
		{
			h ^= (size_t)k.moved[i].pUnit + 0x9e3779b9 + (h << 6) + (h >> 2);
			h ^= (size_t)k.moved[i].iPlotIndex + 0x9e3779b9 + (h << 6) + (h >> 2);
		}

		return h;
	}
};

struct AttackKey
{
	int iAttackerId;
	int iAttackerPlot;
	int iDefenderId;
	int iGarrisonId;
	int iPrevSelfDamage;
	int iPrevUnitDamage;
	int iPrevCityDamage;
	// the attack's neighborhood record, as the estimate depends on where other units stand
	SCombatNeighborhood neighborhood;

	bool operator==(const AttackKey& rhs) const
	{
		return iAttackerId == rhs.iAttackerId &&
			iAttackerPlot == rhs.iAttackerPlot &&
			iDefenderId == rhs.iDefenderId &&
			iGarrisonId == rhs.iGarrisonId &&
			iPrevSelfDamage == rhs.iPrevSelfDamage &&
			iPrevUnitDamage == rhs.iPrevUnitDamage &&
			iPrevCityDamage == rhs.iPrevCityDamage &&
			neighborhood == rhs.neighborhood;
	}
};

struct AttackKeyHash
{
	size_t operator()(const AttackKey& k) const
	{
		size_t h = (size_t)k.iAttackerId;

		h ^= (size_t)k.iAttackerPlot + 0x9e3779b9 + (h << 6) + (h >> 2);
		h ^= (size_t)k.iDefenderId + 0x9e3779b9 + (h << 6) + (h >> 2);
		h ^= (size_t)k.iGarrisonId + 0x9e3779b9 + (h << 6) + (h >> 2);
		h ^= (size_t)k.iPrevSelfDamage + 0x9e3779b9 + (h << 6) + (h >> 2);
		h ^= (size_t)k.iPrevUnitDamage + 0x9e3779b9 + (h << 6) + (h >> 2);
		h ^= (size_t)k.iPrevCityDamage + 0x9e3779b9 + (h << 6) + (h >> 2);
		h ^= k.neighborhood.hash() + 0x9e3779b9 + (h << 6) + (h >> 2);

		return h;
	}
};

//cached outcome of a simulated attack
struct AttackResult
{
	int iUnitDamageDealt;
	int iCityDamageDealt;
	int iDamageTaken;
};

class CDangerCache {
public:
	int getAttackDamage(const CvUnit* pDefender, const CvUnit* pAttacker, const CvPlot* pPlot, const CvPlot* pFrom, int& iReceived, int iAttackerDamage, int iDefenderDamage);
	CDangerCache() : iGeneration(1), iSize(0) {}

	//the plots a unit moved by a predicted withdrawal can attack and capture from its new tile
	struct Coverage { vector<int> attack, capture; };
	const Coverage& getCoverage(const SPlannedEnemy& moved);

	void clear();
	void storeDanger(int iDefenderId, int iDefenderPlot, int iPrevDamage, const SUnitIDValueContainer& unitDamageDealt, const PlannedEnemyContainer& moved, int iDanger, int iAirDamage = 0);
	bool findDanger(int iDefenderId, int iDefenderPlot, int iPrevDamage, const SUnitIDValueContainer& unitDamageDealt, const PlannedEnemyContainer& moved, int& iDanger, int& iAirDamage) const;
private:
	map<pair<const CvUnit*, int>, Coverage> coverage;

	struct Slot
	{
		DefendKey key;
		int iDanger; //full danger, without our interceptors
		int iAirDamage; //the part of it that they could stop
		unsigned iGeneration;

		Slot() : iDanger(0), iAirDamage(0), iGeneration(0)
		{
			key.iDefenderId = 0;
			key.iPlotId = 0;
			key.iPrevDamage = 0;
			key.iDamageHash = 0;
		}
	};

	//returns the matching live slot or the first empty slot on its probe chain
	size_t Probe(const DefendKey& key) const;
	//rebuilds the table at a new power-of-two size, reinserting only live entries
	void Resize(size_t iNewSize);

	//key is defender id, plot, previous damage and a hash of unit damage dealt
	std::vector<Slot> slots;

	// use the same search generation for pairwise forecasts as for whole-plot danger.
	struct DamageEntry
	{
		const CvUnit* pAttacker;
		const CvUnit* pDefender;
		const CvPlot* pPlot;
		int iAttackerDamage, iDefenderDamage, iDealt, iReceived;
		unsigned iGeneration;
	};
	std::vector<DamageEntry> attackDamage;
	unsigned iGeneration; //slots carrying this stamp are live
	size_t iSize; //number of live slots
};

class CAttackCache {
public:
	void clear();
	void storeAttack(int iAttackerId, int iAttackerPlot, int iDefenderId, int iGarrisonId, int iPrevSelfDamage, int iPrevUnitDamage, int iPrevCityDamage, const SCombatNeighborhood& neighborhood, int iUnitDamageDealt, int iCityDamageDealt, int iDamageTaken);
	bool findAttack(int iAttackerId, int iAttackerPlot, int iDefenderId, int iGarrisonId, int iPrevSelfDamage, int iPrevUnitDamage, int iPrevCityDamage, const SCombatNeighborhood& neighborhood, int& iUnitDamageDealt, int& iCityDamageDealt, int& iDamageTaken) const;
protected:
	//key is attacker id
	std::tr1::unordered_map<AttackKey, AttackResult, AttackKeyHash> attackStats;
};

//copy a parent's field into a copy-on-write child. vectors keep the parent's
//capacity so all copies share one heap size class; exact-size copies strand
//freed memory in many size classes (Wine's heap) and exhaust address space.
template<typename T>
inline void CopyFromCoWParent(T& dst, const T& src) { dst = src; }
template<typename T, typename A>
inline void CopyFromCoWParent(vector<T, A>& dst, const vector<T, A>& src) { dst.reserve(src.capacity()); dst = src; }

//copy-on-write for often reused seldom updated fields in tactical positions
template<typename T>
struct SCoWField {
	const T* parentData;
	T localData;
	bool dirty;

	SCoWField() : parentData(NULL), dirty(false) {}

	// leaves the old contents in place. Nothing reads them while the field is clean, and the
	// first write assigns over them, reusing their buffers.
	void inheritFrom(const T& parent) {
		parentData = &parent;
		dirty = false;
	}

	const T& read() const {
		if (dirty || !parentData)
			return localData;
		return *parentData;
	}

	T& write() {
		if (!dirty) {
			if (parentData)
				CopyFromCoWParent(localData, *parentData);
			dirty = true;
		}
		return localData;
	}

	void wipe() {
		T().swap(localData);
		parentData = NULL;
		dirty = false;
	}

	// clears a clean field too, because inheritFrom leaves old contents behind
	void clear() {
		localData.clear();  // reuse allocated memory

		parentData = NULL;
		dirty = false;
	}
};

// A child copies all its scores in one allocation on its first write.
class TacticalPlotScores
{
	typedef std::pair<int, short> Score;
	std::vector<Score> scores;

	struct ByUnit
	{
		// Compare only the unit ID, including when its score is negative.
		bool operator()(const Score& a, const Score& b) const { return a.first < b.first; }
	};

public:
	// Keep the root's allocation size when a child first changes its scores.
	friend void CopyFromCoWParent(TacticalPlotScores& dst, const TacticalPlotScores& src)
	{
		CopyFromCoWParent(dst.scores, src.scores);
	}

	// Each unit can contribute at most one score.
	void reserve(size_t units) { scores.reserve(units); }

	// Count the allocated scores even after clear().
	size_t retainedBytes() const { return scores.capacity() * sizeof(Score); }

	// Missing units contribute zero without inserting into a shared parent.
	short get(int id) const
	{
		std::vector<Score>::const_iterator it = std::lower_bound(scores.begin(), scores.end(), Score(id, 0), ByUnit());
		return it != scores.end() && it->first == id ? it->second : 0;
	}

	// Replace an existing value or insert in unit order.
	void set(int id, short value)
	{
		std::vector<Score>::iterator it = std::lower_bound(scores.begin(), scores.end(), Score(id, 0), ByUnit());
		if (it != scores.end() && it->first == id)
			it->second = value;
		else
			scores.insert(it, Score(id, value));
	}

	// Keep storage for the next position.
	void clear() { scores.clear(); }
	// Allow a hard pool reset to release storage.
	void swap(TacticalPlotScores& other) { scores.swap(other.scores); }
};

// The one general, admiral and sapper that support placement moves, chosen once on the search root. The attack
// forecast counts these same units as able to reach an attack.
struct SSupportSlots
{
	// Starts with every slot free.
	SSupportSlots() : pGeneral(NULL), pAdmiral(NULL), pSapper(NULL) {}

	// Takes the slots a support unit fills. Returns false for any other unit and when a slot it needs is taken.
	bool Claim(const CvUnit* pUnit);

	// Whether this unit fills a slot.
	bool Holds(const CvUnit* pUnit) const { return pUnit && (pUnit == pGeneral || pUnit == pAdmiral || pUnit == pSapper); }

	const CvUnit* pGeneral;
	const CvUnit* pAdmiral;
	const CvUnit* pSapper;
};

// An attack the search root offers, with the plots a bonus would count on: an attacker's firing positions, or an enemy
// city with no attacker.
struct SSupportAttack
{
	const CvUnit* pAttacker;
	vector<const CvPlot*> origins;
};

// A unit that could fill one support slot, rated by the bonus its move could add.
struct SSupportCandidate
{
	// Starts unrated.
	explicit SSupportCandidate(const CvUnit* pCandidate) : pUnit(pCandidate), iGain(0), bCovers(false) {}

	// A larger gain goes first. On equal gain, a unit that covers nothing where it stands goes first.
	bool operator<(const SSupportCandidate& other) const
	{
		if (iGain != other.iGain)
			return iGain > other.iGain;
		return !bCovers && other.bCovers;
	}

	const CvUnit* pUnit;
	int iGain;
	bool bCovers; // it already covers an attack from where it stands
};

class CvBasePosition
{
protected:
	//for final sorting (does not include intermediate moves)
	SCoWField<TacticalPlotScores> plotScores; // not additive (only the final plot value is included in the total evaluation)
	// Only this position owns its local score buffer.
	size_t plotScoreBytes() const { return plotScores.localData.retainedBytes(); }
	int iDamageDelta; //damage dealt - damage received
	int iBonusScore; // additive
	int iTotalScore; // weighted damage and bonus plus the stored plot scores
	// Final plot values minus their stored values, applied only at completion.
	int iFinalPlotAdjustment;
	// Replace a unit's provisional value without copying the plot scores.
	int getFinalPlotAdjustment(int iUnitID, int iNewPlotScore) const
	{
		return iNewPlotScore - plotScores.read().get(iUnitID);
	}
	//for heap sorting (included all moves made in the last generation)
	int iScoreOverParent;
	// The air sweep ranking values of the last generation's moves. Orders the heap, never scores a plan.
	int iRankBonusOverParent;
	// The trade score the plan gained over the root (VOX_TACTICAL_TRADE_SEARCH), part of getScoreTotal
	int iTradeGain;

	//moves already assigned to get into this position (complete, mostly redundant with parent)
	SCoWField<vector<STacticalAssignment>> assignedMoves;

	int movePlotUpdateFlagA; //zero for nothing to do, unit id for a specific unit, -1 for all units
	int movePlotUpdateFlagB; //zero for nothing to do, unit id for a specific unit, -1 for all units

	SCoWField<PlotIndexContainer> freedPlots; //plot indices for killed enemy units, to be ignored for ZOC
	//living defenders that predicted withdrawals moved, one entry each, from this branch's escape rows
	PlannedEnemyContainer plannedEnemies;

	SCoWField<vector<SUnitStats>> availableUnits; //units which still need an assignment
	SCoWField<vector<SUnitStats>> notQuiteFinishedUnits; //unit which have no moves left and we need to do a deferred check if it's ok to stay in the plot
	SCoWField<vector<SUnitStats>> finishedUnits; //unit that is fully finished

	//set in constructor, constant afterwards
	PlayerTypes ePlayer;
	unsigned char nFirstInterestingAssignment; //in case we want to skip INITIALs and BLOCKEDs

	SSupportSlots supportSlots; // the support units placement may move

	//should be unique
	size_t iGeneration;
	unsigned long long iID;

	//------------
	const ReachablePlots& getReachablePlotsForUnit(const SUnitStats& unit) const;
	virtual void wipeDerived() = 0;

	//finding a particular unit
	struct PrMatchingUnit
	{
		int iUnitID;
		PrMatchingUnit(int iID) : iUnitID(iID) {}
		bool operator()(const SUnitStats& other) { return iUnitID == other.iUnitID; }
	};

	enum AddAssignmentResult
	{
		RESULT_NOOP,
		RESULT_ADDED,
		RESULT_ADDED_W_VIS_CHANGE,
		RESULT_NOT_ADDED
	};

public:
	struct PrPositionSortHeapGeneration
	{
		//this is quite tricky. initially we want to explore all sorts of moves, so go breadth-first
		//later on we want to finish the most promising positions quickly, so go depth-first
		bool bDepthFirst;

		PrPositionSortHeapGeneration(bool depthFirst) : bDepthFirst(depthFirst) {}

		//we will pop the *last* element from the heap later
		bool operator()(const CvBasePosition* lhs, const CvBasePosition* rhs) const
		{
			//within a generation always sort by (last round) score
			//continue where it seems most promising right now, ignore "historical" scores
			if (lhs->getGeneration() == rhs->getGeneration())
			{
				// A sweep's ranking value keeps its subtree explored without entering the plan score
				if (lhs->getRankScoreLastRound() != rhs->getRankScoreLastRound())
					return lhs->getRankScoreLastRound() < rhs->getRankScoreLastRound();
				//tie-breaker: use ID to ensure deterministic ordering
				return lhs->getID() > rhs->getID();
			}

			if (bDepthFirst)
				//we want to pick the highest generation first
				return lhs->getGeneration() < rhs->getGeneration();
			else
				//we want to pick the lowest generation first
				return lhs->getGeneration() > rhs->getGeneration();
		}
	};

	struct PrPositionSortArrayTotalScore
	{
		// descending sort by total score, tie-breaker: fewer assignments first
		// second tie-breaker: lower ID first
		bool operator()(const CvBasePosition* lhs, const CvBasePosition* rhs) const
		{
			int iLhsScore = lhs->getScoreTotal();
			int iRhsScore = rhs->getScoreTotal();
			if (iLhsScore != iRhsScore)
				return iLhsScore > iRhsScore;
			if (lhs->GetNumAssignments() != rhs->GetNumAssignments())
				return lhs->GetNumAssignments() < rhs->GetNumAssignments();
			return lhs->getID() < rhs->getID();
		}
	};

	void wipe()
	{
		// common fields
		plotScores.wipe();
		assignedMoves.wipe();
		availableUnits.wipe();
		notQuiteFinishedUnits.wipe();
		finishedUnits.wipe();
		freedPlots.wipe();

		// hook for derived classes
		wipeDerived();

		iID = 0;
	}

	bool isExhausted() const;
	const vector<SUnitStats>& getAvailableUnits() const { return availableUnits.read(); }
	size_t GetNumAvailableUnits() const { return availableUnits.read().size(); }
	const vector<SUnitStats>& getFinishedUnits() const { return notQuiteFinishedUnits.read(); }
	const SUnitStats* getAvailableUnitStats(int iUnitID) const;
	const SUnitStats* GetUnitStats(int iUnitID) const;
	const STacticalAssignment* getInitialAssignment(int iUnitID) const;
	STacticalAssignment* getInitialAssignmentMutable(int iUnitID);
	const STacticalAssignment* getLatestAssignment(int iUnitID) const;
	const STacticalAssignment* getLatestMoveAssignment(int iUnitID) const;
	bool plotHasAssignmentOfType(int iToPlotIndex, eUnitAssignmentType assignmentType) const;
	//whether a predicted withdrawal has moved this unit off its live plot, alive or since killed
	bool hasMovedDefender(const CvUnit* pUnit) const;
	void setFirstInterestingAssignment(size_t i);
	size_t getFirstInterestingAssignment() const;

	int getGeneration() const { return iGeneration; }
	PlayerTypes getPlayer() const { return ePlayer; }
	// Include final positioning and trade gain in the cached position score.
	int getScoreTotal() const { return iTotalScore + iFinalPlotAdjustment + iTradeGain; }
	int getScoreLastRound() const { return iScoreOverParent; }
	// The last round's score plus the ranking values of its air sweeps
	int getRankScoreLastRound() const { return iScoreOverParent + iRankBonusOverParent; }
	void addRankBonusLastRound(int iBonus) { iRankBonusOverParent += iBonus; }

	const vector<STacticalAssignment>& getAssignments() const { return assignedMoves.read(); }
	void SetAssignments(const vector<STacticalAssignment>& newAssignments) { assignedMoves.write() = newAssignments; }
	vector<STacticalAssignment>& getAssignmentsMutable() { return assignedMoves.write(); }
	const STacticalAssignment& GetAssignment(int iIndex) const { return assignedMoves.read()[iIndex]; }
	size_t GetNumAssignments() const { return assignedMoves.read().size(); }

	void UpdateScore(const STacticalAssignment& assignment);
	void UpdateScore(int iUnitId, int iPlotScore, int iOldPlotScore, int iDamageDelta, int iBonusScore);

	//sort descending cumulative score. only makes sense for "completed" positions
	bool operator<(const CvBasePosition& rhs) { return getScoreTotal() > rhs.getScoreTotal(); }

	//debugging
	unsigned long long getID() const { return iID; }

	friend bool positionIsEquivalent(const CvBasePosition* ref, const CvBasePosition* other, size_t nShared);
};

// The military flavors that bend tactical scoring, in slot order. Each scaled score term is multiplied by
// 2^(strength * (flavor - 50) / 50), so 50 leaves every score unchanged. RISK also sets the
// unit loss threshold and the minimum HP, and divides the danger penalty.
struct STacticalFlavors
{
	enum eSlot { RISK, OCCUPATION, ATTRITION, HOLD_CITY, HOLD_GROUND, NUM_SLOTS };
	int iFlavor[NUM_SLOTS];
	float fStrength[NUM_SLOTS];
	// Whether RISK weighs danger. Always true once flavors are resolved with the option on.
	// Vox Deorum: older recordings saved it as false when RISK was only the leader default, and their replays keep
	// stock danger unless a modifier or intent default changes RISK.
	bool bRiskSet;
	// the enemy whose civ modifier applied, or NO_PLAYER
	int iCounterpart;

	// Creates an unresolved vector with unit strength in every slot. RISK starts at -1, which
	// tells the search to use the player's general flavors.
	STacticalFlavors()
	{
		for (int i = 0; i < NUM_SLOTS; i++)
		{
			iFlavor[i] = 50;
			fStrength[i] = 1.f;
		}
		iFlavor[RISK] = -1;
		bRiskSet = false;
		iCounterpart = NO_PLAYER;
	}
};

// One enemy's HOLD_CITY city-threat credit for a search. Attacks earn the credit in
// proportion to the root HP they remove, so killing the enemy earns all of it exactly once.
struct SCityThreatCredit
{
	int iCredit;
	int iRootHP;

	// Starts with no credit for an enemy at the given root HP.
	SCityThreatCredit(int iRootHP_ = 0) : iCredit(0), iRootHP(iRootHP_) {}
};

// Default flavor adjustment for each search intent, in 0..100 points
extern const signed char TACTICAL_INTENT_FLAVOR_DEFAULTS[][STacticalFlavors::NUM_SLOTS];
// The most an attack term may change through its flavor, before the x10 score scale
extern const int TACTICAL_FLAVOR_ATTACK_SHIFT_LIMIT;
// The flavor type name behind each slot, in slot order
extern const char* const TACTICAL_FLAVOR_TYPES[STacticalFlavors::NUM_SLOTS];

// Counts the aircraft the search tracks for each carrier, built on first use so a
// final-move scoring pass scans the unit lists once instead of once per carrier.
struct SCargoCountSnapshot
{
	bool bBuilt;
	map<int, int> trackedCounts;

	// Starts an unbuilt snapshot for one pass with stable unit lists.
	SCargoCountSnapshot() : bBuilt(false) {}
};

class CvTacticalPosition : public CvBasePosition
{
	// Vox Deorum: the command adapter builds native child positions in the simulator and VP64. Only the simulator
	// uses the native plan checker to build children and the local token reader to inspect reach, finished units
	// and ranged targets.
	friend class VoxTacticalCommandAdapter;
	friend class VoxNativePlanChecker;
	friend class VoxLocalTokenAccess;
protected:
	//the positions we can reach by adding more moves
	vector<CvTacticalPosition*> childPositions;

	//so we can look up stuff we haven't cached locally
	const CvTacticalPosition* parentPosition;

	typedef vector<pair<unsigned short, unsigned char>> TactPlotIndexByPlotIndex; //save some bits
	SCoWField<TactPlotIndexByPlotIndex> tactPlotLookup; //map from plot index to storage index
	SCoWField<vector<CvTacticalPlot>> tactPlots; //storage for tactical plots (complete, mostly redundant with parent)
	// the simulated units standing in tactical plots, in order of arrival
	SCoWField<vector<STacticalUnit>> placedUnits;
	//root plots keep their storage slots in every child
	const vector<unsigned char>* pRootTactPlotSlots;

	SCoWField<PlotIndexContainer> enemyPlots; //plot indices for enemy units, to be checked for potential attacks
	SCoWField<SUnitIDValueContainer> unitDamageDealt; //how much damage we've dealt to enemy units, to be included in danger calculations
	// Expected damage from air strikes an interceptor may stop. Only the strike's own score reads it;
	// kills and every other reader of enemy HP use unitDamageDealt alone. City damage uses the negative city ID.
	SCoWField<SUnitIDValueContainer> uncertainDamage;
	// The chance (in 1/10000) that uncertain strikes have already killed each enemy unit
	SCoWField<SUnitIDValueContainer> uncertainKillChance;
	// Interceptions used and bases lost, sorted by owner and unit ID
	SCoWField<vector<SInterceptorState>> interceptorStates;

	//set in constructor, constant afterwards
	eAggressionLevel eAggression;
	unsigned char nOurOriginalUnits; //movable units included in sim (inherited from root)
	unsigned char nOriginalEnemies; //enemy units and cities. ignoring garrisons. not updated after sim-kills!
	unsigned char nKilledEnemies;
	unsigned char nLastCasualtyRow; //one past the latest row that removeCasualties took an enemy for, 0 for none
	bool bHasEscape; //the plan contains a certain withdrawal
	bool bPredictEscapes; //whether to follow a certain withdrawal to its retreat plot; set on the root, inherited
	bool bHasGeneral;
	bool bHasAdmiral;
	bool bHasSiegetower;
	CvPlot* pTargetPlot;
	bool bTargetDistanceRelevant;
	// The intent selects the placement and progress rules for this search
	SearchIntent eSearchIntent;
	// The sum of the units' final placement gains, which a Withdraw reads as its progress test
	int iWithdrawPlacementGain;
	// Per-slot score weights in thousandths, 1000 at a neutral flavor
	unsigned short aFlavorWeight[STacticalFlavors::NUM_SLOTS];
	// The in-city bonus weight, HOLD_CITY's weight above 50 and linear to zero below it
	unsigned short nHoldCityWeight;
	// The ATTRITION weight for hits on enemy land units on our land, at max(ATTRITION, 50 + (HOLD_GROUND - 50) / 2)
	unsigned short nGroundAttritionWeight;
	// The position's trade score (computeTradeScore), kept so each assignment adds only its change to iTradeGain
	int iTradeScore;
	bool bReturnToStartPositions;
	unsigned short nSaveMovement;

	//------------
	const vector<int>& getRangeAttackPlotsForUnit(const SUnitStats& unit) const;
	void getPreferredAssignmentsForUnit(const SUnitStats& unit, int nMaxCount) const;
	// Strikes, sweeps and standing down for an aircraft that acts from its base. When asked, also gives the
	// rank of its best acceptable strike, INT_MIN for none; it stays as the caller set it when no option is scored.
	void getPreferredAssignmentsForAirUnit(const SUnitStats& unit, int nMaxCount, int* piBestStrikeRank = NULL) const;
	size_t addChild(CvTacticalPosition* pChild);
	bool removeChild(CvTacticalPosition* pChild);
	bool isMoveBlockedByOtherUnit(const STacticalAssignment& move, DomainTypes eDomain) const;
	void getPlotsWithChangedVisibility(const STacticalAssignment& assignment, vector<int>& madeVisible) const;
	void updateMoveAndAttackPlotsForUnit(SUnitStats unit);
	CvTacticalPlot* findTactPlotMutable(int iPlotIndex);
	const CvTacticalPlot* findTactPlot(int iPlotIndex) const;
	// The unit lists that hold the aircraft the search tracks, in lifecycle order
	void getTrackedUnitLists(const vector<SUnitStats>* lists[3]) const
	{
		lists[0] = &availableUnits.read();
		lists[1] = &notQuiteFinishedUnits.read();
		lists[2] = &finishedUnits.read();
	}

	//returns the root's storage slot for a plot, or UCHAR_MAX if the root has no slot for it
	unsigned char findRootTactPlotSlot(int iPlotIndex) const
	{
		if (!pRootTactPlotSlots || (size_t)iPlotIndex >= pRootTactPlotSlots->size())
			return UCHAR_MAX;
		return (*pRootTactPlotSlots)[iPlotIndex];
	}

	virtual void wipeDerived()
	{
		vector<CvTacticalPosition*>().swap(childPositions);
		tactPlotLookup.wipe();
		tactPlots.wipe();
		placedUnits.wipe();
		pRootTactPlotSlots = NULL;
		enemyPlots.wipe();
		unitDamageDealt.wipe();
		uncertainDamage.wipe();
		uncertainKillChance.wipe();
		interceptorStates.wipe();
	}

	// the pool releases expanded positions' state and recycles their buffers
	friend class CvTactPosStorage;
	friend class CvCombatPlacement;
	// a plot updates the placed units when a unit enters or leaves it
	friend class CvTacticalPlot;

	// the root reads that chooseSupportUnits rates its candidates with
	void findSupportAttacks(vector<SSupportAttack>& attacks, vector<SSupportAttack>& cities) const;
	bool isSafeSupportStop(const CvUnit* pSupport, const CvPlot* pStop) const;
	bool hasSafeSupportStop(const CvUnit* pSupport) const;

public:

	//hard cap on the number of tactical plots stored per position (see
	//addTacticalPlot); the lookup packs the storage index into unsigned char
	enum { MAX_TACT_PLOTS = 255 };

	CvTacticalPosition();

	// The default flavors are neutral, which keeps the stock scoring
	void initFromScratch(PlayerTypes player, eAggressionLevel eAggLvl, CvPlot* pTarget, bool bTargetDistanceRelevant, bool bReturnToStartPositions, int iSaveMovement,
		const STacticalFlavors& flavors = STacticalFlavors(), SearchIntent eSearchIntent = kSearchIntentUnknown);
	void initFromParent(const CvTacticalPosition& parent);

	//pre-allocate the plot storage up to the hard cap. only the initial
	//position needs this: it absorbs every addTacticalPlot during setup, so
	//reserving up front avoids the geometric-growth reallocation whose copy
	//fails under 32-bit address-space exhaustion (issue #13254). child
	//positions inherit this capacity on first write (CopyFromCoWParent), so
	//every plot copy has the same size and freed copies are reused.
	void reservePlotStorage(size_t units)
	{
		// Reserve scores once for this search.
		plotScores.write().reserve(units);
		tactPlots.write().reserve(MAX_TACT_PLOTS);
		tactPlotLookup.write().reserve(MAX_TACT_PLOTS);
	}

	bool isEarlyFinish(bool bExtraKill = false) const;
	bool haveEnemies() const;
	// Selects the aircraft still able to patrol the final board and returns their added value.
	int selectAirPatrols(vector<int>& selected) const;
	bool addFinishMovesIfAcceptable(bool bEarlyFinish, int& iBadUnitID, int* piBestNoProgressScore = NULL);
	bool isKillOrImprovedPosition(int iDangerReduction = 0, bool bAddsGarrison = false) const;
	void countEnemiesAndCheckVisibility();
	void refreshVolatilePlotProperties(bool bInitial = false);
	void dropSuperfluousUnits(int iMaxUnitsToKeep);

	// Scales a score term by one flavor slot's weight, or divides by it when inverse
	int scaleByFlavor(STacticalFlavors::eSlot eSlot, int iValue, bool bInverse = false) const;
	// Scales an attack term and limits the change to TACTICAL_FLAVOR_ATTACK_SHIFT_LIMIT
	int scaleAttackByFlavor(STacticalFlavors::eSlot eSlot, int iValue) const;
	// Scales a score term by a weight in thousandths, or divides by it when inverse
	static int scaleByWeight(int iWeight, int iValue, bool bInverse = false);
	// Scales an attack term by a weight and limits the change to TACTICAL_FLAVOR_ATTACK_SHIFT_LIMIT
	static int scaleAttackByWeight(int iWeight, int iValue);
	// The extra score a flavor adds to a base value, (weight - 1) x value; negative below 50
	int getFlavorBonus(STacticalFlavors::eSlot eSlot, int iValue) const;
	// One slot's weight in thousandths, 1000 at neutral
	int getFlavorWeight(STacticalFlavors::eSlot eSlot) const { return aFlavorWeight[eSlot]; }
	// The in-city bonus weight in thousandths, zero at HOLD_CITY 0
	int getHoldCityWeight() const { return nHoldCityWeight; }
	// The ATTRITION weight for hits on enemy land units on our land, in thousandths
	int getGroundAttritionWeight() const { return nGroundAttritionWeight; }

	// Rank ground units and aircraft groups before applying the search cap.
	void rankUnitGroups(vector<SUnitStats>& availableUnits_w, int iMaxUnitsToKeep, map<int, int>& bestStrikeRanks, map<int, int>& patrolRanks) const;
	// The units over the cap under the air search, where aircraft groups count once and carriers stay with the cargo
	// that depends on them. Also records the idle groups from the best strike rank of each group leader (unit ID to rank).
	vector<SUnitStats> getUnitsToDropWithAircraft(int iMaxUnitsToKeep, const map<int, int>& bestStrikeRanks, const map<int, int>& patrolRanks) const;
	void addInitialAssignments();
	bool makeNextAssignments(int iMaxBranches, int iMaxChoicesPerUnit, CvTactPosStorage& storage, 
		vector<CvTacticalPosition*>& openPositionsHeap, vector<CvTacticalPosition*>& completedPositions,
		const PrPositionSortHeapGeneration& heapSort, const vector<const CvUnit*>& ourUnits,
		int* piBestNoProgressScore = NULL);
	void updateMovePlotsIfRequired();
	bool addTacticalPlot(const CvPlot* pPlot, const vector<const CvUnit*>& allOurUnits);
	bool addAvailableUnit(const CvUnit* pUnit);
	// Fills in the carrying ship, the carrier-move need, an endangered base and the group of a new aircraft
	void initAircraftStats(SUnitStats& unit) const;
	int countChildren() const;
	float getAggressionBias() const;
	bool canProbablyEndTurnAfterAssignment(const SUnitStats& unit, const CvTacticalPlot* endPlot, eUnitAssignmentType eAssignmentType, int iMoveDanger = -1) const;
	int countBlockingUnitsAtPlot(int iPlotIndex, eUnitMovementStrategy moveType, DomainTypes eDomain, int* piFirstBlockingUnitID = NULL) const;
	pair<int,int> doVisibilityUpdate(const STacticalAssignment& newAssignment);
	AddAssignmentResult addAssignment(const STacticalAssignment& newAssignment);
	// The position's trade score from scratch, and the root's starting value (VOX_TACTICAL_TRADE_SEARCH)
	int computeTradeScore() const;
	void initTradeScore();
	bool isUnique(int levelsToCheck=2) const;
	// Return the last attack added by this position, including before trailing bookkeeping rows.
	const STacticalAssignment* getSupportCheckpointAttack() const;

	const CvTacticalPlot* getTactPlot(int plotindex) const; //get a reference to a local tact plot or higher up in the tree if we didn't modify it
	const CvTacticalPlot* getTactPlotForMove(int plotindex, const CvUnit* pUnit) const;
	CvTacticalPlot* getTactPlotMutable(int plotindex); //this is dangerous! the reference returned by one call may become invalid when calling this a second time
	// Returns the storage slot for a map plot, or UCHAR_MAX if it is outside this position.
	unsigned char findTactPlotSlot(int iPlotIndex) const;
	const vector<CvTacticalPlot>& getTactPlots() const { return tactPlots.read(); };
	// the simulated units of all plots; match iPlotIndex for the units of one plot
	const vector<STacticalUnit>& getPlacedUnits() const { return placedUnits.read(); }

	CvPlot* getTarget() const { return pTargetPlot; }
	eAggressionLevel getAggressionLevel() const { return eAggression; }

	const CvTacticalPosition* getParent() const { return parentPosition; }
	const vector<CvTacticalPosition*>& getChildren() const { return childPositions; }
	const SUnitIDValueContainer& GetUnitDamageDealt() const { return unitDamageDealt.read(); }
	const PlotIndexContainer& getFreedPlots() const { return freedPlots.read(); }
	const PlotIndexContainer& getEnemyPlots() const { return enemyPlots.read(); }
	// Lists the search units the position has killed or moved, for hypothetical healing.
	void getRelocatedUnits(UnitRelocations& relocations) const;
	//only positions past a withdrawal need the corrections for it
	bool hasEscape() const { return bHasEscape; }
	void markEscape() { bHasEscape = true; }
	bool predictsEscapes() const { return bPredictEscapes; }
	void setPredictEscapes(bool bPredict) { bPredictEscapes = bPredict; }
	//the living defenders the plan's withdrawals have moved
	const PlannedEnemyContainer& getPlannedEnemies() const { return plannedEnemies; }
	// Whether a predicted retreat has brought a defender to this plot, where it was not visible as an enemy at the root
	bool hasPlannedEnemyAt(int iPlot) const
	{
		for (size_t i = 0; i < plannedEnemies.size(); ++i)
			if (plannedEnemies[i].iPlotIndex == iPlot)
				return true;
		return false;
	}
	//rebuilds that list from the escape rows and the planned damage
	void updatePlannedEnemies();
	//takes the enemies this row's splash, area damage or support fire killed off the board and counts them
	bool removeCasualties(const STacticalAssignment& row, bool bIncludeTarget);
	//takes the defender of an escape row off its tile and, with a predicted plot, puts it there
	void applyEscape(const STacticalAssignment& row, bool bAttackerAdvanced);
	int getNumEnemies() const { return (int)(nOriginalEnemies - nKilledEnemies); }
	size_t getNumPlots() const { return (int)tactPlots.read().size(); }
	int getTotalNumFriendlyUnits() const { return (int)nOurOriginalUnits; }
	int GetUnitDamage(int iUnitID) const;
	int GetCityDamage(int iCityID) const;
	void ChangeUnitDamage(int iUnitID, int iChange);
	void ChangeCityDamage(int iCityID, int iChange);
	void HealFriendlyUnit(int iUnitID, int iChange);
	bool IsTargetToDistanceRelevant() const { return bTargetDistanceRelevant; }
	// True when the search runs as a Withdraw
	bool isWithdraw() const { return eSearchIntent == kSearchIntentWithdraw; }
	// True when the operational loop runs the search, so less danger or a new garrison counts as progress.
	// Reinforce and Gather also position units outside the loop, so they need the option and a non-barbarian player.
	bool usesOperationalProgress() const
	{
		switch (eSearchIntent)
		{
		case kSearchIntentBattleFriendly:
		case kSearchIntentBattleNeutral:
		case kSearchIntentBattleEnemy:
		case kSearchIntentCityAttack:
		case kSearchIntentCityDefense:
			return true;
		case kSearchIntentReinforce:
		case kSearchIntentGather:
			return MOD_VOX_TACTICAL_OPERATIONAL_LOOP && ePlayer != BARBARIAN_PLAYER;
		default:
			return false;
		}
	}

	// With the air search, aircraft never get the general bonus
	bool HasSupport(DomainTypes eDomain) const { return (MOD_VOX_TACTICAL_AIR_SEARCH && eDomain == DOMAIN_AIR) ? false : (eDomain == DOMAIN_SEA ? bHasAdmiral : bHasGeneral); }
	bool HasCitySupport() const { return bHasSiegetower; }
	// The support units offered to this search that placement may move.
	const SSupportSlots& getSupportSlots() const { return supportSlots; }
	// Chooses the general, admiral and sapper support placement moves, once on the root.
	void chooseSupportUnits(const vector<const CvUnit*>& ourUnits);

	// Air search state (VOX_TACTICAL_AIR_SEARCH)
	const vector<SInterceptorState>& getInterceptorStates() const { return interceptorStates.read(); }
	int getInterceptionsUsed(int iUnitID) const;
	bool isInterceptorBaseLost(int iUnitID) const;
	// The danger cache does not include lost bases in its key.
	bool hasLostInterceptorBases() const
	{
		const vector<SInterceptorState>& states = interceptorStates.read();
		for (size_t i = 0; i < states.size(); ++i)
			if (states[i].bBaseLost)
				return true;
		return false;
	}
	// Checks whether a teammate is jamming this interceptor on the planned board.
	bool isInterceptorJammed(const CvUnit* pInterceptor, PlayerTypes eAttackingPlayer) const;
	void changeInterceptionsUsed(int iUnitID, int iChange);
	void markInterceptorBaseLost(int iUnitID);
	const SUnitIDValueContainer& getUncertainDamage() const { return uncertainDamage.read(); }
	int GetUncertainUnitDamage(int iUnitID) const;
	int GetUncertainCityDamage(int iCityID) const;
	void ChangeUncertainUnitDamage(int iUnitID, int iChange);
	void ChangeUncertainCityDamage(int iCityID, int iChange);
	int GetUncertainKillChance(int iUnitID) const;
	// true for a unit without an aircraft group, or the lowest-ID member of its group that has not acted
	bool isAirGroupLeader(int iUnitID) const;
	// removes a fired missile, a predicted-dead aircraft, or the cargo of a predicted-dead ship from the available units
	void removeSpentAircraft(int iUnitID);
	// spends an interception of the interceptor an air sweep or air strike faces; does nothing for any other row
	// and returns whether there was one
	bool applyAirInterception(const STacticalAssignment& row);
	// moves the aircraft carried by a ship that was assigned to a new plot
	void moveCargoWithCarrier(int iCarrierID, int iToPlotIndex);
	// marks the visible enemy aircraft based on a captured city or carried by a killed ship as having lost their base
	void markAircraftBasesLost(const CvPlot* pPlot, const CvUnit* pKilledShip);
	// for a kill on the plot, before the enemy is removed: marks a captured city's aircraft or a sunk ship's cargo
	void markBasesLostForKill(int iPlotIndex, bool bCityCaptured);
	// true if the interceptor states and both damage records match
	bool airStateEquals(const CvTacticalPosition& other) const;
	// removes the aircraft carried by a ship that is predicted to die from the available units
	void removeCargoOfCarrier(int iCarrierID);
	// Counts aircraft aboard this ship; bTrackedOnly excludes untracked root cargo.
	// An optional snapshot is valid only while the position's unit lists stay fixed.
	int countCargoAircraft(int iCarrierID, bool bTrackedOnly = false, SCargoCountSnapshot* pSnapshot = NULL) const;
	// Counts the tracked aircraft aboard each carrier, clearing the output first.
	void getTrackedCargoCounts(map<int, int>& out) const;
	// records, for every ship of the root position, the aircraft aboard that the search does not track
	void recordCarrierCargo() const;
	// adds the stand-down rows for the remaining members of an aircraft group, in unit ID order
	void standDownAirGroup(int iGroup);
	// adds a combo move's assignment and its optional second one; when either stands down the leader of an aircraft group,
	// the rest of that group stands down after them
	void addAssignmentsWithAirGroups(const STacticalAssignment& first, const STacticalAssignment* pSecond, AddAssignmentResult& resultFirst, AddAssignmentResult& resultSecond);
	// applies the damage of a strike to the certain or the uncertain record
	void applyStrikeDamage(const STacticalAssignment& strike);

	//debugging
	void dumpPlotStatus(const char* fname) const;
	void exportToDotFile(const char* fname) const;
	void dumpChildren(ofstream& out) const;
};

class CvSupportPosition : public CvBasePosition
{
	// Vox Deorum: the VDRL native plan checker, which exists only in the simulator, builds support children while it
	// checks support rows
	friend class VoxNativePlanChecker;
protected:
	//the positions we can reach by adding more moves
	vector<CvSupportPosition*> childPositions;

	//so we can look up stuff we haven't cached locally
	const CvSupportPosition* parentPosition;
	//the position the combat units were in when we started our simulation
	const CvTacticalPosition* tacticalPosition;
	const CvTacticalPosition* finalTacticalPosition;
	SCoWField<vector<SUnitStats>> finalCombatPositionUnits;

	typedef vector<pair<unsigned short, unsigned char>> SupportPlotIndexByPlotIndex; //save some bits
	SupportPlotIndexByPlotIndex supportPlotLookup; //map from plot index to storage index

	const CvPlot* pCenterOfMass;
	int iLastFromAttackPlotIndex;
	int iLastToAttackPlotIndex;
	DomainTypes eLastAttackerDomain;
	int iWaitingUnits;

	// our great generals, admirals and siege towers that placement does not move, from their current tiles.
	// the search never moves them, so the list is fixed for the whole search and includes units outside the battle.
	vector<const CvUnit*> stationarySupportUnits;
	//dummy to avoid returning temporaries
	CvPlot dummyPlot;

	//the number of assignments when each support group ended, ie when the search moved on to the next attack
	vector<size_t> supportGroupEnds;

	size_t addChild(CvSupportPosition* pChild);
	bool removeChild(CvSupportPosition* pChild);

	virtual void wipeDerived()
	{
		vector<CvSupportPosition*>().swap(childPositions);
		finalCombatPositionUnits.wipe();
	}

public:
	CvSupportPosition();

	void initFromTacticalPosition(const CvTacticalPosition& tactPos, const CvTacticalPosition& finalTactPos, const vector<const CvUnit*>& ourUnits, bool bFinalOnly = false);
	void initFromParent(const CvSupportPosition& parent);

	AddAssignmentResult addAssignment(const STacticalAssignment& newAssignment, const CvTacticalPosition* nextTacticalPosition);
	bool isUnique(int levelsToCheck = 2) const;
	void updateMovePlotsForUnit(SUnitStats unit);
	void updateMovePlotsIfRequired();
	bool addInitialAssignments();
	bool addFinishMovesIfAcceptable();
	bool AddAvailableUnit(const CvUnit* pUnit);

	const CvSupportPosition* getParent() const { return parentPosition; }
	const CvTacticalPosition* GetTacticalPosition() const { return tacticalPosition; }
	const CvTacticalPosition* GetFinalTacticalPosition() const { return finalTacticalPosition; }
	void UpdateTacticalPosition(const CvTacticalPosition& tactPos, bool bAfterAttack);
	const vector<SUnitStats>& GetFinalCombatPositions() const { return finalCombatPositionUnits.read(); }
	const vector<CvSupportPosition*>& getChildren() const { return childPositions; }

	bool makeNextAssignments(int iMaxBranches, int iMaxChoicesPerUnit, CvSupportPosStorage& storage,
		vector<CvSupportPosition*>& openPositionsHeap, vector<CvSupportPosition*>& completedPositions,
		const PrPositionSortHeapGeneration& heapSort,
		const vector<const CvTacticalPosition*>& checkpoints);
	void getPreferredAssignmentsForUnit(const SUnitStats& unit, int nMaxCount, bool bLastPosition) const;
	bool hasAcceptableMoveForUnit(const SUnitStats& unit, bool bLastPosition) const;
	const vector<size_t>& GetSupportGroupEnds() const { return supportGroupEnds; }

	bool HasCombatBonus(int iPlotIndex, DomainTypes eDomain) const;
	int GetCityAttackBonus(int iPlotIndex) const;
	// whether a stationary general (or admiral) already covers a unit of this domain on the plot
	bool IsCoveredByStationary(bool bAdmiral, DomainTypes eDomain, int iPlotIndex) const;
	int GetUnitDanger(const SUnitStats& unit, const CvPlot* pPlot, const CvUnit*& pDefender, int& iDefenderDamage) const;
	const CvPlot* GetCenterOfMass() const { return pCenterOfMass; }
	int GetLastFromAttackPlotIndex() const { return iLastFromAttackPlotIndex; }
	int GetLastToAttackPlotIndex() const { return iLastToAttackPlotIndex; }
	// NO_DOMAIN marks a checkpoint used only for final positioning.
	DomainTypes GetLastAttackerDomain() const { return eLastAttackerDomain; }
	int GetNumWaitingUnits() const { return iWaitingUnits; }
};


class CvTactPosStorage
{
public:
	// reserves the spare lists up front so they never reallocate. Every buffer sits in
	// a slot or a spare list, and new ones are made only when the list is empty, so a list never
	// holds more buffers than the slots have fields of its type: one plot table and three unit lists.
	CvTactPosStorage(int iPreallocationSize) : iSize(iPreallocationSize), iCount(0), iTouched(0), aPositions(new CvTacticalPosition[iPreallocationSize]), attackCache(),
		iCapacity(iPreallocationSize), pHeldPosition(NULL)
	{
		spareTactPlots.reserve(iPreallocationSize);
		spareUnitLists.reserve(3 * iPreallocationSize);
	}
	~CvTactPosStorage() { delete[] aPositions; }
	void reset(bool bHard);
	// Estimate the buffers kept across a player change.
	size_t retainedBytes() const;
	int getSizeLimit() const { return iCapacity; }
	// A search takes at most this many positions of the pool, so the pool can be larger than the default search needs
	void setUsableSize(int iLimit) { iSize = iLimit < iCapacity ? iLimit : iCapacity; }
	int getSize() const { return iCount; }
	CvTacticalPosition* first() { return aPositions; }
	// hands a slot that lost its buffers the spare ones before it is used
	CvTacticalPosition* peekNext()
	{
		if (iCount >= iSize)
			return NULL;

		CvTacticalPosition* pNext = aPositions + iCount;
		adoptSpare(pNext->tactPlots.localData, spareTactPlots);
		adoptSpare(pNext->availableUnits.localData, spareUnitLists);
		adoptSpare(pNext->notQuiteFinishedUnits.localData, spareUnitLists);
		adoptSpare(pNext->finishedUnits.localData, spareUnitLists);
		return pNext;
	}
	int consumeOne() { return iCount++; }
	CAttackCache& getAttackCache() { return attackCache; }
	CDangerCache& getDangerCache() { return dangerCache; }
	// The shared state of neighborhood records, reused through one search
	SNeighborhoodCache& getNeighborhoodCache() { return neighborhoodCache; }
	// Holds a position while its units are scored. Scoring never changes the position, so its records share
	// one planned-board index and remembered attacker sides until the release.
	void holdPlacement(const CvTacticalPosition& position)
	{
		pHeldPosition = &position;
		heldPlacement.unbind();
		neighborhoodCache.forgetHeldAttackerSides();
	}
	// Ends the hold and forgets its index and attacker sides before the position can change.
	void releasePlacement()
	{
		pHeldPosition = NULL;
		heldPlacement.unbind();
		neighborhoodCache.forgetHeldAttackerSides();
	}
	// Whether records of a position may use the held placement
	bool isHeld(const CvTacticalPosition& position) const { return pHeldPosition == &position; }
	// The planned-board index of the held position, bound by its first record
	CvCombatPlacement& getHeldPlacement() { return heldPlacement; }

	//builds the shared lookup once the root has added its initial plots
	void buildRootTactPlotSlots(CvTacticalPosition& root, int iMapPlots)
	{
		if (iMapPlots <= 0 || iMapPlots > USHRT_MAX)
			return;

		rootTactPlotSlots.assign(iMapPlots, UCHAR_MAX);
		const CvTacticalPosition::TactPlotIndexByPlotIndex& lookup = root.tactPlotLookup.read();
		for (CvTacticalPosition::TactPlotIndexByPlotIndex::const_iterator it = lookup.begin(); it != lookup.end(); ++it)
			rootTactPlotSlots[it->first] = it->second;
		root.pRootTactPlotSlots = &rootTactPlotSlots;
	}

	// Vox Deorum: Return plot and unit buffers to the spare lists after expansion. Keep fields
	// that children still borrow or that later duplicate checks need.
	void releaseScratch(CvTacticalPosition* pPos)
	{
		pPos->pRootTactPlotSlots = NULL;
		recycleUnlessBorrowed(pPos, &CvTacticalPosition::tactPlots, spareTactPlots);
		recycleUnlessBorrowed(pPos, &CvTacticalPosition::availableUnits, spareUnitLists);
		recycleUnlessBorrowed(pPos, &CvTacticalPosition::notQuiteFinishedUnits, spareUnitLists);
		recycleUnlessBorrowed(pPos, &CvTacticalPosition::finishedUnits, spareUnitLists);
		if (!isBorrowed(pPos, &CvTacticalPosition::tactPlotLookup))
			pPos->tactPlotLookup.wipe();
		if (!isBorrowed(pPos, &CvTacticalPosition::enemyPlots))
			pPos->enemyPlots.wipe();
		// Vox Deorum: Duplicate checks compare damage for air search and for plans with a withdrawal.
		if (!MOD_VOX_TACTICAL_AIR_SEARCH && !pPos->hasEscape() && !isBorrowed(pPos, &CvTacticalPosition::unitDamageDealt))
			pPos->unitDamageDealt.wipe();
		if (!isBorrowed(pPos, &CvTacticalPosition::plotScores))
			pPos->plotScores.wipe();
	}

protected:
	int iSize; //how many the current search may use
	int iCount; //how many are currently in use
	int iTouched; // Slots used or peeked since the last wipe.
	CvTacticalPosition* aPositions; //preallocated block of N positions
	CAttackCache attackCache; //performance optimization, unit strength calculation takes too long
	CDangerCache dangerCache; //performance optimization, unit strength calculation takes too long
	// buffers released by expanded positions, waiting for a new child to take them
	vector<vector<CvTacticalPlot>> spareTactPlots;
	vector<vector<SUnitStats>> spareUnitLists;

	// true when a child has not written this field yet and still reads the position's
	// copy. Grandchildren inherit through their parent's read, so checking children covers all readers.
	template<typename T, typename C>
	static bool isBorrowed(const CvTacticalPosition* pPos, SCoWField<T> C::* field)
	{
		const T* pLocal = &(pPos->*field).localData;
		for (size_t i = 0; i < pPos->childPositions.size(); i++)
		{
			const SCoWField<T>& childField = pPos->childPositions[i]->*field;
			if (!childField.dirty && childField.parentData == pLocal)
				return true;
		}
		return false;
	}

	// moves a field's buffer onto a spare list and empties the field, unless a child still reads it
	template<typename T, typename C>
	static void recycleUnlessBorrowed(CvTacticalPosition* pPos, SCoWField<T> C::* field, vector<T>& spares)
	{
		if (isBorrowed(pPos, field))
			return;

		SCoWField<T>& f = pPos->*field;
		if (f.localData.capacity() > 0)
		{
			spares.push_back(T());
			spares.back().swap(f.localData);
		}
		f.wipe();
	}

	// gives an empty buffer the last spare, whose old contents the next write assigns over
	template<typename T>
	static void adoptSpare(T& localData, vector<T>& spares)
	{
		if (localData.capacity() == 0 && !spares.empty())
		{
			localData.swap(spares.back());
			spares.pop_back();
		}
	}

private:
	vector<unsigned char> rootTactPlotSlots;

	//hide copy constructor and assignment operator
	CvTactPosStorage(const CvTactPosStorage& other);
	const CvTactPosStorage& operator=(const CvTactPosStorage& rhs);
	// The allocation spans all search limits. Reset before changing the usable size.
	const int iCapacity;
	// Reused by every neighborhood record of a search; reset clears the cache
	SNeighborhoodCache neighborhoodCache;
	// The position whose units are being scored, and its planned-board index
	const CvTacticalPosition* pHeldPosition;
	CvCombatPlacement heldPlacement;
};

class CvSupportPosStorage
{
public:
	CvSupportPosStorage(int iPreallocationSize) : iSize(iPreallocationSize), iCount(0), iTouched(0), aPositions(new CvSupportPosition[iPreallocationSize]) {}
	~CvSupportPosStorage() { delete[] aPositions; }
	void reset(bool bHard);
	int getSizeLimit() const { return iSize; }
	int getSize() const { return iCount; }
	CvSupportPosition* first() { return aPositions; }
	CvSupportPosition* peekNext() { return (iCount < iSize) ? aPositions + iCount : NULL; }
	int consumeOne() { return iCount++; }

protected:
	int iSize; //how many do we have
	int iCount; //how many are currently in use
	int iTouched; // Slots used or peeked since the last wipe.
	CvSupportPosition* aPositions; //preallocated block of N positions

private:
	//hide copy constructor and assignment operator
	CvSupportPosStorage(const CvSupportPosStorage& other);
	const CvSupportPosStorage& operator=(const CvSupportPosStorage& rhs);
};

class CvTactAssignmentStorage
{
public:
	CvTactAssignmentStorage(int iPreallocationSize) : iSize(iPreallocationSize), iCount(0), iTouched(0), aAssignments(new STacticalAssignment[iPreallocationSize]) {}
	~CvTactAssignmentStorage() { delete[] aAssignments; }
	void reset(bool bHard);
	int getSizeLimit() const { return iSize; }
	int getSize() const { return iCount; }
	STacticalAssignment* first() { return aAssignments; }
	STacticalAssignment* peekNext() { return (iCount < iSize) ? aAssignments + iCount : NULL; }
	int consumeOne() { return iCount++; }

protected:
	int iSize; //how many do we have
	int iCount; //how many are currently in use
	int iTouched; // Slots used or peeked since the last wipe.
	STacticalAssignment* aAssignments; //preallocated block of N assignments

private:
	//hide copy constructor and assignment operator
	CvTactAssignmentStorage(const CvTactAssignmentStorage& other);
	const CvTactAssignmentStorage& operator=(const CvTactAssignmentStorage& rhs);
};

// One trade route's next trade movement, for the turn-end trade step score
struct STradeStepRoute
{
	PlayerTypes eOwner; //the route's owner
	TeamTypes eTeam; //the team of the route's owner
	DomainTypes eDomain;
	int iTradeUnitID; //the owner's trade unit on the route
	vector<int> vCutPlots; //the plot index of each city whose capture cancels the route: its origin and destination, and for a sea route every city on its path
	vector<int> vStepPlots; //the plot index of each step the route's trade unit takes, in step order
	int iCurrentPlot; //the plot index where the trade unit stands until that movement
};

// The next steps of every route no corporation protects, filled by TacticalAIHelpers::UpdateTradeSteps. Each
// plot maps to (route slot, step slot) pairs, with only the first step of a route that lands on the plot. The trade unit's
// current plot has step slot -1. The steps do not
// depend on the searching player, so they are rebuilt only when the trade connections change (vSignature).
struct STradeSteps
{
	vector<STradeStepRoute> vRoutes;
	tr1::unordered_map<int, vector<pair<int, int> > > stepsByPlot;
	vector<int> vSignature; //the state of the trade connections the steps were built from

	// Drops every route, so the next update rebuilds
	void clear() { vRoutes.clear(); stepsByPlot.clear(); vSignature.clear(); }
};

namespace TacticalAIHelpers
{
	// Classify the primary defender using the enemies left on the planned plot.
	enum PlannedAttackTarget { TARGET_NONE, TARGET_CITY, TARGET_FIELD_UNIT, TARGET_UNIT_IN_CITY };
	PlannedAttackTarget GetPlannedAttackTarget(const CvUnit& attacker, const CvTacticalPlot& target);

	bool SortByExpectedTargetDamageDescending(const CvTacticalUnit& obj1, const CvTacticalUnit& obj2);

	ReachablePlots GetAllPlotsInReachThisTurn(const CvUnit* pUnit, const CvPlot* pStartPlot, int iFlags, int iMinMovesLeft=0, int iStartMoves=-1, const PlotIndexContainer& plotsToIgnoreForZOC=PlotIndexContainer(), bool bCreateIndex=true,
		const PlannedEnemyContainer* pPlannedEnemies=NULL); //enemies a tactical plan has moved
	vector<int> GetPlotsUnderRangedAttackFrom(const CvUnit* pUnit, const CvPlot* pBasePlot, bool bOnlyWithEnemy, bool bIgnoreVisibility);
	vector<int> GetPlotsUnderRangedAttackFrom(const CvUnit* pUnit, ReachablePlots& basePlots, bool bOnlyWithEnemy,  bool bIgnoreVisibility); //sorted, unique
	void UpdatePlotDistanceToTarget(PlayerTypes ePlayer, CvPlot* pTargetPlot, int iMaxSteps = INT_MAX);
	int GetPlotDistanceToTarget(int iPlotIndex, DomainTypes eRelevantDomain);

	bool PerformRangedOpportunityAttack(CvUnit* pUnit, bool bAllowMovement = false, int iSaveMovement = 0);
	bool PerformOpportunityAttack(CvUnit* pUnit, bool bAllowMovement = false);
	bool IsAttackNetPositive(CvUnit* pUnit, const CvPlot* pTarget, int iSelfDamage);
	int GetHitPointsBeforeEnemyTurn(const CvUnit* pUnit, const CvPlot* pPlot);
	pair<CvPlot*, int> FindSafestPlotInReach(const CvUnit* pUnit, bool bAllowEmbark, bool bConsiderPush = false);
	// Garrison helpers shared by the garrison passes, withdraw moves and the search's hold bonus
	bool CanEnemyCaptureCity(PlayerTypes ePlayer, const CvPlot* pCityPlot, const SUnitIDValueContainer& unitDamageDealt, const CvTacticalPosition* plan = NULL);
	bool IsCityFallingWithGarrison(const CvUnit* pUnit);
	bool IsHeldGarrison(const CvUnit* pUnit);
	int GetGarrisonStrengthScore(const CvUnit* pUnit, const CvCity* pCity);
	pair<CvPlot*, int> FindClosestSafePlotForHealing(CvUnit* pUnit, bool bConservative = true, bool bConsiderPush = false);
	bool IsGoodPlotForStaging(CvPlayer* pPlayer, CvPlot* pCandidate, DomainTypes eDomain);
	bool IsCloseToContestedBorder(CvPlayer* pPlayer, CvPlot* pPlot);

	std::vector<CvPlot*> GetPlotsForRangedAttack(const CvPlot* pTarget, const CvUnit* pUnit, int iRange, bool bCheckOccupied);
	// An optional neighborhood supplies the terms that depend on other units. The reported tile damage
	// is already included in the returned total.
	int GetSimulatedDamageFromAttackOnUnit(const CvUnit* pDefender, const CvUnit* pAttacker, const CvPlot* pDefenderPlot, const CvPlot* pAttackerPlot, int& iAttackerDamage, 
									bool bIgnoreUnitAdjacencyBoni=false, int iExtraSelfDamage=0, int iExtraDefenderDamage=0, bool bQuickAndDirty = false,
									const SCombatNeighborhood* pNeighborhood = NULL,
									int* piSupport = NULL, //receives the ranged support damage of a melee attack
									bool bVacatedTarget = false, //the defender plot is empty on the board being forecast
									int* piTileDamage = NULL); // receives the damage that applies to the whole target tile
	int GetSimulatedDamageFromAttackOnCity(const CvCity* pCity, const CvUnit* pAttacker, const CvPlot* pAttackerPlot, int& iAttackerDamage, int& iGarrisonDamage,
									bool bIgnoreUnitAdjacencyBoni=false, int iExtraSelfDamage=0, int iExtraCityDamage=0, int iExtraGarrisonDamage=0, bool bQuickAndDirty = false,
									bool bOverrideGarrison = false, const CvUnit* pGarrisonOverride = NULL, const SCombatNeighborhood* pNeighborhood = NULL);
	// The plot a melee attacker strikes the target from this turn: its own when adjacent, otherwise the last
	// plot of its path. NULL without such a path.
	const CvPlot* GetAttackOriginPlot(const CvUnit* pAttacker, const CvPlot* pTarget);
	// Whether a melee attack from pFrom is certain to make the defender fall back on the live board. iSupportShotDamage
	// is the support damage reported by GetSimulatedDamageFromAttackOnUnit; if certain, iTotalDamage becomes the damage still taken.
	bool ForecastLiveWithdrawal(const CvUnit* pAttacker, const CvPlot* pFrom, const CvUnit* pDefender, int iSupportShotDamage, int& iTotalDamage);
	// The neighborhood record of an attack in a search position, with our units at their planned plots and
	// units the plan has killed left out. pDefender is NULL for a city target. Support the attack's forecast counts
	// is marked in the record; iSelfDamage is the attacker's planned damage.
	void BuildCombatNeighborhood(const CvTacticalPosition& position, const CvUnit* pAttacker, const CvPlot* pAttackerPlot, const CvUnit* pDefender,
									const CvPlot* pTargetPlot, SCombatNeighborhood& neighborhood, int iSelfDamage = 0);
	bool KillLoneEnemyIfPossible(CvUnit* pOurUnit, CvUnit* pEnemyUnit);
	bool IsSuicideMeleeAttack(const CvUnit* pAttacker, CvPlot* pTarget);
	bool CanKillTarget(const CvUnit* pAttacker, CvPlot* pTarget);
	vector<pair<CvPlot*,bool>> GetTargetsInRange(const CvUnit* pUnit, bool bMustBeAbleToKill=false, bool bIncludeCivilians=true);
	pair<int, int> EstimateLocalUnitPower(const ReachablePlots& plotsToCheck, TeamTypes eTeamA, TeamTypes eTeamB, bool bMustBeVisibleToBoth);
	int CountAdditionallyVisiblePlots(CvUnit* pUnit, CvPlot* pTestPlot);
	bool IsPlayerCitadel(const CvPlot* pPlot, PlayerTypes ePlayer);
	int GetOtherPlayerImprovementDamage(const CvPlot* pPlot, PlayerTypes ePlayer, bool bCheckWar);
	int SentryScore(const CvPlot* pPlot, PlayerTypes ePlayer);

	bool FindAndExecuteBestUnitAssignments(PlayerTypes ePlayer, vector<CvUnit*>& vUnits, CvPlot* pTarget, eAggressionLevel eAggLvl, SearchIntent eSearchIntent);
	vector<STacticalAssignment> FindBestUnitAssignments(const vector<CvUnit*>& vUnits, CvPlot* pTarget, eAggressionLevel eAggLvl,
		set<int>& unuseableUnits, bool bTargetDistanceRelevant, bool bReturnToStartPositions = false, int iSaveMovement = 0,
		const STacticalFlavors& flavors = STacticalFlavors(), SearchIntent eSearchIntent = kSearchIntentUnknown,
		bool bPredictEscapes = false //keep planning after a certain withdrawal to a known plot
#if defined(MOD_IPC_CHANNEL)
		, vector<STacticalSearchCandidate>* pCandidates = NULL, int iMaxCandidates = 1 // Vox Deorum: optionally receives the ranked alternative plans
#endif
		);
	// Adds an intent's default points to a resolved vector, skipping slots the operation or zone
	// modifier sets; true when it changes RISK
	bool ApplyIntentFlavorDefaults(SearchIntent eSearchIntent, int (&aiFlavor)[STacticalFlavors::NUM_SLOTS],
		const short* pOperationModifier = NULL, const short* pZoneModifier = NULL);
	// Applies the civ, operation, and zone modifiers (any may be NULL) and the intent default,
	// which yields to operation and zone modifiers, to a general vector; true when a modifier or the intent
	// default changes RISK
	bool ApplyFlavorModifiers(int (&aiFlavor)[STacticalFlavors::NUM_SLOTS], const short* pCivModifier,
		const short* pOperationModifier, const short* pZoneModifier, SearchIntent eSearchIntent, bool bIntentDefaults);
	// The player's general tactical flavors: RISK mapped from VP flavors, the others neutral plus strategy rows,
	// or the custom flavors
	void GetGeneralTacticalFlavors(PlayerTypes ePlayer, STacticalFlavors& flavors);
	// One search's flavors: the general vector plus civ, operation, and zone modifiers and the intent default
	STacticalFlavors ResolveSearchFlavors(PlayerTypes ePlayer, const CvPlot* pTarget, SearchIntent eSearchIntent);
	// Sets the search's accepted losses and minimum HP from RISK or stock offense.
	void SetSearchRiskThresholds(PlayerTypes ePlayer, int iRisk, size_t nUnits);
	// Resets and prepares HOLD_CITY city-threat credit after the root's tactical plots are populated
	void SetSearchCityFlavorTerms(const CvTacticalPosition* pRoot, PlayerTypes ePlayer);
	// Sets the trade routes and gold flavor weight of the search's trade score, and the root's trade score
	void SetSearchTradeRoutes(CvTacticalPosition* pRoot, PlayerTypes ePlayer);
	// Refreshes the next trade steps the search's turn-end score reads when the trade connections changed
	void UpdateTradeSteps();
	// pnAssignmentsConsumed, when given, receives how many leading rows ran before the stream stopped (the operational loop)
	//pEscaped receives the attack of a confirmed withdrawal that stopped the stream
	bool ExecuteUnitAssignments(PlayerTypes ePlayer, const vector<STacticalAssignment>& vAssignments, size_t* pnAssignmentsConsumed = NULL, STacticalMovementGate* pGate = NULL,
		const STacticalAssignment** pEscaped = NULL
#if defined(MOD_IPC_CHANNEL)
		, STacticalExecutionReport* pReport = NULL // Vox Deorum: optional replay facts
#endif
		);
	// Prepares a free replan after a confirmed withdrawal. False if this defender already had one.
	bool ContinueAfterEscape(const STacticalAssignment* pEscape, std::set<std::pair<int, int> >& handledDefenders,
		std::vector<CvUnit*>& vUnits, int& iAttemptCount);
	// Vox Deorum: whether support placement can still make every move these rows' forecasts count. Optionally gives the
	// first row support may move before, and whether a restart after a withdrawal stops all support moves.
	bool CheckSupportTiming(const vector<STacticalAssignment>& rows, size_t* piAfterEscape = NULL, bool* pbStopped = NULL);
	bool AddSupportMoves(CvTacticalPosition& positionAfterCombatMoves, const vector<const CvUnit*>& ourUnits, bool bEarlyExit = false);
}

extern const char* tacticalMoveNames[];
extern const char* postureNames[];
extern const char* assignmentTypeNames[];

#endif //CIV5_TACTICAL_AI_H
