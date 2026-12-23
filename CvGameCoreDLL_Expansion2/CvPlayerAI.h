/*	-------------------------------------------------------------------------------------------------------
	© 1991-2012 Take-Two Interactive Software and its subsidiaries.  Developed by Firaxis Games.  
	Sid Meier's Civilization V, Civ, Civilization, 2K Games, Firaxis Games, Take-Two Interactive Software 
	and their respective logos are all trademarks of Take-Two interactive Software, Inc.  
	All other marks and trademarks are the property of their respective owners.  
	All rights reserved. 
	------------------------------------------------------------------------------------------------------- */
#pragma once

// playerAI.h

#ifndef CIV5_PLAYER_AI_H
#define CIV5_PLAYER_AI_H

#include "CvPlayer.h"
#include "CvPlot.h"

class CvEventTriggerInfo;

class CvPlayerAI : public CvPlayer
{
public:
	CvPlayerAI();
	virtual ~CvPlayerAI();

	static CvPlayerAI& getPlayer(PlayerTypes ePlayer);
	static bool IsValid(PlayerTypes ePlayer)
	{
		return ((int)ePlayer >= 0 && (int)ePlayer < MAX_PLAYERS);
	}

	static void initStatics();
	static void freeStatics();

	void AI_init();
	void AI_uninit();
	void AI_reset();

	void AI_doTurnPre();
	void AI_doTurnPost();
	void AI_doTurnUnitsPre();
	void AI_doTurnUnitsPost();
	void AI_repairGarrisonLinks();

	void AI_unitUpdate(bool bUpdateHomelandAI);
	void AI_conquerCity(CvCity* pCity, bool bGift, bool bAllowSphereRemoval);

	void AI_chooseFreeGreatPerson();
	void AI_chooseFreeTech();
	void AI_chooseResearch();

	void AI_ChoosePolicy();

	void SetVoxStrategist(bool bActive); // Vox Deorum: Set or clear the strategist mark.
	bool IsVoxStrategist() const; // Vox Deorum: Check the mark against the live connection.

	// Vox Deorum: Independent waits for choices that would otherwise go to the game AI.
	enum StrategistChoice
	{
		STRATEGIST_RESEARCH,
		STRATEGIST_POLICY,
		STRATEGIST_IDEOLOGY,
		NUM_STRATEGIST_CHOICES
	};
	bool ShouldWaitForStrategist(StrategistChoice eChoice); // Vox Deorum: Apply the one-turn rule to an empty or unusable queue. Records the wait, so evaluate it last.
	bool ShouldWaitForStrategistIdeology(); // Vox Deorum: Respect the first-tenet wait and the player's own pause.
	void RetryDeferredIdeology(); // Vox Deorum: Retry a paused ideology once before ending this turn.
	bool IsStrategistWaiting(StrategistChoice eChoice) const; // Vox Deorum: Report an unresolved wait from this turn or the last.
	void OnStrategistPolicyPicked(bool bSpentFreeTenet); // Vox Deorum: Finish the policy wait and consume the first-tenet exception when spent.
	void OnStrategistIdeologyPicked(bool bGrantsFreeTenet); // Vox Deorum: Finish the ideology wait and allow one fallback tenet.
	bool HasIdeologyFallbackTenet() const { return m_bIdeologyFallbackTenet; } // Vox Deorum: Check whether the first fallback tenet is still unspent.

	void AI_considerAnnex();
	void AI_considerRaze();
	int AI_computeHappinessFromRazing(CvCity* pCity, int iCurrentHappy, int iCurrentUnhappy);

	virtual void AI_launch(VictoryTypes eVictory);

	void ProcessGreatPeople(void);
	GreatPeopleDirectiveTypes GetDirectiveWriter(CvUnit* pGreatWriter);
	GreatPeopleDirectiveTypes GetDirectiveArtist(CvUnit* pGreatArtist);
	GreatPeopleDirectiveTypes GetDirectiveMusician(CvUnit* pGreatMusician);
	GreatPeopleDirectiveTypes GetDirectiveEngineer(CvUnit* pGreatEngineer);
	GreatPeopleDirectiveTypes GetDirectiveMerchant(CvUnit* pGreatMerchant);
	GreatPeopleDirectiveTypes GetDirectiveScientist(CvUnit* pGreatScientist);
	GreatPeopleDirectiveTypes GetDirectiveGeneral(CvUnit* pGreatGeneral);
	GreatPeopleDirectiveTypes GetDirectiveProphet(CvUnit* pUnit);
	GreatPeopleDirectiveTypes GetDirectiveAdmiral(CvUnit* pGreatAdmiral);
	GreatPeopleDirectiveTypes GetDirectiveDiplomat(CvUnit* pGreatDiplomat);

	bool GreatMerchantWantsCash(PlayerTypes eTargetPlayer = NO_PLAYER);
	CvPlot* FindBestMerchantTargetPlotForCash(CvUnit* pMerchant);
	CvPlot* FindBestMerchantTargetPlotForPuppet(CvUnit* pMerchant);

	//spaceship planning and Citizen Earth Protocol
	const vector<CvCity*> GetBestCitiesForSpaceshipParts();
	CvCity* GetBestCityForUtopiaProject();
	void AI_doSpaceshipAndUtopiaProduction();

	//For Great Diplomats
	CvPlot* FindBestDiplomatTargetPlot(CvUnit* pUnit);
	//And for messengers
	CvPlot* FindBestMessengerTargetPlot(CvUnit* pUnit, const vector<int>& vIgnoreCityStates);
	int ScoreCityForMessenger(CvCity* pCity, CvUnit* pUnit);
	CvPlot* ChooseMessengerTargetPlot(CvUnit* pUnit, vector<int>* pvIgnoreCities = NULL);

	priority_queue<SPlotWithScore> GetBestCultureBombPlots(const UnitTypes eUnit, const vector<CvPlot*>& vPlotsToAvoid, bool bCheckDanger);
	const vector<CvPlot*>& GetTopCitadelPlotsCached();
	bool IsNicePlotForCitadel(const CvPlot* pPlot);
	CvPlot* FindBestCultureBombPlot(CvUnit* pUnit, const vector<CvPlot*>& vPlotsToAvoid);
	CvPlot* FindBestMusicianTargetPlot(CvUnit* pMusician, PlayerTypes& eTargetPlayer);

	// this are used by a city AI to signal that it is committing to build a unit for one of my operations
	virtual OperationSlot PeekAtNextUnitToBuildForOperationSlot(CvCity* pCity, bool& bCitySameAsMuster);
	virtual void CityCommitToBuildUnitForOperationSlot(OperationSlot thisSlot);
	virtual void CityUncommitToBuildUnitForOperationSlot(OperationSlot thisSlot);
	virtual void CityFinishedBuildingUnitForOperationSlot(OperationSlot thisSlot, CvUnit* pThisUnit);
	virtual int GetNumUnitsNeededToBeBuilt();

	void AI_DoEventChoice(EventTypes eChosenEvent);

	// for serialization
	template<typename PlayerAI, typename Visitor>
	static void Serialize(PlayerAI& playerAI, Visitor& visitor);
	virtual void Read(FDataStream& kStream);
	virtual void Write(FDataStream& kStream) const;

protected:
	void AI_doResearch();
	void ChoosePolicies(bool bIdeologyOnly); // Vox Deorum: Share the guarded adoption path with the turn-end retry.

	//cache these
	vector<CvPlot*> m_vCurrentCitadelTargets;
	int m_iCurrentCitadelTargetsTurn;

	// Re-entrancy guard for AI_ChoosePolicy(). Adopting a policy can grant instant yields which loop back
	// into the policy chooser (culture directly, or science -> tech -> culture) while the adoption is still
	// only half applied. Not serialized.
	bool m_bInPolicyChoice;
	bool m_bPolicyChoicePending;

	// Vox Deorum: Connection counter for the strategist mark, or zero when cleared. Not saved.
	long m_lVoxStrategistConnection;

	// Vox Deorum: Neither the wait turns nor the first-tenet exception is saved.
	int m_aiStrategistWaitTurns[NUM_STRATEGIST_CHOICES];
	bool m_bIdeologyFallbackTenet;
	bool m_bIdeologyDeferred; // Vox Deorum: Transient, set only by a player pause.
};

// helper for accessing static functions
#define GET_PLAYER CvPlayerAI::getPlayer

#endif
