# The third-party "VP64 Multithreaded AI" build: inventory for the port (epic 5628, ticket 5629)

Written 2026-12-15 23:5x to 2026-12-16 00:5x EST by impl-5629 (account B, workstation), read only: nothing of the
build was run, built or imported, and no game ran (OWNER PLAYS hold). Decision D420 (the owner, 2026-12-15): port the
build change by change, each behind its own key, off by default, promoted only when proven and with the owner's OK.

Nothing from the build's source is copied here. Descriptions are in our own words, with file names and line counts.
Confidence: `[C]` read in the source, `[I]` inferred; no `[L]` (no live runs).

## 0. In brief

- **What it is.** A DLL with about 9,400 added lines over 109 files on top of VP64's gameplay revision `b13925c160f1`,
  plus about 1,100 runtime lines (proxy, server, renderer) on top of VP64 0.1b8h2 (`b3539b0f8`), plus three small Lua
  changes and two content additions. The README gives no measured gain for any item. The author's forum post, which
  the owner relayed on 2026-12-16, claims 39 % less AI turn time for the whole build on one Huge save. Ticket 5630
  tests that claim for the beta 9 gate (D421, section 8.1).
- **The DLL part** is a fork-join executor on a Windows thread pool, with up to 16 lanes. Workers run private copies
  of the path and distance searches on snapshots the game thread takes, and the game thread applies the results in the
  original loop order. Every ticket joins inside the same call, so no worker runs while game state changes `[C]`.
  The fast paths are guarded by "single player only, game-core thread, lock held"; multiplayer always runs stock `[C]`.
  There is no float, no random-number draw and no unordered container in the new files `[C, grep]`. The determinism
  risk is therefore not thread order. It is whether each re-implementation computes exactly what stock does (see 3).
- **The runtime part** adds a background compression of the post-turn autosave. It is nearly the same design as our
  ticket 5032's way (b1), which was measured GO on 2026-11-24 but has no build ticket yet `[C, tracker grep]`. It also
  adds reused save buffers on the server, a shorter tactical yield, a faster first update after End Turn, a terrain
  bake order, and an AI-turn 30 FPS cap.
- **Rules.** No write to the EXE's code (`.text`) anywhere. The autosave item writes **import slots** of the EXE
  (zlib, KERNEL32, MSVCR90), which D228 allows. No Steam API is touched (D65). There are no EXE address tables and no
  EXE-derived data in the zip (D83/D202) `[C]`.
- **Blockers.** (1) The AI-turn 30 FPS cap and the early frame-wait exit live in a compiled `shell_composite.dll` whose
  source is **not** in the source zip. That item cannot be ported, and for a GPL-3 runtime that is a
  corresponding-source question for the author. (2) The receipt names a compiled-zip SHA-256 that differs from the
  release's asset. Neither blocks the DLL items.
- **Recommendation.** Port in 13 children (section 7), about 135 hours of porting and checks in all. Most items are "take after
  measuring". Four items should not be taken: the tactical move reorder (off even in their build), their profiler and
  PGO capture, their extra options file, and the 30 FPS cap (no source). Our own D165 options cover the queue budget.

## 1. Provenance and hashes (acceptance 1)

**Where the copies are now (correction 2026-12-17 23:3x EST, MC, from 5633-5635's hand-backs):** `C:/c5-64bit-work/5629/` (zip, src and ref) no longer exists. Use 5630's copy of the same zip, `C:/c5-64bit-work/5630/zip/` (SHA-256 `ef3800a1...beca98`, checked 2026-12-17 `[C]`), extracted in `C:/c5-64bit-work/5630/src/VP64-Multithreaded-AI-676ffbfeb-source/`. The port's measurement plan is section 8 of this file (there is no `mt-ai-c8.md` section 8.2). The paths in the table below are the 2026-12-15 originals.

| Item | Value |
|---|---|
| Release | `OberjarlMagnus/Experimental-Build-VP64-5.5.1-`, tag `v0.1.0-beta`, "VP64 Multithreaded AI — Vox Populi 5.5.1 / VP64 0.1bh2", published 2026-12-16T02:59:08Z `[C, gh]` |
| Fetched | only `VP64-Multithreaded-AI-676ffbfeb-source.zip`, with `gh release download`, into the empty folder `C:/c5-64bit-work/5629/zip/`; extracted to `C:/c5-64bit-work/5629/src/`. `compiled.zip` (142,422,826 B) was **not** downloaded |
| Source zip | 151,464,675 B, **SHA-256 `ef3800a1c097c4f931485c3acf934ec2c94127241918b0a652ccbc3808beca98`**. This equals GitHub's asset digest: **PASS**. The release has no `SHA256SUMS.txt`, and `source-receipt.json` does not hash the source zip itself |
| Zip contents | 5352 entries, 397,000,342 B unpacked; no absolute or `../` paths; no `.exe/.dll/.lib/.obj/.pdb/.profdata` file `[C]` |
| `source-receipt.json` | gameplay revision `676ffbfebee7553cc105b2d347b886b67c38f841` (fingerprint over 571 files); `upstream_vp64_revision` `b3539b0f8087ba10b6a7db59b3368a15add3d345`; `stock_gameplay_revision` `b13925c160f1cb192779e8df2f21ddb75f11d545`; a locked PGO profile `steam-om.profdata` (7,581,456 B, 30,680 functions; not in the zip); compiled module hashes, among them the new `VP64SteamAutosaveWorker.exe` and `shell_composite.dll`; map and autoplay updates marked "not tested in game" |
| **Discrepancy** | The receipt's `reference_compiled_zip_sha256` (`9c5f3ddb…f817`) does not match the release's `compiled.zip` digest (`34a9ccf5…1820`). This was not investigated further (we do not fetch `compiled.zip`); question Q2 for the author |

**Baselines (acceptance 2).** Neither revision is in this repository. `b3539b0f8` is **VP64 tag 0.1b8h2** in
VoxPopuliTeam/VP64 (docs/mc-log/2026-12-13.md). Both were fetched as tarballs of VoxPopuliTeam/VP64 into
`C:/c5-64bit-work/5629/ref/`: `b13925c` for `gameplay/` (VP64's DLL tree) and `b3539b0` for `runtime/64bit/` (VP64's
`64bit/` folder). `package/` was compared with upstream `Release-5.5.1` (`04dec8a`), with VP64's own packaged files
set apart. Diffs ignore CR at end of line.

## 2. Diffs with line counts (acceptance 2)

### 2.1 `gameplay/` against VP64 `b13925c160f1`

109 files changed in `CvGameCoreDLL_Expansion2/`, **+9,421 / −467**: 64 new and 45 modified. FirePlace: `FDataStream.h`
+43 and `FStlContainerSerialization.h` +19. The only files removed are Win32 binary libraries (`.lib/.obj` of
CvGameCoreDLLUtil, CvGameDatabase, CvWorldBuilderMap, Lua51, CvLocalization, FirePlace); the root files are equal.

New files (lines): LabTrade.inl 547, LabDistance.inl 410, LabStrength.inl 397, LabCpu.inl 378, LabNeighborhood.inl 330,
ArmyPathWorker.inl 273, LabTradeQueue.h 259, LabRouteScore.inl 254, LabGeometry.inl 253, LabNeighborhood.h 198,
ArmyPathBatch.inl 195, LabStrength.h 176, LabDirect.inl 170, LabRankTrace.h 168, LabSightPass.h 166,
BetaH2Targets.inl 146, LabTacticalPlan.inl 139, LabGeometry.h 137, LabMessenger.inl 134, LabFirst.h 121,
LabTradeReuse.h 113, LabSightTrace.h 102, midnight_tactical_yield.inl 100, LabMixedFlood.inl 98, LabTacticalPlan.h 94,
VP64TurnProfiler.inl 91, LabSettlementLand.h 89, VP64TurnProfileCore.h 88, LabThreatGroup.h 88, LabTacticalUnits.h 87,
LabZoneCapture.inl 86, LabRequirementTrace.h 83, LabArmyKeys.h 82, LabPassiveFrame.h 80, PosturePlan.inl 77,
LabSightKernel.h 73, LabCityRoster.h 73, LabDiplomaticTrace.h 67, LabThreatOracle.inl 65, LabWorkProbe.h 62,
LabCpu.h 60, ArmyPathWorker.h 57, LabFloodTrace.h 56, LabTradeTilePlan.h 53, LabRouteScore.h 50, LabTrade.h 48,
LabDistance.h 44, VP64TurnProfiler.h 38, LabClassRequirements.h 34, LabMessenger.h 30, BetaDistance.h 30,
PostureLinks.h 28, LabTradeRange.h 28, LabFogOffsets.h 28, LabSightBatch.h 25, LabTradeCapacity.h 24,
LabDiplomaticRank.h 22, LabTradeRivers.h 21, LabTradeBounds.inl 21, LabTradeRetire.h 20, LabGeometryFoldSwitch.inl 20,
LabRankGuard.h 14, LabWorkPresence.h 13, LabPassive.h 12.

Modified files (+/−): VP64SpeedP4.h 286/1, CvDiplomacyAI.cpp 250/96, CvAStar.cpp 193/20, CvDistanceMap.cpp 166/18,
CvCity.cpp 143/128, CvPlayer.cpp 111/42, VP64SpeedDanger.inl 108/0, CvTradeClasses.cpp 98/28,
CvTacticalAnalysisMap.cpp 90/2, CvReligionClasses.cpp 82/7, CvGameCoreUtils.cpp 77/0, CvPlot.cpp 61/33,
CvTacticalAI.cpp 55/26, CvDllGame.cpp 48/0, Lua/CvLuaGame.cpp 43/0, CvGameCoreUtils.h 34/0, CvGame.cpp 33/0,
CvUnitMovement.cpp 31/30, CvDangerPlots.cpp 28/0, CvPlayerAI.cpp 21/11, CvAStar.h 17/2, CvTacticalAI.h 16/2,
CvGameCoreDLLPCH.h 14/0, CvCityConnections.cpp 12/12, CvDistanceMap.h 10/0, CvHomelandAI.cpp 9/2, CvMilitaryAI.cpp 8/2,
CvCultureClasses.cpp 8/2, CvSpanSerialization.h 6/0, CvMap.cpp 6/0, CvBuildingClasses.cpp 5/1, CvBuildingClasses.h 5/0,
CvCityStrategyAI.cpp 4/1, CvCity.h 2/1, CvEconomicAI.cpp 2/0, CvDllMap.cpp 2/0, CvDiplomacyAI.h 2/0, CvCityAI.cpp 2/0,
CvBuilderTaskingAI.cpp 2/0; 1/0 each: VP64SpeedTrade.inl, CvTradeClasses.h, CvPlot.h, CvGame.h, CvDllTeam.cpp,
CvDllPlayer.cpp.

### 2.2 `runtime/64bit/` against VP64 `b3539b0f8` (tag 0.1b8h2)

19 files, **+1,658 / −582**: deps/dll.lock 4/554 (replaced by their own revision and profile lock); options:
steam_om_options.h 40 (new), vp64_options.h 4/0, vp64_options.cpp 16/0; proxy: gen/gen_runtime.py 19/2,
proxy_options.cpp 5/0, proxy_pacing.cpp 113/5, proxy_shell.cpp 38/0, proxy_update.cpp 4/1, steam_autosave_trace.h 422
(new), steam_background_capture.h 206 (new), steam_background_job.h 373 (new); render: bakeresidency/residency.cpp 99/6;
server: civ5save-tool/civ5save_main.cpp 3/0, remote/srv_rt.cpp 102/14, srv_main.cpp 7/0, srv_options.cpp 5/0,
steam_save_worker.h 56 (new), steam_stored_save_repack.h 142 (new). **`shell/` is unchanged**, and so are `LICENSE`
and the installer's `notices.py`.

### 2.3 `package/`: the author's own changes (against upstream Release-5.5.1, VP64's packaged files set apart)

- `Community Patch/Core Files/Overrides/TechPanel.lua` 29/1: defers the redraw while the panel is hidden and the player
  is not the active human; it also adds counters and a `print`.
- EUI `UnitFlagManager.lua` 23/16: replaces stored unit references with lookups by owner and ID, and fixes a
  nil-carrier error. This is not in VP64 0.1b8h2 `[C, grep]`. EUI `PlotHelpManager.lua` 1/1: an improvement lookup
  that is safe against nil.
- `VP_MODPACK/UI/InGame.lua`: the CP override plus 38 lines (the autoplay hook); `VP64Autoplay.lua` 75 and `.xml` 15
  (new). Content, see 5.
- `package/Maps/Communitu_79a.lua`, `Continental_Drift.lua`: identical to VP 5.5.1's own map scripts; only their place
  (`Assets/Maps`) is new. Content, see 5.
- `shell_composite.ini`: 9 new `[composite]` keys (`ai_cap_monitor`, `ai_turn_30`, `ai_wake_on_ready`, `ai_world_30`,
  `ai_done_event`, `ai_busy_fps`, `ai_follow_camera`, `ai_first_wait_ms`, `ai_visual_budget`).
  `O.M. Experimental.ini` (new) turns on SteamBackgroundAutosaves, SteamReuseAutosaveBuffers and
  SteamFastTacticalHandoff. Modinfo hash lines, `manifest.json`, `purity.tsv`, `release-options.txt` and the
  `shell_composite.sha256` also change.

## 3. How the threaded parts work, and the determinism question

`[C]` unless marked.

- **Executor.** `LabCpu` (LabCpu.h/.inl) runs fork-join batches on the Windows thread pool, with at most 16 lanes. The
  lane count comes from `VP64_MT_THREADS`, or from `VP64_LAB_LANES` (default 16, 8 when the value is invalid). The
  game thread captures plain snapshots (plot flags, owners, costs) before a batch. Each job writes only its own result
  slot, and the game thread applies the slots in the original loop order. `AsyncTicket` overlaps chunks of one call
  (trade rows, distance chunks, land and sea target distances), but every ticket is joined before the call returns.
  So nothing reads game state while the game thread changes it. When the DLL unloads, `LabCpu::Stop` aborts the
  process if the stop fails.
- **Switches.** Each item reads an environment variable through a new `VP64PlayerOption(fallback, ENVKEY)` in
  `CvGameCoreDLLPCH.h`. The compiled default is **on** for almost all items. Values are off / verify (run both, use
  stock's result, count mismatches) / parallel or on. Only `VP64_MT_TACTICAL` (the move reorder) is off. There are
  also about 40 trace variables and PGO capture switches (`VP64_LAB_CAPTURE_PGO`, `LAB_TRAIN_PROFILE`,
  `VP64_LAB_DUMP_AT`).
- **Guards.** The fast paths run only when the game is not multiplayer, on the game-core thread, with the lock held,
  and without `MOD_CORE_DEBUGGING`. The danger first-reach item (G12) also requires AI logging off and debug mode off. Otherwise stock runs.
- **Thread-order hazards: none found.** The new files have no `float` or `double` (one hit, in a comment), no game RNG
  call, and no `unordered_*` container (grep). Results are kept per job index and do not depend on the lane count by
  construction `[I]`. A 1, 8 and 16 lane identity run must confirm this.
- **The real risk is equivalence with stock.** Many items re-code stock logic instead of calling it:
  - `LabDistance::EdgeCost` hard-codes the path-cost scales (percentages of a base of 120). Stock reads them from game
    data, so a mod or a data change would make the two differ.
  - Private heaps have their own tie order ("equal costs keep the first path"). Stock's open list may break ties
    differently.
  - Some items skip work: the reach query's lookup index (`createIndex`), the passive religion spread of minority
    religions, scoring of settle plots, prerequisite checks in `canConstruct`.
  - The approach ranking in diplomacy replaces a stable sort with a count.
  - The sight fast path changes how range-1 border sources add visibility.

  Each item's verify mode is the author's own check. Ours is D24 identity, key on against key off. Any skipped stock
  call that has a side effect (a cache fill, a counter, an RNG draw) would change the game `[I]`. Each child must
  read the stock function it shortcuts.
- **Multiplayer (D398).** The guards force stock in multiplayer, so the network game cannot desync through these
  items `[C]`. A port keeps that rule until a child proves identity across machines.

## 4. One row per change (acceptance 3)

Columns: **Rules** = D228 (a write to the EXE's `.text`/`.rdata` or a code hook) / D65 (the Steam check) / D83-D202 (EXE
address tables or EXE-derived data). For every G row this is "DLL only: no EXE write, no Steam, no EXE data" `[C]`, and
it is written as "clean". **Hours** are porting hours onto the VP64 fork, without the measurement series. **Rec** is one
of: take; take after measuring (TAM); ours equal or better; do not take. Proposed keys are DLL options under
`[Performance]`, off by default. They need the DLL to read `VP64Options.ini`, a mechanism that is child C1's first job,
in place of the build's environment variables (D255: key, installer, `docs/OPTIONS.md`).

### 4.1 DLL (gameplay) rows

| # | Area and files | What it does | README claim | Determinism risk | Rules | Overlap with our work | Proposed key | Hours | Rec |
|---|---|---|---|---|---|---|---|---|---|
| G1 | Executor and switches: LabCpu.h/.inl, CvGameCoreDLLPCH.h, CvGame.cpp (stop, frames), CvDllGame.cpp (notes), LabFirst.h, LabRankGuard.h and the trace headers | The thread pool fork-join described in 3, the option reader and the trace switches | "More work uses CPU worker threads" | Shared state: snapshots are read-only and results are per slot `[C]`; an abort if stopping fails at unload (a crash risk at exit) | clean | None: we have no threaded AI. The fork's existing `VP64_SPEED_*` packages are single-threaded | `[Performance] AiWorkerThreads` = 0 (off) / N lanes; it is the master switch for G2-G10 | 8 | Take (rework: keys from the options file, no environment variables, a clean stop without abort) |
| G2 | Trade routes in parallel: LabTrade.h/.inl, LabTradeQueue.h, LabTradeReuse.h, LabTradeTilePlan.h, LabTradeRivers/Capacity/Retire.h, LabRouteScore.h/.inl, CvTradeClasses.cpp/.h, CvAStar.cpp (private finders), VP64SpeedTrade.inl +1 | Computes the trade path rows from each origin city and the route scores on workers, then inserts them into the cache in order | "trade route searches, route scoring" | Re-coded trade path cost and tie order against CvAStar's trade finder; the cache insert order | clean | **4808/5320 `VP64_SPEED_TRADE`** (ours, in the fork): this builds on it | `[Performance] AiParallelTrade` | 12 | TAM |
| G3 | Trade bounds: LabTradeRange.h, LabTradeBounds.inl, CvTradeClasses.cpp (`UpdateFurthestPossibleTradeRoute`), CvAStar.cpp (skip bound) | Skips path searches whose length bound already exceeds the best range | (part of trade) | Single-threaded. A bound that is not admissible changes which routes exist | clean | 4808 | `[Performance] AiTradeBounds` | 3 | TAM |
| G4 | Distance by path length in parallel: LabDistance.h/.inl, BetaDistance.h, CvDistanceMap.cpp/.h (`ByPathLength::Update`) | Builds the city distance map with private Dijkstra runs on workers (Win64, single player), with a check against stock in verify mode | "some city distance calculations" | **High**: edge costs are hard-coded constants instead of game data; a private heap tie order | clean | None found; 0562's P5/P6 touch the path finder, not the distance maps | `[Performance] AiParallelDistance` | 8 | TAM, after replacing the constants with values read from the game's data |
| G5 | Distance by plots (geometry) in parallel: LabGeometry.h/.inl, LabGeometryFoldSwitch.inl, CvDistanceMap.cpp (`ByPlots::Update`) | Plot-distance maps per owner computed in parallel; a "folded" variant | (as G4) | Low: plain hex distance with a minimum per plot; the tie between equal cities must keep stock's owner and ID order `[I]` | clean | None | `[Performance] AiParallelGeometry` | 5 | TAM |
| G6 | Tactical target distances: BetaH2Targets.inl, CvTacticalAI.cpp/.h (`UpdatePlotDistanceToTarget`, under `VP64_SPEED_P3`) | Land and sea target distances computed as two overlapped jobs from shared map data | "Tactical AI reuses map data for land and naval searches" | Low to medium: two independent floods joined before use | clean | **P3 tactical package** (`speedup-p3-tactical.md`): extends it | `[Performance] AiParallelTacticalTargets` | 5 | TAM |
| G7 | Reach without the lookup index: CvAStar.cpp/.h (`createIndex` skipped), CvTacticalAI.cpp (`GetAllPlotsInReachThisTurnImpl`, iteration sites), CvHomelandAI.cpp (explorer reach) | Callers that only iterate the reachable plots skip building the plot-to-entry index | "skips building lookup tables it doesn't use" | Low if each such caller truly never looks up by plot `[I]`; one missed lookup would be a wrong result | clean | **0562 P5/P6** (path finder): adjacent, not the same | `[Performance] AiReachNoIndex` | 4 | TAM |
| G8 | Mixed flood fast path: LabMixedFlood.inl, CvAStar.cpp (`VP64_SPEED_P5` site, LabCollectReach) | A faster flood for mixed land and sea reach queries under many guards | (not named) | Medium: a re-coded flood | clean | **0562 P5** (ours): a second fast path on our P5 site | `[Performance] AiMixedFlood` | 4 | TAM |
| G9 | Army paths in parallel: ArmyPathBatch.inl, ArmyPathWorker.h/.inl, LabArmyKeys.h, CvMilitaryAI.cpp (`UpdateAttackTargets`) | Army paths from each muster city to the targets, on workers with private finders | (part of "more work on threads") | Medium: private finders must match stock's army path cost and ties | clean | 0562 P7 (homeland and military) | `[Performance] AiParallelArmyPaths` | 8 | TAM |
| G10 | Tactical analysis map: LabNeighborhood.h/.inl, LabStrength.h/.inl, LabZoneCapture.inl, LabThreatOracle.inl, PostureLinks.h, PosturePlan.inl, CvTacticalAnalysisMap.cpp, VP64SpeedP4.h +286 | Zone neighbourhoods and unit strength projection in parallel, with precomputed neighbour links | (part of "more work on threads") | Medium: the strength sums are integers, so the order of summing does not matter `[C: no float]`; zone pairing order | clean | **0562 P4 (5323)**: a direct extension of our P4 | `[Performance] AiParallelZones` | 10 | TAM |
| G11 | Threat rosters: LabThreatGroup.h, LabCityRoster.h, CvCity.cpp/.h (`IsInDangerFromPlayers`), CvDiplomacyAI.cpp (`GetNumberOfThreatenedCities`) | Groups the threatening players once and walks the city ring faster | (not named) | Low to medium: single-threaded restructure | clean | `speedup-danger.md` (danger package) | `[Performance] AiThreatRosters` | 4 | TAM |
| G12 | Danger fog and first reach: LabFogOffsets.h, LabFirst.h, VP64SpeedDanger.inl +108, CvDangerPlots.cpp | Precomputed ring offsets for fog danger; a cache of a unit's first reach while stock has no danger state | (not named) | Medium: the cache must never serve a stale reach; it refuses many flags | clean | **Our danger package** (`VP64SpeedDanger`): extends it | `[Performance] AiDangerFirstReach` | 5 | TAM |
| G13 | Diplomacy: LabDiplomaticRank.h, LabDiplomaticTrace.h, CvDiplomacyAI.cpp/.h | War allies from a precomputed coop-war list ("compact"); approach ranking by a count in place of a stable sort | (not named) | Medium: the count must keep the stable sort's tie order exactly | clean | `turn-time-0967.md` (diplomacy) | `[Performance] AiDiploShortcuts` | 5 | TAM |
| G14 | Settle plot: LabSettlementLand.h, LabRankGuard.h, CvPlayer.cpp (`GetBestSettlePlot`) | Skips re-scoring plots a stated rule rejects; caches the land-mass count | (not named) | Medium: a skipped plot that stock would score with side effects `[I]` | clean | None | `[Performance] AiSettleShortcut` | 3 | TAM |
| G15 | Building prerequisites: LabClassRequirements.h, LabRequirementTrace.h, LabWorkProbe.h, LabWorkPresence.h, CvBuildingClasses.cpp/.h, CvPlayer.cpp (`canConstruct`), CvCultureClasses.cpp, CvCityStrategyAI.cpp | A derived list of prerequisite classes; a great-work probe that skips cities; a purchase shortcut | (not named) | Low to medium: a pure query, if the derived list equals stock's check | clean | None | `[Performance] AiBuildingShortcuts` | 4 | TAM |
| G16 | Passive religion spread: LabPassive.h, LabPassiveFrame.h, CvReligionClasses.cpp | Skips the passive spread of non-majority religions when no trade refresh is pending | (not named) | **Medium to high**: the skipped computation must have no side effect `[I]` | clean | None | `[Performance] AiReligionPassiveSkip` | 3 | TAM |
| G17 | Missions and messengers: LabMessenger.h/.inl, CvPlayerAI.cpp, CvAStar.cpp (node cache early out), CvDangerPlots.cpp (interrupt) | A short list with cached node data around mission plot paths; skips node updates on plots without units | (not named) | Medium | clean | `turn-time-0965.md` (missionary) | `[Performance] AiMissionShortlist` | 4 | TAM |
| G18 | Sight border pass: LabSightKernel.h, LabSightPass.h, LabSightBatch.h, LabSightTrace.h, CvPlot.cpp/.h (`ChangeKnownAdjacentSight`), CvTacticalAI.cpp (`UpdateVisibilityFromBorders`) | A fast pass for range-1 interior sight sources | (not named) | Medium: visibility counts must stay identical | clean | None | `[Performance] AiSightFastPass` | 4 | TAM |
| G19 | Tactical move reorder: LabTacticalPlan.h/.inl, LabTacticalUnits.h, CvTacticalAI.cpp | Reorders the first generation of tactical moves | (not named) | **Changes the game**: the order of AI moves | clean | 5513 (tactical reconsider) | none | — | **Do not take**: off by default in their own build; it changes results |
| G20 | City connections: LabDirect.inl, CvCityConnections.cpp | Direct-route plots returned as a plain list instead of a reachable-plots container | (not named) | Low | clean | None | `[Performance] AiDirectConnections` | 2 | TAM (small; can join C7) |
| G21 | Tactical lock yield: midnight_tactical_yield.inl, CvTacticalAI.cpp; server srv_main.cpp, srv_options.cpp; options `SteamFastTacticalHandoff` | Where the tactical AI yields the lock, it sleeps 0 ms instead of 1 ms when the server sets `VP64_BETAH2_STEAM_FAST_HANDOFF=1` (windowed runs only, not under the headless host). Writes `steam-handoff.log` into the working folder | "shorten waits when tactical AI yields control" | None for results (timing only); more CPU spin | clean | d165 pacing, `AiUpdateTickMs` | `[Performance] TacticalYieldZero` | 2 | TAM (drop the log file) |
| G22 | Save writing in blocks: CvGameCoreUtils.cpp/.h, CvSpanSerialization.h, CvPlot.cpp (`Serialize`), CvDllMap/Player/Team.cpp, CvMap.cpp, FirePlace FDataStream.h, FStlContainerSerialization.h | Scalar arrays and 16-byte plot-team rows written in bulk into the buffered write stream. The save bytes are meant to be identical | "writes save data in larger blocks" | None for the game. The gate is byte identity of saves | clean | **5038** `VP64_SPEED_SAVEBLK` (ours, a superset, never pinned; *added 2026-12-16 by 5640, the inventory had missed it*), **5479** (buffered save reads, upstream #13832), **5032** (saves off the game thread) | `[Performance] SaveWriteBlocks` | 5 | TAM (gate: the save corpus byte-identical). *Ported by 5640: corpus identical, D24 PASS, -45 % serialization grade C ([mt-ai-c8.md](mt-ai-c8.md)); A/B against 5038's SAVEBLK in a follow-up* |
| G23 | Profiler and PGO capture: VP64TurnProfiler.h/.inl, VP64TurnProfileCore.h, Lua/CvLuaGame.cpp +43 (three Lua functions), CvDllGame.cpp, CvGame.cpp | A per-turn update, AI and autosave timer readable from Lua; PGO training capture | — | None | clean | Ours: `perf/turnbench`, `perf/profilekit`, the server's budget counters | none | — | **Ours equal or better** |
| G24 | Unit movement: CvUnitMovement.cpp 31/30 | Small restructure of `VP64P6CostsForMove` | — | None `[I: equivalent]` | clean | **0562 P6** (ours) | none | — | **Ours equal** |

### 4.2 Runtime rows

| # | Area and files | What it does | README claim | Determinism risk | Rules | Overlap | Proposed key | Hours | Rec |
|---|---|---|---|---|---|---|---|---|---|
| R1 | **Background post-turn autosave**: proxy steam_autosave_trace.h, steam_background_capture.h, steam_background_job.h, gen/gen_runtime.py (a scope around the generated `AutoSave`), proxy_options.cpp; server civ5save_main.cpp (`steam-worker` mode), steam_save_worker.h, steam_stored_save_repack.h; options `SteamBackgroundAutosaves` | During the DLL's post-turn autosave only (`AutoSave_Post_<turn>` in `Saves/single/auto`, the VP_MODPACK DLC layout, **EXE build 26577625 only**): the `deflateInit_` slot asks zlib for level 0. The EXE writes a valid stored save. After the file closes, a thread-pool thread starts `VP64SteamAutosaveWorker.exe` in a job object, with the inherited file handles; the worker re-deflates and checks the result. The proxy then publishes it with a POSIX rename over the original. Limits: 30 s, 73 MB, 576 MB free disk. A generation counter under a lock drops the job if the game touches the file meanwhile | "move Steam post-turn save compression and writing to a background worker" | None for the game; a save that is replaced must load the same (the worker inflates and compares) | **D228: import slots only.** It overwrites EXE import address table entries (`zlib1.dll` deflateInit_/deflate/deflateEnd; `KERNEL32` CreateFileW/A, WriteFile, CloseHandle, MoveFileW, DeleteFileW/A; `MSVCR90` _wfopen/fopen, and fwrite/fclose in trace mode) under `VirtualProtect`. Each slot is checked to hold the export's address before the change, so a slot someone else changed is left alone and logged. No code bytes. D65: no Steam API; "Steam" in the names is the EXE build. D83: no addresses | **5032 way (b1)**: our design, measured GO 2026-11-24 (`saves-off-the-game-thread.md` 0, 6b): the same slot and level 0, but the server compresses. No build ticket found `[C, tracker grep]` | `[Performance] BackgroundAutosave` | 14 | **TAM, merged with our (b1) build**: take their file-API capture, mutation lock and repack checks into the (b1) build, decide worker process or server thread there, and extend it to build 4390913 (CEG does not hash the IAT `[I]`; check) |
| R2 | Autosave trace: the same files; options `SteamAutosaveTrace` | Logs the file and zlib calls of a post-turn autosave | (diagnostic) | None | as R1 | Ours: `budget.save_s` | none | — | Do not take (keep as a debug aid inside R1 at most) |
| R3 | Reused autosave buffer: server remote/srv_rt.cpp; options `SteamReuseAutosaveBuffers` | Recognises the generated `AutoSave(initial=false, postTurn=true)` call. Its nested game `Write` streams into one kept memory buffer (up to 64 MB), and the return path sends the bytes without copying them into a string | "reuse save buffers" | None | clean (server only) | 5248 (stream push), 5032 | `[Performance] AutosaveBufferReuse` | 3 | TAM |
| R4 | Their options file: options/include/steam_om_options.h, srv_options.cpp, vp64_options.h/.cpp | Loads a second file, `O.M. Experimental.ini`, which owns three switches; adds four `[Performance]` ids (default 0) | — | — | clean | `VP64Options.ini` (D88/D255) | — | — | **Do not take**: our keys stay in the one options file |
| R5 | Beta End cadence: proxy_pacing.cpp, gen/gen_runtime.py (marks around `sendTurnComplete`, cancels on turn start, active-player change and `sendTurnUnready`) | For up to 350 ms after End Turn returns, with no AI player active and the queue not held, our existing SecsPerTurn vtable replacement returns the short tick. The next update comes sooner. **On by default** (environment variable `C5_RENDER_BETA_END_TRIAL` unset); off under the single-thread host | "request its next update sooner after End Turn" | None (timing) | clean: the vtable replacement and the queue byte are ours already (data writes) | `AiUpdateTickMs`, d165 | `[Performance] EndTurnQuickTick` | 3 | TAM (with a key; their build has none) |
| R6 | AI-turn queue budget: proxy_pacing.cpp (`ai_visual_budget`, default 0) | A budgeted split of the queue B drain at an AI gap, on top of AiSkipVisualDrain 1 | (not named) | None (timing; D242 lockstep must hold) | clean | **AiSkipVisualDrain 2 + AiDrainUnordered** (`d165-pacing-fix-design.md`, `pacing-memory-growth.md`) | none | — | **Ours equal or better**; revisit only if the author shows a gain |
| R7 | AI-turn 30 FPS cap and early frame-wait exit: packaged shell_composite.ini (9 `ai_*` keys), proxy_shell.cpp +38 (looks up the composite export `VPShell_UpdateEdge`), proxy_pacing.cpp (drain marks, `ai_cap_monitor`) | Caps the client at 30 FPS during AI turns, and ends a frame wait early when the simulation is ready | "the DX11 client aims for 30 FPS and can cut a frame wait short" | None for the game; D242 lockstep | Unknown: the code is in the compiled composite only | `[Performance] MaxFrameRate`, 5622 | — | — | **Do not take (blocked)**: the composite's new code is not in the source zip (`VPShell_UpdateEdge` and the `ai_*` keys appear nowhere in `runtime/64bit/shell/`) `[C, grep]`. Re-implement it ourselves if wanted; question Q1 |
| R8 | Terrain bake order: render/src/bakeresidency/residency.cpp | With bake radius −1 (whole map), first-time bakes of land tiles without a cache go before re-bakes of stale ones ("fresh first"). Every 8th slot goes to a visible re-bake ("balanced"). Environment variables `C5_RENDER_BETA_FRESH_FIRST` and `C5_RENDER_BETA_BALANCED_BAKE`, **on when unset** | "adjusts terrain texture scheduling" | None (render only) | clean | residency `staleFirst` (0365), gray tiles (D86) | `[Renderer] BakeFreshFirst` | 4 | TAM (metric: time to no gray tile after a load) |
| R9 | dll.lock: deps/dll.lock | Their revision, fingerprint and profile lock | — | — | — | ours | — | — | Do not take |

### 4.3 Package (Lua) rows

| # | Files | What it does | Rules | Overlap | Proposed key | Hours | Rec |
|---|---|---|---|---|---|---|---|
| P1 | CP override TechPanel.lua 29/1 | Defers the tech panel redraw while it is hidden and not the active human's | clean | 5622 (frame cost); **our shipped own fix `techpanel-hidden` (5415, beta 8), missed by this inventory** | `[Performance] DeferHiddenTechPanel` | 1 | TAM (drop the counters and the `print`). *Corrected 2026-12-16 by 5644: **ours better, not ported**: 5415 defers every hidden refresh, this a strict subset ([mt-ai-c12.md](mt-ai-c12.md) 2)* |
| P2 | EUI UnitFlagManager.lua 23/16, PlotHelpManager.lua 1/1 | Unit flags look units up by owner and ID instead of keeping references; nil-carrier fix; nil-safe improvement lookup | clean | D235 unit-flags guard (EXE side); our EUI copy in VP_MODPACK; *5496's own fix of upstream #13689, the same bug (added 2026-12-16 by 5644)* | none (a bug fix) | 2 | **Take** as a bug fix after a check against our EUI files. *Ported by 5644 as own fixes `eui-unitflags-byid` and `eui-plothelp-improvement`, Release-5.5.1, not shipped; D235 does not cover it ([mt-ai-c12.md](mt-ai-c12.md) 1)* |
| P3 | modinfo hashes, manifest.json, purity.tsv, release-options.txt, shell_composite.sha256 | Their packaging | — | ours | — | — | Do not take |

## 5. Content additions (apart, for the owner; not ported by default)

- **AI Autoplay menu.** `InGame.lua` hook (+38), `VP64Autoplay.lua` 75 and `.xml` 15. Under "Additional Information"
  during the human's turn, it asks for 1 to 999 turns and calls the game's own `Game.SetAIAutoPlay`. It is shown only
  in single player and not in hot seat, and it needs a free major-civ slot `[C]`. It is not tested in game (receipt).
  No DLL change is needed. Question for the owner: offer it as an `[Extras]` visual or UI addition or not.
- **Map scripts.** `Communitu_79a.lua` and `Continental_Drift.lua` are byte-identical to VP 5.5.1's own map scripts
  `[C]`. The build only copies them to `Assets/Maps` so the setup screen lists them. Question for the owner: whether
  the installer should do the same.

## 6. Licence notices and blockers

- `gameplay/License.rtf` and `runtime/License.rtf` equal the base's. `runtime/64bit/LICENSE` is unchanged against
  0.1b8h2 (GPL-3.0-or-later with VP64's section 7 permission for Civilization V, its SDK libraries and the CP/VP DLL).
  The packaged `VP64-LICENSE.txt` and `VP64-NOTICE.txt` are VP64's own, and `notices.py` is unchanged `[C]`. The build
  adds no new third-party component.
- The new files carry no copyright or SPDX line `[C, grep]`. A port keeps the author's name on commits of code taken
  over (AGENTS.md 3; epic 5628), names the origin in `docs/OPTIONS.md` and here, and keeps VP64's licence headers.
- **Blocker B1, the missing composite source.** The README lists the "shell composite" in `runtime/64bit/`, but the
  build's composite behaviour (R7) is in the compiled `shell_composite.dll` only. The runtime is GPL-3, so the source
  of a distributed binary should come with it. This blocks R7 only. Question Q1 goes to the author through the MC
  (nothing is posted outside by this ticket).
- No other blocker. The DLL part is a derivative of VP's DLL licence, and the runtime part of GPL-3 with the same
  section 7 permission, so taking it into VP64 keeps the same licences (legal review D332 rules apply as for any
  outside contribution) `[I]`.

## 7. Proposed child tickets (for the MC to file under 5628)

Each child must: cherry-pick or adapt the code onto the current VP64 fork branch, crediting the author; add its own key
(off; D255: OPTIONS, installer prompt); pass D24 identity with the key on against off; pass the 1, 8 and 16 lane
identity check where threads are used; keep stock in multiplayer; and measure per section 8. Hours are porting plus
functional checks; the measurement series adds about 4 to 6 oldpc hours each.

| Child | Rows | Size | Depends on |
|---|---|---|---|
| C1 executor and DLL keys: LabCpu reworked, the DLL reads `[Performance]` keys from `VP64Options.ini`, lane count, a clean stop, the identity harness (key on/off, lanes 1/8/16) | G1 | 8 h | — |
| C2 trade in parallel and trade bounds | G2, G3 | 15 h | C1 |
| C3 distance maps (path length with costs from game data; geometry) | G4, G5 | 13 h | C1 |
| C4 tactical analysis map and tactical target distances | G6, G10 | 15 h | C1 |
| C5 path finder: reach without the index, mixed flood | G7, G8 | 8 h | — (single-threaded) |
| C6 army paths in parallel | G9 | 8 h | C1 |
| C7a single-threaded shortcuts, danger and sight: threat rosters, danger first reach, sight border pass | G11, G12, G18 | 13 h | — |
| C7b single-threaded shortcuts, AI choices: diplomacy, settle, building prerequisites, passive religion, missions, city connections | G13-G17, G20 | 21 h | — |
| C8 save writing in blocks; the gate is byte identity over the save corpus | G22 | 5 h | — |
| C9 background autosave, merged into the 5032 (b1) build, plus the reused buffer | R1, R3 | 17 h | MC: decide whether this is the (b1) build ticket |
| C10 timing: zero-sleep tactical yield and the quick tick after End Turn (windowed pairs) | G21, R5 | 5 h | — |
| C11 terrain bake order | R8 | 4 h | — |
| C12 Lua: EUI unit flag fix (bug fix), deferred hidden tech panel | P2, P1 | 3 h | — |
| Owner questions: AI Autoplay menu, map scripts in `Assets/Maps` | section 5 | — | owner |

Total about 135 h of porting with checks. Rows not taken: G19, G23, G24, R2, R4, R6, R7 (blocked), R9, P3.

D421 (5630) may take the build's changes into beta 9 as a whole if its gate passes. In that case C1 to C8 become
"put a key on each item and run its identity check" tickets against the taken code, not ports, and their hours fall by
about half `[I]`. The order and the rows stay the same.

## 8. Measurement plan (acceptance 4, per `docs/briefs/PERFORMANCE.md`)

- **Where and how.** Turn time runs on oldpc, the quiet testbed, with the quiet lock held. Each comparison is one
  interleaved series (`perf/tbjobs/series.py`, statistics by `perf/tbjobs/analyze.py`) with **at least 6 runs per
  arm**, arm order rotated, AI logging and statistics logging off. That is grade A. Both arms use **the same build**:
  the key is the only difference, set per arm through the options file. Record oldpc's core count with every series,
  because threaded gains scale with cores. Repeat the threaded children (C2, C3, C4, C6) on the laptop at grade B to
  show how they scale with cores.
- **Every port that touches a hot function is measured with a retrained profile and against the pin** (MC-B #51156, 2026-12-19,
  from 5633's finding, [mt-ai-c2.md](mt-ai-c2.md) 6.1). The item's code can make clang discard the pin's profile of a hot function,
  and then every player pays, keys off included. "The same build" in the point above holds for key against key only; it needs
  one more arm with the pin's release-pgo DLL, and the port's DLL is built with a profile trained on its own source.
- **Setups** (from the turn-time study): the huge save in late game (`--game huge`, to turn 355), where AI time is
  largest; a Large map with 20 majors; and the 43-civ variant (the build's target, D146). Metric: seconds per AI turn
  over the window (the series' turn time), with the server's `budget` split to show where the time moved. Also report
  the commit growth over 10 turns (memory) for C1 to C4 and C9 (64 MB buffer).
- **Explanation.** Profile before and after each threaded child (`perf/profilekit`): the moved function must lose its
  share, and the gain must match it. The executor's wait and join time is reported.
- **Identity (D24) before timing.** Use `run_d10` (runbook) with the key on against key off on the same save over the
  measured window. Statistics must be identical (`tools/d10/statscmp.py`). For threaded children, also run lanes 1
  against 16. In multiplayer the key must have no effect: one pair game on oldpc and the laptop, D419. For C8 and C9,
  compare saves byte for byte over the corpus; for C9, the replaced save must load to the same game.
- **No branch in a hot function for a key that is off** (MC-B #51216, 2026-12-19). A port adds no branch to a function that every
  search or every unit runs: the release build then drops that function's trained PGO profile, and every player pays, also with the
  key off. Give the worker its own copy instead (C3 did so for `CvAStar::Reset`, `mt-ai-c3.md` 6.5). Before the timing, list the functions
  that lost their profile: `grep "hash mismatch" <release build folder>/compile.log`. The 1 % retrain rule counts functions, not their
  weight, and does not catch this. Read on 2026-12-19 in the release logs of the tickets named `[C]`: C2 `Reset`, `CreateChildren`,
  `GetMultiplePaths`; 5639 `FindPathWithCurrentConfiguration`, `UpdateNodeCacheData`, 5638 `GetPlotsInReach`,
  `GetMultiplePaths`, 5637 `Reset`; C1 none. Not checked for 5637 to 5639: which of these come from the port and which from another base.
- **Timing-only items** (C10, C11, P1) are measured windowed on oldpc (no RTSS open, D317): turn hand-back latency
  after End Turn (C10), time to no gray tile after a load (C11), and frame cost during AI turns (P1, with 5622's
  metric).
- **"Proven", for promotion to default.** Four conditions:
  1. A grade A gain whose 95 % interval excludes zero on at least the huge and the Large setups, with no setup worse.
  2. D24 identity PASS, including lanes 1 against 16.
  3. No new crash or assert in one soak of 100 turns on the 43-civ variant.
  4. The owner's OK (D169/D255).

  Until then each key stays off and is offered as experimental.

### 8.1 Notes for 5630 (the whole-build gate, D421), from the source

- With no environment variable set, every DLL item of section 4.1 is **on**, except the tactical move reorder (G19,
  `VP64_MT_TACTICAL` off) and the trace and capture switches. A build from the zip therefore measures the whole set as
  the author ships it `[C]`.
- The executor uses 16 lanes unless `VP64_MT_THREADS` or `VP64_LAB_LANES` says otherwise. Record the machine's core
  count, and do not set either variable, so that the test matches the author's default.
- Only one item, the danger first-reach cache (G12), switches itself off when AI logging is on or debug mode is set
  `[C, grep]`. Run AI logging off anyway (PERFORMANCE.md).
- The runtime items (R1, R3, R5, R8, G21's server switch) are not in the DLL. In a "DLL alone" comparison only G21's
  1 ms sleep remains, because the server does not set `VP64_BETAH2_STEAM_FAST_HANDOFF`. R5 and R8 are on by default
  only in their proxy and renderer.
- The build's `deps/dll.lock` points to its own profile (`steam-om.profdata`, not in the zip). Build both sides with
  our profile handling, or both without PGO.

## 9. Questions for the author (for the MC; nothing is posted outside by this ticket)

- **Q1.** The source of `shell_composite.dll` as shipped: the `ai_*` keys and the `VPShell_UpdateEdge` export are not in
  the source zip.
- **Q2.** `source-receipt.json`'s `reference_compiled_zip_sha256` differs from the release's `compiled.zip` digest:
  which zip does the receipt describe?
- **Q3.** For the forum claim of 39 % (12-player Huge, turns 202 to 222, H1 against the build): the machine's cores,
  the number of runs, and whether AI logging was off.
- **Q4.** Was the build's verify mode run with every item set to verify, and did it report zero mismatches over a game?

## 10. Not verified

- No item was built or timed, and no gain is shown (the README states none either).
- The equivalence of each re-implementation with stock (section 3) is only read, not run. The side-effect questions
  for G14 and G16 are open.
- Whether CEG on build 4390913 hashes the EXE's import table (relevant if R1 is extended to that build) was not
  checked here.
- The `package/` comparison used upstream Release-5.5.1, not the exact 0.1b8h2 installer layout. VP64's own packaged
  files were recognised by name, not diffed file by file.

Inventory, measurements and what was taken: to be written by 5629 and the children of 5628.

## 11. D421 gate (ticket 5630, impl-5630, 2026-12-16)

The owner's D421: beta 9 waits for this measurement; if the build's AI turn time is at least 19.5 % lower than 0.1b8h2's
(H2) with identical games, its changes go into beta 9. This section measures **the DLL alone** (same server, same data,
headless). Marks: `[C]` read in code or records, `[L]` measured, `[I]` inferred.

### Inputs `[C]`

- **Source**: the release's source zip `VP64-Multithreaded-AI-676ffbfeb-source.zip`, SHA-256 `ef3800a1c097c4f9...`
  (151,464,675 B; the same bytes as 5629's download). Never compiled.zip. Extracted by a script outside the folder that
  refuses absolute and `..` members (5,352 members, 0 refused). Its `source-receipt.json` names `stock_gameplay_revision`
  `b13925c160f1` = H2's VP 5.5.1 pin, and lists its own compiled DLLs and a profile `steam-om.profdata` (not in the zip;
  not used).
- **A** = their `gameplay/` folder laid over a worktree of `b13925c16` in my own fork clone (local scratch branch
  `scratch/5630-mtai`, `c9ee859a2`, never pushed): 111 files changed, +9,483 / -467 lines after line-ending
  normalisation; no file of the pin removed (their tree lacks only the mod folders and `lib/` binaries, which the DLL
  build does not read). New files `Lab*.h/.inl`, `ArmyPath*`, `Beta*`, `Posture*`, `VP64TurnProfile*`; changed
  `CvAStar`, `CvDiplomacyAI`, `CvCity`, `CvDistanceMap`, `CvTradeClasses`, `CvTacticalAI`, `CvPlayer`, and the save
  writers (`FDataStream.h`, `FStlContainerSerialization.h`, `CvSpanSerialization.h`: arrays of plain integers written as one
  block, `MidnightSaveArrays::TryWrite`).
- **Switches**: every feature reads an environment variable with a built-in player default (`VP64PlayerOption` in
  `CvGameCoreDLLPCH.h`); no runtime file of the build sets them. Default worker lanes `VP64_LAB_LANES` = 16
  (`LabCpu.inl` `Threads()`, MaxLanes 16, a Windows thread pool; not clamped to the machine). The job unsets every
  `VP64_MT_*` / `VP64_LAB_*` variable, so A ran at the player default: 16 lanes.
- **B** = `b13925c16` from VP64 (`x64-0.1b8h2-pins`, fetched into my own `--shared` clone of `5381/fork`, which lacks it).
- **Builder**: `tools/x64-dll/build.py --unlocked --stubs keep/pins-5.5/deps-x64-release/stubs --jobs 8`, the same for
  both (`perf/evidence/5630/build_5630.sh`). Both get the same 19 marker defines (beta 8's). Their source needs none of
  their build scripts or EXE tables to build.
- **Server and data**: `server.exe` `ee255619` and the x64 libraries of 5423's inputs (CvGameDatabase_x64 `0e2592b9`,
  CvLocalization_x64 `946173c3`, lua51_x64 `30724d6d`: the same hashes the third-party receipt lists for its own), VP 5.5.1
  test data of 5381 (database `0cd339f2`, localization `b2244abc`, game folder 7,095 files `c706a197`). AI logging off,
  statistics logging on.
- **Game**: the turn-time study's H spec (`perf/turnstudy/scenarios/H-huge-cdrift.spec.json`: Continental Drift, Huge,
  12 majors, 24 city states, Emperor, seeds 4380/4381). The study's own save `TS0438-H-T300` is VP 5.4.8 and no 5.4.8 save
  loads on a 5.5 DLL (memory-cache-matrix.md); 5104's Huge 12-major 5.5 save no longer exists. So the job played the H
  spec on VP 5.5.1 with B's fast DLL from turn 0 to 200 (278 s on oldpc) and saved **`H551-T200.Civ5Save`**, SHA-256
  `3229379ca7d46424c6c9c59fe25bcf3daa153f75fc247635af04e7a99e803cb3`, map 140 x 88, 12 of 12 majors alive (5-14 cities
  each). Kept at `F:/c5-64bit-work/5630/saves/` (outside git).

### Provisional series: fast builds `[L, oldpc job 20261216-002358-f36d, 2026-12-16 00:30-00:40 EST]`

Both arms `fast` (release flags without LTO, no PGO; marked not for timing): A `02bdf627...`, B `5e46efc8...`. The OWNER
PLAYS hold barred LTO on the workstation, so this came first. oldpc (i7-6700K, 4 cores / 8 threads), quiet job on MC-B's
grant #44594, alone, foreign cores 0.115 (MsMpEng), windowcheck flagged 0 of 6. Timed turns 201-220 from H551-T200, 3
rounds interleaved (`perf/tbjobs/series.py` through `job5630.py`), seconds per AI turn = server `turn-times.tsv` mean.

| Arm | s/turn mean | sd | cv | 95 % CI | boot+load | peak WS | machine CPU |
|---|---|---|---|---|---|---|---|
| A (their DLL, 16 lanes) | 3.829 | 0.011 | 0.30 % | 3.801-3.858 | 6.15 s | 346 MB | 18.6 % |
| B (H2's pin) | 4.735 | 0.015 | 0.32 % | 4.697-4.773 | 7.05 s | 246 MB | 17.8 % |

**A - B = -0.906 s/turn, -19.13 % (95 % CI -19.87 .. -18.39 %)**, detectable 0.031 s. **Games IDENTICAL**: statscmp of
round 1, 15 tables, 218,253 rows, turns 200-221. Machine CPU of A is only 0.8 points above B's (one thread of 8 =
12.5 %): on this machine the worker lanes add little parallel work; most of the gain is single-thread work `[I]`.
Evidence: `perf/evidence/5630/oldpc-f36d/`.

This is not the product form. The verdict is taken on release-pgo (below).

### Product form: release-pgo and plain release `[L, oldpc job 20261216-021100-11bc, 2026-12-16 02:13-02:40 EST]`

Built after the OWNER PLAYS hold lifted (DESK LIFT #44640), each one LTO link through quietlock: **pgoA** `a9ea5deb...`
and **pgoB** `b0b7c59d...` = `--config release-pgo --profile vp64-077dc9808.profdata --profile-unlocked` (0.1b8h2's own
profile, `273a25dc...`; pgoB 13 of 30,168 functions unmatched, as 0.1b8h2's take; pgoA 567 unmatched, 1.88 %, the
build warns RETRAIN), **relA** `25f09be6...` and **relB** `0f560fb3...` = `--config release` (LTO, no profile). pgoB is
not byte-equal to 0.1b8h2's shipped std DLL `cc766ff5...` (other tools commit); same source, same profile, same match
count. Same server, data, save and window as above; 6 rounds of the four arms interleaved, order rotated; MC-B's grant
#44643; alone, foreign cores 0.105 (MsMpEng), windowcheck flagged 2 of 24 runs (same verdicts without them).

| Arm | s/turn mean | sd | cv | 95 % CI | boot+load | peak WS | machine CPU |
|---|---|---|---|---|---|---|---|
| pgoA (theirs, release-pgo, 16 lanes) | 2.618 | 0.007 | 0.26 % | 2.611-2.625 | 4.73 s | 348 MB | 18.1 % |
| pgoB (H2, release-pgo) | 3.203 | 0.011 | 0.35 % | 3.191-3.215 | 5.26 s | 247 MB | 16.6 % |
| relA (theirs, release) | 2.965 | 0.012 | 0.39 % | 2.953-2.977 | 5.11 s | 347 MB | 18.4 % |
| relB (H2, release) | 3.650 | 0.012 | 0.34 % | 3.637-3.663 | 5.71 s | 245 MB | 16.7 % |

- **pgoA - pgoB = -0.585 s/turn, -18.27 % (95 % CI -18.66 .. -17.88 %)**, detectable 0.015 s. Games IDENTICAL
  (statscmp round 1, 15 tables, 218,253 rows).
- relA - relB = -0.686 s/turn, -18.78 % (CI -19.21 .. -18.35 %). Games IDENTICAL.
- PGO helps both alike: H2 -12.2 %, theirs -11.7 %; the unmatched functions cost their build about half a point.
- So three builds of the same pair on oldpc give -19.13 % (fast), -18.78 % (release), -18.27 % (release-pgo): all under
  the 19.5 % line.

### Workstation, release-pgo pair `[L, 2026-12-16 02:13-02:29 EST, grade C]`

MC #44626 asked for the pair on a machine with more threads (the workstation, 32 logical processors). Desk place 61
(SLOT), `perf/evidence/5630/ws_5630.sh` (a local BIN of the same inputs, `quietlock run --take`), 6 rounds. **The machine
was not quiet**: total CPU mean 15.1 %, max 34.4 % (cleanmgr, a Visual Studio BackgroundDownload, taskhostw, a
browser, other agents' Python; `perf/evidence/5630/ws-pgo/disturbance.txt`). pgoA 3.198 s/turn (sd 0.332, cv 10.4 %,
2.887-3.834) against pgoB 3.541 (cv 2.6 %): **-9.7 % (CI -19.9 .. +0.5 %), not significant**. Round 1, before the
disturbances began: -16.9 %. Games IDENTICAL. Their DLL's runs scattered far more than H2's under the same load (cv
10.4 % against 2.6 %) `[I]`: its worker lanes wait on threads the other processes delay. More threads did not show a
larger gain here; a quiet repeat needs another place.

### Where the gain comes from `[I]`

Machine CPU of their DLL is only 1.5 (oldpc, of 8 threads: 12.5 % per thread) and 2.4 (workstation, of 32: 3.1 %
per thread) points above H2's: about 0.1-0.8 of one extra thread on average. So most of the -18 % is less work on the
game thread (the rewritten trade-route, distance, strength and tactical paths), not parallel work. The profile that
would show which change gives what is 5629's and the porting children's work; none was taken here.

### Verdict

**VERDICT: FAIL, -18.27 % (95 % CI -18.66 .. -17.88 %)**: the build's DLL alone, product form (release-pgo with H2's
profile on both sides), cuts the AI turn time by 18.3 % against 0.1b8h2's pin on a quiet 8-thread machine, with
identical games: 1.2 points short of D421's 19.5 %. Plain release -18.8 %, fast -19.1 %, also short. Posted to the MC
2026-12-16 02:4x EST (#44667).

**What the runtime changes could add** (not measured; 5629's items R1, R3, R5, R8 and G21's server switch, section 4):
the build also changes the client side: a 30 FPS cap during AI turns, a zero-ms tactical lock yield in windowed runs
(G21), an early exit from the frame wait (`proxy_pacing.cpp`, 118 lines differ from 0.1b8h2's cut `b2b33bd28`;
`residency.cpp` 105 lines), and autosaves written by a background worker (`steam_background_capture.h`,
`VP64SteamAutosaveWorker.exe`). Bounds from the knowledge base: an autosave holds the main thread about 0.67 s on the
huge save (`saves-off-the-game-thread.md`, grade B); at the default interval of 10 turns that is at most about
0.07 s per AI turn (2 % of the 3.2 s DLL turn here), with an autosave every turn at most about 0.67 s (about 20 %). The
frame cap and the frame-wait exit act on the EXE's time between the DLL's player steps in a live game, which a headless
server does not have; no current measurement of that share on VP 5.5.1 exists, so no number is given. The author's 39 %
(against H1) is a live-client number that includes these and H1 to H2. A full-build measurement needs their runtime
(server, proxy, shell changes) built from their source with our tools and laid like an installer, then live client
runs of both products on the H551-T200 save with the turn-time study's client arm (S4 form) on oldpc: about one working
day, most of it the build and the install check.

### Not verified

- Only one game and window (H551-T200, turns 201-220) and one quiet machine (oldpc). Other phases, map sizes and the
  author's own Communitas save were not run.
- The workstation pair is grade C (busy machine).
- Lane counts other than the default 16 were not timed.
- PGO: both arms used H2's profile; a profile trained on their code was not made (it would be the ported form's).
- Their game data (`package/`) was not used: both arms read VP 5.5.1's test database.
- D24 (x64 against the 32-bit twin) was not run; identity here is A against B over 21 turns, three times (fast,
  release, release-pgo) on oldpc and once on the workstation.

### Commands `[C]`

`bash perf/evidence/5630/build_5630.sh fastA fastB pgoA pgoB relA relB` (fast about 2 min each; LTO 4-8 min each),
`python -I -X utf8 perf/evidence/5630/tb5630.py arms ...` / `inputs ... [--save FILE]`, commit and push, then
`bash perf/evidence/5630/oldpc_go.sh <grant post id> "<name>" <expect-min> -- <job5630.py arguments>` and
`bash perf/evidence/5630/analyze_5630.sh <job id> <ref arm>`; the workstation form: `bash perf/evidence/5630/ws_5630.sh
<name> -- <job5630.py arguments>` (a desk SLOT). Runbook: section "Measure a third-party DLL against a pin".

## 12. The move onto pin batch 6 (ticket 5879, impl-5634, 2026-12-20)

Three changes go in as the last layer of pin batch 6 (5876), features and experiments, every key off by default: the trade path searches (5633, key
AiParallelTrade), the city distance map by path length (5634, AiParallelDistance) and 5844's executor change, on C1's executor (5632, AiWorkerThreads).

- **Commits** `[C]`: 14 on `e90b3913f`, x64 only, head `a8be41c91`, local branch `mt-ai-batch6`; bundle
  `C:/c5-64bit-work/5879/keep/5879-x64-on-e90b3913f-v2.bundle` (sha256 `358a4571fe2f53ed...`, read back in a second clone: same tree). Three are
  OberjarlMagnus's, all under noreply addresses. 5844's change stands once, right after C1. The first bundle (13 commits, without `-v2`) is replaced.
- **How to go on:** `server/evidence/5879/HANDOVER.md` (commands, minutes, what each step must show, traps).
- **What was decided in the picks** `[C]`: C2 and C3 put blocks at the same places of `CvAStar.cpp` (`Reset`, the end of the file) and `CvGame.cpp` (two
  includes, two releases at `uninit`): both stay, C2's first. Both private finders have
  their own copy of `CvAStar::Reset` (C2's since `a8be41c91`, MC-B's yes 2026-12-20), so `CvAStar.cpp` only gains two includes at its end; the copies equal stock's on this pin
  (`reset_guard_5879.py`, run by the replay script). Seven `#line` numbers that git merged without a word were wrong (C1's block in `CvGame.cpp`, 15211;
  six in `CvTradeClasses.cpp`): mended in a commit of their own.
- **AiTradeBounds is taken out of the code** (`87dd92452`, as G5 was), not only left off: `CvAStar::CreateChildren` and the walk in
  `UpdateFurthestPossibleTradeRoute` are stock's again. The names AiTradeBounds and AiParallelGeometry stay in C1's table and do nothing. The counters file
  of C2 has `tested` in place of `bound_tested`, and no `bound_skipped` or `tr7_*`.
- **Against batch 6's picks** `[C]`: its 17 x64 commits in 5876's order (5841, 5867, 5868, 5871, 5832, 5866, 5848, 5847, 5855, 5843, 5854, 5835) go onto
  `e90b3913f` without a conflict, and the layer onto them without a conflict. Two files are shared: `CvDistanceMap.cpp` (5871) and `CvGame.cpp` (5871).
  5871 keeps the map by plots up to date, the layer builds the map by path length; neither calls the other. Four `#line` numbers are wrong afterwards
  (`CvDistanceMap.cpp` 188, 209, 222 become 194, 215, 228; `CvGame.cpp` 15211 becomes 15218). `server/evidence/5879/replay_5879.sh <tree>` picks the
  layer, sets the numbers for whatever the batch then holds, commits them and checks; tried on that rehearsal, exit 0.
- **Proofs owed:** `server/evidence/5879/d24-arms.tsv` (each arm, its environment, games, what it must show), run by `server/evidence/5879/d24place_5879.sh` in three
  places (impl-5879, 2026-12-20): e0 (the fast build against itself, an early warning), d1 (all, workers, dist), d2 (trade, verify, nolanes, l8, l1, l16). 10 to 12 min an arm
  of all three games on a quiet desk, up to 25 on a busy one, four games at a time `[I, from 5757's log: 2,075 s of games in all, the longest chain 480 s; 1,106 s at
  --jobs 2]`; 60 to 105 min in all. Replaced: about 3 h, two games at a time. Memory 0.25 to 0.35 GB a game `[L, 5757]`. D24 with sight or danger keys alone (`sgt`, `dgr`) is 5638's debt: its items are not in this layer.
- **The series "keys off against the pin" needs a control DLL** `[I]`: 5871 changes how a game goes, so batch 6 and `e90b3913f` do not play the same
  turns and their times cannot be set side by side. The control is batch 6 without the layer, linked with the same profile (MC-B, 2026-12-20); it is
  also the DLL that ships if the layer fails a proof.
- **Order of the builds** (B = the batch's last x64 commit, L = B with the layer):
  1. `replay_5879.sh` on B gives L. Keep a branch or tag on B.
  2. One instrumented build of L (`--config pgo-instr`) and one training, keys off (`tools/x64-dll/pgo/train.py`): profile P.
  3. Link 1: L with P, release-pgo. Its D24 arm `off` (no keys) is batch 6's own D24.
  4. Link 2: B with P, release-pgo. Its D24 tiny at least, because it may ship.
  5. D24 of L with the keys (`d24-arms.tsv`), then the series.
- **Trap in link 2** `[I]`: a function that differs between L and B has no profile in B, so the control gets slower and hides a cost of the layer. Since
  AiTradeBounds is out and `Reset` has its private copies, the path finder's hot functions are the same text in both. Left are `UpdateTradePathCache`, the trade
  package's `Validate`, `CvDistanceMapByPathLength::Update` and `CvGame::uninit`, under 0.1 % of the counts. Read the list of discarded profiles in both compile logs all the same.
- **The series:** oldpc, quiet, H551-T200, turns 201 to 220, twelve rounds, arms `ctl` (B) and `off` (L, no keys), about 30 min; with a third arm `all` (L, 8 lanes, both
  keys) about 45 min, which would show the gain of both keys together on the new pin. The rule is committed before the run; proposal: passed when the
  upper end of the 95 % interval of off against ctl is below +0.3 % (twelve rounds gave a half width of 0.2 %). Disturbed runs as in `gain-rule-2.txt`.
- **Rows** for `carry.tsv` and `public-texts.tsv`: `server/evidence/5879/carry-rows.txt`, text only; the hashes are the bundle's and change with the picks.
- **Syntax** `[L, 2026-12-20 12:45, GAP #53432]`: the compiler's front end over `CvAStar.cpp`, `CvTradeClasses.cpp`, `CvGame.cpp` and `CvDistanceMap.cpp` of the
  rehearsal (batch 6 and the layer before C2's own copy of `Reset`, all marker defines): 0 errors, no warning in the layer's files, 24 s (`server/evidence/5879/syntax_5879.py`).
  The commit with C2's copy of `Reset` (the tree of batch 6's mt head `fdab511bc`, 6bb896eac) `[L, 2026-12-20 14:34, GAP #53500]`: the same four files, 0 errors, no warning in
  the layer's files, 14 s (`syntax-a8be41c91.txt`). Batch 6's fast build of that head compiled and linked whole at 14:43 (5876's p1, DLL 9422e20e) `[L]`.
- **Server for the proofs and the series:** `VP64Server.exe` 55b750d0 of `x64-e90b3913-pd29d6e6-pgo`, the one batch 6's own D24 uses. Replaced (2026-12-20): 5634's
  older `server.exe` ee255619.
- **e0, the early warning** `[L, 2026-12-20 15:09 to 15:17, GAP #53547/#53555]`: batch 6's FAST build of the mt head (fdab511bc, DLL 9422e20e, server 55b750d0), new
  games tiny to T100 and standard to T200, huge T350 to T400, each with keys off, `all` (8 lanes, trade and distance) and `verify` (the same, MINJOBS 1, both verify keys).
  stats.db of all and verify against off: IDENTICAL in every game (36,853, 383,859 and 618,252 rows). Counters over the three games: all 7,501 trade calls, 16,269
  batches taken, 96 distance maps all taken; verify 137,898 trade searches and 4,930 distance rows compared, 0 different; refused 0, dropped 0. Off: no item ran.
  It compares x64 with x64 and stats only, no saves, no 32-bit DLL: the D24 proof is d1 and d2 on the release-pgo DLL. Times from it mean nothing (fast build, busy desk).
- **The trap of link 2 was met** `[C, compile logs of 5876's p4, 2026-12-20 15:35]`: with mt's profile, std's (the control's) compile log discards the profile of
  `CvPathFinder::GetMultiplePaths` ("control flow change detected (hash mismatch)", counts up to 112,630,168), beside `UpdateTradePathCache`,
  `CvDistanceMapByPathLength::Update` and one function of the trade package (4 lines). mt's own log has none. The source of `GetMultiplePaths` is the same in both
  (the layer adds to CvAStar.cpp only two `#include`s at the end, and to CvAStar.h two inline functions it does not call); why its control flow hash differs is
  not found `[I: an inlined callee from VP64SpeedTrade.inl, which the layer changes by 25 lines]`. By the rule of 5876's plan this means a second training and
  both links again before any timing, so the mt DLL of p4 is not the one that ships: d1 was not started on it (`wait_d1_5879.sh` checks both logs first).
- **After the second training** (5876's relink #53585, 16:00: both trainings merged; rel, relmt and m43 with 0 functions without a profile) the mt DLL that ships is
  `a10d3d4f` (`5876/arms/mt/bin`); d1 ran on it.
- **d1, D24 of the shipping mt DLL with keys on** `[L, 2026-12-20 16:01 to 16:26, GAP #53586/#53621, x64 a10d3d4f against 32-bit 09b8bcc35 (00bf7f59), server 55b750d0,
  run_d10 --jobs 4 beside batch 6's own D24]`: `all` (tiny, standard, huge) PASS, 751 s, 38,478 trade batches and 208 of 208 distance maps taken; `workers` (tiny) PASS, no item
  ran; `dist` (tiny, standard, huge) PASS, 744 s, 266 of 266 maps taken, no trade item. Refused, dropped and mismatches 0 everywhere. Evidence `server/evidence/5879/d24-d1/`.
- **d2, the same DLL** `[L, 2026-12-20 16:30 to 16:52, GAP #53631]`: `trade` alone (MINJOBS 1; tiny, standard, huge) PASS, 743 s, 58,156 batches taken, no distance
  item; `verify` (tiny, standard) PASS, 405 s, 148,446 trade searches and 8,268 distance rows compared, 0 different; `nolanes` (keys without lanes, tiny) PASS, nothing ran;
  `l8` and `l1` (tiny) PASS in D24, and l1's counters equal l8's but for times. The place ended before `l16` by a fault of its judge, not of the DLL: C2's `t0` to `t32` are
  tick sums per work bucket (`STAT_T0..STAT_T32` count `m_iTicks`), and the judge compared them as counts (mended 2026-12-20; l1 judged again: PASS, `d24-d2/l1-rejudged.txt`).
- **l16** `[L, 2026-12-20 16:54, GAP #53674]`: D24 PASS on tiny, counters equal to l8's but for times. **Every arm of `d24-arms.tsv` has passed on the shipping mt DLL a10d3d4f.**
- **The quiet series on batch 6** `[L, oldpc i7-6700K, 2026-12-20 16:36 to 17:28, TB_GRANT #53634, job 20261220-163630-796a, H551-T200 turns 201 to 220, 12 rounds,
  judged by series-rule.txt (agreed by MC-B #53458 before any DLL was linked)]`: ctl = batch 6 std 7f95dc6e, off = mt a10d3d4f with no key, all = the same with both keys on
  8 lanes; both DLLs with the merged profile of both trainings, 0 functions without a profile and 0 hash mismatches in either compile log. VALID: 12 good runs each,
  11/12/12 left (one ctl run disturbed, 0.156 cores of others), statistics of off identical to ctl and to all (217,613 rows), counters as required, order OK.
  **Point 1: keys off is NOT free: off against ctl +0.66 % (95 % +0.10 to +1.22), a cost SHOWN** (all runs: +0.57 %, +0.01 to +1.14). Point 2: all against ctl
  -2.75 % (-3.07 to -2.44), a gain shown; all against off -3.39 %. By the rule the layer does not ship on this series; MC-B decides. Why the layer costs with every key off
  is not known `[I: the key tests and the layout around the code it adds to CvAStar.cpp, CvTradeClasses.cpp, CvGame.cpp and CvDistanceMap.cpp; 5634's key-off DLL was
  0.24 % slower than 0.1b9h1's]`. Evidence `server/evidence/5879/oldpc-796a/`., saves and loads with the keys on, and the series.

## 13. Why the layer costs with every key off (ticket 5892, impl-5892, 2026-12-20)

Section 12 (the move onto batch 6, ticket 5879; ~~on branch `task-5879-2` until it merges~~ on main, 2026-12-21). Its series (oldpc job
20261220-163630-796a) found **off** (mt `a10d3d4f`, no key) **+0.66 % (95 % +0.10 to +1.22)** against **ctl** (std `7f95dc6e`).
This section finds out why. Step 1, reading only, 2026-12-20 17:00 to 18:00 EST: nothing built, run or timed. Evidence: `server/evidence/5892/`.

### 13.1 The size of the cost in 5879's own series `[L, re-read of oldpc-796a; decides nothing, 5879's rule stands]`

- off is slower than ctl in **all 12 rounds** (per-round off/ctl +0.07 to +1.89 %, median **+0.40 %**). The median runs differ by
  +0.36 %, and the per-turn medians by +0.0 to +0.73 % (19 of 20 turns > 0). So the cost is real, small and spread over every turn.
- The mean of +0.66 % is lifted by four off runs with more foreign load (rounds 4, 9, 10, 12: 0.126 to 0.146 cores, under the
  0.15 bound). A fit of s/turn on the other processes' load (0.33 s per core, both arms) gives **+0.40 %** after the adjustment
  (`reanalyze-5879-796a.txt`). The cost to explain is about **+0.3 to +0.5 %**, about 10 to 15 ms of a 3.08 s turn `[I]`.

### 13.2 What runs with every key off `[C, source of fdab511bc against 90095357a]`

The layer changes six files of the base (+190 lines) and adds six new ones (`VP64MtAi*.h/.inl`):

- `CvTradeClasses.cpp` `UpdateTradePathCache`: a `TradePaths` object per call; per search `Take` (false: no batch) and
  `Check`; the stock search is assigned to a default-built map (`waterpaths = GetMultiplePaths(...)`, a move) where stock
  constructs it in place.
- `CvDistanceMap.cpp` `CvDistanceMapByPathLength::Update`: a `PathBatch` per call; `Build` (false), `Check` per city,
  `CheckEnd`, and a destructor that calls `MaybeFlush`.
- `VP64SpeedTrade.inl` `Validate` (the trade package): a memo test `e.uValidGen == g_s.uMemoGen` at its start and a store
  at its end, **with every key off**; `Entry` has one more field.
- `CvGame.cpp`: the executor's stop at `uninit` (not per turn); `CvAStar.h`: two inline functions (no change of layout).
- **Test counters in the series' off arm** `[C]`: 5879's `job5879.py` sets `VP64_MT_AI_C2_DIR` and `VP64_MT_AI_C3_DIR`
  for **every** arm. In the mt DLL with a counters folder, every `UpdateTradePathCache` call reads `QueryPerformanceCounter`
  around each search, and the C2 and C3 counters files are each **rewritten at most once a second** (fopen "w", about 50
  `fprintf`, fclose). That is roughly 120 small-file rewrites in a 20-turn run, which the player never has. ctl (std) writes
  none. Its cost is not known `[I: 0 to 0.3 %; a file closed on oldpc goes past Defender's scan]`.

### 13.3 What the compiler made of it `[C, the map files and DLLs of 5876's rel (std) and relmt (mt), llvm-objdump 19.1.7, llvm-profdata]`

Both DLLs were linked with the same merged profile (`vp64-5876both.profdata`, `281bbbbd...`, 30,360 functions, 0 unmatched in
either compile log). The profile is IR PGO (`-fprofile-generate`), so each function's profile hash covers the callees that the
pre-inliner put into it in its own translation unit `[C: build.log; I: the mechanism]`.

- **31,660 functions in std and 31,775 in mt; 35 shared functions differ in size, 181 exist only in std, 296 only in mt**
  (`mapdiff-std-mt.txt`). ~~Every function that differs lies on a path the layer touches.~~ Corrected 2026-12-20 by
  section 13.5: the masked disassembly finds 42 shared functions with other code, several with no tie to the layer.
- **`CvAStar::CreateChildren`, `GetBest` and `SanitizeFlags` have new callers.** C2's and C3's private finders
  (`VP64MtAiC2.inl` near line 529 to 546, `VP64MtAiC3.inl` near line 373 to 390) call them. In std each has a single caller,
  `FindPathWithCurrentConfiguration`, which inlines it, and no out-of-line copy remains. In mt an out-of-line `CreateChildren`
  (30,672 B, in plain `.text`) and `GetBest` (528 B) exist, and **`FindPathWithCurrentConfiguration` itself is compiled
  differently: 163,552 B in std, 165,232 B in mt** (33,507 against 33,744 instructions; `calls-std-mt.txt`). Its inlining
  changed: in mt it inlines `SanitizeFlags` and makes 2 out-of-line calls to `CvPlayer::IsAtWarWith`, 1 more to `isAtWar` and
  `CanCrossOcean`, 2 more to `getPlayer`, and 7 fewer to `getTeam`. `CreateChildren` is the hottest code of the DLL: its block counts
  sum to 3.12 G in the profile, against 0.16 G for `GetMultiplePaths` (`profdata-records.txt`). ~~This is the first suspect~~
  **Refuted 2026-12-20 by P2 (section 13.7):** without those call sites `FindPathWithCurrentConfiguration` compiles exactly as in mt.
- **The trade package lost its single caller.** C2's `TakeRow` calls `VP64TradeLookup` and `VP64TradeStore`, and its
  `StoreWouldAnswer` calls `Validate`. In std all of them (and `Cfg`) are inlined into `GetMultiplePaths` (24,704 B). In mt,
  `GetMultiplePaths` is 3,968 B and calls out-of-line `VP64TradeLookup` (4,208 B), `VP64TradeStore` (8,368 B), `Validate`
  (5,472 B) and `Cfg` (1,872 B). That is why the profile holds **two records of `GetMultiplePaths`** (std hash `0x0174489efcbb8ced`,
  230 counters; mt `0x0a1286943314edc3`, 89 counters) and two of `Validate` (15 and 13 counters, the memo's branch). It explains
  the "control flow change" 5879 saw in std's compile log with mt's profile (section 12), which was not explained before `[C: the records; I: the pre-inliner]`.
  `Validate`'s loop runs up to 19 M times in the training. **This is the second suspect** `[I]`.
- Other shared functions compiled differently: `InfluenceCost` 2,912 to 1,312 B (other callees inlined), `HavePotentialTradePath`
  +608, `CvDistanceMapByPathLength::Update` +1,756, `UpdateTradePathCache` +368, `GetImprovementDirectives` -512,
  `ExecuteWorkerMoves` -368, `getYieldWithBuild` -144, and smaller ones `[C]`. Every function placed after them in `.text$hot`
  moves, so the alignment of every hot loop changes too `[C: addresses; I: whether it costs]`.

### 13.4 Plan of the measurement (proposed to MC-B, not run)

Method by PERFORMANCE.md: the static comparison above, completed over every shared function, then **one quiet series and
sampled runs with `perf/sampler/sampler.py`** (Win32 thread suspend and dbghelp from the Windows SDK; raw addresses kept and
read back with `llvm-symbolizer --inlining` against the two PDBs, so that time inside `FindPathWithCurrentConfiguration` is
split by inlined function) `[I: plan]`.

1. **Static, the whole DLL** (workstation, GAP --plain, about 15 min, one core): a normalized disassembly of every shared function
   of both DLLs (addresses masked), the list of functions whose code differs.
2. **The fix as a design, then a build** (own `--shared` clone under `C:/c5-64bit-work/5892`, local only; workstation SLOT,
   about 15 min a build, release-pgo with the same merged profile, LTO, 4 jobs). Rule: **the layer adds no call site to a
   function that stock code inlines**:
   (a) the private finders get their own copies of `CreateChildren`, `GetBest` and `SanitizeFlags`, as they already have of
   `Reset`, with a guard script like `reset_guard_5879.py`;
   (b) the trade package's `Validate` goes back to std's text, and the memo moves to C2's own `StoreWouldAnswer`;
   (c) `TakeRow` reaches the package's lookup and store without a second call site. Either C2 keeps its own copies, or the
   package's functions are marked `__forceinline`, which is accepted only if std then compiles to the same bytes.
   The check comes before any timing: step 1's comparison shows that no shared function differs, and both compile logs show 0
   hash mismatches.
3. **One quiet series on oldpc** (TB_GRANT, about 75 min, hard end 95). H551-T200, turns 201 to 220, 12 rounds, 5879's rule.
   Four arms: **ctl** (std 7f95dc6e); **off** (mt a10d3d4f, no key, **no counters folder**, as the player runs it);
   **offc** (the same with both counters folders, as 5879's off); **fix** (step 2, no key, no counters folder).
   About 54 min of runs, then sampled runs of ctl and off, 4 each at `--interval-ms 2` (about 12 min). The differences give:
   offc - off = the test counters, off - ctl = the code, fix - ctl = what is left after the fix.
4. D24 of the fix (tiny, arms off and all; GAP --plain, about 25 min) before it can replace a10d3d4f, if MC-B wants it.

### 13.5 P1: every shared function, masked disassembly `[C, run 2026-12-20 17:52 under DESK OVERRIDE #53721, GAP --plain, START #53726, END #53728, 43 s, exit 0]`

`server/evidence/5892/disasmdiff.py` over 5876's `rel` (std, 7f95dc6e) and `relmt` (mt, a10d3d4f) with their lld map files:
llvm-objdump 19.1.7 over `.text`, each address given to its function by the map, call and jump targets named by symbol
(`name+?` when not at a symbol start, so split cold parts do not count), rip-relative operands masked, nop, int3 and
whitespace dropped. A second hash with every number masked separates **CODE** (other instructions, operands or callees) from
**NUMBERS** (only offsets differ). Output: `server/evidence/5892/disasmdiff3-std-mt.txt` (the final normalisation; the place's
own run, with the first normalisation, listed 199 and is not kept; two reruns of 55 to 61 s each at below-normal priority
refined it without a new place).

- Functions: std 28,152, mt 28,261, shared 27,969, only std 183, only mt 292. **120 shared functions differ: 42 CODE, 78 NUMBERS.**
- **NUMBERS are thread-local offsets** `[C for CvPlayer::Serialize, I for the rest]`: `Serialize<CvPlayer>` differs in 39 of
  12,958 instructions, each `cmpq %rbx, 0x128(%rax)` against `0x130(%rax)`, the slot in the thread-local block (the layer adds
  thread-local variables, so the block grows by 8 bytes ahead of those slots). No class layout changes: the layer adds no member
  to a game class (it changes no game header except `CvAStar.h`). An offset change costs nothing measurable `[I]`.
- **CODE, the path finder and the trade package** (bytes std to mt): `FindPathWithCurrentConfiguration` 163,552 to 165,232;
  `GetMultiplePaths` 24,704 to 3,968; `HavePotentialTradePath` 20,144 to 20,752; `CvDistanceMapByPathLength::Update` 3,264 to
  5,020; `UpdateTradePathCache` 4,176 to 4,544; `InfluenceCost` 2,912 to 1,312; `CvTwoLayerPathFinder::SanitizeFlags` 928 to 160
  (moved to `.text$unlikely`). Section 13.3 has the causes.
- **CODE, stock functions the layer never calls** (`getYieldWithBuild` 38,880 to 38,736, `ExecuteWorkerMoves` 23,312 to 22,944,
  `GetImprovementDirectives` 22,896 to 22,384, `CvAIOperation::Move`, `CvMinorCivQuest::IsExpired`, `ResolveMeleeCombat`,
  `UnitAttackWithMove`, `AI_promote`, `ConnectPointsForStrategy`, `SpawnBarbarianUnits`, `addFreeUnit`, `GetGatherTolerance`,
  `RespondToCoopWarRequest`, `getNumDefenders`, `ScorePlotBuild`, `CvPlayer::CanEmbark` and smaller ones): **in mt they call small
  accessors out of line that std inlines**: `CvUnit::IsCanDefend` (getNumDefenders 4 calls, ResolveMeleeCombat 1,
  SpawnBarbarianUnits 1), `CvPlayer::CanCrossOcean` (IsExpired, RespondToCoopWarRequest, getYieldWithBuild 2, FPWCC 1),
  `CvTeam::isAtWar` (getYieldWithBuild 2), `getImprovementInfo` and `getRouteInfo` (ExecuteWorkerMoves,
  GetImprovementDirectives), `CvUnit::HasPromotion` (AI_promote), `CvGame::GetClosestCityDistanceInPlots`
  (CvAIOperation::Move) `[C: the calls in --range --lines output]`. The layer calls `CanCrossOcean` and
  `GetClosestCityDistanceInPlots` (C2 `Capture`, C3 line 720) but never `IsCanDefend`, `HasPromotion` or `getRouteInfo`. So the
  accessor effect is **not** only new call sites to those accessors: the link's whole-program inliner decides differently
  over the DLL once the layer's functions are in it. ~~`[I: cause; the exact LLVM step not found]`~~ Found 2026-12-20 by the
  inliner's remarks (section 13.11): the accessors' thresholds, not their costs, moved, because the inliner visits the path finder in another order. Whether the step finder copies
  (section 13.6) remove it is P2's comparison to show.
- Which of these carries the 10 to 15 ms per turn is not known from code alone: the call counts are cheap per call, but
  `getNumDefenders`, `getYieldWithBuild` and the worker functions run often in the AI turn `[I]`. P3's sampled runs attribute it.

### 13.6 P2 prepared, not built (2026-12-20)

Branch `fix-5892` in the local clone `C:/c5-64bit-work/5892/fork` (from fdab511bc; push disabled; not pushed anywhere), commit
392d2453c5:

- (a) `VP64MtAiStep.h`: `VP64MtAiStepFinder : CvStepFinder`, base of both private `Finder`s, with `GetBestPrivate`,
  `CreateChildrenPrivate`, `LinkChildPrivate` and `UpdateDownstreamPrivate`, copies of stock's `GetBest`, `CreateChildren`,
  `LinkChild` and `UpdateDownstreamNodes` for a private finder's case only (own callbacks, so no P14, P5 or P6 branch; no
  extra-children callback, which both `Prepare`s already refuse; no `LogNodeAction`, as the guard refuses
  `MOD_CORE_DEBUGGING`; the open-list package's `m_vp64Open`; `NodeAddedToPath` and `AddStopNodeIfRequired` through
  `CvAStar&`, virtual as in stock). Without `VP64_SPEED_OPENLIST`, or in its verify build, the copies call stock's functions.
  The two `SanitizeFlags()` calls are removed (`CvStepFinder::SanitizeFlags` is empty). The private finders now call none of
  stock's loop steps.
- (b) `VP64SpeedTrade.inl` is batch 6's text again (the `uValidGen` memo of f4d5fad49e removed): with the keys on a stored
  search is validated twice again, a small loss for the key-on path only.
- (c) C2's `TakeRow` and `StoreWouldAnswer` still call `VP64TradeLookup`, `VP64TradeStore`, `Validate` and `Cfg`. A hook in
  `GetMultiplePaths` is not possible without changing its text (a function-scope reference lies between the lookup and the
  store). Left as is until P2's comparison says whether `GetMultiplePaths` still differs.
- (ii) `[[clang::always_inline]]` on C2 `Capture`'s accessor calls: **not done**, because the accessor effect of 13.5 also
  hits accessors the layer never calls; it would not reach the cause.
- Guard `server/evidence/5892/step_guard_5892.py <fork> 90095357a` exits 0 on 392d2453c5 and 1 on fdab511bc (it names all five
  faults there); 5879's `reset_guard_5879.py` still exits 0. The front end alone (`syntax_5879_copy.py`, 5879's `syntax_5879.py`,
  with 5876's `relmt` flags) compiles `CvAStar.cpp` with 0 errors and no warning in the layer's files (41 warnings, all stock), 3 s.
- P2's place (an LTO release-pgo build, after batch 6's landing builds): build fix-5892 with `vp64-5876both.profdata`, check
  both compile logs for hash mismatches, then `disasmdiff.py` std against fix. Pass: no CODE function except those the layer
  must change, and `FindPathWithCurrentConfiguration` the same bytes as std. Then P3 (`job5892.py`, `tb5892.py`: arms ctl, off
  without counters folders, offc with them, fix; 12 rounds; sampled ctl and off runs at 2 ms).

### 13.7 P2: the step finder copies change nothing in stock code `[C, run 2026-12-20 18:13 under DESK OVERRIDE #53741, LTO START #53744, END #53749, 369 s, exit 0]`

`server/evidence/5892/lto_p2_5892.sh`: fix-5892 392d2453c5 built release-pgo (LTO, 4 jobs, `vp64-5876both.profdata`, as 5876
built relmt; 306 s), DLL `c5bff1ad...` (17,304,064 B) in `C:/c5-64bit-work/5892/relfix`, then `disasmdiff.py` std against fix.

- PGO diagnostics: hash mismatch 2 (`VP64MtAiC2::SearchJob` and `VP64MtAiC3::SearchJob`, which inline the changed `Flood`),
  missing 4 (the four new `...Private` functions); all in the layer's own code, which does not run with the keys off
  (`pgo-warnings-fix.txt`). Batch 6's std build had 0 and 0.
- **std against fix: 117 shared functions differ, 44 CODE, 73 NUMBERS** (`disasmdiff-std-fix.txt`; std against mt was 120, 42, 78).
  **`FindPathWithCurrentConfiguration` is 165,232 B in fix, as in mt**, and its masked code is the same as mt's; so are
  `getNumDefenders` and `getYieldWithBuild` (`--range`, mt against fix, 0 differ). Every stock function of section 13.5's CODE
  list is still on the list. New on it: `CvAStar::UpdateDownstreamNodes` 1,216 to 448 B (its one caller now is stock's
  `LinkChild`), `InitializeSingleton` and `CreateMiniDump` (same sizes).
- **Conclusion:** the new call sites of the private finders are **not** the cause of the stock code change, and (a) does not make
  key-off free `[C]`. The change to stock functions that the layer never calls (out-of-line `IsCanDefend`, `CanCrossOcean`,
  `isAtWar`, `getImprovementInfo` and others) remains, so it comes from something the layer adds to the link as a whole `[I]`.
  Explained 2026-12-20 in section 13.11: P2 kept C2's calls of the trade package, the edges that move the inliner's visit order.
  The layer's other changes to stock files: hooks in `CvGame.cpp` (+38 lines), `CvTradeClasses.cpp` (+35), `CvDistanceMap.cpp`
  (+61), the two `RetireSearch` members in `CvAStar.h`, and the C2 and C3 code appended to `CvAStar.cpp`.
- Next, proposed (each an LTO place): (1) the same LTO link of std's and fix's objects with `/mllvm:-pass-remarks-missed=inline`
  (lld-link from each build's `link.rsp`, stderr to a file), to read the inliner's reason for, e.g., `IsCanDefend` in
  `getNumDefenders` in both; build.py has no option for extra link flags, so this is a second link, not part of P2.
  (2) Builds with C2 only and C3 only, to find which part moves the inliner.

### 13.8 Control: three std builds of one source `[C, 2026-12-20 18:3x, single-function comparisons, no place]`

impl-5876 found three release-pgo builds of batch 6 std (90095357a, profile 281bbbbd, 30,360 functions, 0 hash mismatches each)
with different bytes: 7f95dc6e (`build.py --unlocked`, `C:/c5-64bit-work/5876/rel`, stubs `keep/pins-5.5/deps-x64-release/stubs`),
30086056 (`build_all` at tools daf20b29a, `lockbuild/deps-daf20b2/dll`) and 0aed11ea (`build_all` at 764206abc, `lockbuild/deps/dll`,
the layout in `c5-i0/dlls/x64-90095357-p764206a-pgo`); the last two use `lockbuild/deps/stubs`.

- `disasmdiff.py --range`, 7f95dc6e against 0aed11ea: **`FindPathWithCurrentConfiguration`, `GetMultiplePaths`, `getNumDefenders`,
  `getYieldWithBuild` and `InfluenceCost` have the same masked code**; the same against 30086056 for the first, third and fifth.
  mt (a10d3d4f) against 0aed11ea differs in all five exactly as against 7f95dc6e. So the layer's code change is not build-to-build
  variation `[C]`.
- **The std builds differ in layout:** 16.1 M bytes differ between 7f95dc6e and 0aed11ea; function addresses shift from the
  first ones on (`FindPathWithCurrentConfiguration` at 0x1805a0d50 against 0x1805a11f0, +0x4a0), and 221 symbols are only in
  7f95dc6e and 160 only in 0aed11ea (`CvWorldBuilderMap` element allocators and others: other library members or link order,
  for impl-5876 to place) (`mapshift.py`). 30086056 and 0aed11ea have the same addresses for both functions checked.
  Whether layout alone moves the AI turn time by 0.3 to 0.5 % is not known `[I]`; 7f95dc6e (ctl) and a10d3d4f (off) were
  built by the same command and stubs.
- **The whole DLL, std against std** `[C, run 2026-12-20 18:25 under DESK OVERRIDE #53751, GAP --plain, START #53754, END #53756,
  127 s for two runs, exit 0; server/evidence/5892/gap_ctl_5892.sh]`: 7f95dc6e against 0aed11ea (the shipped layout's DLL,
  byte-identical to `lockbuild/deps/dll`): shared 27,941, **623 differ, 606 CODE, 17 NUMBERS**
  (`disasmdiff-std7f95-std0aed.txt`). Against 30086056 the result is line for line the same, so 30086056 and 0aed11ea have the
  same code. The CODE differences are register allocation and stack slots at equal sizes (`AssignHomelandMoves`: one register;
  `CvPlayer::reset`: frame offsets) in serialisation, database caching and AI functions.
  **None of the five functions above, and 41 of mt's 42 CODE functions, are on that list**: the two sets do not overlap.
- **Cause of the std variation:** the closed-library stub libraries. 6 of the 8 differ between `keep/pins-5.5/deps-x64-release/stubs`
  (2026-11-26) and `lockbuild/deps/stubs` (2026-12-20); they are native COFF objects (machine 0x8664, not bitcode), so they
  cannot be inlined, but they change which symbols the LTO link must keep external `[C: hashes, member headers; I: mechanism]`.
  Compiler, linker, MSVC, SDK, flags and profile are the same.
- **What this means for 5879 and 5892** `[I]`: the layer's 42 changed functions are a change of their own, not the build noise.
  But one change to the link's inputs (new stubs) alters 606 other functions' code, so any DLL change moves code generation in
  places of its own, and 5879's +0.40 % is one draw of "a change to the link" as much as a cost of the layer's work. A series of
  std 7f95dc6e against std 0aed11ea (the same source, other stubs) would size that variation on oldpc before more fix work.
- **The series std against std** (accepted by MC-B 2026-12-20, prepared, not run; waits for a TB_GRANT after the evening's pair
  games): `job5892.py --arms ctl,std2 --runs 12 --compares "std2,ctl"`, rule `server/evidence/5892/series-rule-std.txt`, judge
  `judge_5892.py`, about 35 min (5879's three arms took 52 min); the third arm off was left out (+50 % time, the limit was +25 %).
  No fix work until it has spoken. Ran 2026-12-20, section 13.9.

### 13.9 The series std against std `[L, oldpc i7-6700K, 2026-12-20 21:16 to 21:54, TB_GRANT #53825, GRANT START #53826, END #53871, job 20261220-211628-159d]`

H551-T200, turns 201 to 220, 12 rounds, arms ctl (std 7f95dc6e) and std2 (std 0aed11ea), no key, no counters folder, the pin's server
55b750d0; rule `server/evidence/5892/series-rule-std.txt` (written before the timing), judge `judge_5892.py`; evidence
`server/evidence/5892/oldpc-159d/` (verdict.txt, analyze.txt, order.txt, windowcheck-series.txt, the ledger runs).

- Valid: 12 good runs per arm, none disturbed (other processes 0.021 to 0.099 cores, bound 0.15); order OK (each arm first 6 times);
  statistics std2 against ctl IDENTICAL (15 tables, 217,613 rows); job PASS.
- **ctl 3.0713 s per turn, std2 3.0753 s: std2 against ctl +0.13 % (95 % -0.02 to +0.28), no difference shown.** analyze.py:
  +0.0039 s per turn, detectable about 0.0061 s.
- **Verdict by the rule (point 2): the build variation is smaller than 0.30 %, so 5879's key-off cost (+0.40 %, off slower in 12 of
  12 rounds) stands as a cost of the layer** `[L]`. The margin is narrow: the upper end +0.28 % is close to the 0.30 % line.
- ctl here (3.0713 s) and ctl in 5879's series (3.0750 s, the same DLL, same save and turns, 4 h earlier) differ by 0.12 %.
- Limit: one other set of link inputs only (the stub libraries), one machine, one huge save.
- Where this leaves 5892 `[I]`: the cost is real and lies in the code generation the layer causes in stock functions (sections 13.5,
  13.7), not in the private finders' call sites. Next candidates, each an LTO place: an inline-remarks link of std and mt, and builds
  with C2 only and C3 only.

### 13.10 Relinking with the inliner's remarks `[C, 2026-12-20 22:26 to 22:33, DESK OVERRIDE #53905, LTO START #53914, END #53916]`

`server/evidence/5892/relink_remarks_5892.py <build folder> <out>`: lld-link 19.1.7 on a build's existing objects and `link.rsp`
(read only; /OUT, /PDB, /MAP, /IMPLIB moved to `<out>`), build.py's link environment, plus `/mllvm:-pass-remarks=inline
/mllvm:-pass-remarks-missed=inline`. lld-link prints the remarks on its output, one line each, without the word "remark":
`<file>:<line>:0: '<callee>' inlined into '<caller>' with (cost=C, threshold=T) at callsite ...` or `... not inlined into ...
because too costly to inline (cost=C, threshold=T)`. `-pass-remarks-with-hotness` is **not** an lld-link option (exit 1 at once,
first attempt under #53885, END #53893).

- std (5876 `rel`): 361 s, 313,138 output lines, 304,566 of them inline remarks; `C:/c5-64bit-work/5892/remarks2/rel/remarks.txt.gz`
  (3.9 MB). Example: `IsCanDefend` is inlined into `getNumDefenders` at 4 call sites, cost 90, threshold 325.
- **A relink is not bit-exact** `[C]`: the relinked DLL (a8b3efdd) differs from the build's own (7f95dc6e) in 22 bytes: the time
  stamp and the debug directory (19), and 3 bytes of code in `HomelandAIHelpers::ScoreAirBase`+0x3e2, a compare whose two memory
  operands are swapped (`cmp 0xf0(%rax)` against `0xf8(%rax)` and back; the result is the same). Whether the remarks flags or the LTO
  link itself cause it is not known `[I]`. Anyone reading a relink's code as the build's own must compare it first
  (`disasmdiff.py`); for the remarks the difference does not matter.
- mt (5876 `relmt`): ~~not yet run~~ run 2026-12-20 22:46 to 22:53 (DESK OVERRIDE #53921, LTO START #53922, END #53934, 374 s, exit 0):
  313,901 output lines, 305,268 inline remarks, `C:/c5-64bit-work/5892/remarks2/relmt/remarks.txt.gz`. The relinked DLL (866ec2da)
  differs from the build's own (a10d3d4f) in 23 bytes: 20 in the time stamp and debug directory, 3 of code at file offset 0x4dc8b2,
  the same kind as std's. Read in section 13.11.

### 13.11 Why the inliner decides differently: the accessors' profile counts drain in another order `[C: the remarks of both relinks, impl-5892b for impl-5892, 2026-12-20 23:00 to 23:30; I where marked]`

Inputs: `C:/c5-64bit-work/5892/remarks2/rel/remarks.txt.gz` (std, section 13.10) and `.../relmt/remarks.txt.gz` (mt). Offline, about
9 s each, no place: `remarks_5892.py`, `remarks_classify_5892.py` (output `server/evidence/5892/remarks-classify-std-mt.txt`) and
`remarks_order_5892.py` (output `remarks-order-std-mt.txt`). The remarks are printed in the order in which the link's bottom-up
(CGSCC) inliner visits the callers, so a remark's line number is its place in that order `[C: the first 31,880 lines of the two files are the
same but for one line that moves; I: that the printed order is the visit order]`.

- **Pairs.** std has 99,358 (callee, caller) pairs, mt 99,741; 52 only in std, 435 only in mt (310 of them name a layer function).
  Of the pairs in both, 57 decide differently: **29 only the threshold moved, 4 the cost and the threshold, 1 only the cost**, and
  23 only the number of call sites (the layer's own sites and assert lines in the path finder and the trade code).
- **Question 1, the cost or the threshold: the threshold.** Each accessor of section 13.5 has the same cost in both builds
  (IsCanDefend 90, CanCrossOcean 150, isAtWar 85, CvUnitPromotions::HasPromotion 190, getImprovementInfo 150, getRouteInfo 130,
  GetClosestCityDistanceInPlots 50). At the sites that change, the threshold falls from **325 to 45** (17 pairs 325 to 45, 3 pairs
  325/45 to 45). Inlined sites, std to mt: IsCanDefend into getNumDefenders 4 of 4 to 0 of 4, into canPlaceCombatUnit 2/2 to 0/2,
  into ResolveMeleeCombat, SpawnBarbarianUnits, UnitAttackWithMove and addFreeUnit 1 to 0; CanCrossOcean into getYieldWithBuild
  2/2 to 0/2, into IsExpired, RespondToCoopWarRequest, GetStrategicValue and FindPathWithCurrentConfiguration 1 to 0; isAtWar into
  getYieldWithBuild 2/2 to 0/2 and GetStrategicValue 1 to 0; getImprovementInfo into GetImprovementDirectives 6/6 to 1/6,
  ExecuteWorkerMoves 4/4 to 1/4, ScorePlotBuild 1 to 0; getRouteInfo into AddRemoveRouteDirective 1 to 0; HasPromotion into
  AI_promote 12/12 to 11/12; GetClosestCityDistanceInPlots into PlotArmyMovesCombat 1 to 0. The other way (more inlined in mt): 8
  pairs, e.g. IsNaturalWonder and getFeatureInfo into InfluenceCost (45 to 325). The one cost change between stock functions,
  countCivTeamsEverAlive into its Lua wrapper (80 to 40), follows from getTeam no longer being inlined into it.
- **Question 2, which accessors grew: none.** No accessor's body or cost changed; nothing of the layer is inlined into them.
- **What 325 and 45 mean** `[I: LLVM 19 InlineCost.cpp, updateThreshold and InlineFunction's callee count update, from knowledge of
  the source, not re-read for this]`: with a profile, a call site gets the hint threshold (325) when the callee's entry count is hot
  and the cold threshold (45, `-inlinecold-threshold`) when it is cold; 225 is the default. Each time a callee is inlined, its entry
  count is reduced by the inlined site's count. Once the callee's hottest caller has inlined it, what is left of its count is cold,
  and every caller visited after that gets 45.
- **The visit order shows it** `[C]` (`remarks-order-std-mt.txt`): in both builds every IsCanDefend site visited after
  `UnitPathInitialize` (the path finder's per-search set-up, IsCanDefend's hottest caller) gets 45 and stays out of line, and the sites
  before it that are not cold themselves get 325. **std visits UnitPathInitialize at line 283,671 of 304,566; mt at 32,268.** The
  same for CanCrossOcean with `TradePathInitialize` (std 283,693, mt 32,290). In std, IsExpired (58,909), getNumDefenders (73,641),
  getYieldWithBuild (241,417) and the other callers of 13.5 come before the drain; in mt they come after it. The path finder's whole
  callback set moves as one block (StepValidGeneric, StepCost, UnitPathInitialize, TradePathInitialize, PathCost, the Valid
  functions, InfluenceCost): std reaches it at the end of the order (283,570, after `CvTwoLayerPathFinder::DeInit` in the shut-down
  code), mt at 32,165.
- **Question 3, which part of the layer moves it** `[C: the order; I: the exact call graph edge]`: in mt the callback block sits
  inside the block of the trade package's functions that are out of line only in mt: `VP64Trade::Begin` 31,869 (the same place in
  std), C2's `ReportDir` and `Verify` 31,885 to 31,893, `Cfg` 31,928, `Validate` 31,945, the callbacks from 32,165, `VP64TradeLookup`
  32,201, C2's `TradePaths::TakeRow` 35,152. In std, Cfg, Validate and VP64TradeLookup exist only inside `GetMultiplePaths`,
  visited at 286,553, after the callbacks. **The doorway is C2's trade code: `TradePaths::TakeRow` and `StoreWouldAnswer` call the
  trade package (`VP64TradeLookup`, `VP64TradeStore`, `Validate`, `Cfg`) as a second caller (section 13.3), reached from the trade
  code that the inliner visits early.** P2 kept those calls (13.6 (c)) and changed nothing (13.7), which agrees. C3 (CvDistanceMap's
  `PathBatch`) is visited at 288,102 to 289,076 in mt, after the callbacks: it is not the doorway `[C]`.
- **In one sentence:** the layer costs with every key off because new call edges in C2's trade code make the link's inliner visit the
  path finder about 250,000 steps earlier; the path finder inlines the hot small accessors first and drains their profile counts, and
  about 30 call sites of those accessors in AI code (getNumDefenders, getYieldWithBuild, IsExpired, the worker AI, AI_promote and
  others) become out-of-line calls `[C for the sites; I that they carry the +0.40 %: not timed]`.
- **A property of the build, not only of the layer** `[I]`: with PGO and full LTO, the inlining of the whole DLL depends on the order
  in which the call graph is visited, so any change that adds an edge between distant parts can move it. The std-against-std
  difference of 13.8 (606 functions after other stub libraries) may be the same effect (not checked). std pays it too: its own
  IsCanDefend sites in `FindPathWithCurrentConfiguration` (lines 285,901 and 286,419) are 45 and out of line in both builds.
- **Not done:** no fix built, nothing timed. Proposal to MC-B (2026-12-20): (A) no static call edge from stock code into the layer
  with every key off, one function pointer per hook (C2 in `UpdateTradePathCache`, C3 in `CvDistanceMap`, the executor in `CvGame`),
  set only when a key is on; (B) if A does not restore std's order, C2 gets its own copies of the trade package's functions (13.4
  step 2 (c)). Each is checked by an LTO build and a remarks relink (pass: UnitPathInitialize and TradePathInitialize visited after
  getNumDefenders, getYieldWithBuild and IsExpired, as in std; then `disasmdiff.py` std against fix shows no stock function in CODE),
  then P3 on oldpc. (C) for the performance team, apart: the drain also costs std (the path finder's own sites); forcing the few hot
  accessors inline would change std and is a speed experiment of its own. Taken up by ticket 5897 (2026-12-21,
  `inliner-count-drain.md`). Correction from it: in std, getNumDefenders, getYieldWithBuild and IsExpired already inline the
  accessors. Std's own drained sites are 618 other sites of the six accessors, and 33,147 sites of 414 callees across the DLL.
  Its oldpc series (2026-12-21, section 4.2 there): forcing them inline gives no gain (+0.09 %, 95 % -0.19 to +0.37), and a
  relink with -inlinecold-threshold=325 is slower (+0.30 %, +0.16 to +0.44). Option (C) is closed with no change.

### 13.12 Fix A: stock code reaches the layer only through load-time hook tables (written 2026-12-20; ~~not built~~ built and checked 2026-12-20 23:19 to 23:35, section 13.13) `[C: source and front end]`

MC's yes to proposal (A) of 13.11 (#53952). Branch `fix-5892a` in the local clone `C:/c5-64bit-work/5892/fork` (from fdab511bc, the mt
head; push disabled; not pushed anywhere), commit **a69bb373be04ad3e22dce675e5567eb9c815ea8f**.

- New `VP64MtAiHooks.h` (under `VP64_MT_AI_C1`): a table of function pointers per child (C2 `TradeTable`: Open, Take, Check,
  Close, Release; C3 `DistanceTable`: Open, Build, Verifying, Take, Finish, Check, CheckEnd, Close, Release; C1 `g_pfnStop`), each
  published through a **volatile** pointer, and small inline scopes `TradeScope` and `DistanceScope` with the method names the stock
  hooks already use, plus `Uninit()` (Stop, then C2's and C3's Release, in the old order). With the pointer NULL every hook does
  nothing and stock runs.
- Stock files: `CvTradeClasses.cpp` declares `VP64MtAiHooks::TradeScope` where `VP64MtAiC2::TradePaths` stood,
  `CvDistanceMap.cpp` `VP64MtAiHooks::DistanceScope` where `VP64MtAiC3::PathBatch` stood, `CvGame::uninit` calls
  `VP64MtAiHooks::Uninit()` in place of the three direct calls. The `#line` directives are kept, so stock line numbers (asserts)
  stay as in the base.
- Each child's `.inl` fills its table with functions in an anonymous namespace (a `TradePaths` or `PathBatch` on the heap behind
  the handle, one allocation per UpdateTradePathCache or Update call) and publishes it from a **load-time initializer**, only when
  its key is set (`AiParallelTrade`, `AiParallelDistance`) or its test counters folder (`VP64_MT_AI_C2_DIR`, `VP64_MT_AI_C3_DIR`,
  which keep their keys-off timing as before). C1 publishes Stop when the lanes, any item's key or `VP64_MT_AI_DIR` is set. Every
  per-call check of the items (`ItemOn`: key, lanes, the multiplayer guard) is unchanged, so with a key on the hooks run as the
  direct calls did `[I until the key-on run]`.
- Why volatile and a load-time store `[I: LLVM GlobalOpt]`: a pointer that the optimiser can see holds only one table, or a
  constant table read through it, could be folded back into direct calls, which would bring back the static edges.
- Checks so far, seconds each, no place: `hooks_guard_5892.py <fork>` exits 0 on a69bb373be and 1 on fdab511bc (12 faults: the
  five direct uses, the missing header, the three pointers); the front end (`syntax_5879_copy.py` with 5876's relmt flags) over
  CvAStar.cpp, CvTradeClasses.cpp, CvDistanceMap.cpp and CvGame.cpp: 0 errors, 0 warnings in the layer's files, 3 to 4 s each.
- Owed (MC's pass rule): the LTO place `lto_fixa_5892.sh` (build, remarks relink, disasmdiff std against fix; about 13 min, hard
  end 25): UnitPathInitialize and TradePathInitialize visited after getNumDefenders, getYieldWithBuild and IsExpired as in std, and no
  stock function in CODE; then P3 on oldpc, with an arm with both keys on and the counters folders to show the hooks run (counters
  above 0) and the game is the same (statistics identical with ctl).

### 13.13 Fix A built: the visit order is back, the ~30 AI call sites are back, other stock functions still differ `[C: build, remarks relink and disasmdiff of 2026-12-20 23:19 to 23:35, DESK OVERRIDE #53961, LTO START #53962, END #53973, 919 s, exit 0; impl-5892c for impl-5892]`

`lto_fixa_5892.sh 53961 23:40 a69bb373be`: release-pgo LTO build of fix-5892a with 5876's merged profile (281bbbbd), 4 jobs, into
`C:/c5-64bit-work/5892/relfixa` (DLL **28e78cf3c7cf5ce937970c361a03bd3dbb9156e95e592407840419587b6e1a6f**, 17,325,568 B; compile 81 s, link 366 s;
repeatability check OK); the remarks relink into `remarks2/relfixa` (367 s, 313,770 lines; its DLL fff156a3 differs from the build's, as every
relink does, 13.10); `disasmdiff.py` std (5876 rel, 7f95dc6e) against fixa. Evidence: `server/evidence/5892/order-fixa.txt`,
`disasmdiff-std-fixa.txt`, `remarks-classify-std-fixa.txt` (remarks_classify_5892.py rel against relfixa, 8 s), `pgo-warnings-fixa.txt`.

- **MC's pass, part 1, the visit order: PASS** `[C]`. UnitPathInitialize is visited at line 283,653 and TradePathInitialize at 283,716 of
  305,169, after IsExpired (58,690), getNumDefenders (73,449) and getYieldWithBuild (241,174): as in std (283,671 / 283,693; mt 32,268 / 32,290).
- **The cause of 13.11 is gone** `[C]`. Every stock function of 13.11's list that called an accessor out of line in mt is no longer in CODE
  against std: getNumDefenders, getYieldWithBuild, IsExpired, ExecuteWorkerMoves and GetImprovementDirectives (now NUMBERS only, offsets),
  AI_promote, ResolveMeleeCombat, SpawnBarbarianUnits, UnitAttackWithMove, addFreeUnit, ScorePlotBuild, RespondToCoopWarRequest, ConnectPointsForStrategy,
  InfluenceCost, GetGatherTolerance, Move, and the two Lua wrappers (29 names of mt's 42 CODE list are gone). Of the pairs (callee, caller) that decide
  differently, std against fixa, only 2 go 325 to 45 (getPlayer and getUnit into SanitizeFlags); none names IsCanDefend, CanCrossOcean, isAtWar,
  getImprovementInfo, HasPromotion or GetClosestCityDistanceInPlots.
- **MC's pass, part 2, no stock function in CODE: FAIL** `[C]`. std against fixa: 28,015 shared functions, 110 differ, **36 in CODE** (mt: 42),
  74 in NUMBERS. Stock functions among the 36, in three groups `[C for the lists; I for the grouping's reasons]`:
  1. *Still as in mt*, the trade package and the path finder (13.3): GetMultiplePaths (24,704 to 3,968 B), HavePotentialTradePath (20,144 to 1,616 B),
     FindPathWithCurrentConfiguration (163,552 to 165,520 B), SanitizeFlags, CanEmbark. The trade package's Lookup, Store, Validate and Cfg keep a second
     caller in C2's own functions (now reached through the table, but compiled and address-taken), so GetMultiplePaths no longer inlines them. This is
     (B)'s part (13.11): C2's own copies of the trade package.
  2. *The hooked functions lose their profile*: the build reports 4 hash mismatches and 13 functions without profile (std and mt: 0 and 0).
     `UpdateTradePathCache` (14,723,418 counts discarded), `CvDistanceMapByPathLength::Update` (4,197,089), `CvGame::uninit` (20,284) and the
     static initializer of CvAStar.cpp: "function control flow change detected (hash mismatch)". The profile is IR-level, so its hash covers the CFG
     after the early inliner, and the scopes' inline `if (table)` tests change that CFG where mt had out-of-line calls into C2 and C3 `[I]`. Without
     their profile both functions leave `.text$hot` (UpdateTradePathCache `.text$unlikely` 4,176 B in std to `.text` 9,024 B; Update `.text$hot`
     3,264 B to `.text` 7,760 B) and their call sites get no-profile thresholds (225, 3000): e.g. VP64Trade::Begin and End are now inlined into
     UpdateTradePathCache, getPlayer, getTeam, isAtWar and isMinorCiv too (45 to 325).
  3. *Moved by the changed counts*: isMinorCiv is now inlined (45 to 325) into DoTurn (CvPlayerCulture), DoBarbCountdown, AssignStartingVotes,
     initFreeUnits and setInitialItems, getWorldInfo into WeightPolicyAttributes and UpdateNumTradeRouteConnections, and the now small
     HavePotentialTradePath into SpreadReligionToOneCity (0 of 4 to 4 of 4); UpdateFurthestPossibleTradeRoute, GetCachedTradePathInfo,
     InitializeSingleton and CreateMiniDump change with them. These are the other way round from 13.11: more inlined than std, not less. Plus the
     layer's own: two VP64Trade hash-map helpers and two CvEnumMap uninit copies.
- **Reading** `[I, not timed]`: fix A removes the specific mechanism of 13.11 (the out-of-line accessor calls in hot AI code). What remains differs
  from std in hot trade and path code (groups 1 and 2, both also in mt or caused by the hooks) and in mostly cold or turn-level code (group 3).
  Whether the remainder costs time is not known; by the MC's written pass fix A does not pass, so P3 was not asked for.
- **Candidate next steps** (none started; MC-B decides): (A2) keep the hooked functions' early CFG as in mt, so the profile matches: the scope
  methods out of line (`__declspec(noinline)`, or defined in the C2 and C3 translation units, with mt's call sites and exception edges), then
  `pgo-warnings` must show 0 hash mismatches; an LTO place of about 13 min with the same script and pass. (B) C2's own copies of the trade package for
  group 1 (13.11). (P3 as prepared) the timing on oldpc of fix A as built: `series-rule-p3.txt` (ctl, off, fix, and the key-on arm), `job5892.py` arms
  `fix` and `on` on bin folder `fixa`, `judge_p3_5892.py`; it would say whether the remainder matters, but by the pass it is not owed yet.

### 13.14 A2: the hooks out of line, so the stock callers keep their profile (written 2026-12-20 23:4x; ~~not built~~ built 2026-12-21 00:12 to 00:26, section 13.15) `[C: source, guard, PGO pre-check; impl-5892c for impl-5892]`

MC-B's word after 13.13 (A2, still fix A; not B, not P3). Fork clone `C:/c5-64bit-work/5892/fork`, branch `fix-5892a`, new local commit
**8a6398bc29c1c4f4f811a70dd4b6aedbfce53387** on a69bb373be (not pushed anywhere).

- `VP64MtAiHooks.h` keeps the tables and pointers but holds no hook body: every method of `TradeScope` and `DistanceScope` and three
  uninit hooks (`Stop`, `ReleaseTrade`, `ReleaseDistance`, in place of the inline `Uninit`) are declared `VP64_MT_AI_HOOK`
  (`__declspec(noinline)`) and defined in the child's `.inl` (C2 and C3 in CvAStar.cpp's translation unit, `Stop` in CvGame.cpp's).
  Each stock caller has one call per hook where it had the direct call into C2 or C3; `CvGame::uninit` has its three calls again.
- The tables are published by `__attribute__((constructor))` functions, not by objects with a dynamic initializer, so the
  translation units' static initializers (`_GLOBAL__sub_I_CvAStar.cpp`, and none in CvGame.cpp) stay as in mt `[C: clang 19.1.7 puts
  a constructor function into llvm.global_ctors directly, test of 2026-12-20 in scratch/attrtest]`.
- `__attribute__((no_profile_instrument_function))` does **not** silence "no profile data available" on profile use in clang 19.1.7
  `[C: same test]`: a function that did not exist when the profile was trained always reports it. So the new hook functions themselves
  cannot have a profile without a retrain.
- **PGO pre-check** `[C]` (`pgo_precheck_5892.py`: the PCH and the four touched files with relfixa's logged command and profile, below
  normal, one at a time, about 24 s, no place). It must name the source as the build does (relative, from the fork tree, with the
  build's object file name), since clang's Microsoft mangling names anonymous namespaces by a hash of the main file's name; named
  otherwise every anonymous-namespace function reports no profile. On a69bb373be it gives exactly the build's 4 hash mismatches
  (UpdateTradePathCache, CvDistanceMapByPathLength::Update, CvGame::uninit, `_GLOBAL__sub_I_CvAStar.cpp`) and its 13 functions without
  profile. **On 8a6398bc29: 0 hash mismatches**; 30 functions without profile, all new functions of the layer (C2's and C3's 13 table
  targets, the 12 scope methods, the 3 uninit hooks, the 3 constructor functions; `_GLOBAL__sub_I_CvGame.cpp` is gone).
- `hooks_guard_5892.py` (extended for A2: constructor functions, no hook body in the header, each hook defined once with
  `VP64_MT_AI_HOOK`, uninit's three calls): PASS on 8a6398bc29, FAIL on a69bb373be (39 faults) and on fdab511bc (30). Front end
  (`syntax_5879_copy.py` with relfixa's flags, defines C1, C2, C3, C8): CvAStar.cpp, CvTradeClasses.cpp, CvDistanceMap.cpp, CvGame.cpp
  0 errors, 0 warnings in the layer's files, 3 to 4 s each.
- Owed: the LTO place `N=fixa2 lto_fixa_5892.sh <order> <last start> 8a6398bc29` (build, remarks relink, disasmdiff, about 15 min,
  hard end 25). MC-B's pass: the visit order as in std, 0 profile hash mismatches, the CODE list against std reduced to the functions
  that carry the layer's own calls, each named with its reason. "0 functions without profile" holds for every stock function; the 30
  new hook functions cannot have one (above).

### 13.15 A2 built: order as std, 0 hash mismatches, 17 CODE functions, each named `[C: build, remarks relink, disasmdiff and --range comparisons of 2026-12-21 00:12 to 00:40, DESK OVERRIDE #53989, LTO START #53994, END #53997, 853 s, exit 0; impl-5892c for impl-5892]`

`N=fixa2 lto_fixa_5892.sh 53989 01:30 8a6398bc29` (started on CLEAR after 5895's SLOT END #53992): release-pgo LTO build into
`C:/c5-64bit-work/5892/relfixa2`, DLL **aaf47eb91153641b464880a12eb516b9da11515edfa1a2126404d59d742723ba** (17,339,904 B; compile 90 s, link
340 s, repeatability check OK); remarks relink into `remarks2/relfixa2` (320 s; its DLL fb328a73, as every relink differs); disasmdiff std
(7f95dc6e) against fixa2. Evidence `server/evidence/5892/`: `order-fixa2.txt`, `disasmdiff-std-fixa2.txt`, `remarks-classify-std-fixa2.txt`,
`pgo-fixa2.txt`; the single-function comparisons (`disasmdiff.py --range ... --lines`, about 1 s each) in `C:/c5-64bit-work/5892/fixa2/rng`.

- **Visit order: as std** `[C]`. UnitPathInitialize 283,891 and TradePathInitialize 283,954 of 305,301, after IsExpired (58,911),
  getNumDefenders (73,670) and getYieldWithBuild (241,409).
- **Profile: 0 hash mismatches, 30 functions without profile, all of them new functions of the layer** `[C: build-summary.json and compile.log]`
  (TradeScope's and DistanceScope's methods, ReleaseTrade, ReleaseDistance, Stop, C2's and C3's table targets, the three constructor
  functions). Every stock function keeps its profile; the pre-check of 13.14 had given the same 0 and 30.
- **Inliner decisions against std: 20 pairs differ** (fix A 56, mt 57), all inside the trade path, path finder and distance map
  functions; none names an accessor of 13.11 in AI code.
- **std against fixa2: 93 shared functions differ, 17 in CODE** (mt 42, fix A 36), 76 in NUMBERS only. The 17, each with its reason:
  1. *They carry the layer's own calls* (5): `CvGame::uninit` (the three hook calls), `CvGameTrade::UpdateTradePathCache` (TradeScope's
     constructor, Take, Check, destructor), `CvDistanceMapByPathLength::Update` (DistanceScope's Build, Verifying, Take, Finish, Check,
     CheckEnd and the batch's branch with its own copy of the apply loop, as in mt), `CvGameTrade::HavePotentialTradePath` (UpdateTradePathCache
     is inlined into it, with the same TradeScope calls; 20,144 to 20,608 B) and its unwind funclet `dtor$115` (stack offsets of the larger frame).
  2. *Stock functions that the layer calls as a second caller* (4), the same as in mt `[C: the functions; I: the reason by section 13.3]`:
     `CvPathFinder::GetMultiplePaths` (24,704 to 3,968 B: the trade package's Lookup, Store, Validate and Cfg stay out of line because C2's
     own trade code calls them too; this is (B)'s part, 13.11), `CvAStar::FindPathWithCurrentConfiguration` (+1,296 B) and
     `CvTwoLayerPathFinder::SanitizeFlags` (928 to 160 B; getPlayer and getUnit no longer inlined into it), which C2's and C3's private
     finders call besides stock; and `CvPlayer::CanEmbark` (the same instructions but one `movzbl` that became `movb` and the jump offsets
     after it; placed in `.text$unlikely` instead of `.text`), whose profile count is shared with the private finders' callers `[I]`.
  3. *No change of code* (8): `CvDllGameContext::InitializeSingleton` and `CreateMiniDump` (the build's own date and time strings);
     `std::operator<<` for `const char*`, `std::_Insert_string` and their catch funclets `catch$33`, `catch$38`, and getline's `catch$17`
     (only the number in the name of an exception continuation label, `$ehgcr_5648_40` against `$ehgcr_5742_40`, which disasmdiff does
     not mask); and one VP64 P5 helper, `vector<PlotMemo>::_Clear_and_reserve_geometric` (one more null test, 288 to 304 B: an inlining
     difference in our own speed package, not stock; `[I]` for why).
- **Reading** `[I, not timed]`: A2 removes everything fix A added (13.13 groups 2 and 3) and keeps fix A's gain (13.13). What is left in stock
  code is the hooked functions themselves and the four functions that the layer shares with stock as a second caller, which mt also had.
  Whether those four cost turn time is what P3 would measure; (B) would remove GetMultiplePaths' part.  P3 ran: section 13.16.

### 13.16 P3 on A2: the series does not reproduce the key-off cost; A2 neither shown nor refused `[L, oldpc i7-6700K, 2026-12-21 02:44 to 03:38, TB_GRANT #54001, GRANT START #54065, END #54083, job 20261221-024142-234a; impl-5892d for impl-5892]`

H551-T200, turns 201 to 220, 12 rounds, the order turned by one place each round (order_5634.py OK, each arm first 3 times); the pin's
server 55b750d0 in every arm. Arms: ctl std 7f95dc6e; off mt a10d3d4f (no key, no counters folder); fix A2 aaf47eb9 (no key, no counters
folder); on A2 aaf47eb9 with VP64_AI_PARALLEL_TRADE=1, VP64_AI_PARALLEL_DISTANCE=1, 8 lanes and both counters folders. Rule
`server/evidence/5892/series-rule-p3.txt` (in force before the timing, unchanged), judge `judge_p3_5892.py` through `analyze_5892.sh`; evidence
`server/evidence/5892/oldpc-234a/` (verdict.txt, analyze.txt, order.txt, counters.txt, windowcheck-series.txt, cmp-*, ledger).

- **Valid**: 12 good runs per arm; one disturbed run left out (off round 2, other processes 0.155 cores, svchost 0.109; bound 0.15), so ctl 12,
  off 11, fix 12, on 12; statistics of off, fix and on each IDENTICAL to ctl (15 tables, 217,613 rows); job PASS.
- **Key-on arm PASS**: C2 calls 24,780, built 4,020, jobs and rows taken 47,808, refused 0, dropped 0, mismatches 0; C3 path calls, built
  and taken 156, path jobs 21,228, path mismatches 0; statistics identical to ctl. A2 does not break the layer with both keys on.
- Seconds per turn over the valid runs: ctl 3.0714, off 3.0770, fix 3.0693, on 2.9775.
  - **off against ctl +0.18 % (95 % -0.02 to +0.39): not wholly above 0.** Over all runs (decides nothing) +0.24 % (95 % +0.01 to +0.47);
    per round off slower than ctl in 9 of 12 (5879's series: 12 of 12, +0.40 %).
  - **fix against ctl -0.07 % (95 % -0.20 to +0.07)**, inside the 0.30 % line; per round fix slower than ctl in 4 of 12.
  - fix against off -0.25 % (95 % -0.45 to -0.06), fix slower than off in 3 of 12 rounds (decides nothing).
  - on against ctl -3.06 % (95 % -3.28 to -2.84), slower in 0 of 12 (decides nothing; 5879's layer with both keys: -2.75 %, 95 % -3.07 to -2.44).
- **Verdict by the rule (point 1): NOT SHOWN. This series does not reproduce the key-off cost (off against ctl is not wholly above 0); A2 is
  neither shown nor refused; MC-B decides.** `[L]`
- Reading `[I, decides nothing]`: the off arm's cost came out smaller than in 5879's series (+0.18 % against +0.40 %) and its lower end
  touches 0 after the one disturbed run left out; fix sits at ctl's level, and fix against off is the only interval of the three that excludes
  0. Together with 13.9 (std against std +0.13 %, 95 % -0.02 to +0.28), the layer's key-off cost on this save is at the edge of what a 12-round
  series on oldpc resolves.
- ctl here 3.0714 s, in 13.9 3.0713 s, in 5879's series 3.0750 s (the same DLL, save and turns).
- Limit: one machine with free cores (oldpc), one huge save, turns 201 to 220.
- **Decision** (MC #54088, 2026-12-21 03:5x EST): A2 is the port's key-off form (layer 5, behind the experimental keys, D420/D429); it still
  ships OFF, the default stays the owner's.

#### 13.16a A2's commits re-made for the fork; not pushed `[C: git, impl-5892d for impl-5892, 2026-12-21 03:4x to 03:5x EST]`

- **Re-made** (MC-B's mend (b)): the clone `C:/c5-64bit-work/5892/fork` (a clone of 5876's local clone) had no handle identity and no
  pre-push hook, so a69bb373be and 8a6398bc29 carried the owner's private identity (fork_identity.py check: REFUSED), and their messages
  named the ticket and this repository's research path. After `fork_identity.py set` on the clone, both were made again on fdab511bc as
  local branch **fix-5892a2**: `70ef0918c0` (hook tables) and **`6be5d2a97af642a7de8880ff5eebb5ba30287f13`** (A2), author and committer
  the handle, messages without ticket ids, this repository's name or research paths. The old commits stay as local branch fix-5892a-orig
  (8a6398bc29); fix-5892a and fix-5892 (392d2453c5) are untouched.
- **Comments only** `[C]`: the trees differ from the old ones only in `VP64MtAiHooks.h` (4 comment lines in the first commit, 5 in A2):
  "c5-64bit-patch epic 5628, ticket 5892" became "ticket 5892", the research path in the "Why" paragraph became "(ticket 5892).", "A2
  (ticket 5892, 2026-12-20, research 13.13)" became "A2 (ticket 5892, 2026-12-20)". Line counts the same (163/163 and 120/120, so `__LINE__`
  and `#line` numbers stay), tokens without comments the same (842/842 and 600/600; `server/evidence/5892/tokcmp_5892.py`), `git diff -w`
  only those lines. **The code is A2's: aaf47eb9's checks (13.15) and P3 (above) stand for 6be5d2a97a.**
- **Checks before a push** `[C]`: `fork_identity.py check <clone> 6be5d2a97a --remote vp64` (remote vp64 added with its push URL disabled
  from the start, only `x64-0.1b10f-pins` fetched as the base): clean. Privacy grep (`server/evidence/5892/privacy_5892.sh`, privacy_5876.sh's
  patterns) over fdab511bc..6be5d2a97a: 0 hits in messages, paths, D/K ids and the owner's names.
- **Finding: the MT AI layer is not on VP64** `[C: git ls-remote --heads, 340 heads, 2026-12-21 03:4x]`. VP64 has `x64-0.1b10f-pins`
  (90095357a) but no `x64-0.1b10f-mtai-pins` and no head holding fdab511bc. A push of 6be5d2a97a would publish 17 commits (90095357a..6be5d2a97a:
  the layer's 15, 3 of them OberjarlMagnus's, and A2's 2), and the grep over that range finds 15 comment lines in the layer's own files
  that name this repository (VP64MtAi.h 1, 4, 10, 19; VP64MtAi.inl 1-2; VP64MtAiC2.h 1, 5, 28; VP64MtAiC2.inl 1, 191; VP64MtAiC3.h 1, 8,
  35; VP64MtAiC3.inl 1).
- **No push** (MC #54096, option (c); #54088's push order withdrawn): the layer goes public only with the pin batch that carries it, its 15
  comment lines reworded then. A2 is kept in the clone (fix-5892a2) and in a bundle on VP64's public base:
  `D:/c5-64bit-backup/bundles/5892-fix-5892a2-on-x64-0.1b10f-pins.bundle` (90095357a..fix-5892a2, head 6be5d2a97a, 70,818 B, SHA-256
  `0692e3a565071db4489459c3e69abbc1f9b9658589259f683892a9cd85289012`, `git bundle verify` OK; the same file in `C:/c5-64bit-work/5892/bundles/`,
  beside a smaller one on fdab511bc, `5892-fix-5892a2-6be5d2a97a.bundle`, SHA-256 `de276c05d1a01a43...`).

## 14. Which done but unpinned items go into the next DLL batch (ticket 6043, impl-6043, 2026-12-23)

A plan, no build, no game, no place: reading, git and one light compile check, 2026-12-23 18:03 to 18:4x EST, in an own clone
`C:/c5-64bit-work/6043/fork` (`git clone --no-checkout --filter=blob:none` of VP64, `gc.auto 0`, push URL disabled; the
batch 8 heads fetched from 6045's clone, the A2 bundle and the C7a lean bundle fetched read only). Input: 5645's table
([mt-ai-c1.md](mt-ai-c1.md) section 2). The MC turns 14.5 into take tickets. Confidence: `[C]` git or source read here,
`[L]` a measurement of an earlier ticket (named), `[I]` inferred. Nothing here is a new speed claim (PERFORMANCE.md).

### 14.1 The pin heads checked against `[C]`

- **P** = the lock: x64 `x64-0.1b10g-pins` **`1978330079`** (batch 7, `deps/dll.lock` on main 3134cbdd02).
- **B** = batch 8 as prepared (6045, branch `task-6045-dll-pin-batch-8` c64470409e): local fork branch `x64-0.1b10h-pins`
  **`a269947ca`** (18 commits over P, not pushed). Batch 8 moves the x64 head P to B; it does not touch any file of the
  A2 layer, and of the items' files only `CvHomelandAI.cpp` (C5's explorer site; no function in common) and `CvPlayer.cpp`
  (C7b's G14 and G15 blocks: `#line` shifts only). If 6045 changes its picks before it is accepted, the
  picks of 14.2 are run again on its final head (`pick.sh`, 14.6; about 1 min).
- **The i0 line** (`i0-0.1b10g-pins` 48b985683, batch 8 `i0-0.1b10h-pins` 70cce2172) holds none of the VP64 packages and
  no MT AI file: every item here is x64 only, behind its define, and the i0 line is the D24 partner (x86, stock). Nothing
  of 14.2 is picked onto i0.
- In P (and B) of the port only C8 (`VP64MtAiC8.*`, SaveWriteBlocks, layer speed in `carry.tsv`) is present. No `VP64MtAi.h`:
  C1 is not pinned, so every item that needs C1's accessor brings C1 with it.

### 14.2 Per item: branch, head, does it still apply, patch ids `[C]`

Method: each commit replayed with `git merge-tree --write-tree --merge-base=<commit>^` onto the running result and
committed with `commit-tree` (trial refs `refs/trial/*` in the clone only; no worktree, nothing pushed); a conflict is
resolved only by two mechanical rules (ours only `#line` lines: take the pick's side; both sides whole `#if
defined(VP64_...)` blocks inserted at one place: keep both), anything else stops. Then `linecheck55.py --base <P or B>
--rev <trial head> --define <the item's defines>`, and `git patch-id --stable` of each original against its pick (equal =
the same change); where a resolution moved a `#line` the changed lines are compared instead (runbook: the patch-id trap).
"Same functions" = `samefuncs.sh` (git's C++ hunk headers, -U0) of the item against the pin's changes since the item's
own base, then the hunks read.

| Item | Branch, head (base) | Commits (patch id, author) | On P and on B |
|---|---|---|---|
| **Layer A2** = C1 + 5844 + C2 + C3 + hooks (G1, G2, G4) | bundle `D:/c5-64bit-backup/bundles/5892-fix-5892a2-on-x64-0.1b10f-pins.bundle`, `fix-5892a2` **`6be5d2a97a`** (on 90095357a, batch 6) | 17: 973132faf `4d8ea8ca01` OberjarlMagnus, b725f9eb6 `d3e107c980`, 923f48b50 `4532b58a67` OberjarlMagnus, 6ad583d05 `0c4953bb72`, f4d5fad49 `dfca57958c`, e247cad06 `fc8e81e0fd`, cfb0a9d3c `edb6872d3c`, 5eb36dbf8 `22ab6c7c2d` OberjarlMagnus, a54fe644d `38a5775ef5`, 8f681330e `fa2aa957ed`, d04691c52 `1ea219be65`, 4afa8e073 `75108908c0`, 1f544336b `91d617e3e8`, e961c063b `4f0cf2eb48`, fdab511bc `18006d53df`, 70ef0918c `73447cc89d`, 6be5d2a97 `ad7e0586d8` (unnamed: the handle) | **applies cleanly**, all 17 patch ids equal on P and on B; linecheck (C1, C2, C3) **OK**, 6 files; none of its 13 files changed since batch 6 (90095357a..B) |
| **C7b** G13-G17, G20 | VP64 `mt-ai-c7b` **`46d23c009`** (on mt-ai-c1 dea0fcb57, pin cd49e5a20) | 8: a36ff67fc `7227d5392c`, b11591e11 `fa4d9bb31b` OberjarlMagnus, f950f6621 `4483be3826` OberjarlMagnus, 5a601ca95 `922fe4de7f` OberjarlMagnus, 2df038aa8 `dc8a425d14` OberjarlMagnus, 8e3b4e1df `923484d733` OberjarlMagnus, 518e4b212 `fa1a841011` OberjarlMagnus, 46d23c009 `8b98d268cf` | **applies with mechanical resolutions**. On C1 alone: one conflict, `CvGame.h` `#line` only (5a601ca95). On the layer: three, `CvGame.cpp` two include blocks side by side plus a `#line` (a36ff67fc), the same `CvGame.h` one, `CvAStar.cpp` two `.inl` includes side by side at the file's end (8e3b4e1df). Every other patch id equal; the three resolved commits' changed lines equal the originals but for the `#line` numbers. linecheck: `#line` numbers only, in 7 files (`CvBuildingClasses.cpp`, `CvCityConnections.cpp`, `CvDangerPlots.cpp`, `CvGame.cpp`, `CvGame.h`, `CvPlayer.cpp`, `CvReligionClasses.cpp`; on B also the shifted `CvPlayer.cpp` lines of batch 8): one numbers commit (fold) |
| **C5** G7, G8 | VP64 `mt-ai-c5` **`91f0cb25c`** (on cd49e5a20; needs no C1) | 2: 8b7524c17 `ef0d43a001` OberjarlMagnus, 91f0cb25c `884245f62e` | **applies cleanly** on P and on B alone, both patch ids equal, linecheck **OK** (4 files). On the layer plus C7b: one conflict, two blocks side by side twice in `CvAStar.cpp` (the start of `FindPathWithCurrentConfiguration`, the file's end): mechanical |
| C6 G9 | VP64 `mt-ai-c6` **`52294494d`** (on mt-ai-c1) | 2: 01cfd154a `3543c66476` OberjarlMagnus, 52294494d `6c8277ac38` | on C1 alone: clean, patch ids equal, `#line` only in `CvGame.cpp`. **On the layer: a real conflict** in `CvAStar.h`: C2's `VP64MtAiC2RetireSearch` and C6's `VP64MtAiC6RetireSearch`, two near copies at one place, plus adjacent blocks in `CvAStar.cpp` and `CvGame.cpp`; not resolved here |
| C10 G21 | VP64 `mt-ai-c10` **`deacd7617`** (on cd49e5a20) | 1: deacd7617 `2a48222903` OberjarlMagnus | one conflict, two hunks in `CvTacticalAI.cpp`: the pick's context still holds P3's retired TA11 block (`VP64P3Ta11::Reset`, removed by 5e3ed4743); dropping that block and keeping the C10 block resolves it; changed lines then equal but for `#line`; linecheck `#line` only (7 lines) |
| C7a lean G18 + G12 fog ring | bundle `C:/c5-64bit-work/5638b/mt-ai-c7a-lean-b10c.bundle`, **`ff2f4162f`** (on f3ecf56a4, batch 3; its C1 29999c24d has C1's patch id `4d8ea8ca01`) | 5 after C1: 4662e323f `1d7d6328fd`, 684477f3e `853a2049bb` OberjarlMagnus, e27c2adba `3fdeb28f45`, 499806ab7 `25c6456128` OberjarlMagnus, ff2f4162f `416fee34a0` | on C1 alone: **clean**, patch ids equal; linecheck `#line` only (`CvDangerPlots.cpp` 3, `CvGame.cpp` 2) |

- **C1's own `#line`**: C1's two commits alone (without the layer's numbers commits) leave `CvGame.cpp`'s `.inl` include at
  `#line 15208` where P and B give 15218 (the layer's fdab511bc sets it). Any take that brings C1 without the whole layer
  carries that fold too.
- **Same functions changed by the pin since the item's base** (D429 point 3), read `[C]`:
  - C7b G20, `CvCityConnections::UpdateRouteInfo`: #13918 (deba4172b, batch 6) and 1978330079 (batch 7) sort the plot lists
    and set the connection flags after the three reach searches; the searches the flood replaces and their inputs are
    unchanged, and `CvAStar.cpp` (the validity functions G20's purity rests on, mt-ai-c7b.md 6 point 3) has no change at all
    between cd49e5a20 and B.
  - C7b G17, `CvDangerPlots::UpdateDanger`: 9e1d08529 (batch 6) adds the restore of the saved danger state inside it;
    G17's hook is the first statement (the shortlist interrupt) and runs as before.
  - C5 G7 site `SITE_SIM_SUPPORT`, `CvSupportPosition::updateMovePlotsForUnit`: upstream 6f03f36e7 lets a support unit stay
    put; its new test compares the entry's plot index with the unit's and calls no `find()`, so "no caller reads the index"
    (mt-ai-c5.md 2.2) still holds.
  - C10, `FindBestUnitAssignments` and `AddSupportMoves`: only the TA11 removal named above.
  - Every other file of every item: no function in common `[C, hunk headers]`; the headers are a heuristic (a hunk is named
    by the function it starts in) and data files are not compared.

### 14.3 What each item would bring, by its own evidence `[L of the tickets named; nothing new measured]`

Every series: oldpc i7-6700K, headless, save H551-T200, turns 201-220, AI logging off, shares of seconds per AI turn; the one
exception is C10's windowed series (oldpc, a huge save, turns 350-354, grade B). Shares of different series are never added.

| Item | Keys (variables) | Share, its series and grade | Against what | Same game | Key-off cost known? |
|---|---|---|---|---|---|
| Layer A2 | AiWorkerThreads (`VP64_AI_WORKER_THREADS`, 0 off, 1-16), AiParallelTrade (`VP64_AI_PARALLEL_TRADE`), AiParallelDistance (`VP64_AI_PARALLEL_DISTANCE`) | **-3.06 %** (95 % -3.28 to -2.84), A2 `aaf47eb9` with both keys and 8 lanes, 12 rounds, 5892's P3 (section 13.16; that arm decides nothing by its rule); **-2.75 %** (-3.07 to -2.44), the layer before A2, 5879's series point 2, gain shown (section 12). Alone, earlier pins: C2 -1.71 % grade B (mt-ai-c2.md 6.4), C3 -1.00 % "earns its place" (mt-ai-c3.md 6.9) | the batch 6 control DLL (std 7f95dc6e), the nearest pin to P of any item | yes: statistics identical in every arm; D24 arms of `d24-arms.tsv` all PASS on a10d3d4f (section 12) | **yes, the best of any item**: A2 with no key against std -0.07 % (-0.20 to +0.07), static pass 17 CODE functions each named, 0 hash mismatches (13.15, 13.16); MC #54088: A2 is the key-off form |
| C7b | AiDiploShortcuts, AiSettleShortcut, AiBuildingShortcuts, AiReligionPassiveSkip, AiMissionShortlist, AiDirectConnections (`VP64_AI_` + the name) | **-5.06 %** (-5.80 to -4.32), all six, grade A, 6 rounds; G20 -2.39 %, G15 -1.55 %, G17, G14, G16, G13 not significant (mt-ai-c7b.md 4.1) | the same DLL `33c3c80f` with its keys off, on pin cd49e5a20 (0.1b9d) with that pin's profile: **not against a pin DLL** | yes: identical statistics; D24 tiny and standard PASS on and verify (40 M comparisons, 0 mismatches) | **no.** C7b puts code with every key off into the path finder's hottest functions: `FindPathWithCurrentConfiguration` (a `StepDepth` object per search, an interlocked count for step finder searches), `UnitPathInitialize` and `UpdateNodeCacheData` (G17) `[C]`, the functions whose inlining moved in 13.11 |
| C5 | AiReachNoIndex, AiMixedFlood | **-0.95 %** (-1.44 to -0.46), both keys, grade A series of 6 rounds, but under the 1 % line where PERFORMANCE.md asks 12 rounds (mt-ai-c5.md 5.1); each key alone not shown | the same DLL `33a9c338` keys off, pin cd49e5a20 | yes: identical statistics; D24 tiny and standard PASS | **no.** Code with every key off in `FindPathWithCurrentConfiguration` (a flood request taken per search) `[C]` |
| C6 | AiParallelArmyPaths (needs AiWorkerThreads) | about 2 to 3 % at 4 or 8 lanes, two series, **both disturbed, not grade A**, not pooled (mt-ai-c6.md 6.1) | same DLL keys off, cd49e5a20 | yes: identical statistics; D24 l1, l8, l16, verify PASS | no; and C6 adds a branch to stock's `CvAStar::Reset` and a direct call in `UpdateAttackTargets`, the form A2 removed from C2 and C3 |
| C10 | TacticalYieldZero (`VP64_TACTICAL_YIELD_ZERO`) | headless -1.06 % (-1.43 to -0.69), grade A, 12 rounds; **windowed: no gain in turn time, grade B** (mt-ai-c10.md 0, 5.2.3) | same DLL keys off, cd49e5a20 | yes (timing only) | no; and in the windowed product the zero sleep can starve the EXE's lock waiter (mt-ai-c10.md 0, a risk read in the code, not seen on the huge save) |
| C7a lean | AiSightFastPass (needs AiWorkerThreads), AiDangerFirstReach | **none shown**: all four pairs OPEN, six of twelve rounds disturbed (mt-ai-c7a.md 0, 8e) | same DLL keys off, f3ecf56a4 | yes in the series; D24 four arms PASS; D24 with one key alone owed | no |

Not candidates: G3 and G5 (taken out of the code, section 12), G6 (replaced by the plain fix 5835, now `VP64_SPEED_TARGETS`
in P), G10 (dropped, 0.03 %), G11 and G12's first reach (left out of the lean C7a), G22 (C8, in P since batch 4).

**Layer (D429): the sources disagree, the MC decides** `[C]`. `carry.tsv` puts C8's rows (OberjarlMagnus's save writer,
key SaveWriteBlocks) in layer **speed** with their `#line` folds, and this ticket says speed; but 5879's text-only rows
for the layer (`server/evidence/5879/carry-rows.txt`, 14 rows) say **feature**, and section 13.16's decision says "layer 5"
(features and experiments). The items are speed packages behind switches (carry.tsv's definition of speed), so the plan
proposes **speed** for every row, the layer's included, and 5879's rows change their layer column at take 1.

**Keys and ids.** No id is reserved: the next free id on main 3134cbdd02 is **76** (70-74 are 5645's, 75 is 6046's), and
each take adds its rows to `options/src/vp64_options.cpp` and `kKeys` of `server/src/srv_dll_keys.cpp` (MC #57518).
`AiWorkerThreads` is a number (0-16), while `srv_dll_keys.cpp` passes only `1` for a key that is on: its take extends
`Apply` to pass the value `[C]`.

### 14.4 The order proposed for the next DLL batch (after 6045's batch 8) `[I: the weighing]`

Weighed: the share and its grade, whether the game stays the same (all do), the key-off cost (section 13: 5879's layer cost
+0.66 % with no key until A2), and one DLL builder at a time (6045). Each take builds on the batch 8 head B as accepted.

1. **The A2 layer (C1, C2, C3)** first. It applies unchanged (17 equal patch ids, linecheck OK), its files have not changed
   since the batch it was measured on, and it is the only item whose key-off cost was measured against a pin DLL and found
   at the control's level. It also brings C1, which C7b, C6 and C7a need.
2. **C7b** next, on the layer: the largest share (-5.06 %, grade A), same game, mechanical conflicts only. But its share is
   against its own keys-off DLL on an old pin, and with every key off it changes the path finder's hottest functions, so it
   must pass A2's static pass (masked disassembly against the control, the inliner's visit order, 0 hash mismatches) before
   its series; if it fails, it gets A2's treatment (hooks out of line) as its own step, not by a later fix.
3. **C5** after C7b, in the same batch if the static pass of 2 and 3 is clean: it applies cleanly alone, but its gain is
   under 1 % with 6 rounds, so the take's series runs 12 rounds; it also touches `FindPathWithCurrentConfiguration`.
4. **Not in the next batch:** C6 (no grade A, a real conflict with C2, and A2's rework first: own `Reset`, hooks), C10 (no
   gain in the windowed game the player runs, and a lock-wait risk there), C7a lean (no gain shown).

One builder: 1 to 3 are one batch ticket with one training and links in this order: the control (B), B + layer, B + layer
+ C7b + C5, so that the series can tell the layer's key-off cost from C7b's and C5's (as 5879 and 5892 did). If the MC
prefers one take per item, they run one after the other on the desk, never at once.

### 14.5 Draft take tickets (for the MC to paste)

Each line: title | touches | acceptance | layer | depends_on.

1. **"Epic 5628: take the A2 layer (C1, C2, C3) onto the next x64 pin, keys off"** | fork: a new local branch from the
   batch 8 x64 head (name by the MC; never pushed by the worker); `tools/release/series/carry.tsv`,
   `public-messages.txt` and `public-texts.tsv` (its rows, from `server/evidence/5879/carry-rows.txt`, hashes and layer renewed); `options/src/vp64_options.cpp`,
   `server/src/srv_dll_keys.cpp` (`Apply` passes AiWorkerThreads' number), `docs/OPTIONS.md` (three rows, author credited),
   `research/08-performance/multithreaded-ai-port.md` (its section) | "The 17 commits of `fix-5892a2` 6be5d2a97a (14.2)
   picked under their authors onto the batch 8 head; the 15 comment lines naming this repository reworded (13.16a) and the
   privacy grep clean; linecheck OK; keys AiWorkerThreads, AiParallelTrade, AiParallelDistance at the next free ids, 0 by
   default, experimental (D420); release-pgo with the batch's profile: 0 hash mismatches in stock functions, disasmdiff
   against the control lists only 13.15's kinds; D24 arms of `server/evidence/5879/d24-arms.tsv` PASS; oldpc 12 rounds ctl,
   off, on: off inside the 0.3 % line, statistics identical; default stays off (owner's OK)." | speed | 6045
2. **"Epic 5628: take C7b's six shortcuts onto the A2 layer, keys off"** | the same branch as 1; carry and public-messages
   rows; options, `kKeys` and OPTIONS rows for six keys; `mt-ai-c7b.md` (its section) | "mt-ai-c7b's 8 commits under their
   authors on take 1's head, the three mechanical resolutions of 14.2 and one `#line` fold commit, linecheck OK; tucheck
   of the changed units; static pass as A2's (no stock function in CODE but the hooked ones, the visit order of
   UnitPathInitialize and TradePathInitialize as the control's, 0 hash mismatches), else an A2-style hook commit first; D24
   tiny, standard and huge with all six on and with verify PASS; oldpc 12 rounds ctl, off, all: off inside the 0.3 % line,
   all against ctl given with its interval; G20's purity re-read on the pin (14.2)." | speed | take 1
3. **"Epic 5628: take C5's reach shortcuts onto the same branch, keys off"** | the same branch; carry rows; options, `kKeys`,
   OPTIONS rows for AiReachNoIndex and AiMixedFlood; `mt-ai-c5.md` | "8b7524c17 and 91f0cb25c under their authors, the
   `CvAStar.cpp` blocks beside C7b's, linecheck OK; the same static pass; D24 with both keys PASS; the 12-round series
   (mt-ai-c5.md 6) with its arm in take 2's series; default off." | speed | take 2 (or take 1 alone if take 2 fails)
4. Later, not for the next batch: **"Epic 5628: C6 army paths in A2's form"** (own copy of `CvAStar::Reset`, a hook table,
   one `RetireSearch` shared with C2; then a clean grade A series on a second save) | speed | take 1. **"Epic 5628: C10 and
   C7a lean: a gain in the windowed product, or close"** (C10: a windowed series with a gain or the item closed; C7a: a
   clean 12-round series and D24 with each key alone) | speed | none.

### 14.6 Not verified, and how to repeat

- **Compiled, one light step** `[L, 2026-12-23 18:25 to 18:26 EST, quietlock --light, 23 s and 46 s]`: the stacked trial
  `refs/trial/all-B` (B + layer + C7b + C5, resolutions of 14.2, `#line` numbers not yet folded) written over a copy of
  `lock-source/197833007/src` (the 49 files that differ), 5639's `tucheck.py` with batch 8's fast build
  `C:/c5-64bit-work/6045/fast` as the template (read only) plus the defines C1, C2, C3, C7B, C5: the PCH, `CvAStar.cpp`,
  `CvGame.cpp`, `CvCityConnections.cpp`, `CvPlayer.cpp`, `CvHomelandAI.cpp`, `CvTacticalAI.cpp`: rc 0, 0 errors, 0 warnings in
  the tree. The other changed units (`CvDiplomacyAI.cpp`, `CvReligionClasses.cpp`, `CvBuildingClasses.cpp`, ...) and the
  define-off text were not compiled; C6, C10 and C7a trials were not compiled.
- No item's key-off cost on P or B is known except A2's (on batch 6), and no share was measured on P or B.
- The trial picks were against B as prepared at c64470409e of 6045's branch; a change of batch 8 before its acceptance
  needs the picks again.
- The "same functions" list is by hunk headers (heuristic); only the shared hunks named in 14.2 were read.
- **Scripts** (`server/evidence/6043/`, run from the worktree root; `FORK=<a fork clone of your own>`, default
  `C:/c5-64bit-work/6043/fork`, which holds the `refs/trial/*` results): `bash server/evidence/6043/pick.sh <label> <base>
  <commit>...` (merge-tree replay with the two rules of `resolve.py`; `DROP=<regex>` drops another package's blocks from the
  pick's side, as for TA11; `refs/trial/<label>` = the result), `showconf.sh <base> <commit>` (the conflict hunks),
  `samefuncs.sh <item base> <item head> <old pin> <new pin>`; linecheck: `python -I -X utf8 perf/evidence/0562/5320/linecheck55.py
  --fork <clone> --base <P or B> --rev refs/trial/<label> --define <defines>`. About 25 s for the 17-commit layer. The
  compile check: copy the lock's source (`lock-source/<commit>/src`, the DLL folders only), write the files that differ with
  `git show refs/trial/<label>:<file>`, then runbook's tucheck line with a fast build of the target head as template.
