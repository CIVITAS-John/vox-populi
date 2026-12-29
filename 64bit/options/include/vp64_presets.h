// vp64_presets.h - the presets of the in-game options menu (ticket 6111): named sets of option values.
//
// The one place that defines them. Readers: the proxy (proxy_vp64_menu.cpp, VP64.GetPresets of the in-game menu) compiles this
// file; Python tools (the launcher's package, epic 5665) read its rows through tools/installer/option_presets.py, so a row keeps
// the form below: one line, {"Key", {value, value, value}, 0 or 1},
//
// The values are the owner's (2026-12-27, tracker/issues/6111-vp64-options-menu-order-indicator-presets.md; the first
// preset's RoadLayout 1, both ConnectionLook 1, GameEventsOneCrossing, LeanLuaCrossing and BakeFreshFirst 1: 2026-12-28,
// tracker/issues/6121-installer-preset-buttons.md). They change nothing about the table's defaults or a release's shipped values (tools/release/releases/): a preset acts only when the player picks it.
//
// Rules, checked by options/tests/test_options.cpp (TestPresets):
//   - EVERY key of the option table has a row (a new option fails the test until somebody has decided its three values);
//   - a value is in the option's range, or kKeep: the preset leaves the player's own value alone;
//   - Low Spec Mode differs from Fixes Only in the rows marked 1 and in no other: they cost memory, video memory, processor or
//     graphics card time.
// Hand-written, included by both trees' toolchains (no STL, no C++11). SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace Vp64Opt
{
enum { kPresetCount = 3, kKeep = -2147483647 };

struct Preset
{
	const char* id;    // for tools and logs; never shown
	const char* name;  // the button
	const char* text;  // what the menu says before it applies the preset
};

struct PresetRow
{
	const char* key;           // a key of the option table
	int value[kPresetCount];   // in kPresets' order
	int resource;              // 1: the row by which Low Spec Mode lowers the load
};

// in the order the menu shows them
const Preset kPresets[kPresetCount] = {
	{"vern", "Vern's Recommended",
	 "The options Vern plays with: the visual additions, and everything the patch can draw and speed up by now."},
	{"fixes", "Fixes Only",
	 "Looks and plays like the base game, with the patch's fixes and speedups. The visual additions are off."},
	{"lowspec", "Low Spec Mode",
	 "Like Fixes Only, with the smallest load on memory, graphics card and processor. The frame rate is held at 60, and gray "
	 "tiles can show for a moment when the camera moves far."},
};

const PresetRow kPresetRows[] = {
	//                         recommended, Fixes Only, Low Spec; lowers the load
	// the world renderer
	{"BakedTileCameraRadius", {-1, -1, 0}, 1},
	{"WhiteFogMask", {1, 1, 1}, 0},
	{"ServerUnits", {1, 1, 1}, 0},
	{"ServerArc", {1, 0, 0}, 0},
	{"ServerPath", {1, 0, 0}, 0},
	{"ServerFarmFields", {1, 1, 1}, 0},
	{"ServerCities", {1, 1, 0}, 1},
	{"ServerLandmarks", {1, 1, 0}, 1},
	{"ServerCombat", {1, 1, 1}, 0},
	{"ModelStore", {1, 1, 0}, 1},
	{"ServerMinimap", {1, 0, 0}, 0},
	{"TerrainFactor2Grid", {1, 1, 1}, 0},
	// speed
	{"AiUpdateTickMs", {0, 0, 0}, 0},
	{"AiSkipVisualDrain", {1, 1, 1}, 0},
	{"AiDrainUnordered", {1, 1, 1}, 0},
	{"GameEventsOneCrossing", {1, 0, 0}, 0},
	{"HiddenEmbarks", {1, 1, 1}, 0},
	{"RenderFrameJobs", {-1, -1, 0}, 1},
	{"MaxFrameRate", {0, 0, 60}, 1},
	{"PlotYieldsOneCrossing", {1, 1, 1}, 0},
	{"SaveStreamReadAhead", {1, 1, 1}, 0},
	{"LeanLuaCrossing", {1, 1, 1}, 0},
	{"SaveWriteBlocks", {1, 0, 0}, 0},
	{"BackgroundAutosave", {1, 0, 0}, 0},
	{"AutosaveBufferReuse", {1, 0, 0}, 0},
	{"EndTurnQuickTick", {1, 0, 0}, 0},
	{"BakeFreshFirst", {1, 0, 0}, 0},
	{"KeyboardHookThread", {1, 1, 1}, 0},
	{"LeaderScenes", {0, 0, 0}, 0},
	// memory
	{"FreeTerrainReserve", {1, 1, 1}, 0},
	{"PackTerrain", {0, 0, 1}, 1},
	{"LeaderScenesKept", {0, 0, 1}, 1},
	// bug fixes
	{"EnableBugfixes", {1, 1, 1}, 0},
	{"FixUnknownWonderBase", {1, 1, 1}, 0},
	{"FixUnitPlacement", {1, 1, 1}, 0},
	{"FixAirBases", {1, 1, 1}, 0},
	{"FixMinimapUnexplored", {1, 1, 1}, 0},
	{"FixSmoothWheel", {1, 1, 1}, 0},
	{"FixPillageAtOnce", {1, 1, 1}, 0},
	{"FixHitlessCityStrike", {1, 1, 1}, 0},
	{"FixFieldsOverRoads", {1, 1, 1}, 0},
	{"FixWallBuffers", {1, 1, 1}, 0},
	{"FixMusicKeptSound", {1, 1, 1}, 0},
	// visual additions: the last two presets switch them off as a whole and keep the player's picks
	{"EnableVisualAdditions", {1, 0, 0}, 0},
	{"RoadLayout", {1, kKeep, kKeep}, 0},
	{"RoadClearance", {0, kKeep, kKeep}, 0},
	{"RoadJunction", {0, kKeep, kKeep}, 0},
	{"RoadJitter", {2, kKeep, kKeep}, 0},
	{"RoadConnectionLook", {1, kKeep, kKeep}, 0},
	{"RailConnectionLook", {1, kKeep, kKeep}, 0},
	{"RoadConnectionAnyOwner", {1, kKeep, kKeep}, 0},
	{"VisibleAreaOutline", {0, kKeep, kKeep}, 0},
	{"PerimeterGarrisons", {1, kKeep, kKeep}, 0},
	{"ShipsMoored", {0, kKeep, kKeep}, 0},
	{"AirInterceptPatrol", {1, kKeep, kKeep}, 0},
	{"AirRebaseFlight", {1, kKeep, kKeep}, 0},
	{"AirAnimationMaxSeconds", {0, kKeep, kKeep}, 0},
	{"AircraftDamageSmoke", {1, kKeep, kKeep}, 0},
	{"WonderPlacement", {1, kKeep, kKeep}, 0},
	{"QuickCombatAnimations", {0, kKeep, kKeep}, 0},
	{"WarSongsOnly", {1, kKeep, kKeep}, 0},
	{"LeaderWarThemeAtWar", {1, kKeep, kKeep}, 0},
	{"ExperimentBriefMovement", {0, kKeep, kKeep}, 0},
	// gameplay changes: as the visual additions
	{"EnableGameplayChanges", {0, 0, 0}, 0},
	{"DeferAIDiplomacy", {0, kKeep, kKeep}, 0},
	// never changed by a preset: what the machine needs, the logs, a test's own options, and the installer's switch
	{"ServerRenderer", {kKeep, kKeep, kKeep}, 0},
	{"ModelCaptureStaging", {kKeep, kKeep, kKeep}, 0},
	{"ProtonDescriptorHeapOff", {kKeep, kKeep, kKeep}, 0},
	{"GuardsWhenOff", {kKeep, kKeep, kKeep}, 0},
	{"KeepRuns", {kKeep, kKeep, kKeep}, 0},
	{"SyncCheck", {kKeep, kKeep, kKeep}, 0},
};
enum { kPresetRowCount = sizeof(kPresetRows) / sizeof(kPresetRows[0]) };
}  // namespace Vp64Opt
