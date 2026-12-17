#include "CvGameCoreDLLPCH.h"
#include "CvExe.h"
#if !defined(VP_OUT_OF_PROCESS)
#include "CvExeApi.h"
#include "CvExeBuild.h"
#include "CvExeSymbols.h"
#endif
#include "CvGameCoreUtils.h"

#include <string.h>

// must be included after all other headers
#include "LintFree.h"

namespace
{
const char* const REASON_NAMES[Exe::NUM_REASONS] =
{
	"ok",
	"bin_hooks_off",
	"unsupported_exe",
	"not_network_game",
	"not_host",
	"unavailable",
	"not_ui_thread",
	"wrong_event_channel",
	"not_multiplayer",
	"tuner_off",
	"already_enabled",
	"pending",
	"not_implemented",
	"busy",
};

Exe::Reason Refuse(const char* szWhat, Exe::Reason eReason)
{
	CUSTOMLOG("Exe: %s refused: %s (%s EXE)",
		szWhat,
		Exe::GetReasonName(eReason),
		Exe::GetBuildName()
	);

	return eReason;
}

#if !defined(VP_OUT_OF_PROCESS)
// The symbols each feature uses
const ExeSymbol RESYNC_SYMBOLS[] =
{
	EXE_Civ5NetMessage_s_wantForceResync,
};

const ExeSymbol YIELD_ICON_MANAGER_SYMBOLS[] =
{
	EXE_InterfaceBuddy_UserInterface,
	EXE_InterfaceBuddy_vftable,
	EXE_InterfaceBuddy_UserInterface_vftable,
	EXE_InterfaceBuddy_YieldIconManager,
	EXE_YieldIconManager_UnregisterForEvents,
	EXE_g_EventSystemLocalMachine,
};

const ExeSymbol TUNER_SYMBOLS[] =
{
	EXE_cvLuaScriptSystem_ms_apSingletonInstance,
	EXE_cvLuaScriptSystem_TunerListener,
	EXE_cvTunerListener_ExitingMultiplayerStagingRoom,
	EXE_cvTunerListener_ListenSocket,
	EXE_g_bEnableTuner,
};

const ExeSymbol UI_COMMAND_STREAM_SYMBOLS[] =
{
	EXE_g_pUIManager,
	EXE_UIManager_CommandStream,
	EXE_UIManager_CommandStreamLeft,
	EXE_UIManager_CommandStreamRight,
	EXE_CCommandStream_SetCount,
	EXE_CCommandStream_CommandCap,
	EXE_CCommandStream_CommandCount,
	EXE_CCommandStream_Commands,
	EXE_CCommandStream_Data,
	EXE_CCommandStream_DataSize,
	EXE_CCommandStream_DataUsed,
	EXE_operator_new_array,
	EXE_operator_delete_array,
	EXE_FireMallocAlignedNoTracking,
	EXE_FireFreeAlignedNoTracking,
};

const ExeSymbol UI_COMMAND_STREAM_USAGE_SYMBOLS[] =
{
	EXE_g_pUIManager,
	EXE_UIManager_CommandStream,
	EXE_CCommandStream_DataSize,
	EXE_CCommandStream_DataUsedOther,
};

const ExeSymbol UI_COMMAND_STREAM_HALVES_SYMBOLS[] =
{
	EXE_CCommandStream_CommandsOther,
	EXE_CCommandStream_DataOther,
};

const ExeSymbol EVENT_STREAM_SYMBOLS[] =
{
	EXE_g_EventSystemLocalMachine,
	EXE_g_EventSystemLocalMachine_Containers,
	EXE_g_EventSystemLocalMachine_MaxPublishedSize,
	EXE_LocalMachineContainer_Size,
	EXE_LocalMachineContainer_BufferSize,
	EXE_LocalMachineContainer_SwapCounter,
	EXE_LocalMachineContainer_BufferHeaderSize,
};

// The handler tables before the containers leave room for two channels
const DWORD NUM_EVENT_CHANNELS = 2;

const ExeSymbol CITY_ART_SYMBOLS[] =
{
	EXE_g_cvCityBuildingSim,
	EXE_cvCityBuildingSim_DeferFlags,
	EXE_cvCityBuildingSim_SlotGrid,
	EXE_cvCityBuildingSim_SlotGrid_GetSlot,
	EXE_cvCityBuildingSim_Cities,
	EXE_cvCityBuildingSim_NumCities,
	EXE_cvCityBuildingSim_CityDataSize,
	EXE_cvCityBuildingSim_MarkDirty,
	EXE_CityData_Free,
	EXE_CityData_Hex,
	EXE_CityData_PalaceArtEntry,
	EXE_CityData_VisHandle,
	EXE_g_cvCityVisSystem,
	EXE_cvCityVisSystem_RemoveWonder,
};

// cvCityBuildingSim_MarkDirty flags the engine's WONDER_REMOVED handler
// passes when it changes the Palace position
const int CITY_ART_DIRTY_PALACE = 13;

// Buildings with this PreferredDisplayPosition go to the Palace position
const int CITY_ART_PALACE_POSITION = 32;

const ExeSymbol TERRAIN_RESERVE_SYMBOLS[] =
{
	EXE_g_cvTerrainSampler,
	EXE_cvTerrainSampler_WordBlocks,
	EXE_cvTerrainSampler_ByteBlocks,
	EXE_TerrainBlockPool_Size,
	EXE_TerrainBlockPool_Capacity,
	EXE_TerrainBlockPool_ResizeWords,
	EXE_TerrainBlockPool_ResizeBytes,
};

const ExeSymbol TERRAIN_COMPACT_SYMBOLS[] =
{
	EXE_g_cvTerrainSampler,
	EXE_cvTerrainSampler_WordBlocks,
	EXE_cvTerrainSampler_ByteBlocks,
	EXE_TerrainBlockPool_Size,
	EXE_TerrainBlockPool_Capacity,
	EXE_TerrainBlockPool_ResizeWords,
	EXE_TerrainBlockPool_ResizeBytes,
	EXE_TerrainBlockGrid_BlocksW,
	EXE_TerrainBlockGrid_BlocksH,
	EXE_TerrainBlockGrid_Entries,
	EXE_TerrainBlockGrid_FreeHead,
	EXE_TerrainBlockGrid_Live,
	EXE_TerrainBlockGrid_Blocks,
	EXE_TerrainWordGrid_Init,
	EXE_TerrainByteGrid_SetTexel,
	EXE_cvMarshSimSystem_StampTexel,
};

// Terrain block grid entry: WORD state at 0, DWORD at 4
const unsigned int TERRAIN_ENTRY_SIZE = 8;
const WORD TERRAIN_BLOCK_IN_POOL = 0;
const WORD TERRAIN_BLOCK_INLINE = 1;
const DWORD TERRAIN_NO_FREE_BLOCK = 0x0FFFFFFF;
const unsigned int TERRAIN_BLOCK_TEXELS = 16 * 16;

// Keeps the pool size in bytes below 2 GB
const DWORD TERRAIN_MAX_BLOCKS = 0x00400000;

// Spare pool blocks left after compacting a grid. An inline block needs a
// pool block again when the engine writes one of its texels; when no spare
// block is left the engine doubles the pool, and if that allocation fails
// it writes past the end of the old one. Without the compaction every block
// has its pool block and the pool never grows during play, so it must not
// grow with it either. Heights are not written during play: a small spare.
// Terrain kinds are written only by the marsh stamp, where the height is
// between the two limits (cvMarshSimSystem_StampTexel): the byte grid keeps
// a spare block for every inline block that has such a height.
const unsigned int TERRAIN_WORD_SPARE_PERCENT = 2;
const unsigned int TERRAIN_WORD_MIN_SPARE_BLOCKS = 256;
const WORD TERRAIN_MARSH_ABOVE_HEIGHT = 0x32C8;
const WORD TERRAIN_MARSH_BELOW_HEIGHT = 0x4650;

bool HasSymbols(const ExeSymbol* aSymbols, unsigned int uiCount)
{
	for (unsigned int i = 0; i < uiCount; ++i)
	{
		if (!ExeSymbols::IsResolved(aSymbols[i]))
		{
			return false;
		}
	}

	return true;
}

//! True if [p, p + uiSize) is committed, readable memory in one region.
//! Asks the memory manager instead of touching the memory, so unlike
//! IsBadReadPtr it cannot trip a guard page.
bool IsReadable(const void* p, size_t uiSize)
{
	MEMORY_BASIC_INFORMATION kInfo;

	if (VirtualQuery(p, &kInfo, sizeof(kInfo)) != sizeof(kInfo))
	{
		return false;
	}

	const DWORD dwReadable = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY
		| PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;

	if (
		kInfo.State != MEM_COMMIT
		|| (kInfo.Protect & (PAGE_GUARD | PAGE_NOACCESS)) != 0
		|| (kInfo.Protect & dwReadable) == 0
	)
	{
		return false;
	}

	const BYTE* pEnd =
		static_cast<const BYTE*>(kInfo.BaseAddress) + kInfo.RegionSize;

	return static_cast<const BYTE*>(p) + uiSize <= pEnd;
}

DWORD ReadDword(DWORD dwAddress)
{
	return *reinterpret_cast<const volatile DWORD*>(dwAddress);
}

DWORD ReadVftable(DWORD dwObject)
{
	const void* p = reinterpret_cast<const void*>(dwObject);
	DWORD dwVftable = 0;

	// memcpy: the address is computed and not known to be aligned
	if (IsReadable(p, sizeof(dwVftable)))
	{
		memcpy(&dwVftable, p, sizeof(dwVftable));
	}

	return dwVftable;
}

//! Engine's InterfaceBuddy, found from GC.GetEngineUserInterface(), or
//! NULL if the memory there does not match one.
void* FindInterfaceBuddy()
{
	const DWORD dwUI = reinterpret_cast<DWORD>(GC.GetEngineUserInterface());

	if (dwUI == 0)
	{
		return NULL;
	}

	const DWORD dwBuddy = dwUI - ExeApi::InterfaceBuddy_UserInterface();
	const DWORD dwVftable = ReadVftable(dwBuddy);
	const DWORD dwUIVftable = ReadVftable(dwUI);

	if (
		dwVftable != ExeApi::InterfaceBuddy_vftable()
		|| dwUIVftable != ExeApi::InterfaceBuddy_UserInterface_vftable()
	)
	{
		CUSTOMLOG(
			"Exe: %08X is not an InterfaceBuddy (vftables %08X / %08X)",
			(unsigned int)dwUI,
			(unsigned int)dwVftable,
			(unsigned int)dwUIVftable
		);
		return NULL;
	}

	return reinterpret_cast<void*>(dwBuddy);
}

//! The engine's cvTunerListener, or NULL before the engine creates it.
BYTE* FindTunerListener()
{
	void* pSingleton = *ExeApi::cvLuaScriptSystem_ms_apSingletonInstance();

	if (pSingleton == NULL)
	{
		return NULL;
	}

	return static_cast<BYTE*>(pSingleton)
		+ ExeApi::cvLuaScriptSystem_TunerListener();
}

bool IsTunerListening(const BYTE* pListener)
{
	const DWORD dwSocket = *reinterpret_cast<const DWORD*>(
		pListener + ExeApi::cvTunerListener_ListenSocket()
	);

	return dwSocket != 0;
}

#ifdef VPDEBUG
//! Every texel of a terrain block grid, read the way the engine reads it,
//! hashed (FNV-1a over the texel values in entry order).
DWORD HashTerrainGrid(const BYTE* pEntries, DWORD dwBlocks,
	const BYTE* pPool, unsigned int uiTexelBytes)
{
	DWORD dwHash = 2166136261u;

	for (DWORD i = 0; i < dwBlocks; ++i)
	{
		const BYTE* pEntry = pEntries + i * TERRAIN_ENTRY_SIZE;
		const WORD wState = *reinterpret_cast<const WORD*>(pEntry);
		const DWORD dwField = *reinterpret_cast<const DWORD*>(pEntry + 4);
		const BYTE* pBlock = wState == TERRAIN_BLOCK_INLINE ? NULL
			: pPool + dwField * TERRAIN_BLOCK_TEXELS * uiTexelBytes;

		for (unsigned int j = 0; j < TERRAIN_BLOCK_TEXELS; ++j)
		{
			DWORD dwValue = 0;

			if (pBlock == NULL)
			{
				dwValue = uiTexelBytes == 2 ? (dwField & 0xFFFF) : (dwField & 0xFF);
			}
			else if (uiTexelBytes == 2)
			{
				dwValue = reinterpret_cast<const WORD*>(pBlock)[j];
			}
			else
			{
				dwValue = pBlock[j];
			}

			dwHash = (dwHash ^ dwValue) * 16777619u;
		}
	}

	return dwHash;
}
#endif

//! Whether the marsh stamp can write a texel of the byte grid's block that
//! has this entry in the word grid
bool CanMarshWriteBlock(const BYTE* pHeightEntry, const BYTE* pHeightPool)
{
	const DWORD dwField = *reinterpret_cast<const DWORD*>(pHeightEntry + 4);

	if (*reinterpret_cast<const WORD*>(pHeightEntry) == TERRAIN_BLOCK_INLINE)
	{
		const WORD wHeight = static_cast<WORD>(dwField);

		return wHeight > TERRAIN_MARSH_ABOVE_HEIGHT
			&& wHeight < TERRAIN_MARSH_BELOW_HEIGHT;
	}

	const WORD* pHeights =
		reinterpret_cast<const WORD*>(pHeightPool) + dwField * TERRAIN_BLOCK_TEXELS;

	for (unsigned int i = 0; i < TERRAIN_BLOCK_TEXELS; ++i)
	{
		if (
			pHeights[i] > TERRAIN_MARSH_ABOVE_HEIGHT
			&& pHeights[i] < TERRAIN_MARSH_BELOW_HEIGHT
		)
		{
			return true;
		}
	}

	return false;
}

//! What CompactTerrainGrid did to one grid, in blocks
struct TerrainGridCompaction
{
	DWORD dwBefore;
	DWORD dwCapacityBefore;
	DWORD dwKept;
	DWORD dwCapacity;
};

//! Turns every pool block of a terrain block grid whose texels all hold one
//! value back into an inline entry, moves the remaining blocks to the front
//! of the pool in their order, and shrinks the pool with the engine's own
//! resize, leaving the spare blocks play can need. Works only on a grid as
//! StartupGame leaves it (every entry in the pool, one pool block each, none
//! free) and changes nothing otherwise. Every texel reads the same before
//! and after. dwHeightPool: 0 for the word grid; for the byte grid, the word
//! grid's pool, already compacted.
Exe::Reason CompactTerrainGrid(
	DWORD dwPool,
	unsigned int uiTexelBytes,
	DWORD dwHeightPool,
	TerrainGridCompaction& kResult
)
{
	const DWORD dwGrid = dwPool - ExeApi::TerrainBlockGrid_Blocks();
	const DWORD dwSizeField = dwPool + ExeApi::TerrainBlockPool_Size();
	const DWORD dwBlocksW = ReadDword(dwGrid + ExeApi::TerrainBlockGrid_BlocksW());
	const DWORD dwBlocksH = ReadDword(dwGrid + ExeApi::TerrainBlockGrid_BlocksH());
	const DWORD dwSize = ReadDword(dwSizeField);

	kResult.dwBefore = dwSize;
	kResult.dwCapacityBefore =
		ReadDword(dwPool + ExeApi::TerrainBlockPool_Capacity());
	kResult.dwKept = dwSize;
	kResult.dwCapacity = kResult.dwCapacityBefore;

	// No map, or already compacted (the engine calls this again without
	// building the map again)
	if (
		dwSize == 0
		|| dwBlocksW == 0
		|| dwBlocksH > TERRAIN_MAX_BLOCKS / dwBlocksW
		|| dwSize != dwBlocksW * dwBlocksH
		|| ReadDword(dwGrid + ExeApi::TerrainBlockGrid_FreeHead()) != TERRAIN_NO_FREE_BLOCK
		|| ReadDword(dwGrid + ExeApi::TerrainBlockGrid_Live()) != dwSize
		|| kResult.dwCapacityBefore < dwSize
	)
	{
		return Exe::REASON_UNAVAILABLE;
	}

	const BYTE* pHeightEntries = NULL;
	const BYTE* pHeightPool = NULL;

	if (dwHeightPool != 0)
	{
		const DWORD dwHeightGrid =
			dwHeightPool - ExeApi::TerrainBlockGrid_Blocks();

		// Both grids must have the same blocks
		if (
			ReadDword(dwHeightGrid + ExeApi::TerrainBlockGrid_BlocksW()) != dwBlocksW
			|| ReadDword(dwHeightGrid + ExeApi::TerrainBlockGrid_BlocksH()) != dwBlocksH
		)
		{
			return Exe::REASON_UNAVAILABLE;
		}

		pHeightEntries = reinterpret_cast<const BYTE*>(
			ReadDword(dwHeightGrid + ExeApi::TerrainBlockGrid_Entries()));
		pHeightPool = reinterpret_cast<const BYTE*>(ReadDword(dwHeightPool));
	}

	BYTE* pEntries = reinterpret_cast<BYTE*>(
		ReadDword(dwGrid + ExeApi::TerrainBlockGrid_Entries()));
	BYTE* pPool = reinterpret_cast<BYTE*>(ReadDword(dwPool));
	const unsigned int uiBlockBytes = TERRAIN_BLOCK_TEXELS * uiTexelBytes;

	if (
		!IsReadable(pEntries, dwSize * TERRAIN_ENTRY_SIZE)
		|| !IsReadable(pPool, dwSize * uiBlockBytes)
	)
	{
		return Exe::REASON_UNAVAILABLE;
	}

	// The entry that uses each pool block; every entry must use its own
	const DWORD NO_ENTRY = 0xFFFFFFFF;
	std::vector<DWORD> aEntryOfBlock(dwSize, NO_ENTRY);

	for (DWORD i = 0; i < dwSize; ++i)
	{
		const BYTE* pEntry = pEntries + i * TERRAIN_ENTRY_SIZE;
		const DWORD dwBlock = *reinterpret_cast<const DWORD*>(pEntry + 4);

		if (
			*reinterpret_cast<const WORD*>(pEntry) != TERRAIN_BLOCK_IN_POOL
			|| dwBlock >= dwSize
			|| aEntryOfBlock[dwBlock] != NO_ENTRY
		)
		{
			return Exe::REASON_UNAVAILABLE;
		}

		aEntryOfBlock[dwBlock] = i;
	}

#ifdef VPDEBUG
	const DWORD dwHashBefore =
		HashTerrainGrid(pEntries, dwSize, pPool, uiTexelBytes);
#endif

	DWORD dwKept = 0;
	DWORD dwMarshSpare = 0;

	for (DWORD dwBlock = 0; dwBlock < dwSize; ++dwBlock)
	{
		const DWORD dwEntryOffset = aEntryOfBlock[dwBlock] * TERRAIN_ENTRY_SIZE;
		BYTE* pBlock = pPool + dwBlock * uiBlockBytes;
		BYTE* pEntry = pEntries + dwEntryOffset;

		// All texels equal: each texel equals the next one
		if (memcmp(pBlock, pBlock + uiTexelBytes, uiBlockBytes - uiTexelBytes) == 0)
		{
			const DWORD dwValue = uiTexelBytes == 2
				? *reinterpret_cast<const WORD*>(pBlock)
				: *pBlock;

			*reinterpret_cast<DWORD*>(pEntry + 4) = dwValue;
			*reinterpret_cast<WORD*>(pEntry) = TERRAIN_BLOCK_INLINE;

			if (
				pHeightEntries != NULL
				&& CanMarshWriteBlock(pHeightEntries + dwEntryOffset, pHeightPool)
			)
			{
				++dwMarshSpare;
			}

			continue;
		}

		// dwKept < dwBlock here, so the two blocks do not overlap
		if (dwKept != dwBlock)
		{
			memcpy(pPool + dwKept * uiBlockBytes, pBlock, uiBlockBytes);
		}

		*reinterpret_cast<DWORD*>(pEntry + 4) = dwKept;
		++dwKept;
	}

	*reinterpret_cast<DWORD*>(dwSizeField) = dwKept;
	*reinterpret_cast<DWORD*>(dwGrid + ExeApi::TerrainBlockGrid_Live()) = dwKept;

	const DWORD dwSpare = pHeightEntries != NULL
		? dwMarshSpare
		: std::max<DWORD>(
			TERRAIN_WORD_MIN_SPARE_BLOCKS,
			dwKept / 100 * TERRAIN_WORD_SPARE_PERCENT);
	const DWORD dwCapacity = dwKept + dwSpare;

	// The engine's resize moves the kept blocks to a new array of exactly
	// that many blocks and frees the old one
	if (dwCapacity < kResult.dwCapacityBefore)
	{
		if (uiTexelBytes == 2)
		{
			ExeApi::TerrainBlockPool_ResizeWords(
				reinterpret_cast<void*>(dwPool), dwCapacity);
		}
		else
		{
			ExeApi::TerrainBlockPool_ResizeBytes(
				reinterpret_cast<void*>(dwPool), dwCapacity);
		}

		// If it cannot allocate, it keeps the old array (still valid) but
		// records the smaller capacity: give back the old array's capacity
		if (ReadDword(dwPool) == reinterpret_cast<DWORD>(pPool))
		{
			*reinterpret_cast<DWORD*>(
				dwPool + ExeApi::TerrainBlockPool_Capacity()) =
				kResult.dwCapacityBefore;
		}
	}

	kResult.dwKept = ReadDword(dwSizeField);
	kResult.dwCapacity = ReadDword(dwPool + ExeApi::TerrainBlockPool_Capacity());

#ifdef VPDEBUG
	const DWORD dwHashAfter = HashTerrainGrid(pEntries, dwSize,
		reinterpret_cast<const BYTE*>(ReadDword(dwPool)), uiTexelBytes);
	ASSERT(dwHashAfter == dwHashBefore,
		"CompactTerrainGrid changed the terrain (%08X -> %08X)",
		dwHashBefore, dwHashAfter);
#endif

	return Exe::REASON_OK;
}

bool s_bTunerAnnouncePending = false;

void AnnounceTuner()
{
	s_bTunerAnnouncePending = false;

	GC.getDLLIFace()->sendChat(
		GetLocalizedText("TXT_KEY_VP_MP_WARNING_FIRETUNER_ENABLED"),
		CHATTARGET_ALL,
		NO_PLAYER
	);
}
#endif // !VP_OUT_OF_PROCESS
} // namespace

//------------------------------------------------------------------------------
const char* Exe::GetReasonName(Reason eReason)
{
	if (eReason < 0 || eReason >= NUM_REASONS)
	{
		return "?";
	}

	return REASON_NAMES[eReason];
}

#if defined(VP_OUT_OF_PROCESS)
//------------------------------------------------------------------------------
// Out of process no Civ V EXE hosts the DLL. Every feature answers as for an
// unknown EXE, and nothing reads or writes another module's memory.
const char* Exe::GetBuildName()
{
	return "Unknown";
}

Exe::Reason Exe::CanScheduleResync()
{
	return MOD_BIN_HOOKS ? REASON_UNSUPPORTED_EXE : REASON_BIN_HOOKS_OFF;
}

Exe::Reason Exe::TryScheduleResync()
{
	return Refuse("TryScheduleResync", CanScheduleResync());
}

Exe::Reason Exe::CanDisableEngineYieldIconManager()
{
	return MOD_BIN_HOOKS ? REASON_UNSUPPORTED_EXE : REASON_BIN_HOOKS_OFF;
}

Exe::Reason Exe::TryDisableEngineYieldIconManager()
{
	return Refuse("TryDisableEngineYieldIconManager", CanDisableEngineYieldIconManager());
}

Exe::Reason Exe::CanRepairCityArt()
{
	return MOD_BIN_HOOKS ? REASON_UNSUPPORTED_EXE : REASON_BIN_HOOKS_OFF;
}

Exe::Reason Exe::TryRepairCityArt(const CvCity& kCity)
{
	(void)kCity;
	return Refuse("TryRepairCityArt", CanRepairCityArt());
}

Exe::Reason Exe::CanGrowUICommandStream()
{
	return MOD_BIN_HOOKS ? REASON_UNSUPPORTED_EXE : REASON_BIN_HOOKS_OFF;
}

Exe::Reason Exe::TryGrowUICommandStream()
{
	return Refuse("TryGrowUICommandStream", CanGrowUICommandStream());
}

Exe::Reason Exe::CanGetUICommandStreamUsage()
{
	return REASON_UNSUPPORTED_EXE;
}

Exe::Reason Exe::TryGetUICommandStreamUsage(
	unsigned int& uiUsed,
	unsigned int& uiCapacity
)
{
	(void)uiUsed;
	(void)uiCapacity;
	return Refuse("TryGetUICommandStreamUsage", CanGetUICommandStreamUsage());
}

Exe::Reason Exe::TryReadLocalMachineEventStreamStats(
	LocalMachineEventStreamStats& kStats
)
{
	(void)kStats;
	return MOD_BIN_HOOKS ? REASON_UNSUPPORTED_EXE : REASON_BIN_HOOKS_OFF;
}

Exe::Reason Exe::CanEnableTunerInMultiplayer()
{
	return MOD_BIN_HOOKS ? REASON_UNSUPPORTED_EXE : REASON_BIN_HOOKS_OFF;
}

Exe::Reason Exe::TryEnableTunerInMultiplayer()
{
	return Refuse("TryEnableTunerInMultiplayer", CanEnableTunerInMultiplayer());
}

// The terrain allocator belongs to the game process.
Exe::Reason Exe::CanReleaseTerrainReserve() { return REASON_UNSUPPORTED_EXE; }
Exe::Reason Exe::TryReleaseTerrainReserve() { return CanReleaseTerrainReserve(); }
Exe::Reason Exe::CanCompactTerrain() { return REASON_UNSUPPORTED_EXE; }
Exe::Reason Exe::TryCompactTerrain() { return CanCompactTerrain(); }

// The tuner is never enabled, so there is nothing to announce after a load
void Exe::OnGameLoaded()
{
}

void Exe::AnnounceTunerAfterLoad()
{
}
#else
const char* Exe::GetBuildName()
{
	return ExeBuild::GetName(ExeBuild::GetType());
}

//------------------------------------------------------------------------------
Exe::Reason Exe::CanScheduleResync()
{
	if (!MOD_BIN_HOOKS)
	{
		return REASON_BIN_HOOKS_OFF;
	}

	if (!HasSymbols(RESYNC_SYMBOLS, _countof(RESYNC_SYMBOLS)))
	{
		return REASON_UNSUPPORTED_EXE;
	}

	if (!GC.getGame().isNetworkMultiPlayer())
	{
		return REASON_NOT_NETWORK_GAME;
	}

	if (!gDLL->IsHost())
	{
		return REASON_NOT_HOST;
	}

	return REASON_OK;
}

Exe::Reason Exe::TryScheduleResync()
{
	const Reason eReason = CanScheduleResync();

	if (eReason != REASON_OK)
	{
		return Refuse("TryScheduleResync", eReason);
	}

	// A byte: the next 3 bytes are not ours
	volatile BYTE* pFlag = ExeApi::Civ5NetMessage_s_wantForceResync();
	*pFlag = 1;

	CUSTOMLOG("Exe: Civ5NetMessage_s_wantForceResync set at %08X",
		(unsigned int)reinterpret_cast<DWORD>(pFlag)
	);

	GC.getDLLIFace()->sendChat(
		GetLocalizedText("TXT_KEY_VP_MP_WARNING_RESYNC_SCHEDULED"),
		CHATTARGET_ALL,
		NO_PLAYER
	);

	return REASON_OK;
}

//------------------------------------------------------------------------------
Exe::Reason Exe::CanDisableEngineYieldIconManager()
{
	if (!MOD_BIN_HOOKS)
	{
		return REASON_BIN_HOOKS_OFF;
	}

	if (
		!HasSymbols(
			YIELD_ICON_MANAGER_SYMBOLS,
			_countof(YIELD_ICON_MANAGER_SYMBOLS)
		)
	)
	{
		return REASON_UNSUPPORTED_EXE;
	}

	if (GC.GetEngineUserInterface() == NULL)
	{
		return REASON_UNAVAILABLE;
	}

	// Handlers are registered per channel; the engine registered these on
	// channel 0, so on another channel the unregister would find nothing
	if (*ExeApi::g_EventSystemLocalMachine() != 0)
	{
		return REASON_WRONG_EVENT_CHANNEL;
	}

	return REASON_OK;
}

Exe::Reason Exe::TryDisableEngineYieldIconManager()
{
	const Reason eReason = CanDisableEngineYieldIconManager();

	if (eReason != REASON_OK)
	{
		return Refuse("TryDisableEngineYieldIconManager", eReason);
	}

	void* pBuddy = FindInterfaceBuddy();

	if (pBuddy == NULL)
	{
		return Refuse("TryDisableEngineYieldIconManager", REASON_UNAVAILABLE);
	}

	void* pManager = static_cast<BYTE*>(pBuddy)
		+ ExeApi::InterfaceBuddy_YieldIconManager();

	ExeApi::YieldIconManager_UnregisterForEvents(pManager);

	CUSTOMLOG("Exe: YieldIconManager_UnregisterForEvents done for %08X",
		(unsigned int)reinterpret_cast<DWORD>(pManager)
	);

	return REASON_OK;
}

//------------------------------------------------------------------------------
Exe::Reason Exe::CanRepairCityArt()
{
	if (!MOD_BIN_HOOKS)
	{
		return REASON_BIN_HOOKS_OFF;
	}

	if (!HasSymbols(CITY_ART_SYMBOLS, _countof(CITY_ART_SYMBOLS)))
	{
		return REASON_UNSUPPORTED_EXE;
	}

	return REASON_OK;
}

Exe::Reason Exe::TryRepairCityArt(const CvCity& kCity)
{
	const Reason eReason = CanRepairCityArt();

	if (eReason != REASON_OK)
	{
		return Refuse("TryRepairCityArt", eReason);
	}

	// The records belong to the main thread
	if (gDLL->IsGameCoreThread())
	{
		return Refuse("TryRepairCityArt", REASON_NOT_UI_THREAD);
	}

	BYTE* pSim = ExeApi::g_cvCityBuildingSim();

	// The handlers queue their messages instead while this is set
	if ((pSim[ExeApi::cvCityBuildingSim_DeferFlags()] & 1) != 0)
	{
		return REASON_BUSY;
	}

	// The engine's hex: x shifted by half the row
	const int iY = kCity.getY();
	const int iX = kCity.getX() - (iY >> 1);
	const int aiHex[3] = { iX, iY, -(iX + iY) };

	const unsigned int uiSlot = ExeApi::cvCityBuildingSim_SlotGrid_GetSlot(
		pSim + ExeApi::cvCityBuildingSim_SlotGrid(), aiHex
	);
	const DWORD dwNumCities =
		*reinterpret_cast<const DWORD*>(
			pSim + ExeApi::cvCityBuildingSim_NumCities()
		);

	if (uiSlot == 0x7FFF || uiSlot >= dwNumCities)
	{
		CUSTOMLOG("Exe: TryRepairCityArt: no art record for %s (%d, %d)",
			kCity.getName().c_str(), kCity.getX(), kCity.getY());
		return REASON_UNAVAILABLE;
	}

	BYTE* pCities = *reinterpret_cast<BYTE**>(
		pSim + ExeApi::cvCityBuildingSim_Cities()
	);
	BYTE* pData = pCities + uiSlot * ExeApi::cvCityBuildingSim_CityDataSize();
	const short* psHex =
		reinterpret_cast<const short*>(pData + ExeApi::CityData_Hex());

	if (pData[ExeApi::CityData_Free()] != 0 || psHex[0] != iX || psHex[1] != iY)
	{
		CUSTOMLOG("Exe: TryRepairCityArt: record %u is not %s's (free %d, hex %d, %d; expected %d, %d)",
			uiSlot, kCity.getName().c_str(),
			static_cast<int>(pData[ExeApi::CityData_Free()]),
			static_cast<int>(psHex[0]), static_cast<int>(psHex[1]),
			iX, iY);
		return REASON_UNAVAILABLE;
	}

	// The engine's art entry for the building (by culture and era), not a
	// BuildingTypes
	int* piPalace =
		reinterpret_cast<int*>(pData + ExeApi::CityData_PalaceArtEntry());
	const int iArtEntry = *piPalace;

	if (iArtEntry == -1)
	{
		return REASON_OK;
	}

	// A building the city has belongs there; the engine replaces the entry
	// itself when that building's art changes
	for (int i = 0; i < GC.getNumBuildingInfos(); ++i)
	{
		const BuildingTypes eBuilding = static_cast<BuildingTypes>(i);
		const CvBuildingEntry* pkBuilding = GC.getBuildingInfo(eBuilding);

		if (
			pkBuilding != NULL
			&& pkBuilding->GetPreferredDisplayPosition() == CITY_ART_PALACE_POSITION
			&& kCity.GetCityBuildings()->GetNumBuilding(eBuilding) > 0
		)
		{
			return REASON_OK;
		}
	}

	// What the engine does when it removes a building from its other
	// positions: clear the record, lay the city out again, remove the model
	*piPalace = -1;
	ExeApi::cvCityBuildingSim_MarkDirty(pSim, aiHex, CITY_ART_DIRTY_PALACE);
	ExeApi::cvCityVisSystem_RemoveWonder(
		ExeApi::g_cvCityVisSystem(),
		pData + ExeApi::CityData_VisHandle(),
		&iArtEntry
	);

	CUSTOMLOG("Exe: TryRepairCityArt: removed art entry %d from %s's Palace position (record %u)",
		iArtEntry, kCity.getName().c_str(), uiSlot);

	return REASON_OK;
}

//------------------------------------------------------------------------------
Exe::Reason Exe::CanReleaseTerrainReserve()
{
	if (!MOD_BIN_HOOKS)
	{
		return REASON_BIN_HOOKS_OFF;
	}

	if (
		!HasSymbols(
			TERRAIN_RESERVE_SYMBOLS,
			_countof(TERRAIN_RESERVE_SYMBOLS)
		)
	)
	{
		return REASON_UNSUPPORTED_EXE;
	}

	return REASON_OK;
}

Exe::Reason Exe::TryReleaseTerrainReserve()
{
	const Reason eReason = CanReleaseTerrainReserve();

	if (eReason != REASON_OK)
	{
		return Refuse("TryReleaseTerrainReserve", eReason);
	}

	const DWORD dwSampler =
		reinterpret_cast<DWORD>(ExeApi::g_cvTerrainSampler());
	const DWORD dwWordPool =
		dwSampler + ExeApi::cvTerrainSampler_WordBlocks();
	const DWORD dwBytePool =
		dwSampler + ExeApi::cvTerrainSampler_ByteBlocks();

	const DWORD dwSize = ExeApi::TerrainBlockPool_Size();
	const DWORD dwCapacity = ExeApi::TerrainBlockPool_Capacity();

	// A map still holds blocks: the engine has not shut the last game's
	// terrain down yet
	if (
		ReadDword(dwWordPool + dwSize) != 0
		|| ReadDword(dwBytePool + dwSize) != 0
	)
	{
		return Refuse("TryReleaseTerrainReserve", REASON_BUSY);
	}

	const DWORD dwWords = ReadDword(dwWordPool + dwCapacity);
	const DWORD dwBytes = ReadDword(dwBytePool + dwCapacity);

	if (dwWords == 0 && dwBytes == 0)
	{
		return REASON_OK;
	}

	ExeApi::TerrainBlockPool_ResizeWords(
		reinterpret_cast<void*>(dwWordPool), 0);
	ExeApi::TerrainBlockPool_ResizeBytes(
		reinterpret_cast<void*>(dwBytePool), 0);

	// 16x16 texels per block, 2 bytes and 1 byte per texel
	CUSTOMLOG("Exe: TryReleaseTerrainReserve: freed %u + %u blocks (%u KB), now %u + %u",
		(unsigned int)dwWords, (unsigned int)dwBytes,
		(unsigned int)((dwWords * 512 + dwBytes * 256) / 1024),
		(unsigned int)ReadDword(dwWordPool + dwCapacity),
		(unsigned int)ReadDword(dwBytePool + dwCapacity)
	);

	return REASON_OK;
}

//------------------------------------------------------------------------------
Exe::Reason Exe::CanCompactTerrain()
{
	if (!MOD_BIN_HOOKS)
	{
		return REASON_BIN_HOOKS_OFF;
	}

	if (!HasSymbols(TERRAIN_COMPACT_SYMBOLS, _countof(TERRAIN_COMPACT_SYMBOLS)))
	{
		return REASON_UNSUPPORTED_EXE;
	}

	return REASON_OK;
}

Exe::Reason Exe::TryCompactTerrain()
{
	const Reason eReason = CanCompactTerrain();

	if (eReason != REASON_OK)
	{
		return Refuse("TryCompactTerrain", eReason);
	}

	// The engine builds and reads the terrain on the main thread
	if (gDLL->IsGameCoreThread())
	{
		return Refuse("TryCompactTerrain", REASON_NOT_UI_THREAD);
	}

	const DWORD dwSampler =
		reinterpret_cast<DWORD>(ExeApi::g_cvTerrainSampler());
	const DWORD dwStart = GetTickCount();

	const DWORD dwWordPool = dwSampler + ExeApi::cvTerrainSampler_WordBlocks();
	const DWORD dwBytePool = dwSampler + ExeApi::cvTerrainSampler_ByteBlocks();

	TerrainGridCompaction kWords = {};
	TerrainGridCompaction kBytes = {};
	const Reason eWords = CompactTerrainGrid(dwWordPool, 2, 0, kWords);

	// The byte grid's spare depends on the heights
	const Reason eBytes = eWords == REASON_OK
		? CompactTerrainGrid(dwBytePool, 1, dwWordPool, kBytes)
		: eWords;

	// 2 and 1 bytes per texel
	const unsigned int uiFreedKB =
		((kWords.dwCapacityBefore - kWords.dwCapacity) * TERRAIN_BLOCK_TEXELS * 2
		+ (kBytes.dwCapacityBefore - kBytes.dwCapacity) * TERRAIN_BLOCK_TEXELS) / 1024;

	CUSTOMLOG("Exe: TryCompactTerrain: words %s %u -> %u blocks (capacity %u -> %u), bytes %s %u -> %u blocks (capacity %u -> %u), %u KB freed in %u ms",
		GetReasonName(eWords), (unsigned int)kWords.dwBefore,
		(unsigned int)kWords.dwKept, (unsigned int)kWords.dwCapacityBefore,
		(unsigned int)kWords.dwCapacity,
		GetReasonName(eBytes), (unsigned int)kBytes.dwBefore,
		(unsigned int)kBytes.dwKept, (unsigned int)kBytes.dwCapacityBefore,
		(unsigned int)kBytes.dwCapacity,
		uiFreedKB, (unsigned int)(GetTickCount() - dwStart));

	return eWords;
}

//------------------------------------------------------------------------------
Exe::Reason Exe::CanEnableTunerInMultiplayer()
{
	if (!MOD_BIN_HOOKS)
	{
		return REASON_BIN_HOOKS_OFF;
	}

	if (!HasSymbols(TUNER_SYMBOLS, _countof(TUNER_SYMBOLS)))
	{
		return REASON_UNSUPPORTED_EXE;
	}

	if (!GC.getGame().isGameMultiPlayer())
	{
		return REASON_NOT_MULTIPLAYER;
	}

	if (*ExeApi::g_bEnableTuner() == 0)
	{
		return REASON_TUNER_OFF;
	}

	const BYTE* pListener = FindTunerListener();

	if (pListener == NULL)
	{
		return REASON_UNAVAILABLE;
	}

	if (IsTunerListening(pListener))
	{
		return REASON_ALREADY_ENABLED;
	}

	return REASON_OK;
}

Exe::Reason Exe::TryEnableTunerInMultiplayer()
{
	const Reason eReason = CanEnableTunerInMultiplayer();

	if (eReason != REASON_OK)
	{
		return Refuse("TryEnableTunerInMultiplayer", eReason);
	}

	BYTE* pListener = FindTunerListener();

	if (!ExeApi::cvTunerListener_ExitingMultiplayerStagingRoom(pListener))
	{
		CUSTOMLOG("Exe: the tuner could not bind or listen on its port");

		return Refuse("TryEnableTunerInMultiplayer", REASON_UNAVAILABLE);
	}

	if (!IsTunerListening(pListener))
	{
		return Refuse("TryEnableTunerInMultiplayer", REASON_UNAVAILABLE);
	}

	CUSTOMLOG("Exe: tuner listener %08X reopened",
		(unsigned int)reinterpret_cast<DWORD>(pListener)
	);

	AnnounceTuner();

	return REASON_OK;
}

void Exe::OnGameLoaded()
{
	s_bTunerAnnouncePending = true;
}

void Exe::AnnounceTunerAfterLoad()
{
	if (!s_bTunerAnnouncePending)
	{
		return;
	}

	s_bTunerAnnouncePending = false;

	if (CanEnableTunerInMultiplayer() == REASON_ALREADY_ENABLED)
	{
		AnnounceTuner();
	}
}

//------------------------------------------------------------------------------
namespace
{
// The engine's 1 MB and 4096 draws fit about 450 unit flags, unchecked
const DWORD UI_GROWTH = 4;
const DWORD UI_DATA_SIZE = UI_GROWTH * 1024 * 1024;
const DWORD UI_COMMAND_CAP = UI_GROWTH * 4096;
const DWORD COMMAND_SIZE = 0x20;
const DWORD DATA_ALIGNMENT = 0x10;

enum GrowResult
{
	GROW_DONE,
	GROW_PENDING,
	GROW_FAILED
};

//! A DX11 stream between its two steps
struct StreamGrowth
{
	BYTE* pStream;
	DWORD dwData;
	DWORD dwCommands;
	DWORD dwOldData;
	DWORD dwOldCommands;
};

// Two with stereo 3D
StreamGrowth s_aGrowth[2];

//! DX11 swaps two halves of each buffer every frame; DX9 has one buffer
bool HasHalves()
{
	return ExeSymbols::IsInBuild(EXE_CCommandStream_DataOther);
}

DWORD StreamFieldsEnd()
{
	DWORD dwEnd = std::max(
		ExeApi::CCommandStream_Data(),
		ExeApi::CCommandStream_DataUsed()
	);

	if (HasHalves())
	{
		dwEnd = std::max(dwEnd, ExeApi::CCommandStream_DataOther());
		dwEnd = std::max(dwEnd, ExeApi::CCommandStream_CommandsOther());
	}

	return dwEnd + sizeof(DWORD);
}

DWORD& Field(BYTE* pStream, DWORD dwOffset)
{
	return *reinterpret_cast<DWORD*>(pStream + dwOffset);
}

DWORD Lower(DWORD dwA, DWORD dwB)
{
	return dwA < dwB ? dwA : dwB;
}

bool IsOneBlock(DWORD dwA, DWORD dwB, DWORD dwHalf)
{
	if (dwA == 0 || dwB == 0)
	{
		return false;
	}

	return dwA + dwHalf == dwB || dwB + dwHalf == dwA;
}

bool IsGrown(BYTE* pStream)
{
	const DWORD dwDataSize =
		Field(pStream, ExeApi::CCommandStream_DataSize());
	const DWORD dwCommandCap =
		Field(pStream, ExeApi::CCommandStream_CommandCap());

	return dwDataSize >= UI_DATA_SIZE && dwCommandCap >= UI_COMMAND_CAP;
}

//! Between frames the current buffer is empty and nothing reads it
bool IsCurrentBufferFree(BYTE* pStream)
{
	return Field(pStream, ExeApi::CCommandStream_DataUsed()) == 0
		&& Field(pStream, ExeApi::CCommandStream_CommandCount()) == 0
		&& Field(pStream, ExeApi::CCommandStream_SetCount()) == 0;
}

//! Both blocks, from the allocators the engine frees them with, or neither
bool AllocateBlocks(
	BYTE* pStream,
	DWORD dwDataSize,
	DWORD dwCommandsSize,
	void*& pData,
	void*& pCommands
)
{
	pData = ExeApi::FireMallocAlignedNoTracking(dwDataSize, DATA_ALIGNMENT);
	pCommands = ExeApi::operator_new_array(dwCommandsSize);

	if (pData != NULL && pCommands != NULL)
	{
		return true;
	}

	CUSTOMLOG("Exe: CCommandStream %08X: out of memory",
		(unsigned int)reinterpret_cast<DWORD>(pStream)
	);

	if (pData != NULL)
	{
		ExeApi::FireFreeAlignedNoTracking(pData);
	}

	if (pCommands != NULL)
	{
		ExeApi::operator_delete_array(pCommands);
	}

	return false;
}

void FinishGrowth(BYTE* pStream, void* pOldData, void* pOldCommands)
{
	Field(pStream, ExeApi::CCommandStream_DataSize()) = UI_DATA_SIZE;
	Field(pStream, ExeApi::CCommandStream_CommandCap()) = UI_COMMAND_CAP;
	ExeApi::FireFreeAlignedNoTracking(pOldData);
	ExeApi::operator_delete_array(pOldCommands);

	CUSTOMLOG("Exe: CCommandStream %08X grown to %u bytes and %u commands",
		(unsigned int)reinterpret_cast<DWORD>(pStream),
		(unsigned int)UI_DATA_SIZE,
		(unsigned int)UI_COMMAND_CAP
	);
}

StreamGrowth* FindGrowth(BYTE* pStream)
{
	for (unsigned int i = 0; i < _countof(s_aGrowth); ++i)
	{
		if (s_aGrowth[i].pStream == pStream)
		{
			return &s_aGrowth[i];
		}
	}

	return NULL;
}

StreamGrowth* StartGrowth(BYTE* pStream)
{
	const DWORD dwDataSize =
		Field(pStream, ExeApi::CCommandStream_DataSize());
	const DWORD dwCommandCap =
		Field(pStream, ExeApi::CCommandStream_CommandCap());
	const DWORD dwData = Field(pStream, ExeApi::CCommandStream_Data());
	const DWORD dwDataOther =
		Field(pStream, ExeApi::CCommandStream_DataOther());
	const DWORD dwCommands =
		Field(pStream, ExeApi::CCommandStream_Commands());
	const DWORD dwCommandsOther =
		Field(pStream, ExeApi::CCommandStream_CommandsOther());

	const DWORD dwCommandsSize = dwCommandCap * COMMAND_SIZE;

	if (
		!IsOneBlock(dwData, dwDataOther, dwDataSize)
		|| !IsOneBlock(dwCommands, dwCommandsOther, dwCommandsSize)
	)
	{
		CUSTOMLOG("Exe: CCommandStream %08X has an unexpected layout",
			(unsigned int)reinterpret_cast<DWORD>(pStream)
		);
		return NULL;
	}

	StreamGrowth* pGrowth = FindGrowth(NULL);

	if (pGrowth == NULL)
	{
		return NULL;
	}

	void* pData = NULL;
	void* pCommands = NULL;

	if (
		!AllocateBlocks(
			pStream,
			2 * UI_DATA_SIZE,
			2 * UI_COMMAND_CAP * COMMAND_SIZE,
			pData,
			pCommands
		)
	)
	{
		return NULL;
	}

	pGrowth->pStream = pStream;
	pGrowth->dwData = reinterpret_cast<DWORD>(pData);
	pGrowth->dwCommands = reinterpret_cast<DWORD>(pCommands);
	pGrowth->dwOldData = Lower(dwData, dwDataOther);
	pGrowth->dwOldCommands = Lower(dwCommands, dwCommandsOther);

	return pGrowth;
}

GrowResult GrowSingleStream(BYTE* pStream)
{
	if (!IsCurrentBufferFree(pStream))
	{
		return GROW_PENDING;
	}

	void* pData = NULL;
	void* pCommands = NULL;

	if (
		!AllocateBlocks(
			pStream,
			UI_DATA_SIZE,
			UI_COMMAND_CAP * COMMAND_SIZE,
			pData,
			pCommands
		)
	)
	{
		return GROW_FAILED;
	}

	DWORD& dwData = Field(pStream, ExeApi::CCommandStream_Data());
	DWORD& dwCommands = Field(pStream, ExeApi::CCommandStream_Commands());
	void* pOldData = reinterpret_cast<void*>(dwData);
	void* pOldCommands = reinterpret_cast<void*>(dwCommands);

	dwData = reinterpret_cast<DWORD>(pData);
	dwCommands = reinterpret_cast<DWORD>(pCommands);
	FinishGrowth(pStream, pOldData, pOldCommands);

	return GROW_DONE;
}

//! DX11: one half per call, a frame apart. In between, the engine's
//! destructor would free a wrong pointer, but it only runs at exit.
GrowResult GrowStream(BYTE* pStream)
{
	if (IsGrown(pStream))
	{
		return GROW_DONE;
	}

	if (!HasHalves())
	{
		return GrowSingleStream(pStream);
	}

	StreamGrowth* pGrowth = FindGrowth(pStream);

	if (pGrowth == NULL)
	{
		pGrowth = StartGrowth(pStream);

		if (pGrowth == NULL)
		{
			return GROW_FAILED;
		}
	}

	if (!IsCurrentBufferFree(pStream))
	{
		return GROW_PENDING;
	}

	const DWORD aData[2] =
	{
		pGrowth->dwData,
		pGrowth->dwData + UI_DATA_SIZE
	};
	const DWORD aCommands[2] =
	{
		pGrowth->dwCommands,
		pGrowth->dwCommands + UI_COMMAND_CAP * COMMAND_SIZE
	};

	DWORD& dwData = Field(pStream, ExeApi::CCommandStream_Data());
	DWORD& dwCommands = Field(pStream, ExeApi::CCommandStream_Commands());
	const DWORD dwDataOther =
		Field(pStream, ExeApi::CCommandStream_DataOther());

	if (dwData != aData[0] && dwData != aData[1])
	{
		const int iHalf = dwDataOther == aData[0] ? 1 : 0;
		dwData = aData[iHalf];
		dwCommands = aCommands[iHalf];
	}

	if (dwDataOther != aData[0] && dwDataOther != aData[1])
	{
		return GROW_PENDING;
	}

	// Both halves are new: nothing refers to the old blocks any more
	FinishGrowth(
		pStream,
		reinterpret_cast<void*>(pGrowth->dwOldData),
		reinterpret_cast<void*>(pGrowth->dwOldCommands)
	);
	pGrowth->pStream = NULL;

	return GROW_DONE;
}
} // namespace

//------------------------------------------------------------------------------
Exe::Reason Exe::CanGrowUICommandStream()
{
	if (!MOD_BIN_HOOKS)
	{
		return REASON_BIN_HOOKS_OFF;
	}

	// Its frame end also copies the data into a 1 MB GPU buffer
	if (ExeBuild::GetType() == ExeBuild::TABLET)
	{
		return REASON_NOT_IMPLEMENTED;
	}

	if (
		!HasSymbols(
			UI_COMMAND_STREAM_SYMBOLS,
			_countof(UI_COMMAND_STREAM_SYMBOLS)
		)
	)
	{
		return REASON_UNSUPPORTED_EXE;
	}

	if (
		HasHalves()
		&& !HasSymbols(
			UI_COMMAND_STREAM_HALVES_SYMBOLS,
			_countof(UI_COMMAND_STREAM_HALVES_SYMBOLS)
		)
	)
	{
		return REASON_UNSUPPORTED_EXE;
	}

	if (*ExeApi::g_pUIManager() == NULL)
	{
		return REASON_UNAVAILABLE;
	}

	return REASON_OK;
}

Exe::Reason Exe::TryGrowUICommandStream()
{
	const Reason eReason = CanGrowUICommandStream();

	if (eReason != REASON_OK)
	{
		return Refuse("TryGrowUICommandStream", eReason);
	}

	BYTE* pUIManager = static_cast<BYTE*>(*ExeApi::g_pUIManager());
	const DWORD aOffsets[] =
	{
		ExeApi::UIManager_CommandStreamLeft(),
		ExeApi::UIManager_CommandStreamRight(),
		ExeApi::UIManager_CommandStream(),
	};
	const DWORD dwStreamSize = StreamFieldsEnd();

	BYTE* apStreams[_countof(aOffsets)];
	BYTE** const ppStreamsBegin = apStreams;
	BYTE** ppStreamsEnd = apStreams;

	for (unsigned int i = 0; i < _countof(aOffsets); ++i)
	{
		BYTE* const* ppStream =
			reinterpret_cast<BYTE* const*>(pUIManager + aOffsets[i]);

		if (IsBadReadPtr(ppStream, sizeof(BYTE*)))
		{
			return Refuse("TryGrowUICommandStream", REASON_UNAVAILABLE);
		}

		BYTE* pStream = *ppStream;

		if (
			pStream == NULL
			|| std::find(ppStreamsBegin, ppStreamsEnd, pStream) != ppStreamsEnd
		)
		{
			continue;
		}

		if (IsBadWritePtr(pStream, dwStreamSize))
		{
			return Refuse("TryGrowUICommandStream", REASON_UNAVAILABLE);
		}

		*ppStreamsEnd++ = pStream;
	}

	bool bPending = false;

	for (BYTE** pp = ppStreamsBegin; pp != ppStreamsEnd; ++pp)
	{
		const GrowResult eResult = GrowStream(*pp);

		if (eResult == GROW_FAILED)
		{
			return Refuse("TryGrowUICommandStream", REASON_UNAVAILABLE);
		}

		bPending = bPending || eResult == GROW_PENDING;
	}

	return bPending ? REASON_PENDING : REASON_OK;
}

//------------------------------------------------------------------------------
Exe::Reason Exe::CanGetUICommandStreamUsage()
{
	if (
		!HasSymbols(
			UI_COMMAND_STREAM_USAGE_SYMBOLS,
			_countof(UI_COMMAND_STREAM_USAGE_SYMBOLS)
		)
	)
	{
		return REASON_UNSUPPORTED_EXE;
	}

	if (*ExeApi::g_pUIManager() == NULL)
	{
		return REASON_UNAVAILABLE;
	}

	return REASON_OK;
}

Exe::Reason Exe::TryGetUICommandStreamUsage(
	unsigned int& uiUsed,
	unsigned int& uiCapacity
)
{
	const Reason eReason = CanGetUICommandStreamUsage();

	if (eReason != REASON_OK)
	{
		return Refuse("TryGetUICommandStreamUsage", eReason);
	}

	BYTE* pUIManager = static_cast<BYTE*>(*ExeApi::g_pUIManager());
	BYTE* const* ppStream = reinterpret_cast<BYTE* const*>(
		pUIManager + ExeApi::UIManager_CommandStream()
	);
	const DWORD dwFieldsEnd = std::max(
		ExeApi::CCommandStream_DataSize(),
		ExeApi::CCommandStream_DataUsedOther()
	) + sizeof(DWORD);

	if (
		IsBadReadPtr(ppStream, sizeof(BYTE*))
		|| *ppStream == NULL
		|| IsBadReadPtr(*ppStream, dwFieldsEnd)
	)
	{
		return Refuse("TryGetUICommandStreamUsage", REASON_UNAVAILABLE);
	}

	uiUsed = Field(*ppStream, ExeApi::CCommandStream_DataUsedOther());
	uiCapacity = Field(*ppStream, ExeApi::CCommandStream_DataSize());

	return REASON_OK;
}

//------------------------------------------------------------------------------
Exe::Reason Exe::TryReadLocalMachineEventStreamStats(
	LocalMachineEventStreamStats& kStats
)
{
	if (!MOD_BIN_HOOKS)
	{
		return REASON_BIN_HOOKS_OFF;
	}

	if (!HasSymbols(EVENT_STREAM_SYMBOLS, _countof(EVENT_STREAM_SYMBOLS)))
	{
		return REASON_UNSUPPORTED_EXE;
	}

	const DWORD dwChannel = *ExeApi::g_EventSystemLocalMachine();

	if (dwChannel >= NUM_EVENT_CHANNELS)
	{
		return REASON_UNAVAILABLE;
	}

	const DWORD dwOffset = dwChannel * ExeApi::LocalMachineContainer_Size();
	const DWORD dwContainer =
		ExeApi::g_EventSystemLocalMachine_Containers() + dwOffset;
	const DWORD dwBufferSize = ExeApi::LocalMachineContainer_BufferSize();

	kStats.dwSwapCounter = ReadDword(
		dwContainer + ExeApi::LocalMachineContainer_SwapCounter()
	);
	kStats.adwPublishedSize[0] = ReadDword(dwContainer);
	kStats.adwPublishedSize[1] = ReadDword(dwContainer + dwBufferSize);
	kStats.dwBufferCapacity =
		dwBufferSize - ExeApi::LocalMachineContainer_BufferHeaderSize();
	kStats.dwMaxPublishedSize = ReadDword(
		ExeApi::g_EventSystemLocalMachine_MaxPublishedSize() + dwOffset
	);

	return REASON_OK;
}
#endif // VP_OUT_OF_PROCESS
