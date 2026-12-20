#pragma once

namespace NetMessageExt
{
	// Used in CvDllNetMessageHandler response functions to detect and translate message to the correct Response function instead of executing the normal handling code
	// All return true if the message was detected and the calling function should return immediately if that is the case.
	namespace Process
	{
		bool ResponseMoveGreatWorks(PlayerTypes ePlayer, int iArg1, int iArg2, int iArg3, int iArg4, int iArg5, int iArg6);
	}

	// Used to send messages by encoding values so that they can safely be transmitted via DLL calls that were designed for a different purpose
	namespace Send
	{
		void DoEventChoice(PlayerTypes ePlayer, EventChoiceTypes eEventChoice, EventTypes eEvent);
		void DoCityEventChoice(PlayerTypes ePlayer, int iCityID, CityEventChoiceTypes eEventChoice, CityEventTypes eCityEvent, int iSpyID, PlayerTypes eSpyOwner);
		void DoMinorBullyAnnex(PlayerTypes ePlayer, PlayerTypes eMinor);
		void DoQuestInfluenceDisabled(PlayerTypes ePlayer, PlayerTypes eMinor, bool bValue);
		void SetDisableAutomaticFaithPurchase(PlayerTypes ePlayer, bool bValue);
		void DoApplyVassalTax(TeamTypes eMaster, PlayerTypes eVassal, int iPercent);
		void DoLiberateVassal(TeamTypes eMaster, TeamTypes eVassal);
		void DoClearDealRenewalID(PlayerTypes ePlayer1, PlayerTypes ePlayer2);
		void SetWorkerPlan(PlayerTypes ePlayer, int iX, int iY, ImprovementTypes eImprovement, int iPriority, bool bLock);
		void ClearWorkerPlans(PlayerTypes ePlayer);
		void RefreshWorkerPlans(PlayerTypes ePlayer);
		void SetPlannedRouteState(PlayerTypes ePlayer, int iX, int iY, RoutePlanTypes eRoutePlan); // iX = -1 for all plots
		void SetWorkerPlanSetting(PlayerTypes ePlayer, WorkerPlanSettingTypes eSetting, bool bValue);
		void AssignToSquad(PlayerTypes ePlayer, int iUnitID, int iSquadNumber); // iSquadNumber = -1 to remove
		void SetSquadEndMovementType(PlayerTypes ePlayer, int iUnitID, int iEndMovementType);
		void DoSquadMovement(PlayerTypes ePlayer, int iSquadNumber, int iX, int iY, bool bEscort, int iEndMovementType);
		void LinkUnits(PlayerTypes ePlayer, int iUnitID);
		void UnlinkUnits(PlayerTypes ePlayer, int iUnitID);
		void DoGroupMovement(PlayerTypes ePlayer, int iUnitID, int iX, int iY);
		void MoveLinkedLeader(PlayerTypes ePlayer, int iUnitID, int iX, int iY);
		//void RefreshTradeRouteCache(PlayerTypes ePlayer);
	}

	// Used to respond to sent messages in the normal fashion
	namespace Response
	{
		void DoEventChoice(PlayerTypes ePlayer, EventChoiceTypes eEventChoice, EventTypes eEvent);
		void DoCityEventChoice(PlayerTypes ePlayer, int iCityID, CityEventChoiceTypes eEventChoice, CityEventTypes eCityEvent, int iSpyID, PlayerTypes eSpyOwner);
		void DoMinorBullyAnnex(PlayerTypes ePlayer, PlayerTypes eMinor);
		void DoQuestInfluenceDisabled(PlayerTypes ePlayer, PlayerTypes eMinor, bool bValue);
		void SetDisableAutomaticFaithPurchase(PlayerTypes ePlayer, bool bValue);
		void DoApplyVassalTax(TeamTypes eMaster, PlayerTypes eVassal, int iPercent);
		void DoLiberateVassal(TeamTypes eMaster, TeamTypes eVassal);
		void DoClearDealRenewalID(PlayerTypes ePlayer1, PlayerTypes ePlayer2);
		void SetWorkerPlan(PlayerTypes ePlayer, int iX, int iY, ImprovementTypes eImprovement, int iPriority, bool bLock);
		void ClearWorkerPlans(PlayerTypes ePlayer);
		void RefreshWorkerPlans(PlayerTypes ePlayer);
		void SetPlannedRouteState(PlayerTypes ePlayer, int iX, int iY, RoutePlanTypes eRoutePlan);
		void SetWorkerPlanSetting(PlayerTypes ePlayer, int iSetting, bool bValue);
		void AssignToSquad(PlayerTypes ePlayer, int iUnitID, int iSquadNumber);
		void SetSquadEndMovementType(PlayerTypes ePlayer, int iUnitID, int iEndMovementType);
		void DoSquadMovement(PlayerTypes ePlayer, int iSquadNumber, int iX, int iY, bool bEscort, int iEndMovementType);
		void LinkUnits(PlayerTypes ePlayer, int iUnitID);
		void UnlinkUnits(PlayerTypes ePlayer, int iUnitID);
		void DoGroupMovement(PlayerTypes ePlayer, int iUnitID, int iX, int iY);
		void MoveLinkedLeader(PlayerTypes ePlayer, int iUnitID, int iX, int iY);
		//void RefreshTradeRouteCache(PlayerTypes ePlayer);
	}
}

