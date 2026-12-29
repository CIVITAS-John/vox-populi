# Where a late AI turn's time goes on beta 10's x64 DLL (ticket 6008)

State 2026-12-23: run and read. The current family profile; it follows `speedup-second-tier-plan.md` 2.2 (2026-12-05, `bc9f5dde3`). Rule, scripts, full lists: `perf/evidence/6008/`; raw data
`D:/c5-64bit-evidence/6008/` (not in git). Marks: `[C]` read, `[L]` measured, `[I]` inferred. **Shares of a turn, not turn times: nothing here says that anything got faster or slower.**

**In brief** `[L]`: path search is 38.1 % of G (46.2 % on 2026-12-05) and 24.7 % of L (29.5 %). The trade-path cache holds 19.9 / 7.4 % (25.5 / 10.8 % before). 122 items at
or above 0.3 % have no ticket (91 of them clearly above on at least one map); together with their unlisted small callees they are the innermost reviewed cost of about 28 % of a turn on both maps. The largest are in section 5.

## 1. What was profiled

- x64 `1978330079` (DLL batch 7, ticket 5998), release-pgo `7b751bf3`, server `14ccb12a`, Release-5.5.1 data. Epic 5628's threads are not in this DLL; of 5628 it takes only the block save writing (5640) `[C]`.
- Sampler, saves and sampled turns as in 2.2: G `VP55-HUGE_0350-B` 351 to 354, L `HI-0771-LC21B55-T200` 201 to 209, processor-time mode, 10 ms, AI logs off, statistics log on.
- Oldpc, job `20261223-103513-43e9`, 10:35 to 10:46 EST: 16 runs of each map in turn, 32 of 32 ok, 40,680 samples on G and 54,499 on L. Each run is kept apart, so every share has a 95 % interval over runs.
- The testbed's quiet proof: alone, foreign load 0.032 cores on average (limit 0.1), but **"undisturbed" is false**: one window reached 0.225 cores. The shares are of the server's own processor time, and by the rule this voids no run.

## 2. How far a share can be trusted

A function of 0.2 to 0.5 % varies by 0.16 to 0.18 points from run to run, 1.7 to 2.0 times what counting alone gives `[L, runs of 2026-12-05]`; with 16 runs the half width near the floor is mostly 0.05 to 0.18 points. The "+-16 % relative" of
`census-b.md`, from counting alone, is too small for items near the floor. "Above" below means that the whole interval lies above 0.3 %, "at" that it holds 0.3 %.

What the profile cannot separate: the DLL, its training profile (inlining), the 5.5.1 data and a game that plays differently all differ from 2.2. A moved share names no cause, and when one family's share falls all others rise.

## 3. The families against 2.2

Inclusive, families overlap. "Moved" = the 95 % interval of the difference leaves zero out (the old side had 3 and 2 runs; about two of 33 per map may do so by chance). All 34 rows: `results/families-G.txt`, `families-L.txt`.

| Family | G rank (old) | G now | G old | L rank (old) | L now | L old | Moved |
|---|---|---|---|---|---|---|---|
| unit AI | 2 (2) | 51.4 | 51.3 | 2 (2) | 51.3 | 51.9 | - |
| path search, all | 3 (3) | 38.1 +- 0.5 | 46.2 | 5 (4) | 24.7 +- 0.6 | 29.5 | G, L down |
| homeland AI | 4 (4) | 30.7 | 30.8 | 6 (6) | 21.6 | 21.9 | - |
| tactical AI | 5 (7) | 22.5 | 22.7 | 3 (3) | 32.0 | 32.6 | - |
| trade-path cache | 6 (5) | 19.9 +- 0.3 | 25.5 | 13 (13) | 7.4 +- 0.3 | 10.8 | G, L down |
| multi-destination paths | 8 (6) | 17.7 | 24.4 | 16 (15) | 5.4 | 7.0 | G, L down |
| reachable sets | 9 (9) | 15.2 | 15.0 | 9 (9) | 12.9 | 12.8 | - |
| builder AI | 10 (11) | 12.4 +- 0.3 | 10.2 | 15 (18) | 5.5 | 5.0 | G up |
| single-unit paths | 11 (10) | 10.9 | 11.9 | 10 (11) | 10.4 | 12.4 | G, L down |
| unit-assignment search | 13 (13) | 8.6 | 7.9 | 7 (7) | 16.0 | 16.4 | G up |
| economic AI | 14 (16) | 8.1 | 6.6 | 11 (12) | 10.4 | 11.4 | G up, L down |
| city production AI | 16 (19) | 5.5 | 4.2 | 19 (20) | 4.8 | 4.7 | G up |
| city connections | 17 (23) | 4.9 | 3.5 | 29 (30) | 1.5 | 1.0 | G up |
| religion AI | 18 (14) | 4.8 | 6.9 | 22 (24) | 3.4 | 3.3 | G down |
| city governor | 19 (24) | 4.4 | 3.3 | 21 (26) | 3.5 | 2.6 | G, L up |
| tactical analysis map | 20 (17) | 4.4 | 6.1 | 14 (10) | 5.9 +- 0.3 | 12.7 | G, L down |
| diplomacy AI | 21 (18) | 4.2 | 4.6 | 8 (8) | 14.0 | 13.3 | - |
| policy and technology AI | 30 (27) | 0.4 | 1.8 | 31 (31) | 0.2 | 0.2 | G down |

**Trap: "step movement cost" reads 0.0 / 0.0 (4.0 / 5.1 before) because the function was replaced, not because the cost is gone.** Since P6 (5325) the path finder calls `VP64P6MovementCost`, which the pattern in 4668's
`families.py` does not match: 3.15 +- 0.22 % on G and 3.30 +- 0.27 % on L. The pattern was left as it is so that both columns are made the same way.

## 4. Listed items that have a ticket

All 344 items at or above the floor are decided one by one in `perf/evidence/6008/reviewed.tsv` (ticket and state, `parts` of a whole that is listed itself, or `none`). Worth a second look although a ticket exists:

- `CvUnitMovement::IsSlowedByZOC` 1.23 / 1.27 %: P6 calls it as it stands and made only the cost after it cheaper `[C, plan, P6 text]`.
- `CvUnit::visibilityRange` 0.38 / 0.49 %: 5181 took the heap block away; what is left is still `getInfoTypeForString` for one constant string on every call `[L, stacks]`.
- `CvAStar::GetExtraChildren` 0.89 / 0.30 % and `CvCity::UpdateYieldFromCorporationFranchises` 0.48 % on G: dropped by the censuses at 0.16 / 0.11 and 0.30 %.
- Diplomacy on L: 0967 measured it and drafted DI-A to DI-C; no ticket builds them. `GetWarAllies` alone is 4.31 % inclusive on L; 5639 has a version behind a key that is off.
- `FindBestUnitAssignments`' own 1.57 / 2.73 % is almost all the `Sleep(1)` hand-over (1.21 / 2.32 %, kernel) `[L]`: 5362, 5642.
- The statistics log (4.3 / 3.0 % of all samples) and the asserts (0966) are in the profile; players do not run the first.

## 5. Without a ticket

Every row with its share, map by map: `perf/evidence/6008/results/no-ticket.txt`. "Whole" = any frame of the group on the stack, so it holds parts that do have tickets; "own" = the innermost reviewed item is in the group, so own shares do
not overlap (`results/groups.txt`; statistics log left out). **No removable part is estimated**; a share is an upper bound for what a fix could take.

| Group | G own / whole | L own / whole | Main items, own list share G / L |
|---|---|---|---|
| Zone look-up per plot of a trade path | - / 2.67 | - / 1.99 | `IsInEnemyDominatedZone` from `AddTradePathToCache` (2.63 / 1.99): `GetZoneByID` finds the zone in a `std::map` for every plot `[C]` (`CvTacticalAnalysisMap.cpp`:1441-1486); the tree walk alone 2.00 / 1.18 |
| Scoring of a trade path | 2.5 / 6.1 | 0.9 / 3.4 | `AddTradePathToCache` own 2.26 / 0.87, `HaveTradePathInCache` 0.45 / 0.39, `GetTerrainYieldChange` 0.40 on G. The trade package leaves the scoring in every rebuild by design |
| Projected yields of worker plots | 2.9 / 3.7 | 2.1 / 2.5 | `UpdateProjectedPlotYields` 2.49 / 1.27, `calculatePlayerYield` 1.04 / 0.94 |
| City yields recomputed | 2.7 / 3.3 | 1.8 / 2.3 | `getBaseYieldRateTimes100` 0.74 / 0.54, `updateExtraSpecialistYield` 0.60 on G |
| Citizens | 1.3 / 3.9 | 1.2 / 2.8 | `OptimizeWorkedPlots` 2.09 / 1.64, `DoInitialAssigment` 1.45 / 0.86 |
| Settle search | 1.2 / 1.9 | 1.0 / 3.9 | `GetBestSettlePlot` 0.53 / 0.46, cities per landmass 0.58 on G |
| Operations made and tested each turn | 0.1 / 3.2 | 0.1 / 2.6 | `addAIOperation` 1.68 on L, `ShouldAbort` 1.45 on G |
| Tactical simulation: copy of a position | 0.8 / 1.1 | 1.4 / 2.0 | `CopyFromCoWParent` 1.12 / 1.89 |
| Tactical simulation: the step, equal positions, sight | 1.5 / - | 3.3 / - | `makeNextAssignments` 0.56 / 0.48, `doVisibilityUpdate` 0.33 / 0.99 |
| Entry tests of a unit | 0.8 / 1.3 | 1.5 / 2.4 | `canMoveInto` 0.51 / 0.64, `getAirliftFromPlot` 0.43 on L |
| Adjacency agreement of improvements | 1.1 / 1.8 | 0.4 / 0.8 | `AgreeOnAdjacentImprovements` 1.23 / 0.41 |
| Tactical AI's visibility pass; sight of moving units | 0.7 / - | 1.3 / - | `UpdateVisibility` 0.32 / 1.57, `changeAdjacentSight` 0.34 / 1.15 |
| Barbarians' moves | 0.1 / 1.0 | 0.1 / 1.3 | `AssignBarbarianMoves` 1.01 / 1.32 |
| Resource count at a turn's start | 0.55 | 0.90 | `CvPlayer::setTurnActive` own time: a walk over every plot for every resource, for two ASSERTs `[C]` (`CvPlayer.cpp`:34262-34335). The review's OT4, meant for package P10, which never became a ticket. That the walk is most of the own time is `[I]` (`getOwner` alone is 0.24 / 0.53) |
| A* clears its node block | 0.59 | 0.39 | `CvAStar::Reset` |
| City-connection test of a plot | 0.50 | 0.1 | `IsPlotCityConnection` |

The two rows that read cheapest to look at first `[I]`: the zone look-up (the answer is one flag per zone, asked per plot) and the resource count (one walk can count every resource). Counted by 6037 (2026-12-23, section 7: 99.9 / 99.4 % of the
zone look-ups repeat, but a flag per zone alone is not exact; the walk repeats 98 % of its plot visits); neither built nor timed. (Was: "Neither has been counted, built or timed.")
The other rows need a repeat count before anybody can say that a part is removable, as 6015 does for `IsTestCityStrategy_UnderBlockade` (here 0.46 +- 0.16 / 0.27 +- 0.08 %, at the floor; it is not in the lists because one listed callee
holds 80 % of it).

## 6. Limits

- Two saves, late turns, headless, no human player; nothing about early turns, small maps or the EXE's side.
- "Has a ticket" is a reading by hand from a word search; hits of common words (`push`, `find`, `Rebuild`) were judged by the word alone. Function names only: a ticket that describes a cost without naming the function is missed.
- `callers6008.py` and `groups6008.py` were written after the shares were seen. They add columns; they changed no list and no verdict.

## 7. The two cheapest rows counted (ticket 6037, 2026-12-23)

Rule written before any build or run: `perf/evidence/6037/RULE.md`; scripts and results `perf/evidence/6037/`. **Counts and upper bounds, no speed claim**: every share is this
profile's (section 1, oldpc, 16 runs a map), read again from its stacks; no time measured on the workstation is used.

### 7.1 `CvPlayer::setTurnActive`'s resource walk (row "Resource count at a turn's start")

- **It is in the release builds** `[C]`: `tools/x64-dll/build.py` gives release (and so fast, release-pgo) `FINAL_RELEASE` and `VPRELEASE_ERRORMSG`; `CvAssert.h` defines
  `CVASSERT_ENABLE` when `VPRELEASE_ERRORMSG` is set, so both `ASSERT`s and the walk that feeds them are compiled in. The walk (`CvPlayer.cpp`:34266-34336 at `1978330079`) runs at the end
  of every major civ's turn: for each resource, every plot of the map, `getOwner() == GetID()` first.
- **Its share** `[L, 6008's raw samples split by source line, lines6037.py]`: the walk's lines hold **0.345 +- 0.090 %** of all cycles on G and **0.781 +- 0.094 %** on L, all of it
  in setTurnActive's own instructions (the plot getters are inlined; nothing beneath). setTurnActive's own time is 0.548 / 0.982 % by the same split (6008's list: 0.55 / 0.90), so the walk is
  **63 % (G) / 80 % (L) of its own time**. Most is line 34273, the owner test (0.245 / 0.609 %). The block's other ASSERT-only checks (gold from diplomacy, city-state yields,
  34337-34451) hold 0.021 / 0.005 %, beneath, so nothing. Output: `results/lines-setTurnActive.txt`.
- Removing the ASSERTs changes no game result `[L, 0966, 2026-11-30]`: a release-pgo without `VPRELEASE_ERRORMSG` played G, L and S identically.
- Counts of the walk and the verdict: 7.3.

### 7.2 `IsInEnemyDominatedZone` from `AddTradePathToCache` (row "Zone look-up per plot of a trade path")

- **What lies beneath** `[L, 6008's named stacks, beneath6037.py]` (% of all cycles, G / L): the item 2.630 +- 0.340 / 1.991 +- 0.213; the `std::map` tree walk in `GetZoneByID`
  1.883 / 0.846; `GetZoneCity` (a city look-up by id) 0.349 / 0.135; `IsUpToDate` checks 0.228 / 0.079; **a whole tactical-map rebuild 0.093 +- 0.064 / 0.914 +- 0.107**: on L almost half of
  the item is the owner's map being rebuilt by the trade-path scoring, its first reader in that player-turn. A flag per zone cannot skip that rebuild (it needs the fresh zones); whether
  another reader would have paid it anyway is counted in the GAP (6015's form). Output: `results/beneath-6008.txt`.
- The answer is a function of (map owner, build of the owner's map, the plot's zone id) `[C]`, the KEY the GAP counts repeats of; its check (a repeat with another answer) must be 0.

### 7.3 Counts, upper bounds and verdicts

The run `[L]`: one plain GAP on the workstation, 2026-12-23 19:29-19:34 EST (0136 START #58127 under override #58088), `perf/evidence/6037/gap.sh` at `5700c52051`:
a fast build of the pin + `count-6037.patch` (`-DVP64_6037_COUNT`, DLL `4fbf7d3d`, 131 s), the pin layout's server `14ccb12a`, headless `run_server.py --load` on copies of the two saves,
G 350 -> 355 and L 200 -> 210, AI logs off, statistics log on, Release-5.5.1 data. **No change to game results**: the counting runs' `stats.db` against the pin's release-pgo DLL `7b751bf3`
on the same windows, `statscmp` IDENTICAL on both maps (G 15 tables, 56,713 rows; L 16 tables, 64,763 rows). Results: `perf/evidence/6037/results/table.txt` (the RULE's table),
`table-after-run.txt` (with the reading added after the run), `rows-G.csv`, `rows-L.csv`, `gap-logs.txt`.

**(a) Zone look-up per plot of a trade path.** Calls a turn (core update): **G 2.05 M** (1.24-2.51 M over turns 350-354), **L 0.53 M** (0.41-0.67 M over 200-209). Distinct
(map owner, build, zone) keys a turn: G 2,268, L 2,919. **Repeated: 99.889 % (G), 99.447 % (L)**; the same plot asked again in the same build: 98.9 / 96.8 %. Answers true 11.5 / 15.9 %;
zones without a city (ocean) 7.4 / 0.6 %. Calls outside the core update (not counted above) 105,529 / 22,998 in the window.
- **The key's check failed** (RULE.md, "After the run"): G 3,357 and L 526 repeats answered otherwise than their key's first call, only in the two turns around a city's change of
  hands (G 351-352, L 202-203; `MilitarySummary`: Egypt lost a city at 352, Polynesia at 203) `[L]`. Cause `[I]`: the zone keeps the lost city's id, `GetZoneCity()` no longer finds it
  and the answer turns false inside one build. So **a flag per zone taken at the build is not exact**, and the RULE gives no verdict for that fix. A fix that keeps the live city test
  (zone index per plot in a vector instead of the `std::map` walk, the zone's flag, then `GetZoneCity()` as today) is exact by construction.
- Rebuilds of the map made inside these calls: G 10 (of 300 on the core update), L 144 (of 1,183); **7 of 10 / 132 of 144 were next read by another reader** before any other rebuild:
  the rebuild beneath the item (L 0.914 %) only moves here; another reader pays it otherwise `[L]`.
- **Upper bounds** `[I]` (after the run, with the zone city's presence in the KEY: repeated share >= (calls - 2 x distinct) / calls = 0.9978 / 0.9889): the acceptance's formula
  2.62 [2.29, 2.96] % of a turn (G) and 1.97 [1.76, 2.18] % (L); without the rebuild beneath, **2.53 [2.13, 2.93] / 1.07 [0.75, 1.38] %**; keeping the live city test (`GetZoneCity`,
  0.349 / 0.135 %) leaves about **2.18 / 0.93 %**. Reading: worth a fix ticket (draft A in the 6037 issue), above the 0.3 % floor on both maps, the largest of section 5's rows.

**(b) Resource walk at a turn's end.** 57 resources; G 10,240 plots, 7 walks a turn (7 major civs), 583,680 owner tests a walk for 398 owned plots and 101 (plot, resource) hits;
L 5,133 plots, 20 walks a turn, 292,581 tests a walk for 66 owned plots. **ASSERT fails 0 / 0** on both maps. One pass instead of one per resource repeats nothing: 1 - 1/57 = 98.2 %
of the visits are repeats. **Upper bound** `[I]` = 0.982 x the walk's share: **0.339 [0.251, 0.427] % of a turn (G)**, **0.767 [0.675, 0.860] % (L)**; leaving the walk out of the build
(only where the ASSERTs are not compiled) 0.345 / 0.781 %. **Verdict (RULE): YES** (L above the floor; G at it). Draft B in the 6037 issue.

What is not shown: no time was measured; the bounds are 6008's shares times exact counts of two windows of two saves; the fix's own cost (a vector per map build; one pass with two
arrays of 57) is not in them.
