# Speedups P3, tactical AI: A5, TA14, MB2 (ticket 4809): design note

Ticket `tracker/issues/4809-speedups-p3-tactical.md`, epic 0504. impl-4809, 2026-11-18/19. Line numbers are at pin batch
5's x64 branch `x64-batch5` `1fd51353e` (fork `CvGameCoreDLL_Expansion2/`; batch 4 `c29442e8c` + 4813's finder fix +
x64-ifver; lines of the files below are the batch-4 lines, neither commit touches them). Fork clone of this ticket
`C:/c5-64bit-work/4809/fork`; package branch **`perf/speed-p3`**, cut from `x64-batch5` on 2026-11-19 01:05
(`perf/evidence/0504/4809/recut_b5.sh`; it was first cut from `c29442e8c` with no commits, lead-0504's order after batch
5 appeared). One define `VP64_SPEED_P3` for the package; each item its own counter (section 5). Confidence marks as in
`research/README.md`. (Replaced 2026-11-19: the 2026-11-18 21:15 draft's TA14 notes, now section 1.)

## 1. TA14: the unread citadel scan

**What runs** `[C]`. The `CvTacticalPlot` constructor (`CvTacticalAI.cpp`:8534, the line at 8557) sets `bMightWantCitadel =
kPlayer.IsNicePlotForCitadel(pPlot)` for every tactical plot. `IsNicePlotForCitadel` (`CvPlayerAI.cpp`:3442) calls
`GetTopCitadelPlotsCached` (3414), which once per player per game turn (`m_iCurrentCitadelTargetsTurn`) runs
`GetBestCultureBombPlots(eGeneral, {}, bCheckDanger=false)` (3195) over every plot of the map and keeps the top 5 in
`m_vCurrentCitadelTargets`. Nothing reads the result: `isNicePlotForCitadel()` (`CvTacticalAI.h`:914) has no caller;
`GetTopCitadelPlotsCached`, `m_vCurrentCitadelTargets` and `m_iCurrentCitadelTargetsTurn` (`CvPlayerAI.h`:112-113,
reset at `CvPlayerAI.cpp`:97) have no other user and are not serialized. So the scan can affect the game only through
its side effects.

**Side effects, call by call** `[C, by reading]`:

1. *The closest-city map refresh.* For a candidate plot that passes the GP-improvement, `canBuild`, razing and
   `GetDefenseBuildValue / 10 > 0` tests, the scan calls `GetClosestCityByPlots` and `GetCityDistanceInPlots`
   (`CvPlayer.cpp`:41749-41770). For a major civ they read `CvGame::m_cityDistancePlots`, whose getters run `Update()`
   when the map is dirty (`CvDistanceMap.cpp`:123-168); for a minor civ they use the capital and `plotDistance` (no map).
   `CvDistanceMapByPlots::Update()` (226-266) reads only the alive players, their city lists (ids, plots) and
   `isMajorCiv` (and, **corrected 2026-12-20, 5871**, the owner of each plot, which decides between cities at the same
   distance; a change of an owner called nothing until 5871's mend, so until then a map refreshed early and one refreshed
   late in the turn could differ; the guard below replays the same call and is not touched by this:
   `03-dll-engine-boundary/save-determinism.md` 2k). Every change of the others calls `SetClosestCityMapDirty()` **after** the change: `initCity`
   (`CvPlayer.cpp`:2923, after `addCity` and `init`), `deleteCity` (41719; `acquireCity` and city death go through it),
   loading (45957); a player's death follows the deletion of its last city, a rebirth an `initCity`. So outside the
   inside of `initCity` (between `addCity()` and its `SetClosestCityMapDirty()`), a read returns the current state
   whether or not the scan refreshed the map before. **Inside that window it does not**: if the map was dirty before
   `initCity` and the scan was the last reader, the scan's refresh leaves it clean with the old cities, and a read inside
   `CvCity::init` gets the old map; without the scan the same read finds it dirty and rebuilds it with the new city
   half made. That is the refresh the review asked to keep. **The guard** (exact): on the speed path, at the place where
   the scan ran (the first `IsNicePlotForCitadel` of the player in the turn), if the player is a major civ and the plots
   map is dirty, replay the scan's loop **up to its first call of `GetClosestCityByPlots`** (the same builds, the same
   plots in the same order, the same tests before the call) and make that call; if no plot reaches it, make none. When
   the map is clean the call is a pure read, so nothing is replayed (the common case: the map is dirty only after a city
   change and until its next reader).
2. *Lua hooks.* `canBuild` -> `canHaveImprovement` raises `GameEvents.PlotCanImprove` only with `MOD_EVENTS_PLOT`
   (`CvPlot.cpp`:2913). Our option file has `EVENTS_PLOT` = 0 (`(1) Community Patch/Database Changes/
   NewCustomModOptions.xml`:1046) `[C]`. The speed path runs the original scan whenever `MOD_EVENTS_PLOT` is on, so a mod
   set with the option on keeps the hook calls (and the two-thread unlock that every raise does).
3. *Reads.* `GetCultureBombBoost` (a field), `getImprovementType`, `GetImprovementInfo`, `canBuild` (const; its only
   static is the `IMPROVEMENT_FEITORIA` id, initialised once), `getOwningCity`, `IsRazing`, `GetDefenseBuildValue`
   (const), `RING` iteration, `isCity`, `getOwner`, `getTeam`, `IsStealBlockedByImprovement`, `IsChokePoint`,
   `getResourceType`, `IsImprovementEmbassy`, `GetPlayerThatBuiltImprovement`, `getYield`, the minor-civ queries
   (`IsFriends`, `IsProtectedByMajor`, `GetAlly`), `GetCivOpinion` (const) and `IsBadTheftTarget` (non-const by
   signature; reads approach, war state and minor friendship). The `mutable` members on these paths are `CvPlot`'s water
   and adjacency flags (`CvPlot.h`:977-980), memo bits of terrain facts. `[I]` none of them changes what a later call
   returns; the identity runs (section 6) are the check.
4. *An original defect, harmless to the removal:* `goodPlots.top()` after the last `pop()` reads an empty priority
   queue (`CvPlayerAI.cpp`:3433) whenever the last candidate is taken without a 30 % drop before it: a read of the
   vector's still-allocated buffer past its size (it returns the candidate just taken), no write, no fault in our builds,
   the same list as with a check. Upstream #13885 adds the check (ticket 5631, 2026-12-16, `[C]` + stand-in `[L]`:
   [upstream-take-13885.md](../03-dll-engine-boundary/upstream-take-13885.md) 3). (Corrected 2026-12-16 by 5631; was
   "when fewer candidates than 5 exist: a read of freed or unused memory".)

**The speed path** (`CvPlayerAI::IsNicePlotForCitadel`, `VP64_SPEED_P3`): with `MOD_EVENTS_PLOT` off, keep the once per
player per turn test on `m_iCurrentCitadelTargetsTurn` (set it as the original does), run the guard of item 1, return
false (the field is unread). Counters: `P3_TA14` scans skipped, `P3_TA14G` guard replays, `P3_TA14R` refreshes made.

## 2. MB2: the simulation's buffers kept across a player change

**What happens at the pin** `[C]`. The tactical simulation keeps three pools of preallocated slots: `gTactPosStorage`
(6000 `CvTacticalPosition`), `gSupportPosStorage` (60 `CvSupportPosition`), `gAssignmentStorage` (2000
`STacticalAssignment`) (`CvTacticalAI.cpp`:43-45). `FindBestUnitAssignments` (12190) starts every simulation with
`reset(eLastTactSimPlayer != ePlayer)` on each (12252-12254): a soft reset (same player) only sets the use count to 0
and keeps every slot's containers with their capacity; a **hard reset** (the player changed) also `wipe()`s every slot
of the pool (`swap` with an empty container: all buffers freed) and empties the tactical pool's spare buffer lists
(12921-12944). So the first simulation of every player in a turn starts on empty slots and allocates again what the
previous player's simulations had grown. MB2: on the speed path a hard reset does what a soft reset does (keeps the
buffers), unless the kept memory passes a cap; then it wipes as the pin does.

**Why this is exact** `[C]`: the game's result depends only on the containers' contents, never their capacity, as long
as every slot is fully re-initialised before it is read. Slots are only handed out by `peekNext()` and then
- a tactical root by `initFromScratch` (10135-10170): sets every scalar and `clear()`s every container field
  (`childPositions`, `tactPlotLookup`, `tactPlots`, `availableUnits`, `notQuiteFinishedUnits`, `finishedUnits`,
  `assignedMoves`, `enemyPlots`, `freedPlots`, `unitDamageDealt`, `plotScores`): every field `wipe()` touches
  (`CvTacticalAI.h`:1271-1283, 1365-1371);
- a tactical child by `initFromParent` (10173-10218): every scalar from the parent, `childPositions.clear()`, and every
  copy-on-write field `inheritFrom` the parent (parent pointer set, `dirty` false: `read()` returns the parent's data
  and `write()` first copies it over the local buffer, `CvTacticalAI.h`:1125-1166; old local contents are never read);
- a support root by `initFromTacticalPosition` (11662-11716) and a child by `initFromParent` (11718-11757): the same
  pattern for its fields (`finalCombatPositionUnits` included);
- an assignment slot by `STacticalAssignment::init` (all eight `peekNext()` sites, 7819-10974) which sets every field
  and `clear()`s `unitDamage` and `unitHealing` (`CvTacticalAI.h`:588-589).
The soft reset already relies on exactly this (slots reused within a player's turn hold the previous simulation's
contents); a hard reset without `wipe()` leaves the same kind of contents, from another player. The spare lists hold
buffers whose contents the adopting field clears or never reads (the same argument; `adoptSpare` only moves a buffer
into a field whose capacity is 0, `CvTacticalAI.h`:1618-1625). The slot addresses (`aPositions + i`) are fixed for the
pool's life, so nothing that keys on a slot pointer moves.

**Pointer-order check** `[C]` (no iteration ordered by pointer value that MB2 could move): the open-position heap orders
by generation, last-round score and slot ID (`PrPositionSortHeapGeneration`, `CvTacticalAI.h`:1233-1255); completed
positions by total score, assignment count, ID (1257-1268); `gOverAllChoices`, `gPossibleMoves`,
`gPossibleRangedAttacks` (`OptionWithScore<STacticalAssignment*>`) by score only, stable (`CvGameCoreUtils.h`:448-452;
the pointers are slots of `gAssignmentStorage`, fixed); `SComboMove` by score (`CvTacticalAI.h`:708-722); the sets of
units and plots in `CvTacticalAI.cpp`:2591-2665 by unit id and plot index (`PrSortByUnitId`, `PrSortByPlotIndex`); the
one pointer-keyed container, `map<const CvTacticalPosition*, ...> nextAttackPosition` (12760, used by `find` at 11421),
keys on slot addresses, which MB2 does not move. No container's buffer address is a key or a sort criterion.

**The cap and the memory** : before skipping a wipe the speed path sums the kept capacity of the tactical pool (each
slot's vector fields: capacity x element size; `plotScores`, a `map`, as size x 48 B `[I]` node size; the spare lists'
buffers) and wipes as the pin does when the sum exceeds `VP64_SPEED_P3_MB2_CAP_MB` MiB (**default 16 since
fork `a6fc1778b`, 2026-11-19**; it was 32, the review's figure, until slice 3's measurements, 6.5). Each hard reset
writes one row to `%VP64_SPEED_DIR%\VP64P3Mb2.csv` (turn, player, kept bytes, kept or wiped). The D151 memory after 10
turns: 6.5. Counters: `P3_MB2` hard resets with buffers kept, `P3_MB2W` hard resets
wiped at the cap.

## 3. The statics list and the two-thread answers

The rule (the Architect's review section 2): no state live across a hook raise and reachable from a ui-thread DLL call
unless the working object owns it or no raise can occur while it is live.

| Static or global | added by | live across a raise? reachable from the ui thread? | answer |
|---|---|---|---|
| (none in TA14's code) | TA14 | the guard reads `m_iCurrentCitadelTargetsTurn` (existing member) and the existing distance map | no new state |
| kept buffers of `gTactPosStorage`, `gSupportPosStorage`, `gAssignmentStorage` and the spare lists | MB2 (existing pools; MB2 keeps their capacity) | the buffers are existing globals' memory; between simulations they hold no state any later read uses (section 2: every slot is re-initialised before it is read). The pools are used only by `TacticalAIHelpers::FindBestUnitAssignments` and the support search, called only from `CvTacticalAI.cpp` (no other file calls them `[C, grep]`), i.e. from the AI's turn on the game-core thread. Whether a hook can raise inside a simulation is the pin's question, not MB2's: MB2 adds no state that lives from one simulation to the next | safe: MB2 adds capacity, not state |
| `static FILE*` of the MB2 row file, its row count | MB2 (statistics) | written only from the hard reset, inside `FindBestUnitAssignments` (core thread) | not reachable from a ui call |
| the counter rows (`P3_TA14`, `P3_TA14G`, `P3_TA14R`, `P3_MB2`, `P3_MB2W`) | both | `VP64SpeedVerify.h`'s logger, which takes its own SRW lock (the kit) | safe |

## 4. A5: the camp search without embarking (slice 2)

Not built in slice 1 (the brief). This section is the design and the proof as far as slice 1 read the code `[C, by
reading, 2026-11-19]`; slice 2 builds it and closes the items marked open.

**The call** (`CvTacticalAI.cpp`:1030): `FindUnitsForHarassing(pCamp, iRange, -1, -1, DOMAIN_LAND, false,
bAllowEmbarkation=true, 3)`; inside (4825-4890), for each of our units on a plot of the step finder's reach set of the
camp, after the cheap filters: flags `MOVEFLAG_AI_ABORT_IN_DANGER | MOVEFLAG_NO_EMBARK` (the inverted name), plus
`APPROX_TARGET_RING1 | APPROX_TARGET_NATIVE_DOMAIN` when an enemy unit stands in the camp and the unit cannot attack
with a move; then `TurnsToReachTarget(pCamp, iFlags, iRange)`, a full path search. A5 decides "no path" without the
search where the finder provably finds none.

**What the finder lets such a unit enter** (`CvAStar.cpp`, `PathValid` 1572-1700):
1. An unrevealed plot is refused at once (1585) unless the unit is human-controlled (`isHuman(ISHUMAN_AI_UNITS)`), the
   search has `MOVEFLAG_PRETEND_ALL_REVEALED`, or the unit's AI type is `UNITAI_EXPLORE`. So for an AI non-explorer,
   unrevealed water is closed: **the review's "unrevealed water" hole does not exist for those units**; for the three
   exceptions it does, and A5 never skips them.
2. On a revealed plot, with `MOVEFLAG_NO_EMBARK`, a step from a native-domain plot to a non-native one is refused
   (1668-1671, under `CanEverEmbark()`); a unit that can never embark cannot enter a non-native plot's terrain at all
   (`bCanEnterTerrainIntermediate`, 1654). A step from non-native to non-native is allowed ("move along if already on
   water"): so a unit that **starts** on a non-native plot (embarked, or cargo: `isNativeDomain` is false for cargo) is
   never skipped.
3. "Native" is `CvUnit::isNativeDomain` (`CvUnit.cpp`:14564-14610) for a land unit: not water; or water with an
   improvement that `IsAllowsWalkWater`; or **ice** (treated like land); or shallow water for `IsEmbarkDeepWater` units;
   or any water for `canMoveAllTerrain` units. These are the "ice and every other way": the test uses this function
   itself, plot by plot, so it follows whatever the unit's promotions make native.

**Correction 2026-11-19 (slice 2, 6.3)**: the finder also makes non-adjacent steps (airlift, sealift: `UnitPathGetExtraChildren`); the claim below that every step goes to an adjacent plot of `N(u)` holds only when no lift is possible for the team, and A5 now skips nothing otherwise.

**The exact test**: let `N(u)` be the plots revealed to the unit's team for which `u->isNativeDomain(plot)` holds. For an
AI-controlled non-explorer land unit standing on a native plot, every step of any path the finder accepts goes to a plot
of `N(u)` (items 1 and 2), so the path stays in the connected component of `N(u)` (the 6 hex neighbours, the map's wrap; "8-neighbour" until 2026-11-19, corrected: `NUM_DIRECTION_TYPES` is 6) that
holds the unit's plot. The search's destination test needs the camp (or, with `APPROX_TARGET_RING1`, the camp or a plot
next to it; with `APPROX_TARGET_NATIVE_DOMAIN` only native ones). **If no admissible destination lies in that
component, the search returns "no path", and skipping it is exact.** The other refusals of `PathValid`/`PathCost`
(territory, enemy cities, stacking, danger abort) only remove steps, so they cannot make a path the test misses.
Implementation (slice 2): one flood fill per call from the camp's admissible destinations over `N` for each distinct
native class among the candidates (base land; with `IsEmbarkDeepWater`; `canMoveAllTerrain` units are not skipped),
then a membership test per unit before `TurnsToReachTarget`. Open for slice 2: (a) `PathDestValid` (1117-1200) and the
approximate-destination code read once more for any destination the flood fill must include; (b) whether a unit's
native set can change during the call (a promotion taken mid-call: not on this path `[I]`); (c) the cost of the flood
fill against the searches it saves, measured.

**The finder history** (`speedup-p0-measurements.md` P0.2; `speedup-danger.md` 8.2b-8.2d): a skipped search no longer
advances the finder's generation counter and leaves no node data behind. On batch 4 alone that could change later
searches through the not-refreshed neighbour reads; pin batch 5 carries 4813's fix of both read sites and A10's 32-bit
generation id, so on `perf/speed-p3` (cut from `x64-batch5`) a skipped search changes no later answer, as the danger
package's skipped searches showed on the same base (8.6, 8.10). Identity on M, H and E is the check.

**Verify mode** (`VP64_SPEED_P3_VERIFY`): every skip also runs the original `TurnsToReachTarget` and checks
`VP64_SPEED_CHECK_K("P3_A5", ..., fast = unreachable, orig = (turns <= iRange), unit id, camp plot, flags, 0)`, and plays
the original. **Negative control** (`VP64_SPEED_P3_SPOIL=<n>`): the n-th unit the test finds reachable is skipped as if
unreachable (counted as a spoil); a verify run must count a difference when that unit's search finds a path
(`_SPOIL_EVERY` for the identity job's negative test). Coverage: the counters `P3_A5` (searches skipped) and `P3_A5T`
(tests made), and the M, H and early fixed-seed windows.

## 5. Counters and files

`VP64SpeedTotals.csv` (the kit's logger, `VP64SpeedVerify.h` taken from `perf/speed-danger-b5`): one row per counter
package above, `checks` = the count (fast = orig, so `differences` stays 0). `VP64P3Mb2.csv`: MB2's rows.
**Since fork `2e3c73c26` (round 4, 2026-11-19, 6.7) both exist only in a statistics build**: `VP64_SPEED_P3_STATS`, or
any of `_VERIFY`, `_SPOIL`, `_SPOIL_EVERY`, `_DIAG`, `_TA14_FORCE_DIRTY` (`VP64_SPEED_P3_STATS_ON` in
`VP64SpeedVerify.h`); the product form `VP64_SPEED_P3` alone writes no file and takes no lock. `VP64SpeedInfo.txt` names
`VP64_SPEED_P3`, `VP64_SPEED_P3_STATS` and `VP64_SPEED_P3_MB2_CAP_MB` with its origin ("source default" or "-D"): the
cap's default is now defined in `VP64SpeedVerify.h`, before the logger, so every translation unit sees one value.
(Replaced 2026-11-19: "the cap only when it is passed on the command line, not the source default", which held up to
`a6fc1778b`.)

## 6. Results

### 6.1 Slice 1: TA14 and MB2 on batch 5 (impl-4809, 2026-11-19, workstation shared: no timing claims)

Fork `perf/speed-p3` **`093213292`** = `x64-batch5` `1fd51353e` + one commit (TA14 and MB2 behind `VP64_SPEED_P3`;
files `CvPlayerAI.cpp`, `CvTacticalAI.cpp`, `CvTacticalAI.h`, `CvGame.h`, new `VP64SpeedVerify.h`); every block followed
by `#line N`, `linecheck.py` against `x64-batch5` OK (4 files). Scripts `perf/evidence/0504/4809/` (`recut_b5.sh`,
`run_s1.sh`); scratch `C:/c5-64bit-work/4809/`. The reference is 4807's batch-5 stand-in (`speedup-danger.md` 8.10):
`x64-batch5`'s release DLL **`72693B8E...1556`**, built by `defineoff.py` with the batch-4 pin's version string and epoch,
in the batch-4 pin layout's bin (server `fc73e60e`), copied to `C:/c5-64bit-work/4809/layout-ref`.

**Identity M and H** `[L, 2026-11-19 01:30-01:37 EST, headless]`: the fast on build (`kitbuild.py --define
VP64_SPEED_P3`) **`CDF8BF8F...FE5A`** against `72693B8E` (`idjob.py --windows M,H`): **M 150..160 IDENTICAL (15 tables,
32,815 rows), H 300..305 IDENTICAL (14 tables, 125,209 rows); `idjob: IDENTICAL`** (`id-on.txt`).

**Define off** `[C, 01:37-01:46 EST]`: `defineoff.py` on `perf/speed-p3` with no define (stubs of 4807's b5 slice,
`--deps`; the batch-4 pin's version string and epoch) built **`A61B65CC...E912`**; `dllcmp.py --allow-build-id` against
`72693B8E`: **IDENTICAL-EXCEPT-BUILD-ID** (only the PE time stamp, the two debug-directory time stamps and the PDB GUID
differ; `defineoff.txt`). (`defineoff.py`'s own verdict compares with the batch-4 pin of `deps/dll.lock` and is
DIFFERENT, by design: batch 5 carries the finder fix and the export.)

**Narrowing gate** `[C, 01:46-01:52 EST]` (`narrow.sh`, `-DVP64_SPEED_P3`): **794 sites, baseline 798, 0 new**, 4 gone
(`narrow.txt`).

**Coverage and memory** (`cov_s1.sh`: M and E again, each window its own `VP64_SPEED_DIR`, identity again IDENTICAL:
M 32,815 rows, **E 0..50 IDENTICAL (15 tables, 20,619 rows)**; files `id-M/`, `id-E/`, `id-H/`; the kit's totals stop one
turn before the window's end, as they always do):

| window | TA14 scans skipped | guard replays / refreshes | MB2 hard resets kept / wiped at the cap | largest kept buffers at a hard reset |
|---|---|---|---|---|
| M 150-160 | 203 | 0 / 0 | 227 / 0 | 23.2 MiB |
| H 300-305 | 143 | 0 / 0 | 161 / 10 | 38.8 MiB (cap 32 MiB binds) |
| E 0-50 | 365 | 0 / 0 | 374 / 0 | 12.3 MiB |

- TA14: in all 711 skipped scans the closest-city map was clean at the player's first tactical plot, so the guard's
  replay path never ran (not even in E's first 50 turns, with every city founded then): other readers rebuild the map
  between a city change and the tactical turn `[I]`. The guard is exact by construction (section 1) but **its replay path
  is not yet exercised by any window**: open (6.2).
- MB2: one hard reset per simulating player, 27-30 a turn on H; the tactical pool's buffers kept between two players
  reach 23 MiB on M and pass the cap on H (largest per turn 32.7-38.8 MiB, turns 300-305), where 10 of 171 hard resets
  fell back to the pin's wipe. So MB2 holds up to 32 MiB that the pin frees at each player change. The memory after
  10 turns (D151) is slice 3's.

**Verdict of slice 1**: TA14 and MB2 on pin batch 5 (`perf/speed-p3` `093213292`): define off IDENTICAL-EXCEPT-BUILD-ID
against the batch-5 release, define on IDENTICAL on M, H and E, narrowing gate 0 new.

### 6.2 Not verified after slice 1

- (Done in slice 2, 6.3: exercised with the map forced dirty, 368 of 368 equal.) TA14's guard replay path (no window had a dirty map at a scan): a verify mode for TA14 (run the original scan too and
  compare the map's dirty flag and contents after both) or a seeded window with a city founded right before a major's
  tactical turn; slice 2.
- (Done in slice 3, 6.5: release identity M/H/E IDENTICAL, D24 PASS; the rest there.) Identity with the **release** on
  build (slice 1 used the fast build; the kit's rule: the release build for timing arms and the one release
  confirmation); D24; the coverage windows; the memory after 10 turns; the oldpc dev pair (slice 3; the lead holds oldpc
  now).
- The reference is our own build of `x64-batch5`, not a lock-named batch-5 DLL: when `deps/dll.lock` names batch 5, run
  `defineoff.py` once against the lock.
- A5: not built (slice 2); section 4's open items (a)-(c).

### 6.3 Slice 2: A5 with its verify mode, the negative control and the TA14 guard exercise (impl-4809, 2026-11-19, workstation shared: no timing claims)

Fork `perf/speed-p3`: `e6a78f05f` (A5, `VP64_SPEED_P3_VERIFY`, `_SPOIL`/`_SPOIL_EVERY`, `_TA14_FORCE_DIRTY`),
`6d6ea4634` (`VP64_SPEED_P3_DIAG`), **`dd428c34d`** (the lift exclusion below). `linecheck.py` OK against `x64-batch5`
(defines `VP64_SPEED_P3`, `VP64_SPEED_P3_VERIFY`). Scripts `perf/evidence/0504/4809/run_s2.sh`, `diag_s2.sh`,
`run_s2b.sh`; evidence `perf/evidence/0504/4809/s2/`. Reference as in 6.1 (`72693B8E`, server `fc73e60e`). Fast builds.

**Round 1 (`e6a78f05f`)** `[L, 2026-11-19 02:59-03:53 EST, headless]`:
- A5 verify (`9C1C9369`): **M PASS** (1,658 tests, 1,209 skips, 0 differences, game IDENTICAL); **H FAIL**: 897 tests,
  850 skips, **3 differences** (turn 303, camp plot 3863: three units whose search found a path of 1-2 turns); **E**:
  1,210 tests, 0 skips (early units are all joined to their camps) so verifyrun counts no check there.
- On-mode identity (`E657D2ED`): M and E IDENTICAL, **H DIFFERENT** at turn 303 (`MilitarySummary.Danger`, row 113:
  127 against 129): the same wrong skips change the game.
- Diagnosis (`VP64_SPEED_P3_DIAG`, `FF2BEB87`, `s2/diag-H/VP64P3A5Diag.csv`): each of the three paths has **a jump**
  from a plot outside the fill to a plot next to the camp 9 plots away ((73,28) -> (82,25); (79,19), a city, ->
  (82,25)): the unit finder's **extra children**, `UnitPathGetExtraChildren` (`CvAStar.cpp`:2253-2381): airlift from a
  city of the unit's team that `CanAirlift()` (an airport) or a plot next to it, airlift from an improvement that
  `IsAllowsAirliftFrom`, sealift from a `CanSealift()` city, and whatever the airlift/sealift GameEvents allow. Section
  4's proof missed them: it read `PathValid`, which judges a step, not how the finder makes the steps. **Correction
  2026-11-19 (replaces section 4's claim that every step goes to an adjacent plot)**: A5 now skips nothing in a call
  where a lift is possible for the team (any city of the team with `CanAirlift()` or `CanSealift()`, any improvement type
  with `IsAllowsAirliftFrom`, or one of `EVENTS_AIRLIFT`, `EVENTS_SEALIFT`, `EVENTS_CITY_AIRLIFT`, `EVENTS_CITY_SEALIFT`
  on; in VP only `BUILDING_AIRPORT` has `Airlift`, no building has `Sealift`, no improvement allows airlift, and the four
  options are 0 `[C, 0438's database]`). Change of port (admirals) is for sea units only.
- **TA14 guard exercise** (`VP64_SPEED_P3_TA14_FORCE_DIRTY=1`: at every major civ's first scan of a turn the map is
  made dirty first; verify build `0702CE1F`): the guard's decision (replay reaches a `GetClosestCityByPlots`) against the
  scan's (the map rebuilt by the scan): **equal 368 of 368 times** (M 80, H 55, E 233 forced; 711 checks in all), verify
  games IDENTICAL on M, H and E. With the same force in the on build (`1D228F15`) M and E IDENTICAL (H differs only by
  A5's round-1 skips). So the replay path is exercised and agrees with the scan.
- **Negative control** (`VP64_SPEED_P3_SPOIL_EVERY=5`, verify `BD677B72`, M): **caught**: 89 spoilt skips, 36
  differences (first at turn 150), game IDENTICAL.

**Round 2 (`dd428c34d`, the lift exclusion)**: `[L, 2026-11-19 04:08-04:29 EST, headless]`: verify `453F49F6`, on `2707FF6F`.
- A5 verify (`verifyrun --package P3_A5 --expect clean`, `s2/vr3.txt`): **M PASS** (1,658 tests, **1,209 skips**, 0
  differences, game IDENTICAL); **H PASS** (374 tests, **354 skips**, 0 differences, game IDENTICAL; round 1 had 897 /
  850: the teams with an airport no longer skip); **E**: 1,210 tests, 0 skips, game IDENTICAL (verifyrun reports E as
  FAIL only because no check ran there: early units are all joined to their camps by land).
- **On-mode identity** (`idjob.py --windows M,H,E`, `s2/id3.txt`): **M 150..160 IDENTICAL (15 tables, 32,815 rows), H
  300..305 IDENTICAL (14, 125,209), E 0..50 IDENTICAL (15, 20,619)**.

**Verdict of slice 2**: with the lift exclusion, A5 is verify-clean on M and H (1,563 skipped searches, every one
checked against the search it replaces, 0 that found a path) and plays the reference game on M, H and E; the negative
control is caught; TA14's guard replay agrees with the scan in all 368 forced cases. Not shown: a skip in E (none
happen there), A5's speed after the lift exclusion (on H it now skips 354 searches in 5 turns instead of 850; the value
is slice 3's oldpc pair to say), the cost of the lift check (one pass over the team's cities and the improvement types
per call), the D24 save test, the memory after 10 turns, a release build.

### 6.4 Not verified after slice 2

- (Done in slice 3, 6.5, as far as one define allows: the package -0.39 % on H, A5's share inferred at about 0.03-0.05 s;
  the fill and lift-check cost described, not timed alone.) A5's value on H after the lift exclusion; the cost of the
  flood fill and the lift check (slice 3, oldpc).
- A narrower lift rule (exclude only units within airlift reach of an airport city: the unit's own plot or a plot next to
  it must be a lift-from plot, and the target side an airlift-to plot) would keep more H skips; not built, the
  conservative rule is exact by construction.
- (Done in slice 3, 6.5, 2026-11-19: release identity M/H/E IDENTICAL, D24 PASS; the coverage windows, memory after 10
  turns and the oldpc pairs there, with what stayed open in 6.6.) Release-build identity, D24, the coverage windows
  (CONG, CORP), memory after 10 turns, the oldpc dev pair (slice 3).
- `defineoff.py` against `deps/dll.lock` once it names batch 5 (the define-off check of slice 1 used our batch-5
  reference; A5's code added since is define-on only and `linecheck.py` passes).

### 6.5 Slice 3: release builds, D24, MB2's cap, memory after 10 turns, the oldpc dev pairs (impl-4809, 2026-11-19)

Fork `perf/speed-p3` **`dd428c34d`** (unchanged since slice 2). Script `perf/evidence/0504/4809/run_s3.sh` (steps
`onrel onrel16 id id16 x86 d24`); evidence `perf/evidence/0504/4809/s3/`; scratch `C:/c5-64bit-work/4809/`. Reference as
in 6.1 (`72693B8E`, the batch-4 pin layout's bin, server `fc73e60e`, `layout-ref`). `deps/dll.lock` on main still named
batch 4 when this slice ran (main `a1936044f`, 04:45 EST).

**Builds** (`kitbuild.py --config release`): **on, cap 32** (`--define VP64_SPEED_P3` on `dd428c34d`, whose default cap was 32) and **on, cap
16** (`--define VP64_SPEED_P3 --define VP64_SPEED_P3_MB2_CAP_MB=16`). The cap is a compile-time define
(`CvTacticalAI.cpp`, MB2's block: `#ifndef VP64_SPEED_P3_MB2_CAP_MB` / `#define ... 32`); `VP64SpeedInfo.txt` names it when passed with `-D`.
No run-time setting, no new state (the statics list of section 3 is unchanged).

**A5's own cost after the lift exclusion** `[C, by reading dd428c34d]`: per `FindUnitsForHarassing` call, at the first
eligible unit only (later units of the call reuse both): (1) the lift check `VP64P3A5LiftPossible`: the four lift options,
one pass over the improvement types (`IsAllowsAirliftFrom`) and one over the team's cities (`CanAirlift`/`CanSealift`),
stopping at the first hit; (2) when no lift is possible, the flood fill `VP64P3A5Fill`: a `char` per map plot set to 0 (a
`std::vector<char>` of `numPlots()`, allocated per call) and a fill over the 6 hex neighbours of the revealed,
embark-free component that holds the camp, each plot tested with `isRevealed` and `needsEmbarkation`; then per unit
one byte read. Against it each skip saves one `TurnsToReachTarget`, a full unit path search. The counts (the release
runs below, the same as slice 2's verify runs `s2/vr3-*`): M 150-159 **1,658 tests, 1,209 skips** (73 %); H 300-304 **374
tests, 354 skips** (95 % of the tests; slice 2's round 1, before the lift exclusion, tested 897 and skipped 850: the
calls of teams with an airport city now return at the lift check and are not counted as tests); E 0-49 1,210 tests, 0
skips (every early unit is joined to its camp, so E pays the fills and the lift checks for nothing). No in-build timer
was added: the workstation is shared and the oldpc pairs below measure the package as a whole.

**DLLs** `[C]` (`s3/dlls-SHA256.txt`): on, cap 32 **`C3AB351D...3E26`** (built 04:48-04:55 EST); on, cap 16 **`9337DA36...A9C3`**
(04:55-05:02), both of `dd428c34d`; **the branch head `a6fc1778b` (default cap 16), on: `2FF12C7F...FA25D`** (06:25-06:31,
`run_s3.sh head`).

**Identity, release builds** `[L, 2026-11-19 05:03-05:09 and 06:31-06:35 EST, headless, workstation]` (`idjob.py`, one
window per job with its own `VP64_SPEED_DIR`; `s3/id32-*/`, `s3/id16-*/`, `s3/idh-*/`): against `72693B8E` in
`layout-ref`:

| build | M 150..160 | H 300..305 | E 0..50 |
|---|---|---|---|
| on, cap 32 `C3AB351D` | IDENTICAL (15 tables, 32,815 rows) | IDENTICAL (14, 125,209) | IDENTICAL (15, 20,619) |
| on, cap 16 `9337DA36` | IDENTICAL (15, 32,815) | IDENTICAL (14, 125,209) | not run |
| **head `a6fc1778b`, on `2FF12C7F`** | IDENTICAL (15, 32,815) | IDENTICAL (14, 125,209) | IDENTICAL (15, 20,619) |

(The head's MB2 rows equal the cap-16 build's: M 221 kept / 6 wiped, H 143 / 28, E 374 / 0.)

The counters of the release runs equal slice 2's fast and verify runs (A5 above; TA14 203 / 143 / 365 scans skipped).

**MB2 at both caps** `[L, same runs; VP64P3Mb2.csv, one row per hard reset, kept bytes = the tactical pool's vector
capacities + map nodes at 48 B + spare lists, measured before the keep-or-wipe decision]`:

| window | cap | hard resets kept / wiped | kept bytes at a hard reset: median / p90 / max (MiB) |
|---|---|---|---|
| M 150-160 | 32 | 227 / 0 | 18.2 / 19.6 / 23.2 |
| M 150-160 | 16 | 221 / 6 | 13.9 / 15.8 / 18.2 |
| H 300-305 | 32 | 161 / 10 | 24.0 / 31.0 / 38.8 |
| H 300-305 | 16 | 143 / 28 | 8.2 / 23.8 / 34.4 |
| E 0-50 | 32 | 374 / 0 | 5.5 / 11.9 / 12.3 |

(At cap 16 the kept sizes are lower because each wipe starts the slots over; a size above the cap is the one measured
right before that wipe.)

**Coverage windows, release cap 32** `[L, 2026-11-19 05:27-05:32 EST, headless]` (`run_s3.sh cov`: `idjob.py --window`
on 4803's coverage saves `F:/c5-64bit-work/4803/coverage/SK4803-*`, read only; `s3/cov-*/`): all **IDENTICAL** against
`72693B8E`: CONGM 180..183 (World Congress; 14 tables, 16,612 rows), CONGH 305..308 (14, 82,168), SPECH 310..313
(special session; 14, 82,689), CORPM 240..245 (the first corporation; 14, 42,812). Counters (the kit's totals stop one
turn before the window's end): A5 skips / tests CONGM 495 / 624, CONGH 217 / 230, SPECH 195 / 215, CORPM 86 / 215; TA14
64 / 82 / 89 / 91 scans skipped; MB2 hard resets kept / wiped (all turns, `VP64P3Mb2.csv`) CONGM 85 / 0 (max 22.8 MiB),
CONGH 105 / 7 (max 39.6), SPECH 112 / 5 (max **41.4**, the largest seen), CORPM 109 / 0 (max 31.8, median 30.8: just
under the cap at every reset).

**D24** (`run_d10.py`, x86 `95FBCBA6` = 4807 b5's `i0-ship-batch5` release, copied; x64 cap-32 `C3AB351D` in
`layout-on` = `layout-ref` with the on DLL, `s3/layout-on-SHA256.txt`; order exception none, D18 on both)
`[L, 2026-11-19 05:09:33-05:25:22 EST, headless, wall 949 s]`: **PASS, all three parts on tiny, standard and huge**
(walls 255, 455, 940 s; `s3/d24-report.txt`, the user folder written as `%USERPROFILE%`).

**The oldpc D178 dev pairs** (`perf/evidence/0504/4809/pairs_s3.sh`; `perf/speedkit/pair.py`, quiet, 3 runs per arm,
every arm a copy of `layout-ref`'s bin with its DLL, server `fc73e60e`; staged on C:). `tbpair.py` takes two arms and
COMMON 23 compares arms only inside one interleaved set, so three jobs: **M** ref `72693B8E` vs on32 `C3AB351D`, M
151-165 (job `20261119-045554-bb81`); **H** ref vs on32, H 301-311 (`20261119-045645-47ad`); **Hc** on32 vs on16
`9337DA36`, H 301-311 (`20261119-050221-a80e`: the time and memory cost of the lower cap measured directly). Analysis:
`python -I perf/tbjobs/analyze.py <fetch dir> --ref <arm a>`; memory after 10 turns (D151) = `series.json`'s
`memAfter10MB` per run.

*Expected, written before the jobs ran* `[I]`: from the profile shares at the pin (ticket brief, 4802 and 0437): M: A5's
search is 6.7-8.9 % of an M turn and 73 % of the tests now skip, TA14 1.6 %, MB2 a part of allocation's 6-7 %: about
-5 to -10 % on M; H: A5 1.2 % (95 % skipped), TA14 0.1 %, MB2 a part of allocation's 4.6 %: about -1 to -3 % on H, so
small that 3 runs per arm may not resolve it (8.11's plain pair resolved 0.31 s on H with 6 runs). The cap pair: a few
more wipes per turn on H (28 instead of 10 in H 300-305's six turns, the identity runs above): expected below detection. Memory: MB2
keeps up to the cap between players while the pin frees and regrows; private bytes after 10 turns may move by less than
the kept size, since the pin's freed memory stays in the heap `[I]`. stats.db IDENTICAL in every pair.

**Results** `[L, oldpc, quiet; NVIDIA GeForce RTX 2080, driver 32.0.16.1088 of 2026-07-21 (D175)]` (evidence
`perf/evidence/0504/4809/s3/oldpc-<id>/`: `analysis.txt`, `series.json`, `turnbench.json`, `cmp-*`, `gpu.txt`,
`quiet-summary.json`, `mem-after-10.txt`; job manifests and process lists left out):

| pair (3 runs per arm) | arm a | arm b | difference b - a | private MB after 10 turns (D151), mean a / b | stats.db round 1 |
|---|---|---|---|---|---|
| **M** 151-165, job `bb81`, 2026-11-19 05:42:05-05:43:54 EST | ref 1.001 s/turn (sd 0.008) | on32 0.915 (sd 0.013) | **-0.086 s (-8.58 %)**, 95 % CI [-0.114, -0.058], significant (detectable about 0.025) | 213.6 / 230.8 (**+17.2 MB**); growth 0.74 / 1.42 MB per turn | IDENTICAL (15 tables, 52,706 rows) |

| H 301-311, job `47ad`, 05:43:55-06:03:25 EST | ref 15.521 (sd 0.667) | on32 15.723 (sd 0.697) | +0.202 s (+1.30 %), 95 % CI [-1.570, +1.973], **not significant** (detectable about 1.56): **void, a Defender scan** (below) | 322.7 / 329.9 (**+7.2 MB**) | IDENTICAL (14 tables, 270,241 rows) |

| **H2** H 301-311, **6 runs per arm**, job `2200`, 06:22:09-06:59:06 EST, quiet proof **undisturbed** (foreign cores 0.055) | ref 14.840 (sd 0.023) | on32 14.781 (sd 0.018) | **-0.059 s (-0.39 %)**, 95 % CI [-0.086, -0.032], significant (detectable about 0.033) | 325.1 / 332.7 (**+7.6 MB**); peak working set 259 / 266 MB | IDENTICAL (14 tables, 270,241 rows) |
| **Hc** H 301-311, job `a80e`, 06:03:28-06:22:07 EST, quiet proof **undisturbed** (foreign cores 0.09) | on32 14.961 (sd 0.057) | on16 14.919 (sd 0.037) | -0.043 s (-0.28 %), 95 % CI [-0.167, +0.082], **not significant** (detectable about 0.11) | 331.9 / 326.3 (**-5.6 MB**); peak working set 267 / 260 MB | IDENTICAL (14 tables, 270,241 rows) |

H's job `47ad` ran under a Windows Defender scan (`MsMpEng.exe` 142 CPU-s, foreign cores 0.205 against 0.10; it was busy
in every sample of rounds 1 and 2 and in 2 of 17 of round 3; `s3/oldpc-47ad/runs-defender.txt`): sd 0.67 s per arm
against 0.07 in 8.11's quiet H. Its only nearly clean round, 3, gave ref 14.934 against on32 14.918 s (-0.016 s; one
pair of runs, no claim). So H was repeated with 6 runs per arm (job `20261119-060415-2200`, row **H2**, the H result):
quiet and undisturbed, every round in favour of on32 (`s3/oldpc-2200/runs-defender.txt`); it meets the grade-A
conditions of `docs/briefs/PERFORMANCE.md` rule 7 as 8.11 of `speedup-danger.md` does (one interleaved series, one
machine, the same scenario, save and logging, six runs per arm, quiet, the same game).

M's quiet proof: alone, but **undisturbed = false** (foreign cores 0.118 against the limit 0.10; Defender's
`MsMpEng.exe` 7.6 CPU-s of 13.0 foreign): a dev pair, not grade A; the difference is 3.4 times its detectable size.

**MB2's cap: decided 16 MiB** (fork `a6fc1778b`, the default of `VP64_SPEED_P3_MB2_CAP_MB` changed from 32; the line
count is unchanged, `linecheck.py` OK against `x64-batch5` with `VP64_SPEED_P3,VP64_SPEED_P3_VERIFY,VP64_SPEED_P3_DIAG`).
The numbers: on H the lower cap wipes 28 of 171 hard resets instead of 10 and costs **no measurable time** (-0.043 s,
not significant, detectable 0.11 s, about 0.7 % of an H turn) while it holds **5.6 MB less** private memory after 10
turns (326.3 against 331.9 MB); on M it keeps 221 of 227 (6 wipes, none at 32), so M's share of MB2's gain is nearly
all kept (M's +17.2 MB at cap 32 comes from kept buffers of 18 MiB median, which at 16 drop to 14 MiB median `[I]` for
the memory; M at cap 16 was not timed); E never reaches 16 (max 12.3 MiB). Lower caps were not tried. The cap is a
compile-time define, so a build that wants another value passes `-DVP64_SPEED_P3_MB2_CAP_MB=N`; no run-time option, no
new state (section 3's statics list unchanged).

**What the M difference is made of** `[I]` (one define, so no arm per item; the pin's profile shares of 4802,
`speedup-p0-shares.md` A5, taken on the shared workstation, scaled to oldpc's 1.001 s M turn): the camp search's
`TurnsToReachTarget` is 5.9-7.5 % of an M turn (0.059-0.075 s) and A5 skips 73 % of the tested searches: **A5 about
0.04-0.055 s** less the fills and lift checks; TA14's scan 1.6 % (the ticket's brief; **about 0.016 s**, all of it
skipped); the rest, **about 0.015-0.03 s, MB2** (allocation was 6-7 % of an M turn at the pin, 0437, the ticket's
brief). The sum fits the measured 0.086 s.

**What the H difference is made of** `[I]` (the same method, H turn 14.84 s): the package gives **-0.059 s (-0.39 %)**,
below the -1 to -3 % expected. The camp search's `TurnsToReachTarget` is 0.99 % of an H turn at the pin (about 0.147 s
here). Before the lift exclusion A5 skipped 850 of 897 tested searches on H; now 354 (the calls of teams with an
airport city skip nothing): if the searches cost alike, **A5 is worth at most about 0.147 x 354 / 897 = 0.058 s**, less
the fills and lift checks, so roughly 0.03-0.05 s; **TA14 about 0.015 s** (0.1 %); **MB2 0 to about 0.015 s**: the cap
pair shows that wiping 18 more of 171 hard resets costs nothing measurable, so the allocations MB2 saves on H are a
small part of allocation's 4.6 %. A narrower lift rule (6.4) is where H's lost A5 value would come back.
**A5's value on H after the lift exclusion** (6.4's first item): about 40 % of what it was before the exclusion, by the
skip counts (354 of 850); measured only as part of the package's -0.059 s.

**Verdict of slice 3**: the package on pin batch 5 (fork `perf/speed-p3` `a6fc1778b`, release `2FF12C7F`) plays the
reference game (identity M, H, E and the four coverage windows with `C3AB351D` = the same code at cap 32; M, H, E with
`2FF12C7F`), passes D24's three parts, and on oldpc saves **8.6 % of an M turn** (dev pair, slightly disturbed) and
**0.39 % of an H turn** (6 runs per arm, quiet, significant), both at cap 32; memory after 10 turns **+17.2 MB on M and
+7.6 MB on H** at cap 32, about 5.6 MB less on H at the chosen cap 16 (M at 16: not measured).

### 6.6 Not verified after slice 3

- (Done in round 4, 6.7: fork `2e3c73c26`.) **Statistics always on in the on build**: `VP64_SPEED_P3` alone keeps the kit's counters (`VP64_SPEED_CHECK`, an SRW
  lock per check, `VP64SpeedTotals.csv` rewritten each turn) and MB2's row file (`VP64P3Mb2.csv`, one row per hard
  reset, `fflush` each), written to `%VP64_SPEED_DIR%` or else the process's working folder. Fine for this ticket (the
  define stays off in every product build), but a product form needs them behind a statistics define, as 4807 has
  `VP64_SPEED_DANGER_STATS`; their small cost is inside every on arm measured here (the timing is conservative by it).
- MB2's kept size and its cap count the tactical pool only (`CvTactPosStorage`: slot vectors, `plotScores` nodes at 48 B
  `[I]`, the spare lists); the support pool (60 slots) and the assignment pool (2000 slots, two small vectors each) keep
  their buffers too and are not counted `[I: small]`.
- A5 verify (skip against search) ran on M, H and E only (slice 2); the coverage windows above are identity runs.
- The time split between A5, TA14 and MB2: one define, so the pairs measure the package; the split above is from the
  pin's profile shares and the counters `[I]`.
- (Done in round 4, 6.7: the product form at cap 16 timed on M and H, 6 per arm.) Timing of the chosen cap: every timed on arm is the cap-32 build `C3AB351D`; the head `2FF12C7F` (cap 16) is the
  cap-16 build's code with another version string and was not timed; M at cap 16 was neither timed nor
  memory-measured. The M pair is a dev pair (3 per arm, slightly disturbed); H2 is the grade-A-conditions result.
- (Done in round 4, 6.7.) `VP64SpeedInfo.txt` does not name the cap when it comes from the source default (it prints the define only when
  defined before the logger's header); `VP64P3Mb2.csv`'s rows show which cap ran.
- The narrower lift rule (6.4, a note only); windowed identity; the client soak (not in this slice).
- (Done in round 4, 6.7.) Define off of the head `a6fc1778b`: not rebuilt; its only change since slice 1's define-off check is inside a
  `VP64_SPEED_P3` block (`linecheck.py` OK).
- (Done in round 4, 6.7, against main's lock.) The reference is our own build of `x64-batch5`; `defineoff.py` against `deps/dll.lock` when it names batch 5 or the
  0.1b pin (still batch 4 at the end of this slice).

### 6.7 Round 4: the product form, its define off against the batch-5 lock, identity and the oldpc pairs (impl-4809, 2026-11-19)

Fork `perf/speed-p3` **`2e3c73c26`** (pushed, fast-forward from `a6fc1778b`): one commit, three files
(`VP64SpeedVerify.h`, `CvPlayerAI.cpp`, `CvTacticalAI.cpp`): the counters (`VP64_P3_COUNT`, a no-op without statistics)
and MB2's row file behind `VP64_SPEED_P3_STATS_ON` (section 5), MB2's default cap 16 moved into `VP64SpeedVerify.h` and
named in `VP64SpeedInfo.txt` with its origin. Every block keeps its `#line N`; `linecheck.py` against `x64-batch5`
(defines `VP64_SPEED_P3,VP64_SPEED_P3_VERIFY,VP64_SPEED_P3_DIAG`): OK, 4 files. Scripts `perf/evidence/0504/4809/run_r4.sh`
(steps `on defoff id stats pairs`), `r4/defineoff_lock.py`, `r4/fetch_r4.sh`; evidence `perf/evidence/0504/4809/r4/`. The
lock's layout `%USERPROFILE%/c5-i0/dlls/x64-1fd51353-p1e09fc7` was not laid out at 19:10 or 19:20 EST, so identity and the
pairs use slice 3's reference **`72693B8E`** (`C:/c5-64bit-work/4809/layout-ref`, server `fc73e60e`), as the brief allows.

**The product-form release build** `[C]`: `kitbuild.py --config release --define VP64_SPEED_P3` (no statistics, cap 16 by
default): **`54E9AB9E...BE29`**, 23,685,632 B, 2026-11-19 19:19-19:26 EST (`r4/dlls-SHA256.txt`).

**Define off against main's `deps/dll.lock`** `[C, 2026-11-19 19:27:54-19:42:23 EST]` (x64-batch5 `1fd51353e`, release
DLL **`78355A75...EAFE6`**, ticket 0551's, version `Release-5.4.8-65-g1fd51353e Copy`, epoch 1795059558 = the commit time
of the lock's tools `1e09fc7c2`): this branch still carries the batch-4 lock and may not touch `deps/*.lock`, so
`r4/defineoff_lock.py` runs `defineoff.py` unchanged with three inputs replaced for the run: main's lock (saved by `git
show`), the pin DLL read from the folder 0551 lays out from (`F:/c5-64bit-work/0551/layouts/x64-1fd51353-p1e09fc7/bin`,
read only, SHA-256 checked against the lock) and the lock's describe passed literally to `build_as_pin.py`. With
`--deps` (4809's stubs) and `--control`: the define-off DLL of `2e3c73c26` **`4B1760E9...384C`** (23,681,536 B) against
`78355A75`: **IDENTICAL-EXCEPT-BUILD-ID** (the PE time stamp, the two debug-directory time stamps and the PDB GUID differ;
the checksum is equal); **control**: the pin's own copy built by the same steps is **`78355A75`, byte-identical to the
lock's release DLL**, so this repository's tools at the epic head (`tools/x64-dll/build.py` changed since `1e09fc7c2`)
still build the pin's bytes (`r4/defineoff.txt`, `defineoff.json`).

**Identity, the product form** `[L, 2026-11-19 19:42:23-19:47:15 EST, headless, workstation]` (`idjob.py`, one window
per job with its own `VP64_SPEED_DIR`, `r4/r4on-*/idjob.txt`): `54E9AB9E` against `72693B8E` in `layout-ref`: **M 150..160
IDENTICAL (15 tables, 32,815 rows), H 300..305 IDENTICAL (14, 125,209), E 0..50 IDENTICAL (15, 20,619)**, the row counts
of slice 3. **The product form wrote no file**: each window's `VP64_SPEED_DIR` stayed empty (no `VP64SpeedInfo.txt`,
`VP64SpeedTotals.csv` or `VP64P3Mb2.csv`), as the statistics gate intends.

**The statistics build's counters** `[L, 2026-11-19 19:47:15-19:51:03 EST, headless]` (fast, `VP64_SPEED_P3` +
`VP64_SPEED_P3_STATS`, **`E25783B2...F0C5`**; `idjob.py` M, `r4/r4stats-M/`): M 150..160 IDENTICAL (15 tables, 32,815
rows); `VP64SpeedTotals.csv` **equal to slice 3's head run** (`s3/idh-M`, release `2FF12C7F`, the same code at cap 16):
P3_A5T 1,658, P3_A5 1,209, P3_TA14 203, P3_MB2 201, P3_MB2W 4 (to turn 159); `VP64P3Mb2.csv` **byte-identical** to
slice 3's (227 rows: 221 kept, 6 wiped, max 18.2 MiB); `VP64SpeedInfo.txt` now reads `define VP64_SPEED_P3`, `define
VP64_SPEED_P3_MB2_CAP_MB=16 (source default)`, `define VP64_SPEED_P3_STATS`.

**The oldpc pairs** (`perf/speedkit/pair.py`, quiet, **6 runs per arm**, ref `72693B8E` vs on `54E9AB9E`, both in
`layout-ref`'s bin, server `fc73e60e`; `run_r4.sh pairs`) `[L, oldpc; NVIDIA GeForce RTX 2080, driver 32.0.16.1088 of
2026-07-21 (D175)]`:

| pair (6 runs per arm) | ref `72693B8E` | on `54E9AB9E` (product form, cap 16) | difference on - ref | private MB after 10 turns (D151), mean ref / on | stats.db round 1 |
|---|---|---|---|---|---|
| **M** 151-165, job `20261119-192656-1940`, 19:27:29-19:31:03 EST, quiet, **undisturbed** (foreign cores 0.062) | 0.998 s/turn (sd 0.025) | 0.898 (sd 0.004) | **-0.100 s (-10.04 %)**, 95 % CI [-0.127, -0.073], significant (detectable about 0.029) | 214.8 / 219.1 (**+4.3 MB**); growth 0.70 / 0.50 MB per turn | IDENTICAL (15 tables, 52,706 rows) |
| **H** 301-311, job `20261119-192727-443e`, 19:31:05-20:08:02 EST, quiet, **undisturbed** (foreign cores 0.057) | 14.836 s/turn (sd 0.054) | 14.809 (sd 0.029) | -0.027 s (-0.18 %), 95 % CI [-0.086, +0.033], **not significant** (detectable about 0.070) | 324.6 / 325.2 (**+0.6 MB**); growth 2.24 / 1.79 MB per turn; peak working set 259 / 260 MB | IDENTICAL (14 tables, 270,241 rows) |

Both series meet the grade-A conditions of `docs/briefs/PERFORMANCE.md` rule 7 (one interleaved series each, one
machine, the same scenario, save and logging, six runs per arm, quiet, undisturbed, the same game); evidence
`r4/oldpc-1940/`, `r4/oldpc-443e/` (`analysis.txt`, `series.json`, `turnbench.json`, `cmp-ref-on/`, `gpu.txt`,
`quiet-summary.json`, `mem-after-10.txt`; job manifests and process lists left out). Neither was disturbed by Defender
(`MsMpEng.exe` 7.2 and 54.6 CPU-s, foreign cores under the 0.10 limit), so neither was resubmitted.

**Why the numbers moved** `[L for the numbers, I for the split]`:
- **M -0.100 s (-10.0 %)**, both arms the same game: A5's skipped camp searches (1,209 of 1,658 tests in M 150-159), TA14's
  skipped scans (203) and MB2's kept buffers (221 of 227 hard resets kept at cap 16), split as in 6.5 (A5 about 0.04-0.055
  s, TA14 about 0.016 s, MB2 the rest). It is larger than slice 3's -0.086 s (cap 32 with the statistics on, 3 per arm,
  slightly disturbed): the product form takes no SRW lock and writes no row per check (6.6's first item said the
  statistics' cost was inside every measured on arm), within the two series' intervals `[I]`.
- **H -0.027 s, not resolved**: slice 3's H2 measured -0.059 s [-0.086, -0.032] for the package at cap 32 with
  statistics, and its cap pair Hc put cap 16 at -0.043 s against cap 32 (not significant, detectable 0.11). So H's effect
  is about 0.03-0.06 s (0.2-0.4 %), at or below this series' detectable 0.070 s; PERFORMANCE.md's pitfalls ask 12 runs per
  arm for a claim under 1 % on a logged-on testbed. **H at cap 16 stands as "no measurable change, 95 % CI
  [-0.086, +0.033] s, at most +0.22 %"** (lead-0504, thread 0504 #7210 answer, 2026-11-19: no 12-per-arm H series); **M
  -10.04 % is the package's grade-A result**.
- **Memory after 10 turns** (D151): **+4.3 MB on M, +0.6 MB on H** with the product form at cap 16, against slice 3's
  +17.2 MB on M and +7.6 MB on H at cap 32 with statistics. The cap explains M's drop (kept buffers of 13.9 MiB median at 16
  against 18.2 at 32, 6.5) only in part `[I]`: the statistics' own memory is small (one `VP64P3Mb2.csv` handle, the
  logger's few rows), so most of the rest is the heap's behaviour after the pin frees and regrows the pools, which these
  numbers do not separate. On H the cap wipes 28 of 171 hard resets (6.5), so little more is kept than the pin keeps.

**Verdict of round 4, item A**: the product form `2e3c73c26` (`VP64_SPEED_P3` alone: no file, no lock, MB2 cap 16) is
define-off IDENTICAL-EXCEPT-BUILD-ID against main's batch-5 lock `78355A75` (control byte-identical), plays the reference
game on M, H and E, its statistics build counts what slice 3 counted, and on oldpc saves **10.0 % of an M turn** (grade-A
conditions) with no measurable change on H (-0.18 %, not significant) and **+4.3 / +0.6 MB** after 10 turns on M / H.

**Not verified in round 4**: H's gain at a resolving series size (12 per arm; not to be run, the lead's word); M at cap 32 in the product form (not
needed: 16 is the default); D24 and the coverage windows on `2e3c73c26` itself (the change since `a6fc1778b` is inside
statistics gates only, `linecheck.py` OK, identity M/H/E IDENTICAL; slice 3's D24 ran `C3AB351D`, the same game code);
windowed identity and the client soak with the P3 package; the narrower lift rule (6.4); the reference for identity and
timing is our own build of x64-batch5 (`72693B8E`, batch-4 version string), not the lock's `78355A75` (whose layout was not
laid out); the define-off control shows the two are the same code.


## 7. P3 on VP 5.5 (ticket 5321, epic 0562): the re-base on the trade package and the new items

Written by impl-5321 (epic 0562 wave B, account B), 2026-12-06 from 13:27 EST. Fork clone `C:/c5-64bit-work/5321/fork`,
branch **`perf/speed-p3-55`** cut from the trade package's head **`1ae1b885f`** (ticket 5320, on the x64 pin `bc9f5dde3`;
both packages edit `CvTacticalAI.cpp`). Every record and command: `perf/evidence/0562/5321/` (`rebase.txt`, `exactness.txt`,
`statics.txt`, `compare4809.txt`, the scripts). Line numbers are `1ae1b885f`'s, which are `bc9f5dde3`'s logical lines.
Items are cited by the review's IDs (D179). Marks as in `research/README.md`.

### 7.1 The re-base of TA14, MB2, A5 `[C]`

4809's diff `1fd51353e..2e3c73c26` for `CvGame.h`, `CvPlayerAI.cpp`, `CvTacticalAI.cpp`, `CvTacticalAI.h` applied with
`git apply --3way` **cleanly** (no conflict, no fuzz; only the places moved: TA14 3441 -> 3770, A5 4823 -> 4880, MB2
12921 -> 13040). 4809's copy of the kit header was not taken (the pin carries the kit); its P3 parts moved to the
package's own header **`VP64SpeedP3.h`** (statistics gate, counter macro, MB2's cap as `VP64P3_MB2_CAP_MIB`) and its
`VP64SpeedInfo.txt` lines to the kit's per-package place in `VP64SpeedVerify.h`'s `Log::WriteInfo`, after TRADE's, with
`#line 261` (the same kind of addition 5320 made; no kit change). Every other added line of 4809 is in the branch
unchanged (`compare4809.txt`, `#line` masked). 5.5's changes that the three proofs read: section 1's replay still matches
`GetBestCultureBombPlots` (3524-3741); A5's inputs unchanged (census-a 1.2); MB2's slots gained `pRootTactPlotSlots`
(set by both inits, cleared by `wipeDerived` and `releaseScratch`) and the pool `rootTactPlotSlots` (rebuilt by every
simulation) and the spare-buffer lists (a hard reset clears them, as before): "every slot re-initialised before it is
read" holds, and MB2's kept-bytes count now adds `rootTactPlotSlots`. `#line` numbers set by 5320's `linecheck55.py`
against `1ae1b885f`: OK, 5 files, no base line removed (`lines_5321.sh`).

### 7.2 The new items `[C, by reading; the phase 2 runs are the check]`

| Item | What the fast path does | Why it is exact (detail: `exactness.txt`) | Verify / negative control | Counter |
|---|---|---|---|---|
| MB1 | when a hard reset does wipe (MB2 at its cap), each of the three pools wipes only the slots handed out or peeked since its last wipe (`vp64Touched`, raised at every reset to `iCount + 1`) | slots above the mark are untouched since a wipe (empty containers); `wipe()` is idempotent; no slot is read before `peekNext` + init | by construction; identity | `P3_MB1` (slot wipes saved) |
| TA2 | `UpdatePlotDistanceToTarget` also fills one `int` array per domain (land/hover, sea) with what `ReachablePlots::find` answers for every plot; `GetPlotDistanceToTarget` reads it (no hash lookup, no binary search) | `find` returns the first stored record of a plot (stable-sorted index from `createIndex`, made by both producers); the fill walks the records backwards; INT_MAX where none, for other domains and out-of-range indices; the arrays are read only while the map is non-empty, i.e. after the last update | `P3_TA2V`: every read against the original lookup, the original played; `_SPOIL` / `_SPOIL_EVERY` flip the answer's low bit | `P3_TA2` reads, `P3_TA2U` fills |
| TA17 | on the headless host (`server.exe` without `--remote`, read once from the process) the two tactical `Sleep(1)` hand-overs are skipped, and with them TRADE's `LockYield` there | a sleep and a lock hand-over are not game state; the lock is never let go, so nothing can change the game there (LockYield keeps its meaning); in the client (`--remote`) the block runs as before | identity on headless runs | `P3_TA17` |
| VX4 (plot-score copies) | `CvBasePosition::plotScores` is a sorted `vector<pair<int, short>>` (`VP64P3PlotScores`) instead of `map<int, short>` | only `UpdateScore` uses it (find by unit id, insert-or-set); nothing iterates, compares or hashes it; the flat form answers both the same way | by construction; identity | none |

Counting build (`VP64_SPEED_P3_COUNT`, statistics only): **TA11** (`getPreferredAssignmentsForUnit`: calls, calls whose
unit stats and count repeat an earlier call of the same simulation, and of those the ones whose candidate lists also
repeat: the upper bound of an exact reuse) and **DG8** (`GetSimulatedDamageFromAttackOnUnit`: calls and calls with the
inputs of an earlier call of the same simulation window). TA11 is built only if the count passes the value floor
(the brief); DG8 is decided by the same count.

### 7.3 Statics and two-thread answers

`perf/evidence/0562/5321/statics.txt`: TA14 adds no state; MB2's flag and kept buffers as 4809 (re-read on 5.5); MB1's
`vp64Touched` per pool (reset-only, core thread); TA2's two arrays beside the existing global map (same writer, same
readers, tactical AI only); TA17's constant host flag; VX4 a container change. Statistics, diagnosis and counting
statics exist only in their builds (the counting table of DG8 is reachable from a ui-thread danger query: counting
builds run headless only).

### 7.4 Builds `[L, workstation, 2026-12-06 15:25-16:20 EST, plain GAPs on 0136]`

`perf/evidence/0562/5321/builds.txt`: the pin's release stubs, then nine fast builds (`fb_5321.sh`), each with the pin's
seven marker defines and TRADE's four: trade `7AFA981F` (`1ae1b885f`, no P3), on `9A67DEA0`, verify `7C50DE4A`, spoil
`03C082A4` (verify + `_SPOIL=1000`), spoilevery `364869F6` (`_SPOIL_EVERY=1`), count `1A475676` (`_COUNT`), and the
43-civ trade43 `0726A669`, on43 `541BBCD2`, verify43 `F173E504` (fork `ac25ee4e1`). All rc 0, 0 errors; the warning
summary of on and verify equals the trade base's (`-Wdeprecated-declarations` 220 / 84 sites): no new warning.

### 7.5 Phase 2: headless identity, verify, negative controls and counts on the laptop

Job `perf/evidence/0562/5321/job5321.py` (5320's `job5320.py` with P3's arms; `submit5321.py`, `inputs5321.py`,
`inputs.json`, `test_job5321.py`): games G (VP55-HUGE_0350-B 350-355), L (HI-0771-LC21B55-T200 200-210), S (the Standard
fixed-seed game 0-50) with arms trade, on, verify, spoil, spoilevery, count; V300 (the same game 0-300, trade and
verify); C43 (30 majors, Large, 0-100, the 43-civ builds). Pass lines: the job's docstring. MC-B's grant #33577: J0 smoke
then J1. Results below when run.

**J0 smoke** `[L, laptop, job 20261206-162701-7b98, 16:27-16:34 EST; perf/evidence/0562/5321/laptop-J0/judge.txt]`: every
game to start + 2, every series exit 0, no refusal; job exit 1 only from the short windows of S, V300 and C43 (turns
0-2 have no tactical simulation, citadel scan or camp search, so their verify, spoil and count builds wrote no P3 row
and spoilevery stays IDENTICAL; on,trade and on43,trade43 IDENTICAL). **G 350-352 and L 200-202 pass every line**:

| Window | on / verify / spoil / count vs trade | verify: reads or checks, 0 differences | spoil | spoilevery |
|---|---|---|---|---|
| G 350-352 | IDENTICAL (14 tables, 22,511 rows) | P3_TA2V 791,844; P3_TA14V 25; P3_A5 26 verified skips (46 tests) | caught (TA2V 1 difference = 1 spoil) | DIFFERENT |
| L 200-202 | IDENTICAL (14 tables, 12,544 rows) | P3_TA2V 329,195; P3_TA14V 37; P3_A5 52 (136 tests) | caught | DIFFERENT |

Coverage in the count build (G / L, two turns): TA2 1,350,533 / 329,195 reads from 166 / 140 fills (about 8,100 and 2,350
reads per fill); TA17 55 / 17 hand-overs skipped; TA14 49 / 37 scans skipped; MB2 43 kept / 6 wiped (G), 37 / 0 (L);
MB1 25,481 slot wipes saved in G's 6 wipes (L had none); A5 54 / 52 skips of 94 / 136 tests.

**The counts for TA11 and DG8** (count build, same two turns): TA11 `getPreferredAssignmentsForUnit` G 102,771 calls,
99,548 (96.9 %) repeat an earlier call's unit stats and count within the same simulation, 79,866 (77.7 %) of them with
the same candidate lists; L 25,580 / 23,806 (93.1 %) / 17,129 (67.0 %). That is the upper bound of an exact reuse keyed
on the unit (the real key must also hold the position's inputs, census-a 1.1); on an inclusive share of 2.27 / 3.24 %
(G / L, 0911) it is far above the 0.3 % floor, so **TA11 passes the count and is built next** (its own run: key, verify
mode). DG8 `GetSimulatedDamageFromAttackOnUnit` G 215,713 calls, 115,504 (53.5 %) with the inputs of an earlier call in
the same simulation window; L 42,731 / 21,268 (49.8 %); against 0.70 / 0.85 % for all callers (0.22 / 0.42 inside the
simulation) a memo could remove at most about half: about 0.35 / 0.4 % `[I]`, at the floor: **DG8 dropped** (lead-0562 #33734, 2026-12-06; the counting code stays statistics-only).

**Define-off byte check** `[L, workstation, 2026-12-06 17:22:41-17:33:53 EST, LTO START/END 5321 on 0136 (#33707)]`:
**IDENTICAL-EXCEPT-BUILD-ID.** Route: **control** (main's `deps/dll.lock` names `bc9f5dde3` but its `release` line still
names the previous pin's layout, not on disk; 5320's driver copied as `perf/evidence/0562/5321/defineoff_control.py`
with `--ref` and `--define`), run by `defoff_5321.sh`: `perf/speed-p3-55` (`ac25ee4e1`) with P3 off against the trade
head `1ae1b885f`, both built in the same run with the same tools (epoch of `957531e59`, offline, the pin's describe and
release stubs), **both with the pin's seven marker defines and TRADE's four in `CL`**: branch `B5996112...`, reference
`8BB31A90...`, both 16,699,904 B; only the PE and debug time stamps and the PDB GUID differ, the checksum is equal (links
321 s and 302 s). Records `defineoff.txt`, `defineoff.json`. So with the define off the package changes no byte of the
markers + TRADE DLL.

**J1, the stage check of P3 without TA11** `[L, laptop, job 20261206-173625-bb6b, 17:36-18:10 EST, exit 0, job5321: PASS;
perf/evidence/0562/5321/laptop-J1/]` (fast builds of 7.4; MC-B's grant #33599, word #33685):

| Game | on vs trade | verify vs trade: IDENTICAL, P3 checks, 0 differences | spoil (verify on) | spoilevery | count vs trade |
|---|---|---|---|---|---|
| G 350-355 | IDENTICAL (15 tables, 56,752 rows) | TA2V 2,705,936; TA14V 101; A5 110 skips verified (177 tests) | caught (TA2V 1 = 1 spoil) | DIFFERENT | IDENTICAL |
| L 200-210 | IDENTICAL (16, 64,693) | TA2V 4,460,008; TA14V 335; A5 591 (1,180) | caught | DIFFERENT | IDENTICAL |
| S 0-50 | IDENTICAL (16, 20,249) | TA2V 113,214; TA14V 380; A5 0 skips (831 tests) | caught | DIFFERENT | IDENTICAL |
| V300 0-300 | - | IDENTICAL (16, 1,012,228): TA2V 107,509,447; TA14V 5,132 with **TA14G 1** (the guard's replay path ran once, unforced, and the game stayed identical); A5 3,518 (13,334) | - | - | - |
| C43 0-100 (43-civ builds) | IDENTICAL (16, 172,259) | IDENTICAL: TA2V 4,303,972; TA14V 2,924; A5 117 (3,960) | - | - | - |

Coverage of the by-construction items in the same runs: MB1 50,407 / 105,740 / 1,603,262 slot wipes saved (G / L / V300),
MB2 89 kept, 12 wiped (G) and 312 / 24 (L); TA17 114 / 241 / 4,322 hand-overs skipped; VX4 runs in every arm (no counter).
TA11 count over the full windows: G 268,980 calls, 260,913 (97.0 %) same unit key, 217,938 (81.0 %) same lists; L
369,940 / 351,906 (95.1 %) / 260,706 (70.5 %); S 12,843 / 8,713 / 6,752. DG8: G 513,135 / 245,329 (47.8 %), L 558,936 /
312,184 (55.9 %). Not yet: TA11 (designed in STATE-5321.md, next run), D24, memory after 10 turns, timing (oldpc, PGO
arms), a release define-on build in an identity window, the windowed pair and client soak.

### 7.6 TA11 and the J2 laptop job (2026-12-07, sixth run)

**TA11 as coded** `[C by reading; J2 is the check]` (fork `perf/speed-p3-55` @`8d0e3f956`, three commits on `ac25ee4e1`;
own define `VP64_SPEED_P3_TA11`, only with `VP64_SPEED_P3`; `P3_COUNT` together with `P3_TA11` is an `#error`):
`getPreferredAssignmentsForUnit` keeps each call's answer for the rest of the simulation under an exact key, the unit's
stats and count, together with a record of every position input that the call read. A later call whose recorded inputs
are all equal replays the answer into NEW slots with the same contents, consumed in the same number and order. The
store is emptied at the tactical pool's reset and at each lock hand-over of the two searches (beside TRADE's
LockYield). `_VERIFY` recomputes every reused list and compares it field by field (`P3_TA11V`). `_SPOIL` and
`_SPOIL_EVERY` cover it. The count build (`P3_COUNT`) counts exact repeats and checks each one against the original
(`P3_TA11X`). Argument: `perf/evidence/0562/5321/exactness.txt` "TA11 (second run)". Statics rows (store, recorder,
scratch; no ui-thread path): `statics.txt`.

**Builds** `[L, workstation, 2026-12-07 14:43:56-14:54:56 EST, plain GAP opened by the MC #35166, END #35189]`:
seven fast builds of `8d0e3f956` (count2, on2, verify2, spoil2, spoilevery2, on243, verify243), each with the pin's
seven marker defines and TRADE's four. All seven ended rc 0 and all are repeatable. The hashes are in `builds.txt`.
Compared with the trade arm, the TA11 arms add no warning. count2's warning set equals the first run's count arm.

**J2 stage 1, the value floor and the smoke check** `[L, laptop, job 20261207-150902-9d46, 15:09-15:14 EST, exit 0,
job5321: PASS; perf/evidence/0562/5321/laptop-J2s/]` (the MC's grant #35220; G VP55-HUGE_0350-B from turn 350, L
HI-0771-LC21B55-T200 from turn 200, `--smoke`):

| Game | on2 vs trade | verify2 vs trade (TA11V checks, differences) | spoil2 (verify on) | spoilevery2 | count2 vs trade (TA11X exact repeats, differences) |
|---|---|---|---|---|---|
| G | IDENTICAL (14 tables, 22,511 rows) | IDENTICAL: 11,362, 0; TA2V 791,844; TA14V 25 | caught: TA11 1 spoil -> TA11V 1 difference; TA2 the same | DIFFERENT | IDENTICAL: 22,360 of 102,771 calls, 0 |
| L | IDENTICAL (14, 12,544) | IDENTICAL: 3,299, 0; TA2V 329,195; TA14V 37 | caught (TA11 and TA2) | DIFFERENT | IDENTICAL: 3,299 of 25,580 calls, 0 |

**Value floor** (`floor5321.py`, plan section 5): strict hit share (exact repeats / calls of count2) x TA11's
inclusive share: G 21.76 % x 2.27 % = **0.49 %** of the turn, L 12.90 % x 3.24 % = **0.42 %**. Both are above the
0.3 % floor, so **TA11 is kept** (for the next steps; corrected 2026-12-08 by 7.9: timed against P3 without it, TA11
makes the turn slower, G +1.34 %, L +2.46 %, and is dropped). The verify arm gives the same share on the turn it recorded (G 11,362 / 52,517 =
21.6 %, L 3,299 / 25,580 = 12.9 %). A recording note `[L]`: in G, count2's totals file ends at turn 351 and the other
arms' files end at turn 350. The games are IDENTICAL, so this difference is in when the statistics file was written,
not in the play. The strict count is far below the first run's loose counts (G 81.0 % same lists): an exact key on
every position input the call reads leaves about a fifth of the G calls and an eighth of the L calls as repeats.

**J2, the full check of P3 with TA11** `[L, laptop, job 20261207-151801-05df, 15:18-15:52 EST, exit 0, job5321: PASS
(19 lines), perf/evidence/0562/5321/laptop-J2/]` (the same grant, on the MC's word #35247 after the stage-1 verdict):

| Game | on2 vs trade | verify2 vs trade: IDENTICAL, TA11V checks (0 differences) | spoil2 | spoilevery2 | count2 vs trade: TA11X exact repeats / calls (0 differences) |
|---|---|---|---|---|---|
| G 350-355 | IDENTICAL (15 tables, 56,752 rows) | 49,840; TA2V 2,705,936; TA14V 101 | caught (TA11, TA2) | DIFFERENT | IDENTICAL: 70,131 / 268,980 (26.07 %) |
| L 200-210 | IDENTICAL (16, 64,693) | 52,999; TA2V 4,460,008; TA14V 335 | caught | DIFFERENT | IDENTICAL: 52,999 / 369,940 (14.33 %) |
| S 0-50 | IDENTICAL (16, 20,249) | 2,179; TA2V 113,214; TA14V 380 | caught | DIFFERENT | IDENTICAL: 2,179 / 12,843 (16.97 %) |
| V300 0-300 | - | IDENTICAL (16, 1,012,228): 1,439,488 of 8,179,991 calls; TA2V 107,509,447; TA14V 5,132, TA14G 1 | - | - | - |
| C43 0-100 (43-civ) | IDENTICAL (16, 172,259) | IDENTICAL: 57,884 of 353,723 calls; TA2V 4,303,972 | - | - | - |

Over the full windows the floor holds with more margin than the smoke check: G 26.07 % x 2.27 % = **0.59 %**, L 14.33 % x
3.24 % = **0.46 %**. The J1 items are unchanged (MB1, MB2, TA14, A5, TA2 and TA17 counters equal J1's on every game).
TA11's gain is not measured yet. The share x inclusive figure is the most it could remove. Timing (grade A on oldpc
with the PGO arms) gives the real figure. Not yet: the define-off confirming link at the final head (planned in the
same START-REQUEST as the PGO links), D24 (`--jobs 1`), memory after 10 turns, timing, the windowed pair and the client
soak.

### 7.7 The define-off at the final head and the PGO arms (2026-12-07, seventh run)

**Define-off at the final head** `[L, workstation, 2026-12-07 17:53-18:02 EST, LTO turn opened by the MC #35449, END
#35461]`: `perf/speed-p3-55` @`8d0e3f956` with every P3 define off, against the trade head `1ae1b885f`, both release
builds with the pin's seven marker defines and TRADE's four in CL, the same stubs, built in the same run by the control
route (`defineoff_control.py --pin bc9f5dde3 --ref 1ae1b885f --markers-on`; epoch 1795654662, tools 957531e59, as the
first run): **IDENTICAL-EXCEPT-BUILD-ID** (new DE16B5E1, ref E20531D5, 16,699,904 B each; only the time stamps and the
PDB GUID differ). File: `perf/evidence/0562/5321/defineoff-final.txt`. This confirms the argument of the third run
(TA11's commits touch only `VP64_SPEED_P3*` blocks and their `#line`s).

**PGO arms.** Each arm has its own trained profile (plan section 5, PERFORMANCE.md):
- pin = TRADE (`1ae1b885f` + markers + TRADE four) is **adopted** from 5322's own pin arm, with no link
  (`pgo5321.py adopt pin rel`): release-pgo DLL E5B2047C (5322's 'pgo pin rel', 2026-12-07 16:51), profile e5346241
  (5322's S6-2 training, oldpc job 20261207-010221-934b, 47,478 functions). Before the copy the script checked 5322's
  build record (rc 0, commit, defines, config, DLL hash), the profile hash, and that 5322's `build_as_pin.py`
  (49da7bf9), `defineoff.py` (066f83e2), `tools/x64-dll/build.py` (3902685b) and stubs tree (e3e35ce1) equal the ones
  this ticket's on arm is built with (a detached worktree of 0a1cffe5f at `C:/c5-64bit-work/5321/r0960`). `[C]`
- on = P3 with TA11 (`8d0e3f956` + markers + TRADE four + `VP64_SPEED_P3` + `VP64_SPEED_P3_TA11`): pgo-instr link
  rc 0 in 317 s, DLL 8D3CC05D (17:53-18:08 turn). Training: laptop job, see below.
- on training `[L, laptop, job 20261207-182341-3eb8, 18:23-18:27 EST, exit 0, tjob5321 train: PASS; the MC's GO
  #35477]`: G 350-355 (40 s), L 200-210 (42 s), S 0-50 (17 s), one run each, one raw profile each (11.6 MB); merged on
  the workstation: `vp64-5321-on.profdata` 29915fb6, 47,516 functions (the pin's: 47,478). The pin profile was trained
  on oldpc and this one on the laptop. The training games are deterministic, so the counts should not depend on the
  host `[I]`. The run times match 5322's oldpc training (33, 36 and 13 s).
- on release-pgo link `[L, workstation, 2026-12-07 19:54-19:59 EST, LTO turn opened by the MC #35517, END #35566]`:
  rc 0 in 300 s, DLL A569DB9E (profile 29915fb6). The pair for D24, memory and timing is pin E5B2047C / on A569DB9E.

**D24 and the memory after 10 turns** `[L, laptop, 2026-12-07]` (release-pgo pin E5B2047C vs on A569DB9E, the pin's
server layout ee255619; `tjob5321.py`, the code of tjob5320/5322):
- Job 20261207-200007-6ac7 (20:02-20:24 EST, the MC's GO #35517, exit 0, `tjob5321 d24mem: PASS`;
  `perf/evidence/0562/5321/laptop-D24M/`): **D24 PASS** (`run_d10.py --games tiny,standard --allow-subset --jobs 1`,
  tiny and standard parts 1-3 pass, 1,078 s) against the 32-bit pin 24BD72DF. Memory, L 201-212, 3 runs per arm: pin
  241.07 MB (sd 4.32), on 248.47 (sd 1.07), +7.40 MB (+3.07 %), Welch 95 % CI [-1.51, +7.65] %: the mean was just
  above the +3 % bound (MC #33134), so the MC asked for 6 more runs per arm (#35588).
- Job 20261207-202548-15eb (20:27-20:34 EST, exit 0; `laptop-mem6/`): pin 242.5, on 245.1, +2.6 MB (+1.07 %).
- **All 9 runs per arm: pin 242.06 MB (sd 2.89), on 246.24 (sd 2.69), +4.19 MB = +1.73 %, Welch 95 % CI [+0.58,
  +2.88] % (df 15.9): within the +3 % bound.** on,pin stats.db IDENTICAL in both jobs (16 tables, 78,158 rows).
- Where the memory goes `[I, from counts]`: the difference is fixed from the first turn (turn 200 private: on about
  +12 MB) and the growth per turn is the same (on 1.01-1.12, pin 0.92-1.23 MB per turn in the first job). MB2 keeps
  the tactical pools' capacity up to its 16 MiB cap by design (section 6.5); J2's verify2 rows on L (job
  20261207-151801-05df, `VP64P3Mb2.csv`) show 8 to 15 MiB kept at the end of each turn, with 0 to 5 wipes a turn.
  TA11's store is emptied at every simulation's start, so it adds no memory that outlives a simulation.

### 7.8 The oldpc D178 pair and grade A (2026-12-07, eighth run)

Release-pgo pin E5B2047C (profile e5346241) against on A569DB9E (profile 29915fb6), the same server ee255619, on oldpc
QUIET (alone), the MC's grant #35635; `tr_5321.py` / `tjob5321.py`, analysis `perf/tbjobs/analyze.py --ref pin`.
Evidence `perf/evidence/0562/5321/oldpc-grade/`.

**D178 dev pair** `[L, oldpc, job 20261207-220144-0bb9, 22:01-22:08 EST, exit 0, tjob5321 pair: PASS]`, 3 runs per arm,
the start turn the save's turn + 1: G 351-356 on - pin -0.0876 s/turn (**-2.56 %**, 95 % CI [-0.148, -0.027] s),
L 201-211 -0.0813 s/turn (**-3.99 %**, CI [-0.0875, -0.0751] s); on,pin stats.db IDENTICAL (G 15 tables 68,036 rows,
L 16 tables 71,437 rows). No regression: the grade series may follow.

**Grade A** `[L, oldpc, job 20261207-220837-c0e9, 22:08-22:30 EST, exit 0, tjob5321 grade: PASS]`, 12 runs per arm
interleaved, quiet (alone=True; undisturbed=False, foreign cores 0.082), each arm its own trained profile:

| Game | pin s/turn (cv) | on s/turn (cv) | on - pin | 95 % CI | Identity |
|---|---|---|---|---|---|
| G VP55-HUGE_0350-B 351-356 | 3.404 (0.72 %) | 3.333 (0.34 %) | -0.0709 s, **-2.08 %** | [-0.0876, -0.0543] s = [-2.57, -1.60] % | IDENTICAL, 15 tables 68,036 rows |
| L HI-0771-LC21B55-T200 201-211 | 2.054 (1.44 %) | 1.975 (1.46 %) | -0.0785 s, **-3.82 %** | [-0.1033, -0.0537] s = [-5.03, -2.61] % | IDENTICAL, 16 tables 71,437 rows |

Both significant and above the 0.3 % floor. The quiet log has over-bound windows from 22:23:55 to 22:27:38 (L rounds
7-11); without the 9 runs that overlap them (`window5325.py`): L pin n=7 2.0355 (cv 0.24 %), on n=8 1.9563 (cv 0.37 %),
**-3.89 %**, CI [-0.0861, -0.0723] s: the same answer with a tighter interval. G has no run in such a window.
Files: `oldpc-grade/grade-{G,L}.txt`, `window-{G,L}.txt`; the fetched job in `C:/c5-64bit-work/5321/tb-j-grade`.

**Sampled profile delta** (one sampled run per arm and game, in the same job; `profile_delta.py --top 30`,
`oldpc-grade/delta-{G,L}.txt`): sample totals G 53.84 -> 53.79 G cycles (-0.1 %), L 70.78 -> 69.29 (-2.1 %).
- **The function that moved: `ntdll!NtDelayExecution`, self 0.66 -> 0 G cycles (G, -1.23 % of the pin's total) and
  0.99 -> 0 (L, -1.40 %).** The pin's L stacks show it as `KERNELBASE!SleepEx <- TacticalAIHelpers::FindBestUnitAssignments
  <- FindAndExecuteBestUnitAssignments <- ExecuteAttackWithUnits <- ProcessDominanceZones` `[C, from the stacks]`: the
  tactical `Sleep(1)` hand-over that TA17 skips on the headless host. The sampler counts the sleeping thread's wall time,
  so this is wall time, not CPU work.
- L: `FindBestUnitAssignments` inclusive 11.31 -> 9.81 G (-2.12 %), `FindAndExecuteBestUnitAssignments` 12.79 -> 11.03,
  `ProcessDominanceZones` 20.86 -> 18.95; `FindBestUnitAssignments` self 0.94 -> 0.37. G: `FindBestUnitAssignments`
  inclusive 4.71 -> 4.77 (no move in this one sample).
- **TA11 does not show as a gain in these samples** `[I]`: `CvTacticalPosition::getPreferredAssignmentsForUnit`
  inclusive L 2.65 -> 3.00 G (G: on 1.65 G; the pin's G report does not list it among its top inclusive entries), its self time about equal (G 0.72 -> 0.69,
  L 1.47 -> 1.54), and TA11's recorder `VP64P3Ta11Call::~VP64P3Ta11Call` is new at 0.32 G self in both games. One
  sampled run per arm cannot separate this from noise; TA11's own net value is not measured (it would need an arm with
  `VP64_SPEED_P3` on and `VP64_SPEED_P3_TA11` off). Measured 2026-12-08 in 7.9: TA11 costs G +1.34 %, L +2.46 %.
- Moves of trade functions (`UpdateTradePathCache`, `AddTradePathToCache`, `TradePathLandValid`) and of functions that
  go from 0 to a value or back are inlining differences between the two separately trained PGO links (TRADE is in both
  arms); they are not attributed to P3.

### 7.9 The player's case: TA17 behind its own define, P3 without TA17, and TA11's own value (ticket 5362)

Result first: P3 without TA17 and without TA11 (what a player would get) is **G -1.91 %, L -3.72 %** turn time on oldpc
(grade A, identical games); **TA11 makes the turn slower (G +1.34 %, L +2.46 %) and is dropped**. Details below.

Written by impl-5362 (epic 0562, account B), 2026-12-07 from 23:18 EST. Why: 7.8's grade A (G -2.08 %, L -3.82 %) is
headless turn time and its measured mover is the tactical `Sleep(1)` that TA17 skips only on the headless host; in the
product (the server with `--remote`) that block runs as before. So what players get (TA14, MB1, MB2, TA2, VX4, TA11
without TA17) was not measured, nor TA11's own gain (lead-0562 #35691, MC-B #35694). Records and drivers:
`perf/evidence/0562/5362/`.

**TA17's own define** `[C]`: fork branch **`perf/speed-p3-55-ta17`**, one commit **`4df231818`** on `8d0e3f956`
(describe `0.1b5h3-49-g4df2318185`, the handle identity). TA17's two blocks in `CvTacticalAI.cpp`
(`FindBestUnitAssignments`, `AddSupportMoves`) are now `#if defined(VP64_SPEED_P3) && defined(VP64_SPEED_P3_TA17)`;
`VP64SpeedP3.h` compiles the headless-host read (`VP64P3HeadlessHost`) only with the new define and documents it;
`VP64SpeedVerify.h` writes `define VP64_SPEED_P3_TA17` into a statistics build's info file (inside the P3 block, before
its `#line`). No other line changes, and no line count changes inside `CvTacticalAI.cpp`. Without the define, a P3
build keeps every tactical lock hand-over on every host, as the client does; with it, the headless host skips them as
in 5321. The define stays OFF in product builds until the MC's word.

**Fast builds** `[L, workstation, 2026-12-07 23:51 - 2026-12-08 00:03 EST, one plain GAP on the MC's GO #35769]`: the
pin's stubs, then trade (`1ae1b885f`), on3 (P3 + TA11), onn3 (P3 only), verify3, spoil3, spoilevery3, each with the
pin's seven markers and TRADE's four, TA17 off in every P3 arm; all rc 0, repeatable (`perf/evidence/0562/5362/builds.txt`).
Trap found: main's `deps/dll.lock` pins b2690b0e1 since 5277, so the bc9f5dde3 stubs build only from a worktree whose
lock pins bc9f5dde3 (0a1cffe5f); the first try from main failed at the stubs step (runbook updated).

**J2, the identity of P3 with TA17 off** `[L, laptop, job 20261208-000525-87b3, 00:05-00:17 EST, exit 0, job5362: PASS;
the MC's grant #35800; perf/evidence/0562/5362/laptop-J2/]`, headless (the host on which TA17 would act):

| Game | on3 / onn3 vs trade | verify3 vs trade: checks, 0 differences | spoil3 (verify on) | spoilevery3 | TA17 skips |
|---|---|---|---|---|---|
| G 350-355 | IDENTICAL / IDENTICAL (15 tables, 56,752 rows) | IDENTICAL: TA11V 49,604; TA2V 2,705,936; TA14V 101; A5 110 | caught: TA11 1 spoil -> TA11V 1 difference; TA2 the same | DIFFERENT | 0 |
| L 200-210 | IDENTICAL / IDENTICAL (16, 64,693) | IDENTICAL: TA11V 52,624; TA2V 4,460,008; TA14V 335; A5 591 | caught (TA11, TA2) | DIFFERENT | 0 |
| S 0-50 | IDENTICAL / IDENTICAL (16, 20,249) | IDENTICAL: TA11V 2,179; TA2V 113,214; TA14V 380 | caught (TA11, TA2) | DIFFERENT | 0 |

The other counters equal 5321's J2 (MB1 50,407 / 105,740 slot wipes saved, MB2 89/12 and 312/24, TA2 reads, TA11N calls
211,118 / 369,940). TA11's reuses are slightly fewer than with TA17 (G 49,604 against 49,840, L 52,624 against 52,999,
S equal): with TA17 off the hand-overs run on the headless host too, and TA11's store is emptied at each one (7.6). This
is the expected trace of TA17 being off `[I, from the counts]`.

**The two define checks** `[L, workstation, 2026-12-08 03:23-03:41 EST, LTO turn L1 on the MC's GO #35943, START #35962,
END #35979]`, both by the control route (`defineoff_control.py`, epoch 1795654662, tools 957531e59), both sides with the
pin's seven markers and TRADE's four in CL, this ticket's stubs (tree e3e35ce1 = 5321's):
- **define-off**: `4df231818` with every P3 define off against the trade head `1ae1b885f`: **IDENTICAL-EXCEPT-BUILD-ID**
  (new C8BD0BA6, ref E20531D5, 16,699,904 B each; the reference hash equals 5321's own define-off reference of 7.7, so
  the route reproduces). `perf/evidence/0562/5362/defineoff-off.txt`.
- **define-on**: `4df231818` against `8d0e3f956` (5321's head), both with `VP64_SPEED_P3`, `_TA11` and `_TA17` (the old
  head has no TA17 define and runs TA17 unconditionally): **IDENTICAL-EXCEPT-BUILD-ID** (new F55212A3, ref 38DDC3D8,
  16,720,384 B each). So with the new define on, the package is byte for byte 5321's; the define only removes TA17
  when it is off. `perf/evidence/0562/5362/defineon.txt`.
- The PGO instrumented links in the same turn: on (P3 + TA11, TA17 off) D730EF97 (338 s), onn (P3 only) 60D8B48A
  (323 s); the base arm is 5321's release-pgo pin, adopted (`builds.txt`).
- Training `[L, laptop, job 20261208-041919-84be, 04:21-04:25 EST, exit 0, tjob5362 train: PASS; the MC's GO #35991]`:
  G 350-355, L 200-210, S 0-50, one run per arm (on, onn), one raw profile each (11.6 MB); merged on the workstation:
  on `vp64-5362-on.profdata` 2bbf68b0 (47,515 functions), onn `vp64-5362-onn.profdata` 10f0e747 (47,478). The pin's
  profile e5346241 was trained on oldpc (5322); the training games are deterministic `[I]` (as 7.7).
- Release-pgo links `[L, workstation, 2026-12-08 05:56-06:07 EST, LTO turn L2 on the MC's GO #36027, START #36050, END
  #36054]`: on A6D3D23B (profile 2bbf68b0, 312 s), onn 1E6D661D (profile 10f0e747, 296 s). The three timed arms are
  pin E5B2047C / on A6D3D23B / onn 1E6D661D, each with its own profile, the same server ee255619.

**D178 dev pair** `[L, oldpc QUIET, job 20261208-062332-d7bf, 06:23-06:33 EST, exit 0, tjob5362 pair: PASS; the MC's grant
#36077]`, 3 runs per arm, three arms interleaved, the start turn the save's turn + 1, on,pin and onn,pin stats.db
IDENTICAL (G 15 tables 68,036 rows, L 16 tables 71,437 rows):

| Game | pin s/turn | on (P3 + TA11) - pin | onn (P3 only) - pin |
|---|---|---|---|
| G 351-356 | 3.400 | -0.0311 s, **-0.91 %**, CI [-0.0587, -0.0034] | -0.0621 s, **-1.83 %**, CI [-0.1068, -0.0175] |
| L 201-211 | 2.041 | -0.0397 s, **-1.95 %**, CI [-0.0551, -0.0243] | -0.0720 s, **-3.53 %**, CI [-0.0915, -0.0525] |

No regression against the base; P3 without TA17 still gains. Notable already here `[I, 3 runs]`: the arm without TA11
is FASTER than the one with it. Files `oldpc-grade/pair-{G,L}.txt`, `pair-judge.txt`. The grade series followed.

**Grade A, three arms** `[L, oldpc QUIET, job 20261208-063308-d0f8, 06:33-07:1x EST, exit 0, tjob5362 grade: PASS; the
MC's grant #36077]`, 12 runs per arm interleaved, release-pgo each with its own profile (pin E5B2047C / e5346241, on
A6D3D23B / 2bbf68b0, onn 1E6D661D / 10f0e747), the same server ee255619; on,pin and onn,pin stats.db IDENTICAL in both
games (G 15 tables 68,036 rows, L 16 tables 71,437 rows). `perf/tbjobs/analyze.py --ref pin` and `--ref onn`:

| Game | pin s/turn (cv) | on (P3 + TA11, TA17 off) - pin | onn (P3 only) - pin | on - onn (TA11's own value) |
|---|---|---|---|---|
| G 351-356 | 3.397 (0.23 %) | -0.0203 s, **-0.60 %**, CI [-0.0267, -0.0140] | -0.0650 s, **-1.91 %**, CI [-0.0767, -0.0533] | **+0.0447 s, +1.34 %**, CI [+0.0329, +0.0565] |
| L 201-211 | 2.049 (1.03 %) | -0.0277 s, **-1.35 %**, CI [-0.0506, -0.0049] | -0.0763 s, **-3.72 %**, CI [-0.0952, -0.0574] | **+0.0486 s, +2.46 %**, CI [+0.0254, +0.0717] |

All significant. The quiet log has two over-bound windows in L (06:54:20-06:57:38 and 07:01:43-07:02:31); without the
10 runs that overlap them (`perf/evidence/0562/5362/window5362.py`, `oldpc-grade/window-L.txt`): pin n=9 2.0425 (cv
0.24 %), on n=9 2.0053, onn n=8 1.9640: on - pin **-1.82 %** CI [-0.0432, -0.0312] s, onn - pin **-3.84 %** CI
[-0.0831, -0.0738] s, on - onn **+2.10 %** CI [+0.0357, +0.0468] s: the same answer with tighter intervals. G has no run
in such a window. Files `oldpc-grade/grade-{G,L}.txt` (ref pin), `grade-{G,L}-ta11.txt` (ref onn), `window-{G,L}.txt`.

**Sampled profile delta** (one sampled run per arm and game in the same job; `profile_delta.py --top 30`,
`oldpc-grade/delta-{G,L}-pin-onn.txt` and `delta-{G,L}-onn-on.txt`) `[I for single-sample moves]`:
- pin -> onn (what the player's P3 moves): totals G 53.69 -> 52.56 G cycles (-2.1 %), L 69.99 -> 67.98 (-2.9 %).
  **`TacticalAIHelpers::FindBestUnitAssignments` inclusive G 5.17 -> 3.85 (-2.47 % of the pin's total), L 11.53 ->
  9.78 (-2.50 %)**, with `ProcessDominanceZones` G 12.29 -> 10.86, L 20.44 -> 18.29 and
  `CvTacticalPosition::addAssignment` L 2.66 -> 2.20 inclusive: the tactical simulation itself is cheaper (MB1/MB2's
  kept pools, TA2's dense distance arrays, VX4), not a skipped sleep. The tactical `Sleep(1)` is in every arm here
  (TA17 is off), and its sampled wall time still moves (`NtDelayExecution` self G 0.64 -> 0.27, L 1.95 -> 1.10 G) although
  the number of hand-overs is the same game logic in every arm: a `Sleep(1)` lasts as long as the system timer's period
  allows, so this row is sampling noise of one run, not P3 `[I]`.
- onn -> on (what TA11 adds): totals G +1.5 %, L +2.1 %. `ProcessDominanceZones` inclusive L 18.29 -> 20.75 (+3.63 %);
  `CvTacticalPosition::getPreferredAssignmentsForUnit` is not cheaper with TA11 (L self 1.28 -> 1.26, inclusive 2.27 ->
  2.47 G); TA11's recorder `VP64P3Ta11Call::~VP64P3Ta11Call` costs 0.36 G self in L; heap free calls rise (`free_base`,
  `RtlFreeHeap` inclusive 0 -> 2.8 / 2.7 G in L, partly an inlining difference of the two PGO links). The record of every
  call's position inputs costs more than the about 14-26 % of calls it lets TA11 replay (7.6's counts).
- Moves from 0 to a value or back (trade functions, `PathValid`, diplomacy rows) are inlining differences between the
  separately trained PGO links, as in 7.8.

**Verdict and recommendation for the pin batch** (`[L]` for the numbers, the advice is ticket 5362's):
1. **P3 for players: default ON, without TA17's effect and without TA11.** The player's case (P3 with TA17 off, the
   server `--remote` path) is measured as the arm onn on the headless host, where the hand-over then runs as in the
   client: G **-1.91 %**, L **-3.72 %** (-3.84 % without the over-bound windows), identical games (J2 and the grade's
   stats.db), above the 0.3 % floor. 5321's -2.08 % / -3.82 % with TA17 is the same size: the sleep TA17 skips is wall
   time on the headless host only; what P3 saves in the product is the simulation's CPU work.
2. **TA11: DROP.** With TA11 the turn is slower than without it: G +1.34 %, L +2.46 % (+2.10 % windowed), significant
   in both games. Its define stays out of product builds; its code can stay behind `VP64_SPEED_P3_TA11` (off) or be
   left out when the pin batch re-makes the package.
   **Done 2026-12-18 (ticket 5627): TA11's code is removed from the x64 line**, VP64 branch `x64-0.1b10a-retire-ta11`,
   one commit `af3e0f51f` on the pin `1ce8dcba5`: the define, the recorder, the replay and TA11's part of the counting
   build (counters `P3_TA11*`); DG8's count under `VP64_SPEED_P3_COUNT` and everything else of P3 stay. Product source
   unchanged after the preprocessor `[C]` (`upstream-dll-takes.md` section 41). The code can still be read at `1ce8dcba5`
   and on `perf/speed-p3-55-ta17`. Its exact key did not track new scoring inputs by itself: whoever tries such a reuse
   again has to extend the key with every input a later scoring change reads.
3. **TA17 (`VP64_SPEED_P3_TA17`)**: it changes only the headless host (tests, timing, the server's own headless runs),
   never a player's game; turning it on is a matter for the headless tooling, not for the product. It stays OFF in
   product builds until the MC's word.
