# Epic 5628 C7b: six single-threaded AI shortcuts (items G13-G17, G20 of the "VP64 Multithreaded AI" build), ticket 5639

Written 2026-12-16 for lead-5639 (account A, workstation). Epic 5628 (D420), child C7b, rows G13, G14, G15, G16, G17
and G20 of [multithreaded-ai-port.md](multithreaded-ai-port.md) section 4. Confidence marks: `[C]` read in the code
(the pin's files, the fork branch, the build's source copy, read only, nothing of it run), `[L]` run here, `[I]`
inferred. Times are EST.

## 0. In brief

- **Branch:** fork VoxPopuliTeam/VP64 `mt-ai-c7b`, cut from C1's `mt-ai-c1` `dea0fcb57` (on the x64 0.1b9d pin
  `cd49e5a20`). Define `VP64_MT_AI_C7B` (needs `VP64_MT_AI_C1`; the marker `VP64MtAiC7b.h` has its row in
  `tools/x64-dll/build.py`). Commits:

  | Commit | What | Author |
  |---|---|---|
  | `a36ff67fc` | the frame: `VP64MtAiC7b.h/.inl`, the sites table, `On()`, the verify switch, the counters, `CvGame.cpp` hooks | our own |
  | `b11591e11` | G13 diplomacy | OberjarlMagnus |
  | `f950f6621` | G16 passive religion spread | OberjarlMagnus |
  | `5a601ca95` | G14 settle plot | OberjarlMagnus |
  | `2df038aa8` | G15 building shortcuts | OberjarlMagnus |
  | `8e3b4e1df` | G17 mission shortlist and empty-plot early out | OberjarlMagnus |
  | `518e4b212` | G20 city connections by a flood | OberjarlMagnus |
  | `46d23c009` | G15's purchase site runs stock only in verify mode (review finding 1) | our own |

  The build's commits carry OberjarlMagnus as author, under their GitHub noreply address; the committer is the
  project's handle. The workers' clones had other hashes for G14, G15, G17 and G20 (`ab9ac756d`, `df9d22715`,
  `94fe38b1d`, `b54313d0d`); the branch holds the lead's picks listed above.
- **Keys**, all off by default, read by C1's accessor from environment variables (`1` or `on`, any case) until ticket
  5645 points the reader at `VP64Options.ini [Performance]`: G13 `AiDiploShortcuts` (`VP64_AI_DIPLO_SHORTCUTS`), G14
  `AiSettleShortcut` (`VP64_AI_SETTLE_SHORTCUT`), G15 `AiBuildingShortcuts` (`VP64_AI_BUILDING_SHORTCUTS`), G16
  `AiReligionPassiveSkip` (`VP64_AI_RELIGION_PASSIVE_SKIP`), G17 `AiMissionShortlist` (`VP64_AI_MISSION_SHORTLIST`),
  G20 `AiDirectConnections` (`VP64_AI_DIRECT_CONNECTIONS`).
- **Guard** `[C]`: every site asks `VP64MtAiC7b::On(site)` = C1's `VP64MtAi::ItemOn` (key on, not multiplayer,
  `CvGame::IsGameCoreUpdate()`, `MOD_CORE_DEBUGGING` off). Multiplayer, the UI thread and worker threads run stock.
- **Rule each item keeps** `[C]`: with the key on, every answer equals stock's and no stock call with a side effect
  (cache fill, counter, random draw, Lua hook) is skipped unless the shortcut makes it itself or shows it has nothing
  left to do. Section 2 is the argument, per item.
- **State on 2026-12-16** (section 4): linecheck and single-unit compiles pass; an independent read-only review of
  `518e4b212` found no answer that differs from stock's and one verify-mode defect, fixed in `46d23c009`. x64 fast and
  release-pgo builds exit 0 (release-pgo `33c3c80f`). **D24 PASS** with all six keys on and again with verify on
  (about 40 M comparisons of an item's answer with stock's over both games, 0 mismatches) `[L]`. **Gain, grade A on
  oldpc: all six keys on -5.06 % AI turn time (95 % CI -5.80 .. -4.32 %), games identical**; per key alone G20 -2.39 %,
  G15 -1.55 % (both significant), G17 -0.56 %, G14 -0.41 %, G16 -0.39 %, G13 +0.06 % (not significant) `[L]`.

## 1. What was taken from the build, per item `[C]`

- **G13 diplomacy (adapted).** Taken: `GetWarAllies` split into `CalculateWarAllies(..., bool compact)`; the compact
  scan of coop-war targets (the build's lambda became the class `VP64MtAiC7bDiplo::CoopWarTargets`, built lazily once
  per call); the approach ranking by a count (`VP64MtAiC7bDiplo::ApproachRanking`, the build's
  `LabDiplomaticRank::Count`). Left out: the fixed arrays in place of `vMinorsToCheck` / `vValidPlayers` (allocation
  only; a key could not switch them without a second copy of the function). With the define on and the key off the
  ranking runs `StockRanking`, a retyped copy of stock's three steps.
- **G14 settle plot (adapted: key and verify only).** Taken: the reject test (`VP64MtAiC7bB::SettleReject` = the
  build's `LabRank::Reject`) per plot at the same place. Key read once per `GetBestSettlePlot` call. Added
  `CvGame::VP64IsClosestCityPlotsMapDirty()` in `CvGame.h` (only without `VP64_SPEED_P3`, which declares the same).
  Left out: the landmass count cache (`LabSettlementLand::Query`, site `settle_landmass` unused): exact in principle,
  but it saves only a short sum per plot and needed its own lock and map checks in the build.
- **G15 buildings (three parts).** Prerequisite classes adapted: `VP64MtAiC7bB::PrereqClasses`, a mutable member of
  `CvBuildingEntry`, derived on first use from `GetPrereqNumOfBuildingClass(i) != 0` (the build changed the XML load
  instead), reset in `CacheResults`; `ClassWalk` walks it in both loops of `CvPlayer::canConstruct`. Great-work probe
  taken exact (`CvCityBuildings::VP64MayHoldGreatWork`, only for `iIndex >= 0`). Purchase widened: the build used the
  counts-free `IsCanPurchase` only when `!bUnitOnly && !bFaithPurchase`; ours for every unit of `ChooseHurry`'s loop.
  Not taken: the `labConstructResult` trace.
- **G16 passive religion (adapted).** Taken: the skip test (`VP64MtAiC7bReligion::PassiveSkip`) at the same place.
  The key replaces the build's per-update frame (`LabPassive::Frame`); `On()` = `MOD_BALANCE_VP` and the site's key,
  once per `SpreadReligionToOneCity` call. The pending test (`CvGameTrade::VP64MtAiC7bPassivePending`, declared in
  `CvTradeClasses.h`, defined in the item's .inl, `CvTradeClasses.cpp` untouched) is the early-out of
  `UpdateTradePathCache` as the fork has it: the clear-request count (`m_iTradePathsClearRequests`, added in the fork
  after the build's base) and each owner's per-thread refresh turn. The build read only the game-core counter.
  Left out: trace, timing samples, the frame.
- **G17 missions (part 1 adapted, part 2 exact behind the key).** The shortlist (`VP64MtAiC7bC::Shortlist`): taken
  with any checks >= 2, any flags and any turn limit (the build: 2 to 4 checks and one flag set, so one caller); P14
  not required (`NoSearchHooks` copies `VP64P14Guard`'s conditions); no `UnitPathCacheData` member and no
  `UnitPathUninitialize` hook (a search is bound by finder and generation id); the restore keeps the node's stale
  `iEndTurnDanger` (the build zeroed it). The empty-plot early out (`EmptyPlotFill`): the build ran it in every unit
  search without a key; ours is behind `On(SITE_MISSION_EXTRA)` (same key). Not taken: the trace
  (`VP64_MT_MESSENGER_TRACE`), the profiler.
- **G20 city connections (adapted).** Taken: the level-by-level flood in place of the three `GetPlotsInReach` calls of
  `CvCityConnections::UpdateRouteInfo`, as `CvStepFinder::VP64DirectFlood` and `VP64MtAiC7bC::DirectPlots`; same
  qualification and fallbacks (other configuration, a step-finder search open, `bad_alloc`). Changed: returns stock's
  `ReachablePlots` without `createIndex`, so the loops stay stock text (only the three call lines change). Not taken:
  the trace, the helper `RetireLabTradeSearch` (our generation step is inline).

## 2. The stock functions each item shortcuts, and their side effects `[C]`

### 2.1 G13, `CvDiplomacyAI::GetWarAllies` (site `diplo_war_allies`)

- Skipped or called fewer times: `CvPlayer::isAlive`, `isMajorCiv`, `getNumCities`, `getTeam`;
  `CvDiplomacyAI::IsHasMet` -> `CvTeam::isHasMet`; `CvTeam::IsHasDefensivePact`, `GetMaster`;
  `CvDiplomacyAI::GetCoopWarState` (table read). **Side effects: none.**
- Why equal: stock's inner scan (per ally, per team member, over the major players) qualifies a player only by tests on
  the call's state; `Collect` lists exactly these with stock's if/else-if structure (a defensive pact that fails its
  state test does not fall through to the master tests). Normal mode: pact with the target team ONGOING, or PREPARING
  when not defensive; the target's master >= PREPARING (stock's code, not its comment). Reverse mode: ONGOING in all
  three. Only the yes/no reaches the result; the push into `result` and `vCheckVassals`, the break and `bBreak` are
  stock's, so content and order are stock's. The function is const; the list cannot go stale within the call.
- Offline model check `[L, model]`: a Python transcription of both agreed on 200,000 random states (both modes,
  defensive both ways). Tests the transcription, not the compiled code.

### 2.2 G13, approach ranking in `SelectBestApproachTowardsMajorCiv` (site `diplo_rank`)

- Skipped: `CvWeightedVector::push_back` (an `ASSERT(iWeight >= 0)` only in non-final builds; the count keeps it per
  player read), `StableSortItems` (local vector), `GetElement`. `GetPlayerStrategicApproachValue` (table read) is still
  called. **Side effects: none.**
- Why equal: `StableSortItems` is `std::stable_sort`, highest weight first. The first index of the player = entries of
  higher weight + entries of equal weight earlier in the input; absent player = -1, stock does nothing. The body (stock
  text) runs once for a place >= 0 because every path ends in `break`. Model check `[L, model]`: 200,000 random lists
  with duplicates, ties and negative weights, equal to Python's stable sort.

### 2.3 G14, `CvPlayer::GetBestSettlePlot` (site `settle_skip`)

- When: no unit, no AI logging, after the zone and at-war checks, before `IsPlotTargetedForCity`; the found-value cache
  current (`m_iPlotFoundValuesUpdateTurn` = this turn, size = plot count) and the closest-city map not dirty. Reject
  when the cached value is < 0, or == 0 with cities.
- Skipped: `IsPlotTargetedForCity` (operations loop, `plotDistance`); `GetCityDistanceInPlots` ->
  `CvGame::GetClosestCityDistanceInPlots` -> `CvDistanceMapWrapper::GetDistance` (rebuilds only when dirty; the skip
  needs it clean); `MapToPercent`; `CvMap::getLandmassById`, `getCapitalCity`, `CvLandmass::getCitiesPerPlayer`;
  `CvPlot::isCoastalLand()` (cached flag by default); `CvPlot::getFoundValue` -> `getPlotFoundValue` ->
  `updatePlotFoundValues` (returns at once with the cache current). **Side effects: none** under the two conditions.
- Why equal: stock's final test `(cities == 0 && value < 0) || (cities > 0 && value <= 0)` drops the same plot before
  `vSettlePlots.push_back`; both conditions are re-checked per plot, so a refresh by an earlier plot is seen. Barbarians
  and minors without settlers never set the update turn: never skipped.

### 2.4 G15, `CvPlayer::canConstruct` prerequisite loops (site `building_prereq`)

- Per unlisted class (prerequisite count 0), both loops: `GC.getBuildingClassInfo`,
  `CvCivilizationInfo::getCivilizationBuildings`, `GC.getBuildingInfo`, `CvTeam::isObsoleteBuilding`,
  `CvPlayer::getBuildingClassCount`, `getBuildingClassPrereqBuilding` (returns 0 at once for a count of 0). **Side
  effects: none.** The bodies act (tooltip, `return false`, city name list) only on `have < need`, i.e. `have < 0`,
  excluded because the list is used only when every count is >= 0 (else stock's walk). Listed classes go in ascending
  order, so tooltip lines keep stock's order.
- Thread safety: the lazy list has one writer, because `On()` needs `IsGameCoreUpdate()`.

### 2.5 G15, `CvGameCulture::GetGreatWorkController` (site `building_great_work`)

- At class 1 of a city with no stored great-work entry equal to `iIndex`, the city is left. Skipped for classes 1..N:
  `CvCity::GetBuildingTypeFromClass` (the lazy `CacheBuildingTypeByClass` already ran at class 0), `GC.getBuildingInfo`,
  `CvCityBuildings::GetNumBuilding`, `GetBuildingGreatWork`. **Side effects: none.** Stock can return only on a stored
  index equal to `iIndex` >= 0, which does not exist there.

### 2.6 G15, `ChooseHurry` unit purchase in `CvCityStrategyAI.cpp` (site `building_purchase`)

- The `CvCity::IsCanPurchase` overload without counts first builds the player's building counts (`firstCity/nextCity`,
  `GetAllBuildingsHere`, a local vector); the shortcut passes a static empty vector. **Side effects: none** (reads, a
  local allocation). The counts are read only in the building branch (`canConstruct` under `eBuildingType !=
  NO_BUILDING`); for a unit, gold or faith, they are never read.

### 2.7 G16, `CvGameReligions::SpreadReligionToOneCity` (site `religion_passive`, Vox Populi only)

- When: the source city's majority is not `eReligion`, `GetReligion(eReligion, owner)` is not NULL, the religion's
  beliefs belong to `eReligion`, and no trade path refresh is pending for either owner.
- Skipped: `IsCityConnectedToCity` (`GetReligion` index fill: the skip makes the same call;
  `CvReligionBeliefs::GetSpreadDistanceModifier` -> `IsBeliefValid` -> `GetReligion` of the beliefs' religion: the slot
  just filled; `GetReligionDistance`, `GetReligiousMajority`, `GetOwnedReligion`, `GetStateReligion`,
  `CvPlayerTrade::GetTradeRouteRange`: reads; four `CvGameTrade::HavePotentialTradePath`, each running
  `UpdateTradePathCache` = `ClearTradePathsCacheIfRequested` and the once-a-turn refresh: both excluded by the pending
  test, so the calls only read the cache) and `GetAdjacentCityReligiousPressure` (returns 0 for a non-majority religion
  before any modifier). **Side effects: none left.**
- Why equal: with pressure 0 nothing after `if (iPressure > 0)` runs (no `AddReligiousPressure`, `RecomputeFollowers`,
  `IncrementNumTradeRouteConnections`); the connection's yes/no does not matter.

### 2.8 G17 part 1, the mission shortlist (site `mission_shortlist`)

- Where: around the exact-search loop of `CvPlayerAI::FindBestReachableMissionPlot`; a land, non-combat unit that cannot
  attack, AI, guard passed. Each search is checked at `UnitPathInitialize` (finder `GC.GetPathFinder()`, lock held,
  same unit, place, moves, turn and slice, PT_UNIT_MOVEMENT, valid destination, empty ZOC ignore list, same flags, at
  most `checks` searches); any other unit search on the thread ends it. `UpdateNodeCacheData` restores a plot's record
  recorded by the first search instead of filling it.
- Skipped (the whole fill): `CvPlot::isRevealed`, `isVisible`, `getTeam`, `getPlotCity`, `CvTeam::isAtWar`,
  `CvUnit::isNativeDomain`, `CvPlot::isValidRoute`, `getAirliftFromPlot`, `getSealiftFromPlot`, `canChangeAdmiralPort`,
  `isVisibleEnemyUnit`, `isVisibleEnemyDefender`, `isNeutralUnit`, `CanStackUnitAtPlot`, `canEnterTerrain` (P5's
  `VP64CanEnterTerrainBoth`), `canEnterTerritory`, `CvUnitMovement::GetMovementCost*FromPromotions`. **Side effects:
  reads only**, except the Lua events CanAirliftFrom, CanSealiftFrom, CityCanAirlift, CityCanSealift, which the guard
  requires off. `canLoad`'s CanLoadAt is reached for air units only. No lazy cache is filled on these paths.
- Why equal: the fill depends on the plot, the unit, the sanitized flags and the destination only through
  `bIsDestination` (adds MOVEFLAG_ATTACK only for a unit that can attack: excluded). Between searches only
  `GeneratePath` / `GetPathLastPlot` run (path cache, the held lock is never let go). A danger rebuild
  (`UpdateDanger`, which raises the city bombard range event) ends the shortlist (`ShortlistInterrupt`). The restore
  sets the generation id and `bEndTurnDangerKnown = false`: the node is stock's bit for bit.

### 2.9 G17 part 2, the empty-plot early out (site `mission_extra`, same key)

- In `UpdateNodeCacheData`'s visible-plot branch, for a plot with no head unit: skipped `isVisibleEnemyUnit`,
  `isVisibleEnemyDefender`, `isNeutralUnit` (all false on an empty plot) and `CanStackUnitAtPlot` (=
  `getUnitLimit() > 0` there, since `CountStackingUnitsAtPlot` is 0). **Side effects: none** (reads). Runs in every
  unit search on the update thread, not only missions.

### 2.10 G20, `CvCityConnections::UpdateRouteInfo` (site `direct_connections`)

- Stock: three `CvPathFinder::GetPlotsInReach` (road, rail, water) -> `Configure` -> `FindPathWithCurrentConfiguration`
  with no destination and no cost function: every step costs `PATH_BASE_COST`, no heuristic, so the search is
  breadth-first, popped level by level, each level in ascending plot index (`PrNodeIsBetter`: cost, then y, then x).
  Validity (`CityConnectionLandValid`, `CityConnectionWaterValid`) reads only the entered plot. River edges
  (`AddCityConnectionRiverConnections`, road only, `MOD_BALANCE_RIVER_CITY_CONNECTIONS`) follow the source's rivers.
- The flood reproduces the entries (`SMovePlot` with level, 0 moves, stock's normalized-distance expression).
- Finder state skipped: nodes, lists, `m_pBest`, `m_iDestHitCount`, debug counters, lift flags (stock leaves them until
  the next `Reset()`; we reset at once; every step-finder user starts with a generation step and `Reset` before reading
  nodes, by grep); the generation id +1 as stock; P5 PF12's stamp counter is not advanced (stamps are compared only for
  equality); P5's lazy memo may be allocated later (zeros either way). **Side effects: none that a reader sees.**

## 3. Verify mode and counters `[C]`

`VP64_MT_AI_C7B_VERIFY=1` (read once per process): where a site can, it computes its own answer and stock's, uses
stock's, and counts. The game is then stock's. `VP64_MT_AI_C7B_DIR` = a folder: `VP64MtAiC7b-<pid>.txt` is rewritten
there at most once a second from `CvGame::update` and at `CvGame::uninit` (the server ends with `TerminateProcess`, so
nothing is written at unload): the keys, `verify 0|1`, and per site calls (`On()` true), taken, compared, mismatches.

| Site | Verify compares |
|---|---|
| `diplo_war_allies` | both result vectors, content and order |
| `diplo_rank` | the counted place against `StockRanking`'s index |
| `settle_skip` | a rejected plot is not skipped; at `getFoundValue` the value against the cached one and stock's final test |
| `building_prereq` | stock's full walk; per unlisted class `have < need` (const reads) is a mismatch |
| `building_great_work` | the left city is walked anyway; a hit is a mismatch |
| `building_purchase` | **nothing since `46d23c009`**: verify mode runs stock's call alone (a second `IsCanPurchase` raised the `CityCanTrain` Lua hook twice) |
| `religion_passive` | stock's two calls where the skip would fire: pressure != 0, trade route count != 0, changed majority, changed clear count or refresh turn; then stock's text runs |
| `mission_shortlist` | the restore never answers; all 21 filled fields of stock's fill against the record, and the danger unknown; a mismatch ends the shortlist |
| `mission_extra` | the four stock queries beside the early out, then stock's text |
| `direct_connections` | the flood (without generation step and `Reset`), then stock's `GetPlotsInReach`; every entry in order (index, length, moves, distance) and the size |

Unused rows: `diplo_extra`, `settle_landmass`, `settle_extra`, `building_extra`, `religion_extra`, `direct_extra`.

Expected with the keys on `[I]` (worker C): `mission_shortlist` taken > 0 on turns where great people pick mission plots;
`mission_extra` taken very large; `direct_connections` taken 3 per city with a harbour (2 otherwise, 0 when
land-blockaded) per player turn. Verify runs: mismatches 0 everywhere. `counters_5639.py` sums a folder.

## 4. Results

| Check | Result |
|---|---|
| `linecheck55.py --base cd49e5a20 --define VP64_MT_AI_C1,VP64_MT_AI_C7B` (`perf/evidence/0562/5320/`) at `518e4b212` | OK, 16 files `[L, 2026-12-16]` |
| Review: define-off text against the pin, text and `__LINE__` per line, every changed file | identical; one redundant `#line 808` in `CvGame.h` 812-816 inside a define-on block `[C]` |
| tucheck, part A (`CvDiplomacyAI.cpp`, `CvReligionClasses.cpp`), define on / off | exit 0, 0 errors, 0 warnings in the tree `[L, 13:08:48 / 13:09:29]` |
| tucheck, part B (`CvPlayer.cpp`, `CvBuildingClasses.cpp`, `CvCultureClasses.cpp`, `CvCityStrategyAI.cpp`), on / off | exit 0, 0 errors, 0 warnings `[L, 13:09-13:11]` |
| tucheck, part C (`CvAStar.cpp`, `CvPlayerAI.cpp`, `CvDangerPlots.cpp`, `CvCityConnections.cpp`), on / off | exit 0, 0 errors, 0 warnings `[L, 13:33:13-13:33:57]` |
| tucheck after `46d23c009`: `CvCityStrategyAI.cpp`, `CvGame.cpp` | pass `[L, 2026-12-16]` |
| G13 offline model checks (war allies, ranking) | 200,000 random states each, equal `[L, model]` |
| x64 fast build at `46d23c009` (`build_5639.sh fast`, GAP #45078 on MC #45071, `--jobs 4`) | rc 0 in 106 s, 0 errors, 0 unresolved, narrowing 0 new (796 sites, baseline 809); marker defines end `VP64_MT_AI_C1`, `VP64_MT_AI_C7B`; DLL `247134c4` (13,970,944 B) `[L, 13:59-14:01]` |
| x64 release-pgo at `46d23c009`, 0.1b9d profile `vp64-cd49e5a20.profdata` (175a9855, `--profile-unlocked`; LTO place on hold #45100) | rc 0 in 331 s (link 254 s), 0 errors, 0 unresolved, narrowing 0 new; 94 of 30,175 functions unmatched (0.31 %, profile current); DLL `33c3c80f` (17,227,264 B) `[L, 16:50-16:56]` |
| D24 arm `on`: all six keys = 1; `d24_5639.sh run` = 5632's `d24ws_mtai.sh`, run_d10 tiny + standard `--allow-subset --jobs 1`, `33c3c80f` in server `ee255619`'s bin vs the pin's x86 twin `115de941` (SLOT #45119) | **PASS**, parts 1-3 both games, 1010 s, no `refused` line `[L, 17:06-17:23]` |
| D24 arm `verify`: the same plus `VP64_MT_AI_C7B_VERIFY=1` | **PASS**, 1004 s; counters 0 mismatches in every site `[L, 17:23-17:40]` |
| Gain, oldpc, `job5639.py`: arms off, all, each key alone, H551-T200 turns 201-220 (job 20261216-180457-6faa, TB_GRANT 5639-O1) | all - off **-5.06 %**, games IDENTICAL; section 4.1 `[L, 19:08-20:03]` |

The D24 counters (24 server processes per arm; `server/evidence/5639/d24ws/c7b-counters-*.txt`) show every site ran
in both games `[L]`:

| Site | Arm `on`: calls / taken | Arm `verify`: compared / mismatches |
|---|---|---|
| diplo_war_allies | 508,318 / 1,200,437 coop-war scans answered by the target list | 508,318 / 0 |
| diplo_rank | 20,742 / 145,194 rankings by count | 145,194 / 0 |
| settle_skip | 3,651 / 2,443,179 plots not scored | 2,443,179 / 0 |
| building_prereq | 2,477,076 / 4,416,876 short class walks | 4,416,876 / 0 |
| building_great_work | 10,949 / 214,911 cities skipped | 214,911 / 0 |
| building_purchase | 2,875,018 / 2,875,018 | not compared (stock only in verify mode) |
| religion_passive | 31,736 / 939,047 pressure calls skipped | 939,047 / 0 |
| mission_shortlist | 1,670 / 3,329,758 node fills restored | 3,329,758 / 0 |
| mission_extra (empty-plot early out) | 27,191,696 / 27,191,696 | 28,100,322 / 0 |
| direct_connections | 75,314 / 75,314 floods | 75,314 / 0 |

`settle_landmass` and the `_extra` rows other than `mission_extra` have no code (0). The verify arm counts more
empty-plot fills than the `on` arm because there the shortlist recomputes the node fills it would restore.

### 4.1 The gain on oldpc (grade A) `[L, 2026-12-16 19:08-20:03 EST]`

Job 20261216-180457-6faa (`grant_5639.sh` -> `oldpc_go.sh` -> `tb5639.py submit`, TB_GRANT 5639-O1, MC-B #45108):
one x64 release-pgo DLL `33c3c80f` (fork `46d23c009`, profile `vp64-cd49e5a20.profdata` 175a9855) in server.exe
`ee255619` with the x64 libraries of 5423's inputs, VP 5.5.1 test data of 5381 (database `0cd339f2`, localization
`b2244abc`, game folder 7,095 files `c706a197`), 5630's save H551-T200 (`3229379c`: Continental Drift, Huge, 12 majors,
24 city states, Emperor), timed turns 201-220, AI logging off, statistics logging on, `perf/tbjobs/series.py`, 8 arms x 6
rounds interleaved with the order rotated. The arms are the same bin and differ only in the six environment variables.
oldpc (i7-6700K, 4 cores / 8 threads), quiet job, alone, undisturbed False (foreign cores 0.091: MsMpEng in 30 runs;
svchost, RuntimeBroker, SearchApp, explorer in a few); the windowcheck's flagged-out results agree with all runs. Free
commit at the memprobe before: 24.8 GB. Evidence `server/evidence/5639/oldpc-6faa/` (analyze.txt, windowcheck, series,
ledger run records, counters, compare).

| Arm | s/turn mean | sd | cv | 95 % CI | boot+load | peak WS | Arm - off | 95 % CI of the difference |
|---|---|---|---|---|---|---|---|---|
| off (all six keys off) | 3.175 | 0.018 | 0.57 % | 3.156-3.194 | 5.38 s | 248 MB | | |
| **all six on** | **3.015** | 0.018 | 0.59 % | 2.996-3.033 | 5.11 s | 248 MB | **-0.161 s, -5.06 %** | -5.80 .. -4.32 % |
| G20 dir alone | 3.099 | 0.024 | 0.77 % | 3.074-3.125 | 5.19 s | 249 MB | -0.076 s, -2.39 % | -3.26 .. -1.51 % |
| G15 bld alone | 3.126 | 0.014 | 0.44 % | 3.112-3.140 | 5.14 s | 249 MB | -0.049 s, -1.55 % | -2.21 .. -0.90 % |
| G17 mis alone | 3.157 | 0.009 | 0.29 % | 3.148-3.167 | 5.21 s | 249 MB | -0.018 s, -0.56 % | -1.18 .. +0.05 % (n.s.) |
| G14 set alone | 3.162 | 0.026 | 0.81 % | 3.135-3.189 | 5.20 s | 249 MB | -0.013 s, -0.41 % | -1.32 .. +0.50 % (n.s.) |
| G16 rel alone | 3.163 | 0.021 | 0.68 % | 3.140-3.185 | 5.20 s | 249 MB | -0.012 s, -0.39 % | -1.21 .. +0.43 % (n.s.) |
| G13 dip alone | 3.177 | 0.012 | 0.38 % | 3.164-3.190 | 5.21 s | 249 MB | +0.002 s, +0.06 % | -0.59 .. +0.70 % (n.s.) |

Detectable differences 0.023-0.036 s per arm pair. Machine CPU 16.1-16.9 % in every arm (one thread of 8 = 12.5 %).
**Games: off against all IDENTICAL** (statscmp of round 1, 15 tables, 217,283 rows, turns 200-221); the counters show
0 mismatches, and each key's sites are active only in its own arms.

**Why it moved** `[I, from the counters; no sampled profile was taken]`: the single-key gains add up to -5.24 %, close
to the -5.06 % of all six together, so the items act on separate work. Per run (boot, load and 20 turns) of the `all`
arm: 7,870 city-connection reach queries answered by the flood (G20, about 390 a turn; -0.076 s a turn is about 0.19 ms
saved per query: the step finder's open-list search over the whole map against a plain breadth-first pass); 377,600
`canConstruct` calls with 725,622 short class walks, 269,983 purchase checks without the building-count vector and
173,099 cities skipped by the great-work probe (G15; -0.049 s a turn is about 2.6 us per `canConstruct` call);
1,944,400 restored node fills in 303 mission shortlists and 5.6 M empty-plot early outs (G17); 325,207 plots not
scored in 60 settle searches (G14); 708,204 skipped pressure calls (G16); 308,857 coop-war scans and 17,542 rankings
(G13: no measurable gain on this save). A before/after sampled profile (`perf/profilekit`) is not done: a follow-up for
the promotion question, not needed for an experimental key.

Against the third-party build's whole DLL (-18.3 % on the same save and machine with release-pgo, 5630 section 11),
these six single-threaded items give about 5 points of it.

The single-unit compiles used the template `C:/c5-64bit-work/5632/fast-on` (a fast build's `compile.log`), which
defines `VP64_SPEED_P3`; so `CvGame.h`'s C7b copy of `VP64IsClosestCityPlotsMapDirty` (used only without P3) was not
compiled `[I: same one-line body]`. The G14 and G17 commits were not compiled alone.

## 5. Costs with the keys off (review) `[C]`

- Every site: one `ItemOn` (a key array read) per call; for `mission_extra` per empty visible plot, after a head-unit
  test that every visible plot fill now makes.
- G20, define on, key on or off: every `FindPathWithCurrentConfiguration` of every finder calls `GC.GetStepFinder()`
  and compares a pointer; step-finder searches add an interlocked increment and decrement (`StepDepth`). Not measured;
  small next to a search `[I]`.
- G13 ranking, define on, key off: `StockRanking` does stock's work (vector, stable sort, search).
- `VP64_SPEED_OPENLIST_VERIFY` builds only: the flood's `Reset()` runs the open-list check's `EndSearch/StartSearch`
  once more (test counters).

## 6. Risks and open questions

Review findings (finding 1, the G15 purchase verify defect, is fixed in `46d23c009`):

2. **G15 canConstruct cost** `[I]`: `ClassWalk`'s usability test scans all of `vPreExistingBuildings` (one entry per
   building, about 2x the class count in VP) on each call that reaches it, to save a loop over classes. The saving may
   be small or negative: the key's gain must be measured alone before it ships (`job5639.py` arm `bld`).
3. **G20 purity** `[I]`: equality rests on reading that no validity or extra-children callback of the two path types
   has a side effect or reads the parent. Re-check at every pin change; a callback change would not be noticed by the
   function-pointer check.
4. **G20 nested search** `[C/I]`: `StepDepth` counts only searches inside `FindPathWithCurrentConfiguration`. The
   fallback is right only if no caller keeps using the step finder's lists after `FindPath` returns while a
   city-connection update can run. `GetPath`, `GetPlotsInReach`, `GetMultiplePaths` read them at once; no
   counterexample found, nothing enforces it.
5. **G17 hooks** `[I]`: "no Lua hook in a land unit search changes a fill input" rests on P14's hook list and a grep;
   `PathCost` and `PathValid` were not re-audited. A mod with CanMoveInto, airlift or sealift events turns the
   shortlist off.
6. **G16 divide by zero** `[I]`: stock's `IsCityConnectedToCity` divides by the trade route range; with a range of 0
   and a cached path stock would crash where the skip does not. No known setup has a zero range.

Workers' open questions:

- G16 reads `m_iTradePathsClearRequests` without a lock, as stock does; under the guard state changes come from the
  same thread `[I]`. G16 runs only in Vox Populi games (Community Patch games run stock).
- G14 fires only for calls without a unit and without AI logging: a run with AI logging on never takes it.
- G17's shortlist is wider than the build's (any flags, 2 to 12 checks; callers: merchant 4, the `iFlags` caller 4,
  musician 12). Exact by the same argument, but the build only ever ran the narrow case. When the danger plots are
  dirty at the first search, that shortlist keeps nothing.
- G15 canConstruct with a negative class or building count (a stock bug state) falls back to stock's walk.

## 7. Traps met (2026-12-16) `[L]`

- linecheck55 needs its own `#line` after every `#else`, not only after `#endif`.
- Edit anchors in the pin's files repeat: `#endif` followed by `#line 4692` occurs 4 times in `CvAStar.cpp`; anchor on
  unique text (about 5 minutes lost).
- tucheck takes the defines of the template's compile line: the template had `VP64_SPEED_P3`, so a block only for
  builds without P3 was never compiled. Check which defines the template carries.
- tucheck is a light step (PCH about 5 s, 5-35 s per unit, no link): the MC allowed it without a desk place (#45030);
  run it through quietlock `--light`.
- A session restart stopped workers A and B at about 13:00; their successors reviewed the uncommitted work line by
  line against the pin before committing.
- A verify mode that calls a stock function twice is not free of side effects when that function raises a Lua hook
  (`CvCity::canTrain` raises `CityCanTrain`); found only by the review.

## 8. Not verified

- D24 covers the tiny and standard games only (the huge game is not in `--allow-subset`); a 43-civ build, VP 5.4.8
  and windowed play were not run.
- The G13 model checks test a transcription, not the compiled code.
- The G17 claim that no other Lua hook is reachable is a grep `[I]`.
- Multiplayer: every site is closed when the guard fails `[C]`; not run.
- The gain is one save (H551-T200, turns 201-220) on one machine; the Large and 43-civ setups of the epic's promotion
  rule were not run, and no sampled profile was taken (4.1).

## 9. Scripts

`server/evidence/5639/` (own code, run from the worktree root): `tucheck.py` (chosen translation units against the PCH
with the clang-cl line of an earlier fast build's `compile.log` plus extra defines, no link; exit 0 = all compiled);
`build_5639.sh fast|rel` (x64 fast in a GAP place; release-pgo in an LTO/SLOT place with the 0.1b9d profile and
`--profile-unlocked`; defines from `build.py`'s marker rows, no `CL`); `privacy_5639.sh` (identity check, grep of the new
commits for local paths, decision ids, agent and owner names); `push_5639.sh` (`mt-ai-c7b` to VP64 by name,
fast-forward only); `tb5639.py arms|inputs|submit` (the one arm bin folder, `inputs.json`, the testbed submit);
`job5639.py` (the oldpc gain job: one DLL, arms differ only in the six variables, `series.py` turns 201 .. to-turn-1
from H551-T200, interleaved, AI logging off, round 1's `stats.db` off against all, counters per arm); `oldpc_go.sh`
(the grant's checks: memprobe >= 6 GB free commit, oldpc idle, RTSS closed, branch pushed; then the submit);
`analyze_5639.sh <job>` (fetch, statistics against `off`, window checks, counters); `counters_5639.py <dir>` (sums the
`VP64MtAiC7b-<pid>.txt` files; last line `counters_5639: files N, mismatches M`).
