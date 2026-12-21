// srv_active_team.h - what the EXE is told about the new active player's team (ticket 5762, 2026-12-18; GPL-3.0-or-later).
//
// The EXE keeps one flag "the active team can build bridges" and one bridge style. The DLL sends them
// (GameplayBridgeChanged) when the active team learns the technology or enters the Modern era, and the EXE asks for them
// when a view is loaded; nobody sends them when the active player changes (observer mode, the AI takeover key, hot seat),
// so the new player saw no bridges until the next load. research/05-graphics-composition/extras.md X4d.
//
// TO BE REMOVED with ticket 5766, which sends the same call from the DLL's own CvGame::setActivePlayer: one place owns it
// then. Until both are in, a second call with the same values does nothing in the EXE.
#pragma once
#include "srv_remote.h"

namespace SrvRemote
{
// Forwards PublishActivePlayer, always and first; then, only when the new active player's team can build bridges,
// GameplayBridgeChanged(true, style), the style by the DLL's own expression (CvTeam::changeBridgeBuildingCount). A team
// without it gets nothing (no "false"), nor does any state that is not plainly the new player's: no context or game, no
// player, no team (ICvGameContext1::GetTeam checks the upper bound only), or a game whose active player is another one.
//
// Getters only: no game state is written and no random number drawn. The DLL's wrapper of the game takes the game-core
// lock for as long as it lives; bSuppressLock (this thread's t_bSuppressLock) is set around it, so this read never waits
// for another thread: it runs inside CvGame::setActivePlayer, which reads the same values without the lock. Every wrapper
// is released before the second call crosses.
template<class TPublish, class TBridge>
void ForwardActivePlayer(ICvGameContext1* pCtx, PlayerTypes ePlayer, PlayerTypes eOldPlayer, bool& bSuppressLock,
                         TPublish publish, TBridge bridge)
{
	publish(ePlayer, eOldPlayer);
	if(!pCtx || (int)ePlayer < 0 || ePlayer == eOldPlayer)
		return;
	int iStyle = -1;   // -1: nothing to send
	const bool bBefore = bSuppressLock;
	bSuppressLock = true;
	if(ICvGame1* pGame = pCtx->GetGame())
	{
		const int iTeam = pGame->GetActivePlayer() == ePlayer ? (int)pGame->GetActiveTeam() : -1;
		if(ICvTeam1* pTeam = iTeam >= 0 ? pCtx->GetTeam((TeamTypes)iTeam) : NULL)
		{
			if(pTeam->IsBridgeBuilding())
				iStyle = (int)pTeam->GetCurrentEra() >= pCtx->GetLAST_BRIDGE_ART_ERA() ? 1 : 0;
			pTeam->Destroy();
		}
		pGame->Destroy();
	}
	bSuppressLock = bBefore;
	if(iStyle >= 0)
		bridge(true, (unsigned char)iStyle);
}
}  // namespace SrvRemote
