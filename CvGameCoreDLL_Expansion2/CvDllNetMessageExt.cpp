#include "CvGameCoreDLLPCH.h"
#include "CvDllNetMessageExt.h"
#include "CvDiplomacyAI.h"

namespace NetMessageExt
{
	namespace
	{
		// Validation helpers - network messages can contain invalid data
		bool IsPlayerInvalid(PlayerTypes ePlayer)
		{
			return ePlayer < 0 || ePlayer >= MAX_PLAYERS;
		}

		bool IsTeamInvalid(TeamTypes eTeam)
		{
			return eTeam < 0 || eTeam >= MAX_CIV_TEAMS;
		}

		// The unit a linked movement message names. NULL if it is not a living unit of the sending human player (it may be gone by now), or if no linked movement is in this game
		CvUnit* GetUnitToLink(PlayerTypes ePlayer, int iUnitID)
		{
			if ((!MOD_LINKED_MOVEMENT && !MOD_SQUADS) || IsPlayerInvalid(ePlayer) || !GET_PLAYER(ePlayer).isAlive())
				return NULL;

			CvUnit* pUnit = GET_PLAYER(ePlayer).getUnit(iUnitID);
			return (pUnit && !pUnit->isDelayedDeath() && pUnit->isHuman(ISHUMAN_AI_UNITS)) ? pUnit : NULL;
		}
	}

	namespace Process
	{
		bool ResponseMoveGreatWorks(PlayerTypes ePlayer, int iArg1, int iArg2, int iArg3, int iArg4, int iArg5, int iArg6) {
			if (iArg6 < 999)
				return false;

			// Note: Caller (CvDllNetMessageHandler::ResponseMoveGreatWorks) already checks
			// isFinalInitialized() before calling us. Individual Response functions also
			// validate their inputs for defense in depth.

			switch (iArg6)
			{
				case 999:				
				{
					PlayerTypes eActualPlayer = ePlayer;
					EventTypes ePlayerEvent = static_cast<EventTypes>(iArg1);
					EventChoiceTypes eEventChoice = static_cast<EventChoiceTypes>(iArg3);
					Response::DoEventChoice(eActualPlayer, eEventChoice, ePlayerEvent);					
					break;
				}
				case 1000:
				{
					PlayerTypes eActualPlayer = ePlayer;
					CityEventTypes eCityEvent = static_cast<CityEventTypes>(iArg1);
					int iCityID = iArg2;
					CityEventChoiceTypes eEventChoice = static_cast<CityEventChoiceTypes>(iArg3);
					int iSpyID = iArg4;
					PlayerTypes eSpyOwner = static_cast<PlayerTypes>(iArg5);
					Response::DoCityEventChoice(eActualPlayer, iCityID, eEventChoice, eCityEvent, iSpyID, eSpyOwner);
					break;
				}
				case 1001:
				{
					PlayerTypes eActualPlayer = ePlayer;
					PlayerTypes eMinor = static_cast<PlayerTypes>(iArg1);
					Response::DoMinorBullyAnnex(eActualPlayer, eMinor);
					break;
				}
				case 1002:
				{
					PlayerTypes eActualPlayer = ePlayer;
					PlayerTypes eMinor = static_cast<PlayerTypes>(iArg1);
					bool booleanFromInt = false;
					booleanFromInt = iArg2 == 1;
					Response::DoQuestInfluenceDisabled(eActualPlayer, eMinor, booleanFromInt);
					break;
				}
				case 1003:
				{
					PlayerTypes eActualPlayer = ePlayer;
					bool bValue = iArg1 == 1;
					Response::SetDisableAutomaticFaithPurchase(eActualPlayer, bValue);
					break;
				}
				case 1004:
				{
					TeamTypes eMaster = static_cast<TeamTypes>(iArg1);
					PlayerTypes eVassal = static_cast<PlayerTypes>(iArg2);
					int iPercent = iArg3;
					Response::DoApplyVassalTax(eMaster, eVassal, iPercent);
					break;
				}
				case 1005:
				{
					TeamTypes eMaster = static_cast<TeamTypes>(iArg1);
					TeamTypes eVassal = static_cast<TeamTypes>(iArg2);
					Response::DoLiberateVassal(eMaster, eVassal);
					break;
				}
				case 1006:
				{
					PlayerTypes ePlayer1 = static_cast<PlayerTypes>(iArg1);
					PlayerTypes ePlayer2 = static_cast<PlayerTypes>(iArg2);
					Response::DoClearDealRenewalID(ePlayer1, ePlayer2);
					break;
				}
				case 1007:
				{
					Response::SetWorkerPlan(ePlayer, iArg1, iArg2, static_cast<ImprovementTypes>(iArg3), iArg4, iArg5 == 1);
					break;
				}
				case 1008:
				{
					Response::ClearWorkerPlans(ePlayer);
					break;
				}
				case 1009:
				{
					Response::RefreshWorkerPlans(ePlayer);
					break;
				}
				case 1010:
				{
					Response::SetPlannedRouteState(ePlayer, iArg1, iArg2, static_cast<RoutePlanTypes>(iArg3));
					break;
				}
				case 1011:
				{
					Response::SetWorkerPlanSetting(ePlayer, iArg1, iArg2 == 1);
					break;
				}
				case 1012:
				{
					Response::AssignToSquad(ePlayer, iArg2, iArg1);
					break;
				}
				case 1013:
				{
					Response::SetSquadEndMovementType(ePlayer, iArg2, iArg1);
					break;
				}
				case 1014:
				{
					Response::DoSquadMovement(ePlayer, iArg1, iArg2, iArg3, iArg4 == 1, iArg5);
					break;
				}
				case 1015:
				{
					Response::LinkUnits(ePlayer, iArg1);
					break;
				}
				case 1016:
				{
					Response::UnlinkUnits(ePlayer, iArg1);
					break;
				}
				case 1017:
				{
					Response::DoGroupMovement(ePlayer, iArg1, iArg2, iArg3);
					break;
				}
				case 1018:
				{
					Response::MoveLinkedLeader(ePlayer, iArg1, iArg2, iArg3);
					break;
				}
			}
			return true;
		}
	}
	

	namespace Send
	{
		void DoEventChoice(PlayerTypes ePlayer, EventChoiceTypes eEventChoice, EventTypes eEvent)
		{	
			gDLL->sendMoveGreatWorks(ePlayer, static_cast<int>(eEvent), -1, static_cast<int>(eEventChoice), -1, -1, 999);
		}
		void DoCityEventChoice(PlayerTypes ePlayer, int iCityID, CityEventChoiceTypes eEventChoice, CityEventTypes eCityEvent, int iSpyID, PlayerTypes eSpyOwner)
		{			
			gDLL->sendMoveGreatWorks(ePlayer, static_cast<int>(eCityEvent), iCityID, static_cast<int>(eEventChoice), iSpyID, eSpyOwner, 1000);
		}
		void DoMinorBullyAnnex(PlayerTypes ePlayer, PlayerTypes eMinor)
		{	
			gDLL->sendMoveGreatWorks(ePlayer, eMinor, -1, -1, -1, -1, 1001);
		}
		void DoQuestInfluenceDisabled(PlayerTypes ePlayer, PlayerTypes eMinor, bool bValue)
		{
			int booleanToInt = 0;
			if (bValue) {
				booleanToInt = 1;
			} else {
				booleanToInt = 0;
			}
			gDLL->sendMoveGreatWorks(ePlayer, eMinor, booleanToInt, -1, -1, -1, 1002);
		}
		void SetDisableAutomaticFaithPurchase(PlayerTypes ePlayer, bool bValue)
		{
			int booleanToInt = bValue ? 1 : 0;
			gDLL->sendMoveGreatWorks(ePlayer, booleanToInt, -1, -1, -1, -1, 1003);
		}
		void DoApplyVassalTax(TeamTypes eMaster, PlayerTypes eVassal, int iPercent)
		{
			PlayerTypes eMasterPlayer = GET_TEAM(eMaster).getLeaderID();
			gDLL->sendMoveGreatWorks(eMasterPlayer, static_cast<int>(eMaster), static_cast<int>(eVassal), iPercent, -1, -1, 1004);
		}
		void DoLiberateVassal(TeamTypes eMaster, TeamTypes eVassal)
		{
			PlayerTypes eMasterPlayer = GET_TEAM(eMaster).getLeaderID();
			gDLL->sendMoveGreatWorks(eMasterPlayer, static_cast<int>(eMaster), static_cast<int>(eVassal), -1, -1, -1, 1005);
		}
		void DoClearDealRenewalID(PlayerTypes ePlayer1, PlayerTypes ePlayer2)
		{
			gDLL->sendMoveGreatWorks(ePlayer1, static_cast<int>(ePlayer1), static_cast<int>(ePlayer2), -1, -1, -1, 1006);
		}
		void SetWorkerPlan(PlayerTypes ePlayer, int iX, int iY, ImprovementTypes eImprovement, int iPriority, bool bLock)
		{
			gDLL->sendMoveGreatWorks(ePlayer, iX, iY, static_cast<int>(eImprovement), iPriority, bLock ? 1 : 0, 1007);
		}
		void ClearWorkerPlans(PlayerTypes ePlayer)
		{
			gDLL->sendMoveGreatWorks(ePlayer, -1, -1, -1, -1, -1, 1008);
		}
		void RefreshWorkerPlans(PlayerTypes ePlayer)
		{
			gDLL->sendMoveGreatWorks(ePlayer, -1, -1, -1, -1, -1, 1009);
		}
		void SetPlannedRouteState(PlayerTypes ePlayer, int iX, int iY, RoutePlanTypes eRoutePlan)
		{
			gDLL->sendMoveGreatWorks(ePlayer, iX, iY, static_cast<int>(eRoutePlan), -1, -1, 1010);
		}
		void SetWorkerPlanSetting(PlayerTypes ePlayer, WorkerPlanSettingTypes eSetting, bool bValue)
		{
			gDLL->sendMoveGreatWorks(ePlayer, static_cast<int>(eSetting), bValue ? 1 : 0, -1, -1, -1, 1011);
		}
		void AssignToSquad(PlayerTypes ePlayer, int iUnitID, int iSquadNumber)
		{
			gDLL->sendMoveGreatWorks(ePlayer, iSquadNumber, iUnitID, -1, -1, -1, 1012);
		}
		void SetSquadEndMovementType(PlayerTypes ePlayer, int iUnitID, int iEndMovementType)
		{
			gDLL->sendMoveGreatWorks(ePlayer, iEndMovementType, iUnitID, -1, -1, -1, 1013);
		}
		void DoSquadMovement(PlayerTypes ePlayer, int iSquadNumber, int iX, int iY, bool bEscort, int iEndMovementType)
		{
			gDLL->sendMoveGreatWorks(ePlayer, iSquadNumber, iX, iY, bEscort ? 1 : 0, iEndMovementType, 1014);
		}
		void LinkUnits(PlayerTypes ePlayer, int iUnitID)
		{
			gDLL->sendMoveGreatWorks(ePlayer, iUnitID, -1, -1, -1, -1, 1015);
		}
		void UnlinkUnits(PlayerTypes ePlayer, int iUnitID)
		{
			gDLL->sendMoveGreatWorks(ePlayer, iUnitID, -1, -1, -1, -1, 1016);
		}
		void DoGroupMovement(PlayerTypes ePlayer, int iUnitID, int iX, int iY)
		{
			gDLL->sendMoveGreatWorks(ePlayer, iUnitID, iX, iY, -1, -1, 1017);
		}
		void MoveLinkedLeader(PlayerTypes ePlayer, int iUnitID, int iX, int iY)
		{
			gDLL->sendMoveGreatWorks(ePlayer, iUnitID, iX, iY, -1, -1, 1018);
		}
	}

	namespace Response
	{
		// Response handlers receive data from network messages. The Send-side validates before sending,
		// so invalid data here indicates either a bug in Send logic, network corruption, or a desync.
		// ASSERTs help trace these issues during development; defensive returns prevent crashes in release.

		void DoEventChoice(PlayerTypes ePlayer, EventChoiceTypes eEventChoice, EventTypes eEvent)
		{
			ASSERT(!IsPlayerInvalid(ePlayer), "DoEventChoice: invalid ePlayer from network");
			if (IsPlayerInvalid(ePlayer))
				return;

			CvPlayer& kActualPlayer = GET_PLAYER(ePlayer);
			if (!kActualPlayer.isAlive())
				return;

			kActualPlayer.DoEventChoice(eEventChoice, eEvent, false);
		}

		void DoCityEventChoice(PlayerTypes ePlayer, int iCityID, CityEventChoiceTypes eEventChoice, CityEventTypes eCityEvent, int iSpyID, PlayerTypes eSpyOwner)
		{
			ASSERT(!IsPlayerInvalid(ePlayer), "DoCityEventChoice: invalid ePlayer from network");
			if (IsPlayerInvalid(ePlayer))
				return;

			CvPlayer& kActualPlayer = GET_PLAYER(ePlayer);
			if (!kActualPlayer.isAlive())
				return;

			int iLoop = 0;
			CvCity* pLoopCity = NULL;
			for (pLoopCity = kActualPlayer.firstCity(&iLoop); pLoopCity != NULL; pLoopCity = kActualPlayer.nextCity(&iLoop))
			{
				if (pLoopCity->GetID() == iCityID)
				{
					pLoopCity->DoEventChoice(eEventChoice, eCityEvent, false, iSpyID, eSpyOwner);
					break;
				}
			}
		}

		void DoMinorBullyAnnex(PlayerTypes ePlayer, PlayerTypes eMinor)
		{
			ASSERT(!IsPlayerInvalid(ePlayer), "DoMinorBullyAnnex: invalid ePlayer from network");
			ASSERT(!IsPlayerInvalid(eMinor), "DoMinorBullyAnnex: invalid eMinor from network");
			if (IsPlayerInvalid(ePlayer) || IsPlayerInvalid(eMinor))
				return;

			CvPlayer& kMinor = GET_PLAYER(eMinor);
			if (!kMinor.isAlive() || !kMinor.isMinorCiv())
				return;

			kMinor.GetMinorCivAI()->DoMajorBullyAnnex(ePlayer);
		}

		void DoQuestInfluenceDisabled(PlayerTypes ePlayer, PlayerTypes eMinor, bool bValue)
		{
			ASSERT(!IsPlayerInvalid(ePlayer), "DoQuestInfluenceDisabled: invalid ePlayer from network");
			ASSERT(!IsPlayerInvalid(eMinor), "DoQuestInfluenceDisabled: invalid eMinor from network");
			if (IsPlayerInvalid(ePlayer) || IsPlayerInvalid(eMinor))
				return;

			CvPlayer& kMinor = GET_PLAYER(eMinor);
			if (!kMinor.isAlive() || !kMinor.isMinorCiv())
				return;

			kMinor.GetMinorCivAI()->SetQuestInfluenceDisabled(ePlayer, bValue);
		}

		void SetDisableAutomaticFaithPurchase(PlayerTypes ePlayer, bool bValue)
		{
			ASSERT(!IsPlayerInvalid(ePlayer), "SetDisableAutomaticFaithPurchase: invalid ePlayer from network");
			if (IsPlayerInvalid(ePlayer))
				return;

			CvPlayer& kPlayer = GET_PLAYER(ePlayer);
			if (!kPlayer.isAlive())
				return;

			kPlayer.SetDisableAutomaticFaithPurchase(bValue);
		}

		void DoApplyVassalTax(TeamTypes eMaster, PlayerTypes eVassal, int iPercent)
		{
			ASSERT(!IsTeamInvalid(eMaster), "DoApplyVassalTax: invalid eMaster from network");
			ASSERT(!IsPlayerInvalid(eVassal), "DoApplyVassalTax: invalid eVassal from network");
			if (IsTeamInvalid(eMaster) || IsPlayerInvalid(eVassal))
				return;

			CvTeam& kMasterTeam = GET_TEAM(eMaster);

			if (!kMasterTeam.CanSetVassalTax(eVassal))
				return;

			iPercent = max(iPercent, /*0*/ GD_INT_GET(VASSALAGE_VASSAL_TAX_PERCENT_MINIMUM));
			iPercent = min(iPercent, /*25*/ GD_INT_GET(VASSALAGE_VASSAL_TAX_PERCENT_MAXIMUM));

			int iCurrentTaxRate = kMasterTeam.GetVassalTax(eVassal);

			kMasterTeam.SetNumTurnsSinceVassalTaxSet(eVassal, 0);
			kMasterTeam.SetVassalTax(eVassal, iPercent);

			// Note: using EspionageScreen dirty for this.
			GC.GetEngineUserInterface()->setDirty(EspionageScreen_DIRTY_BIT, true);

			// notify diplo AI if there was some change
			if (iPercent != iCurrentTaxRate)
			{
				CvPlayer& kVassalPlayer = GET_PLAYER(eVassal);
				if (kVassalPlayer.isAlive())
				{
					kVassalPlayer.GetDiplomacyAI()->DoVassalTaxChanged(eMaster, (iPercent < iCurrentTaxRate));

					// send a notification if there was some change
					Localization::String locString;
					Localization::String summaryString;
					if (iPercent > iCurrentTaxRate)
					{
						locString = Localization::Lookup("TXT_KEY_MISC_VASSAL_TAX_INCREASED");
						summaryString = Localization::Lookup("TXT_KEY_MISC_VASSAL_TAX_INCREASED_SUMMARY");
					}
					else
					{
						locString = Localization::Lookup("TXT_KEY_MISC_VASSAL_TAX_DECREASED");
						summaryString = Localization::Lookup("TXT_KEY_MISC_VASSAL_TAX_DECREASED_SUMMARY");
					}

					locString << kMasterTeam.getName().GetCString() << iCurrentTaxRate << iPercent;

					kVassalPlayer.GetNotifications()->Add(NOTIFICATION_GENERIC, locString.toUTF8(), summaryString.toUTF8(), -1, -1, kMasterTeam.getLeaderID());
				}
			}
		}

		void DoLiberateVassal(TeamTypes eMaster, TeamTypes eVassal)
		{
			ASSERT(!IsTeamInvalid(eMaster), "DoLiberateVassal: invalid eMaster from network");
			ASSERT(!IsTeamInvalid(eVassal), "DoLiberateVassal: invalid eVassal from network");
			if (IsTeamInvalid(eMaster) || IsTeamInvalid(eVassal))
				return;

			CvTeam& kMasterTeam = GET_TEAM(eMaster);

			if (!kMasterTeam.CanLiberateVassal(eVassal))
				return;

			// End our vassalage peacefully
			GET_TEAM(eVassal).DoEndVassal(eMaster, true, false);

			// Find our vassals
			for (int iVassalPlayer = 0; iVassalPlayer < MAX_MAJOR_CIVS; iVassalPlayer++)
			{
				PlayerTypes eVassalPlayer = (PlayerTypes) iVassalPlayer;
				if (GET_PLAYER(eVassalPlayer).isAlive() && GET_PLAYER(eVassalPlayer).getTeam() == eVassal)
				{
					GET_PLAYER(eVassalPlayer).GetDiplomacyAI()->DoLiberatedFromVassalage(eMaster, false);
				}
			}
		}
		void DoClearDealRenewalID(PlayerTypes ePlayer1, PlayerTypes ePlayer2)
		{
			// SetRenewDealID needs two different major civs
			const bool bValid = ePlayer1 >= 0 && ePlayer1 < MAX_MAJOR_CIVS && ePlayer2 >= 0 && ePlayer2 < MAX_MAJOR_CIVS && ePlayer1 != ePlayer2;
			ASSERT(bValid, "DoClearDealRenewalID: invalid players from network");
			if (!bValid)
				return;

			GC.getGame().GetGameDeals().SetRenewDealID(ePlayer1, ePlayer2, -1);
		}

		void SetWorkerPlan(PlayerTypes ePlayer, int iX, int iY, ImprovementTypes eImprovement, int iPriority, bool bLock)
		{
			ASSERT(!IsPlayerInvalid(ePlayer), "SetWorkerPlan: invalid ePlayer from network");
			if (IsPlayerInvalid(ePlayer) || !GET_PLAYER(ePlayer).isAlive())
				return;

			CvPlot* pPlot = GC.getMap().plot(iX, iY);
			if (!pPlot)
				return;

			if (eImprovement < NO_IMPROVEMENT || eImprovement >= GC.getNumImprovementInfos())
				return;

			GET_PLAYER(ePlayer).GetBuilderTaskingAI()->SetWorkerPlan(pPlot, eImprovement, iPriority, bLock);
		}

		void ClearWorkerPlans(PlayerTypes ePlayer)
		{
			ASSERT(!IsPlayerInvalid(ePlayer), "ClearWorkerPlans: invalid ePlayer from network");
			if (IsPlayerInvalid(ePlayer) || !GET_PLAYER(ePlayer).isAlive())
				return;

			GET_PLAYER(ePlayer).GetBuilderTaskingAI()->ClearWorkerPlans();
		}

		void RefreshWorkerPlans(PlayerTypes ePlayer)
		{
			ASSERT(!IsPlayerInvalid(ePlayer), "RefreshWorkerPlans: invalid ePlayer from network");
			if (IsPlayerInvalid(ePlayer) || !GET_PLAYER(ePlayer).isAlive())
				return;

			// Re-plan so changed plans take effect this turn
			GET_PLAYER(ePlayer).GetBuilderTaskingAI()->RefreshPlans();
		}

		void SetPlannedRouteState(PlayerTypes ePlayer, int iX, int iY, RoutePlanTypes eRoutePlan)
		{
			ASSERT(!IsPlayerInvalid(ePlayer), "SetPlannedRouteState: invalid ePlayer from network");
			if (IsPlayerInvalid(ePlayer) || !GET_PLAYER(ePlayer).isAlive())
				return;

			if (eRoutePlan < NO_PLANNED_ROUTE || eRoutePlan > ROAD_PLANNING_PRIORITY_CONSTRUCTION)
				return;

			if (iX == -1)
			{
				// All plots
				for (int iI = 0; iI < GC.getMap().numPlots(); iI++)
					GC.getMap().plotByIndexUnchecked(iI)->SetPlannedRouteState(ePlayer, eRoutePlan);
			}
			else
			{
				CvPlot* pPlot = GC.getMap().plot(iX, iY);
				if (!pPlot)
					return;
				pPlot->SetPlannedRouteState(ePlayer, eRoutePlan);
			}

			GET_PLAYER(ePlayer).GetBuilderTaskingAI()->InvalidateWorkerPlanUI();
		}

		void SetWorkerPlanSetting(PlayerTypes ePlayer, int iSetting, bool bValue)
		{
			ASSERT(!IsPlayerInvalid(ePlayer), "SetWorkerPlanSetting: invalid ePlayer from network");
			if (IsPlayerInvalid(ePlayer) || !GET_PLAYER(ePlayer).isAlive())
				return;

			if (!CvBuilderTaskingAI::IsValidWorkerPlanSetting(iSetting))
				return;

			GET_PLAYER(ePlayer).setOption(static_cast<PlayerOptionTypes>(iSetting), bValue);
			GET_PLAYER(ePlayer).GetBuilderTaskingAI()->InvalidateWorkerPlanUI();
		}

		void AssignToSquad(PlayerTypes ePlayer, int iUnitID, int iSquadNumber)
		{
			ASSERT(!IsPlayerInvalid(ePlayer), "AssignToSquad: invalid ePlayer from network");
			if (IsPlayerInvalid(ePlayer) || iSquadNumber < -1)
				return;

			// The unit may be gone by now
			CvUnit* pUnit = GET_PLAYER(ePlayer).getUnit(iUnitID);
			if (pUnit)
				pUnit->AssignToSquad(iSquadNumber);
		}

		void SetSquadEndMovementType(PlayerTypes ePlayer, int iUnitID, int iEndMovementType)
		{
			ASSERT(!IsPlayerInvalid(ePlayer), "SetSquadEndMovementType: invalid ePlayer from network");
			if (IsPlayerInvalid(ePlayer) || iEndMovementType < ALERT_ON_ARRIVAL || iEndMovementType > WAKE_ON_ALL_ARRIVED)
				return;

			CvUnit* pUnit = GET_PLAYER(ePlayer).getUnit(iUnitID);
			if (pUnit)
				pUnit->SetSquadEndMovementType(static_cast<SquadsEndMovementType>(iEndMovementType));
		}

		void DoSquadMovement(PlayerTypes ePlayer, int iSquadNumber, int iX, int iY, bool bEscort, int iEndMovementType)
		{
			ASSERT(!IsPlayerInvalid(ePlayer), "DoSquadMovement: invalid ePlayer from network");
			if (!MOD_SQUADS || IsPlayerInvalid(ePlayer) || !GET_PLAYER(ePlayer).isAlive() || iSquadNumber < 0)
				return;

			if (iEndMovementType < ALERT_ON_ARRIVAL || iEndMovementType > WAKE_ON_ALL_ARRIVED)
				return;

			CvPlot* pPlot = GC.getMap().plot(iX, iY);
			int iLoop = 0;
			CvUnit* pUnit = GET_PLAYER(ePlayer).firstUnitInSquad(&iLoop, iSquadNumber);
			if (!pPlot || !pUnit)
				return;

			CvUnit::dispatchingNetMessage(true);
			pUnit->DoSquadMovement(pPlot, bEscort, static_cast<SquadsEndMovementType>(iEndMovementType));
			CvUnit::dispatchingNetMessage(false);
		}

		void LinkUnits(PlayerTypes ePlayer, int iUnitID)
		{
			ASSERT(!IsPlayerInvalid(ePlayer), "LinkUnits: invalid ePlayer from network");
			CvUnit* pUnit = GetUnitToLink(ePlayer, iUnitID);
			if (!pUnit)
				return;

			CvUnit::dispatchingNetMessage(true);
			pUnit->LinkUnits();
			CvUnit::dispatchingNetMessage(false);
		}

		void UnlinkUnits(PlayerTypes ePlayer, int iUnitID)
		{
			ASSERT(!IsPlayerInvalid(ePlayer), "UnlinkUnits: invalid ePlayer from network");
			CvUnit* pUnit = GetUnitToLink(ePlayer, iUnitID);
			if (pUnit)
				pUnit->UnlinkUnits();
		}

		void DoGroupMovement(PlayerTypes ePlayer, int iUnitID, int iX, int iY)
		{
			ASSERT(!IsPlayerInvalid(ePlayer), "DoGroupMovement: invalid ePlayer from network");
			CvUnit* pUnit = GetUnitToLink(ePlayer, iUnitID);
			CvPlot* pPlot = GC.getMap().plot(iX, iY);
			if (!pUnit || !pPlot)
				return;

			CvUnit::dispatchingNetMessage(true);
			pUnit->DoGroupMovement(pPlot);
			CvUnit::dispatchingNetMessage(false);
		}

		void MoveLinkedLeader(PlayerTypes ePlayer, int iUnitID, int iX, int iY)
		{
			ASSERT(!IsPlayerInvalid(ePlayer), "MoveLinkedLeader: invalid ePlayer from network");
			CvUnit* pUnit = GetUnitToLink(ePlayer, iUnitID);
			CvPlot* pPlot = GC.getMap().plot(iX, iY);
			// The unit may no longer be linked by now
			if (!pUnit || !pPlot || !GET_PLAYER(ePlayer).getUnit(pUnit->GetLinkedLeaderID()))
				return;

			CvUnit::dispatchingNetMessage(true);
			pUnit->MoveLinkedLeader(pPlot);
			CvUnit::dispatchingNetMessage(false);
		}
	}
}