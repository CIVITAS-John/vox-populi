/*	-------------------------------------------------------------------------------------------------------
	© 1991-2012 Take-Two Interactive Software and its subsidiaries.  Developed by Firaxis Games.  
	Sid Meier's Civilization V, Civ, Civilization, 2K Games, Firaxis Games, Take-Two Interactive Software 
	and their respective logos are all trademarks of Take-Two interactive Software, Inc.  
	All other marks and trademarks are the property of their respective owners.  
	All rights reserved. 
	------------------------------------------------------------------------------------------------------- */
#pragma once

#ifndef CIV5_POLICYAI_H
#define CIV5_POLICYAI_H

//++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//  CLASS:      CvPolicyAI
//!  \brief		Handles policy AI decisions for one player
//
//!  Key Attributes:
//!  - Object created by CvPlayerPolicies (so one per player)
//!  - Design described in Doc\Tech\GameCoreDLL\PolicyAI.doc
//++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
class CvPolicyAI
{
public:
	CvPolicyAI(CvPlayerPolicies* currentPolicies);
	~CvPolicyAI(void);

	// Initialization
	void Reset();

	// Serialization routines
	template<typename PolicyAI, typename Visitor>
	static void Serialize(PolicyAI& policyAI, Visitor& visitor);
	void Read(FDataStream& kStream);
	void Write(FDataStream& kStream) const;

	// Establish weights for one flavor
	void AddFlavorWeights(FlavorTypes eFlavor, int iWeight, int iPropagationPercent);

	// Choose a player's next policy purchase
	int ChooseNextPolicy(CvPlayer* pPlayer, bool bIgnoreCost = false, bool bFirstTenetOnly = false); // Vox Deorum: Skip the normal queue on retry.
	bool CanContinuePolicyBranch(PolicyBranchTypes ePolicyBranch);

	// Ideology
	void DoChooseIdeology(CvPlayer* pPlayer);
	void DoConsiderIdeologySwitch(CvPlayer* pPlayer);
	int GetBranchBuildingHappiness(CvPlayer* pPlayer, PolicyBranchTypes eBranch);
	int GetNumHappinessPolicies(CvPlayer* pPlayer, PolicyBranchTypes eBranch);

	int WeighBranch(CvPlayer* pPlayer, PolicyBranchTypes eBranch);
	int WeighPolicy(CvPlayer* pPlayer, PolicyTypes ePolicy);

	// Vox Deorum: Collect the same eligible policies and branches with optional AI scoring.
	void UpdateAdoptablePolicies(CvPlayer* pPlayer, bool bIgnoreCost, bool bRank);
	// Vox Deorum: Read the candidates from the most recent collection or decision.
	const CvWeightedVector<int>& GetAdoptablePolicies() const { return m_AdoptablePolicies; }

	// Vox Deorum: Force next policy selection
	void SetNextPolicy(int iPolicy) { m_iNextPolicy = iPolicy; }
	int GetNextPolicy() const { return m_iNextPolicy; }
	bool HasUsableNextPolicy(CvPlayer* pPlayer); // Vox Deorum: Check whether the queued pick can be used now.
	void SetFirstTenet(int iPolicy) { m_iFirstTenet = iPolicy; } // Vox Deorum: Store the first tenet's policy ID, or NO_POLICY to clear it.
	int GetFirstTenet() const { return m_iFirstTenet; } // Vox Deorum: Read the saved first-tenet pick.
	void GetPossibleFirstTenets(CvPlayer* pPlayer, std::vector<PolicyTypes>& vTenets) const; // Vox Deorum: List level 1 tenets for the player's ideology choice.
	bool ValidateFirstTenet(CvPlayer* pPlayer); // Vox Deorum: Check the saved pick before ideology adoption and clear it if stale.

private:
	bool CanChooseQueuedPolicy(int iPolicy); // Vox Deorum: Validate the encoded policy or branch ID.
	bool ShouldKeepPolicyForLater(CvPlayer* pPlayer) const; // Vox Deorum: Preserve a pick that does not fit a free tenet.
	bool IsFirstTenetInIdeology(PolicyBranchTypes eIdeology) const; // Vox Deorum: Check whether the stored pick belongs to the adopted ideology.
	bool CanSpendFirstTenet() const; // Vox Deorum: Check whether the stored pick can be bought now.
	void AdoptIdeology(CvPlayer* pPlayer, PolicyBranchTypes eBranch); // Vox Deorum: Adopt an ideology and run the normal adoption effects.

	// Internal methods
	void WeightPrereqs(const vector<int>& vTempWeights, int iPropagationPercent);
	void PropagateWeights(int iPolicy, int iWeight, int iPropagationPercent, int iPropagationLevel);
	Firaxis::Array<int, NUM_YIELD_TYPES> WeightPolicyAttributes(CvPlayer* pPlayer, PolicyTypes ePolicy);
	bool IsBranchEffectiveInGame(PolicyBranchTypes eBranch);

	// Logging functions
	void LogPolicyAttributeYields(CvPlayer* pPlayer, PolicyTypes ePolicy, Firaxis::Array<int, NUM_YIELD_TYPES> yields);
	void LogPossiblePolicies();
	void LogPolicyChoice(PolicyTypes ePolicy);
	void LogBranchChoice(PolicyBranchTypes eBranch);
	void LogIdeologyChoice(CvString &decisionState, int iWeightFreedom, int iWeightAutocracy, int iWeightOrder);
	CvString GetLogFileName(CvString& playerName) const;

	// Private data
	CvPlayerPolicies* m_pCurrentPolicies;
	CvWeightedVector<int> m_PolicyAIWeights;

	// First NUM_POLICY_BRANCH_TYPE entries are branches; policies start after that
	CvWeightedVector<int> m_AdoptablePolicies;

	// Locally cached GlobalAIDefines
	int m_iPolicyWeightPropagationLevels;
	int m_iPolicyWeightPercentDropNewBranch;

	// Vox Deorum: Forced next policy selection
	int m_iNextPolicy;
	// Vox Deorum: Policy ID of the queued first tenet, or NO_POLICY
	int m_iFirstTenet;
};
FDataStream& operator<<(FDataStream&, const CvPolicyAI&);
FDataStream& operator>>(FDataStream&, CvPolicyAI&);

// the policy choice's unit sanity values once per decision (64-bit build, VP64_SPEED_POLICY); without the define its two
// macros expand to the original code
#include "VP64SpeedPolicy.h"

#endif //CIV5_POLICYAI_H
