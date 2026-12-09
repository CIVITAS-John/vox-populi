#pragma once

#ifndef CV_EXE_H
#define CV_EXE_H

class CvCity;

namespace Exe
{
	//! Why a CanX / TryX refused; Lua gets GetReasonName().
	enum Reason
	{
		REASON_OK,
		REASON_BIN_HOOKS_OFF,
		REASON_UNSUPPORTED_EXE,
		REASON_NOT_NETWORK_GAME,
		REASON_NOT_HOST,
		REASON_UNAVAILABLE,
		REASON_NOT_UI_THREAD,
		REASON_WRONG_EVENT_CHANNEL,
		REASON_NOT_MULTIPLAYER,
		REASON_TUNER_OFF,
		REASON_ALREADY_ENABLED,
		REASON_PENDING,
		REASON_NOT_IMPLEMENTED,
		REASON_BUSY,
		NUM_REASONS
	};

	const char* GetReasonName(Reason eReason);

	//! Running EXE variant: "DX11", "DX9", "Tablet" or "Unknown".
	const char* GetBuildName();

	Reason CanScheduleResync();
	Reason TryScheduleResync();

	Reason CanDisableEngineYieldIconManager();
	Reason TryDisableEngineYieldIconManager();

	//! UI thread only
	Reason CanGrowUICommandStream();
	Reason TryGrowUICommandStream();

	Reason CanGetUICommandStreamUsage();
	Reason TryGetUICommandStreamUsage(
		unsigned int& uiUsed,
		unsigned int& uiCapacity
	);

	//! "LocalMachineEventStream" in the engine's debug info. The low bit of
	//! the swap counter picks the buffer being written.
	struct LocalMachineEventStreamStats
	{
		DWORD dwSwapCounter;
		DWORD adwPublishedSize[2];
		DWORD dwBufferCapacity;
		DWORD dwMaxPublishedSize;
	};

	//! Reads only, and does not log a refusal: it is called every frame.
	Reason TryReadLocalMachineEventStreamStats(
		LocalMachineEventStreamStats& kStats
	);

	Reason CanEnableTunerInMultiplayer();
	Reason TryEnableTunerInMultiplayer();

	//! A resync reloads the game but keeps the tuner open: after a load,
	//! the next AnnounceTunerAfterLoad repeats the chat announcement.
	void OnGameLoaded();
	void AnnounceTunerAfterLoad();

	//! The engine keeps a removed Palace in a city's art (its Palace branch
	//! clears the wrong field), so a captured capital kept its Palace model
	//! until a reload. TryRepairCityArt removes it the way the engine removes
	//! other buildings. Main thread only. REASON_OK: nothing (more) to do;
	//! REASON_BUSY: the engine is not taking changes now, try again later.
	Reason CanRepairCityArt();
	Reason TryRepairCityArt(const CvCity& kCity);

	//! The engine reserves the terrain's texel memory at startup for the
	//! largest map it supports (152 x 96 plots, about 178 MB), before the DLL
	//! loads, and never gives it back. TryReleaseTerrainReserve frees it
	//! while no map uses it; the engine then allocates what the next map
	//! needs when it builds that map. Call before a game is set up or loaded.
	//! REASON_OK: freed, or nothing to free; REASON_BUSY: a map still uses it.
	Reason CanReleaseTerrainReserve();
	Reason TryReleaseTerrainReserve();

	//! The engine keeps the terrain's texels (heights, and a byte per texel
	//! for the terrain kind) in blocks of 16x16 texels, and gives every block
	//! of the map its own memory when it builds the map, even a block whose
	//! texels all hold one value (open sea, flat land), which its format can
	//! store in place. TryCompactTerrain stores those blocks in place and
	//! frees their memory; every texel keeps its value. Call on the main
	//! thread after the engine has built the map's terrain and before play
	//! starts. REASON_OK: compacted; REASON_UNAVAILABLE: no freshly built
	//! terrain (nothing changed).
	Reason CanCompactTerrain();
	Reason TryCompactTerrain();
}

#endif // CV_EXE_H
