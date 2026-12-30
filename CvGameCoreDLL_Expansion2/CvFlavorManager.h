/*	-------------------------------------------------------------------------------------------------------
	© 1991-2012 Take-Two Interactive Software and its subsidiaries.  Developed by Firaxis Games.  
	Sid Meier's Civilization V, Civ, Civilization, 2K Games, Firaxis Games, Take-Two Interactive Software 
	and their respective logos are all trademarks of Take-Two interactive Software, Inc.  
	All other marks and trademarks are the property of their respective owners.  
	All rights reserved. 
	------------------------------------------------------------------------------------------------------- */
#pragma once

#ifndef CIV5_FLAVOR_MANAGER_H
#define CIV5_FLAVOR_MANAGER_H

#include "CvEnumMap.h"

//++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//  CLASS:      CvFlavorRecipient
//!  \brief		Based class - all classes that are going to receive flavor updates derive from this
//
//!  Key Attributes:
//!  - All classes derived from this must implement the FlavorUpdate() method
//!  - Stores the local version of the flavors; all deriving classes should call StoreLatestFlavors()
//!    at the start of FlavorUpdate()
//++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
class CvFlavorRecipient
{
public:
	CvFlavorRecipient();
	virtual ~CvFlavorRecipient();
	virtual void Init();
	virtual void Uninit();

	bool IsCity() const;

	void SetFlavors(const CvEnumMap<FlavorTypes, int>& piUpdatedFlavorValues, const char* reason);
	void ChangeFlavors(const CvEnumMap<FlavorTypes, int>& piDeltaFlavorValues, const char* reason, bool effectstart);

	int GetLatestFlavorValue(FlavorTypes eFlavor, bool bAllowNegative = false);

protected:

	virtual void FlavorUpdate() = 0;
	virtual void LogFlavorChange(FlavorTypes eFlavor, int change, const char* reason, bool start) = 0;

	bool m_bIsCity;
	//a simple vector<int> does the job as well and is easier to debug. but the change would break savegames.
	CvEnumMap<FlavorTypes, int> m_piLatestFlavorValues;
};

//++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//  CLASS:      CvFlavorManager
//!  \brief		Handles AI requests for updates to a player's flavor settings
//
//!  Key Attributes:
//!  - One flavor manager per player
//!  - Primary input is default flavor data from Leaderheads XML file
//!  - Secondary input is request for flavor updates based on strategic concerns
//!  - Creates commands to flavor-based AI decision subsystems to recalibrate based
//!    on new flavor data
//++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
class CvFlavorManager
{
public:
	CvFlavorManager(void);
	~CvFlavorManager(void);

	// Setup stuff
	void Init(CvPlayer* pPlayer);
	void Uninit();
	void Reset();
	template<typename FlavorManager, typename Visitor>
	static void Serialize(FlavorManager& flavorManager, Visitor& visitor);

	// Flavor arrays have no length in the save. Version 0 saves lack the five tactical flavors, which load as 0.
	template<typename Visitor, typename FlavorMap>
	static void SerializeFlavors(Visitor& visitor, FlavorMap& values)
	{
		if (visitor.isSaving() || GC.getSaveVersion() >= CvGlobals::SAVE_VERSION_AI_OVERRIDES)
		{
			visitor(values);
			return;
		}

		for (int i = 0; i < GC.getNumFlavorTypes(); i++)
		{
			const CvString& type = GC.getFlavorTypes((FlavorTypes)i);
			if (type == "FLAVOR_RISK" || type == "FLAVOR_OCCUPATION" || type == "FLAVOR_ATTRITION" ||
				type == "FLAVOR_HOLD_CITY" || type == "FLAVOR_HOLD_GROUND")
				visitor.loadAssign(values[i], 0);
			else
				visitor(values[i]);
		}
	}

	void Read(FDataStream& kStream);
	void Write(FDataStream& kStream) const;

	// Routines to add/remove a target object to receive flavor updates
	void AddFlavorRecipient(CvFlavorRecipient* pTargetObject, bool bPropegateFlavorValues = true);
	void RemoveFlavorRecipient(CvFlavorRecipient* pTargetObject);

	void ChangeLeader(LeaderHeadTypes eOldLeader, LeaderHeadTypes eNewLeader);

	// External routines used to set flavors - each call broadcasts a flavor update to all recipients
	void ChangeActivePersonalityFlavors(const CvEnumMap<FlavorTypes, int>& piDeltaFlavorValues, const char* reason, bool effectstart);
	void ChangeCityFlavors(const CvEnumMap<FlavorTypes, int>& piDeltaFlavorValues, const char* reason, bool effectstart);
	void ResetToBasePersonality();
	void AdjustWeightsForMap();

	// External routines to retrieve Default Personality flavor values
	int GetPersonalityIndividualFlavor(FlavorTypes eType);
	CvEnumMap<FlavorTypes, int>& GetAllPersonalityFlavors();
	int GetPersonalityFlavorForDiplomacy(FlavorTypes eType);

	// Active flavors include strategy and custom adjustments to the base personality.
	int GetActiveFlavor(FlavorTypes eType) const { return m_piActiveFlavor[eType]; }
	int GetBasePersonalityFlavor(FlavorTypes eType) const { return m_piPersonalityFlavor[eType]; }
	bool HasCustomFlavors() const { return m_bHasCustomFlavors; }
	int GetCustomFlavor(FlavorTypes eType) const { return m_CustomFlavors[eType]; }

	// Convert between the 0..100 custom scale and the signed deltas used by strategies.
	static int FlavorToGameScale(int iValue);
	static int FlavorFromGameScale(int iGame);
	static int ShiftFlavor(int iValue, int iGameDelta);

private:

	void RandomizeWeights();
	void BroadcastFlavorsToCities(const CvEnumMap<FlavorTypes, int>& piDeltaFlavorValues, const char* reason, bool effectstart);
	void BroadcastFlavorsToNonCities(const CvEnumMap<FlavorTypes, int>& piDeltaFlavorValues, const char* reason, bool effectstart);
	void BroadcastBaseFlavors();

	void LogActivePersonalityChange(FlavorTypes eFlavor, int change, const char* reason, bool start);

	CvEnumMap<FlavorTypes, int> m_piPersonalityFlavor;
	CvEnumMap<FlavorTypes, int> m_piActiveFlavor;
	CvEnumMap<FlavorTypes, int> m_CustomFlavors;
	int m_iCustomFlavorSetTurn;
	bool m_bHasCustomFlavors;
	CvPlayer* m_pPlayer;
	typedef vector<CvFlavorRecipient*> Flavor_List;
	Flavor_List m_FlavorTargetList;
};

FDataStream& operator>>(FDataStream&, CvFlavorManager&);
FDataStream& operator<<(FDataStream&, const CvFlavorManager&);

#endif // CIV5_FLAVOR_MANAGER_H